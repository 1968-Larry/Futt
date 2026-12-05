#include "radio_link.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "device.h"
#include "logging.h"
#include "seq_tracker.h"
#include "settings_hooks.h"
#include "settings_table.h"
#include "text_format.h"
#include "version.h"

// ---------- Receive interrupt ----------

static volatile bool gRxFlag = false;
static volatile uint32_t gRxFlagMs = 0;

// DIO1 signals both RxDone and TxDone. The timestamp is taken here, as
// close to the end of reception as possible, because time sync uses it.
static void IRAM_ATTR onDio1() {
  gRxFlag = true;
  gRxFlagMs = millis();
}

// ---------- State ----------

static FrameHandler gHandler = nullptr;
static uint32_t gLastTxMs = 0;
static uint16_t gTxSeq = 0;
static uint32_t gLastProtocolWarnMs = 0;
static bool gProtocolWarned = false;

struct TxItem {
  FrameType type;
  uint8_t body[kLongBodySize];
  uint8_t len;
  TxPriority priority;
  TxDoneFn done;
  uint16_t seq;  // assigned on first transmission
};

static const int kTxQueueSize = 8;
static TxItem gQueue[kTxQueueSize];
static int gQueueCount = 0;
static bool gInFlight = false;  // gQueue[0] has been transmitted and awaits its ACK
static uint32_t gSentAtMs = 0;
static uint32_t gWaitMs = 0;
static uint8_t gRetries = 0;

static const char* frameName(FrameType type) {
  switch (type) {
    case FrameType::Ack:
      return "Ack";
    case FrameType::TimeSync:
      return "TimeSync";
    case FrameType::SyncRequest:
      return "SyncRequest";
    case FrameType::SyncReply:
      return "SyncReply";
    case FrameType::Crossing:
      return "Crossing";
    case FrameType::ConfigValues:
      return "ConfigValues";
    case FrameType::DumpRequest:
      return "DumpRequest";
    case FrameType::LogChunk:
      return "LogChunk";
  }
  return "?";
}

// ---------- Raw reception ----------

// A frame read from the radio but not yet handled.
struct RawRx {
  bool valid;
  int state;
  size_t len;
  uint8_t data[256];
  RxMeta meta;
};

// The SX1262 transmits from the same buffer it receives into. A frame that
// has arrived but not been read yet when we are about to transmit is
// therefore read out first and held here until the transmit is done.
static RawRx gHeld;

static bool readRaw(RawRx* raw) {
  if (!gRxFlag) return false;
  noInterrupts();
  gRxFlag = false;
  uint32_t rxMs = gRxFlagMs;
  interrupts();

  size_t len = radio.getPacketLength();
  if (len > sizeof(raw->data)) len = sizeof(raw->data);
  raw->state = radio.readData(raw->data, len);
  raw->len = len;
  raw->meta.rxLocalMs = rxMs;
  raw->meta.rssi = radio.getRSSI();
  raw->meta.snr = radio.getSNR();
  raw->valid = true;
  radio.startReceive();
  return true;
}

// ---------- Transmit ----------

static bool transmitFrame(FrameType type, uint16_t seq, const void* body, size_t bodyLen) {
  uint8_t buf[kMaxFrameSize];
  size_t len = encodeFrame(type, gDevice.mac, seq, body, bodyLen, buf, sizeof(buf));
  if (len == 0) {
    logMsg(LogCat::Radio, "ERROR: could not encode %s frame", frameName(type));
    return false;
  }
  if (!gHeld.valid) readRaw(&gHeld);
  int state = radio.transmit(buf, len);
  // TxDone raised DIO1 as well; that is not a received frame.
  gRxFlag = false;
  radio.startReceive();
  gLastTxMs = millis();
  if (state != RADIOLIB_ERR_NONE) {
    logMsg(LogCat::Radio, "ERROR: transmit of %s failed, code=%d", frameName(type), state);
    return false;
  }
  return true;
}

bool radioSendNow(FrameType type, const void* body, size_t bodyLen) {
  return transmitFrame(type, 0, body, bodyLen);
}

bool radioSendAck(const uint8_t* target, uint16_t ackedSeq) {
  AckBody body;
  memcpy(body.target, target, 6);
  body.ackedSeq = ackedSeq;
  return transmitFrame(FrameType::Ack, 0, &body, sizeof(body));
}

