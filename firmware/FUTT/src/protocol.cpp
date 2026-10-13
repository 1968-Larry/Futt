#include "protocol.h"

#include <string.h>

#include "crc32.h"
#include "version.h"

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
  size_t total = kFrameHeaderSize + bodySize + kFrameCrcSize;
  if (outCap < total) return 0;

  FrameHeader header;
  header.proto = LORA_PROTOCOL_VERSION;
  header.type = (uint8_t)type;
  memcpy(header.src, src, 6);
  header.seq = seq;

  memset(out, 0, total);
  memcpy(out, &header, kFrameHeaderSize);
  if (bodyLen > 0) memcpy(out + kFrameHeaderSize, body, bodyLen);
  uint32_t crc = crc32(out, kFrameHeaderSize + bodySize);
  memcpy(out + kFrameHeaderSize + bodySize, &crc, kFrameCrcSize);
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
  if (len != kFrameHeaderSize + bodySize + kFrameCrcSize) return DecodeResult::BadLength;

  uint32_t received;
  memcpy(&received, data + kFrameHeaderSize + bodySize, kFrameCrcSize);
  if (received != crc32(data, kFrameHeaderSize + bodySize)) return DecodeResult::BadCrc;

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
    case DecodeResult::BadCrc:
      return "CRC-32 mismatch";
  }
  return "?";
}
