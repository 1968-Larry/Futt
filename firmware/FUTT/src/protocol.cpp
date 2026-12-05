#include "protocol.h"

#include <string.h>

#include "sha256.h"
#include "version.h"

static HmacKey gKey;
static bool gKeyReady = false;

void frameSetPassword(const char* password) {
  hmacSha256Init(&gKey, (const uint8_t*)password, strlen(password));
  gKeyReady = true;
}

static const HmacKey& key() {
  if (!gKeyReady) frameSetPassword(kDefaultSystemPassword);
  return gKey;
}

static void frameCheck(const uint8_t* data, size_t len, uint8_t out[kFrameCheckSize]) {
  uint8_t mac[32];
  hmacSha256(key(), data, len, mac);
  memcpy(out, mac, kFrameCheckSize);
}

uint16_t frameKeyFingerprint() {
  static const uint8_t kLabel[] = "FUTT key fingerprint";
  uint8_t mac[32];
  hmacSha256(key(), kLabel, sizeof(kLabel) - 1, mac);
  return (uint16_t)(mac[0] << 8 | mac[1]);
}

size_t frameBodySize(uint8_t type) {
  switch ((FrameType)type) {
    case FrameType::Ack:
    case FrameType::TimeSync:
    case FrameType::SyncRequest:
    case FrameType::SyncReply:
    case FrameType::DumpRequest:
      return kShortBodySize;
    case FrameType::Crossing:
    case FrameType::ConfigValues:
    case FrameType::LogChunk:
      return kLongBodySize;
  }
  return 0;
}

size_t encodeFrame(FrameType type, const uint8_t* src, uint16_t seq, const void* body,
                   size_t bodyLen, uint8_t* out, size_t outCap) {
  size_t bodySize = frameBodySize((uint8_t)type);
  if (bodySize == 0 || bodyLen > bodySize) return 0;
  size_t total = kFrameHeaderSize + bodySize + kFrameCheckSize;
  if (outCap < total) return 0;

  FrameHeader header;
  header.proto = LORA_PROTOCOL_VERSION;
  header.type = (uint8_t)type;
  memcpy(header.src, src, 6);
  header.seq = seq;

  memset(out, 0, total);
  memcpy(out, &header, kFrameHeaderSize);
  if (bodyLen > 0) memcpy(out + kFrameHeaderSize, body, bodyLen);
  frameCheck(out, kFrameHeaderSize + bodySize, out + kFrameHeaderSize + bodySize);
  return total;
}

DecodeResult decodeFrame(const uint8_t* data, size_t len, DecodedFrame* out) {
  if (len != kShortFrameSize && len != kLongFrameSize) {
    // Firmware before 1.5 used 22, 33 and 37 byte packets starting with a type of 2..9.
    if (len == 37 && data[0] >= 2 && data[0] <= 9) return DecodeResult::OldFirmware;
    return DecodeResult::BadLength;
  }
  if (data[0] != LORA_PROTOCOL_VERSION) {
    return (data[0] >= 2 && data[0] <= 9) ? DecodeResult::OldFirmware : DecodeResult::OtherProtocol;
  }
  size_t bodySize = frameBodySize(data[1]);
  if (bodySize == 0) return DecodeResult::UnknownType;
  if (len != kFrameHeaderSize + bodySize + kFrameCheckSize) return DecodeResult::BadLength;

  uint8_t expected[kFrameCheckSize];
  frameCheck(data, kFrameHeaderSize + bodySize, expected);
  if (memcmp(expected, data + kFrameHeaderSize + bodySize, kFrameCheckSize) != 0) {
    return DecodeResult::BadCheck;
  }

  memcpy(&out->header, data, kFrameHeaderSize);
  memcpy(out->body, data + kFrameHeaderSize, bodySize);
  out->bodyLen = bodySize;
  return DecodeResult::Ok;
}

const char* decodeResultName(DecodeResult result) {
  switch (result) {
    case DecodeResult::Ok:
      return "ok";
    case DecodeResult::BadLength:
      return "unexpected length";
    case DecodeResult::OldFirmware:
      return "sender runs firmware older than 1.5";
    case DecodeResult::OtherProtocol:
      return "different protocol version";
    case DecodeResult::UnknownType:
      return "unknown frame type";
    case DecodeResult::BadCheck:
      return "check failed (another FUTT system, or a different system password)";
  }
  return "?";
}