static uint32_t drawWaitMs() {
  return cfg.ackTimeoutMs + (uint32_t)random(0, (long)cfg.ackJitterMs + 1);
}

static void popHead(bool delivered) {
  TxDoneFn done = gQueue[0].done;
  for (int i = 1; i < gQueueCount; i++) gQueue[i - 1] = gQueue[i];
  gQueueCount--;
  gInFlight = false;
  if (done != nullptr) done(delivered);
}

bool radioSendReliable(FrameType type, const void* body, size_t bodyLen, TxPriority priority,
                       TxDoneFn done) {
  if (bodyLen > kLongBodySize) return false;
  int firstMovable = gInFlight ? 1 : 0;

  if (gQueueCount >= kTxQueueSize) {
    // A crossing may push out the newest queued log chunk; nothing else is
    // ever dropped to make room.
    int victim = -1;
    if (priority == TxPriority::High) {
      for (int i = gQueueCount - 1; i >= firstMovable; i--) {
        if (gQueue[i].priority == TxPriority::Low) {
          victim = i;
          break;
        }
      }
    }
    if (victim < 0) {
      logMsg(LogCat::Radio, "WARNING: send queue full - %s frame dropped", frameName(type));
      return false;
    }
    TxDoneFn victimDone = gQueue[victim].done;
    for (int i = victim + 1; i < gQueueCount; i++) gQueue[i - 1] = gQueue[i];
    gQueueCount--;
    if (victimDone != nullptr) victimDone(false);
  }

  int index = gQueueCount;
  if (priority == TxPriority::High) {
    index = firstMovable;
    while (index < gQueueCount && gQueue[index].priority == TxPriority::High) index++;
  }
  for (int i = gQueueCount; i > index; i--) gQueue[i] = gQueue[i - 1];
  TxItem& item = gQueue[index];
  item.type = type;
  memset(item.body, 0, sizeof(item.body));
  if (bodyLen > 0) memcpy(item.body, body, bodyLen);
  item.len = (uint8_t)bodyLen;
  item.priority = priority;
  item.done = done;
  item.seq = 0;
  gQueueCount++;
  return true;
}

// Frames whose progress is logged. Log chunks are not: a dump is hundreds
// of them and would flood the very log being collected.
static bool isQuiet(FrameType type) {
  return type == FrameType::LogChunk;
}

static void driveReliable(uint32_t nowMs) {
  if (gQueueCount == 0) return;
  TxItem& head = gQueue[0];

  if (!gInFlight) {
    gTxSeq = seqNext(gTxSeq);
    head.seq = gTxSeq;
    gRetries = 0;
    gInFlight = true;
    if (!isQuiet(head.type)) {
      logMsg(LogCat::Ack, "Sending %s seq=%u (attempt 1/%lu)", frameName(head.type), head.seq,
             (unsigned long)cfg.maxRetries + 1);
    }
    transmitFrame(head.type, head.seq, head.body, head.len);
    gSentAtMs = millis();
    gWaitMs = drawWaitMs();
    return;
  }

  if ((uint32_t)(nowMs - gSentAtMs) <= gWaitMs) return;
  if (gRetries < cfg.maxRetries) {
    gRetries++;
    if (!isQuiet(head.type)) {
      logMsg(LogCat::Ack, "Retransmission %u/%lu of %s seq=%u", gRetries,
             (unsigned long)cfg.maxRetries, frameName(head.type), head.seq);
    }
    transmitFrame(head.type, head.seq, head.body, head.len);
    gSentAtMs = millis();
    gWaitMs = drawWaitMs();
    return;
  }
  logMsg(LogCat::Ack, "FAILED: %s seq=%u got no ACK after %u retransmissions", frameName(head.type),
         head.seq, gRetries);
  popHead(false);
}

// ---------- Receive ----------

static void handleAck(const DecodedFrame& frame) {
  AckBody ack;
  memcpy(&ack, frame.body, sizeof(ack));
  if (!macEquals(ack.target, gDevice.mac)) return;
  if (!gInFlight || gQueueCount == 0 || ack.ackedSeq != gQueue[0].seq) return;
  if (!isQuiet(gQueue[0].type)) {
    char mac[13];
    macToStr(frame.header.src, mac);
    logMsg(LogCat::Ack, "ACK received from %s for %s seq=%u", mac, frameName(gQueue[0].type),
           ack.ackedSeq);
  }
  popHead(true);
}

static void warnForeignFrame(DecodeResult result) {
  // A unit with other firmware keeps transmitting; say so now and then.
  uint32_t now = millis();
  if (gProtocolWarned && (uint32_t)(now - gLastProtocolWarnMs) < 30000UL) return;
  gProtocolWarned = true;
  gLastProtocolWarnMs = now;
  logMsg(LogCat::Radio, "WARNING: frame ignored - %s. Flash the same firmware (v%s) on all units.",
         decodeResultName(result), FW_VERSION_STRING);
}

// Frames from another FUTT system, or from a unit with a different system
// password: counted, and reported at most every 30 s.
static uint32_t gBadCheckCount = 0;
static uint32_t gLastBadCheckWarnMs = 0;
static bool gBadCheckWarned = false;

static void noteBadCheck() {
  gBadCheckCount++;
  uint32_t now = millis();
  if (gBadCheckWarned && (uint32_t)(now - gLastBadCheckWarnMs) < 30000UL) return;
  logMsg(LogCat::Radio,
         "WARNING: %lu frame(s) failed the check - another FUTT system nearby, or a unit with a "
         "different system password",
         (unsigned long)gBadCheckCount);
  gBadCheckWarned = true;
  gLastBadCheckWarnMs = now;
  gBadCheckCount = 0;
}

static void processRaw(const RawRx& raw) {
  if (raw.state == RADIOLIB_ERR_CRC_MISMATCH) {
    logMsg(LogCat::Radio, "Frame with radio CRC error discarded");
    return;
  }
  if (raw.state != RADIOLIB_ERR_NONE) {
    logMsg(LogCat::Radio, "ERROR: reading frame failed, code=%d", raw.state);
    return;
  }

  DecodedFrame frame;
  DecodeResult result = decodeFrame(raw.data, raw.len, &frame);
  if (result == DecodeResult::OldFirmware || result == DecodeResult::OtherProtocol) {
    warnForeignFrame(result);
    return;
  }
  if (result == DecodeResult::BadCheck) {
    noteBadCheck();
    return;
  }
  if (result != DecodeResult::Ok) {
    logMsg(LogCat::Radio, "Frame discarded (%u bytes): %s", (unsigned)raw.len,
           decodeResultName(result));
    return;
  }
  if (macEquals(frame.header.src, gDevice.mac)) return;  // own echo

  if ((FrameType)frame.header.type == FrameType::Ack) handleAck(frame);
  if (gHandler != nullptr) gHandler(frame, raw.meta);
}

static void receivePending() {
  // A handler may transmit (an ACK, say), which may hold a new frame, so
  // keep going until nothing is left.
  static RawRx raw;
  for (int guard = 0; guard < 4; guard++) {
    if (gHeld.valid) {
      raw = gHeld;
      gHeld.valid = false;
    } else if (!readRaw(&raw)) {
      return;
    }
    processRaw(raw);
  }
}

// ---------- Public ----------

void radioLinkInit(FrameHandler handler) {
  gHandler = handler;
  // A random first sequence number: if this unit restarts quickly, its
  // first new frame must not look like a repeat of its last one.
  gTxSeq = (uint16_t)(esp_random() & 0xFFFF);
  radio.setDio1Action(onDio1);
  radio.startReceive();
}

void radioLinkTick(uint32_t nowMs) {
  receivePending();
  driveReliable(nowMs);
}

bool radioReliableBusy() {
  return gInFlight;
}

uint8_t radioReliableAttempt() {
  return gRetries;
}

uint32_t radioLastTxMs() {
  return gLastTxMs;
}

uint32_t radioAirtimeMs(size_t frameLen) {
  return (uint32_t)(radio.getTimeOnAir(frameLen) / 1000UL);
}

bool hookTxPower(uint32_t raw, char* err, size_t errLen) {
  int state = radio.setOutputPower((int8_t)(int32_t)raw);
  if (state != RADIOLIB_ERR_NONE) {
    snprintf(err, errLen, "radio.setOutputPower failed, code=%d", state);
    return false;
  }
  return true;
}
