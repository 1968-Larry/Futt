#pragma once
// LoRa frame format shared by all units.
//
// Every frame is: header (10 bytes) + body (fixed per frame type) + check
// (4 bytes over header and body: the first bytes of HMAC-SHA256 keyed with
// the system password). There are exactly two frame lengths:
//   short frame: 22 bytes (8-byte body)   ~92 ms airtime
//   long frame:  33 bytes (19-byte body)  ~121 ms airtime
// Each frame type always uses the same length, and the receiver rejects a
// frame whose length does not match its type. The radio's own CRC-16 is
// also enabled, so a frame that fails the check is almost never a damaged
// one: it comes from another FUTT system, or from a unit with a different
// system password. Units only talk to units with the same password.
//
// Sequence numbers: only reliable frames (Crossing, LogChunk) carry a
// non-zero seq, from a per-device counter that skips 0. The receiver uses
// it to detect retransmissions and lost frames. Fire-and-forget frames use
// seq 0 so they never disturb that tracking.

#include <stddef.h>
#include <stdint.h>

enum class FrameType : uint8_t {
  Ack = 1,           // short  any -> any      acknowledges one reliable frame
  TimeSync = 2,      // short  master -> all   master clock + client config hash
  SyncRequest = 3,   // short  client -> master "please send a time sync now"
  SyncReply = 4,     // short  client -> master liveness + role, firmware, config hash
  Crossing = 5,      // long   client -> master photocell/button trigger (reliable)
  ConfigValues = 6,  // long   master -> all   up to three client setting values
  DumpRequest = 7,   // short  master -> one   send me your SUPERDEBUG buffer
  LogChunk = 8,      // long   client -> master piece of a SUPERDEBUG buffer (reliable)
};

static const size_t kFrameHeaderSize = 10;
static const size_t kFrameCheckSize = 4;

// Used until a system password is set in the setup portal.
static const char* const kDefaultSystemPassword = "FUTT";
static const size_t kShortBodySize = 8;
static const size_t kLongBodySize = 19;
static const size_t kShortFrameSize = kFrameHeaderSize + kShortBodySize + kFrameCheckSize;  // 22
static const size_t kLongFrameSize = kFrameHeaderSize + kLongBodySize + kFrameCheckSize;    // 33
static const size_t kMaxFrameSize = kLongFrameSize;

#pragma pack(push, 1)
struct FrameHeader {
  uint8_t proto;   // LORA_PROTOCOL_VERSION
  uint8_t type;    // FrameType
  uint8_t src[6];  // sender MAC
  uint16_t seq;    // 0 for fire-and-forget frames
};

struct AckBody {
  uint8_t target[6];  // who sent the frame being acknowledged
  uint16_t ackedSeq;
};

struct TimeSyncBody {
  uint32_t masterMillis;  // master's millis() when the frame was built
  uint16_t configHash;    // hash of the client settings the master wants
  uint8_t reserved[2];
};

struct SyncRequestBody {
  uint8_t reserved[8];
};

struct SyncReplyBody {
  uint16_t configHash;  // hash of the client settings this client runs
  uint8_t role;         // Role
  uint8_t fwMajor;
  uint8_t fwMinor;
  uint8_t fwPatch;
  uint16_t batteryMv;  // client battery voltage; 0 = not measured or no battery
};

// Crossing flags
static const uint8_t kCrossHasBeacon = 0x01;  // a tag identity is included
static const uint8_t kCrossUncertain = 0x02;  // the identification was not confident

struct CrossingBody {
  uint32_t syncedTime;  // trigger time in the master's clock
  uint16_t major;
  uint16_t minor;
  int8_t rssi;
  uint8_t candidates;  // tags seen in the crossing window
  uint8_t lane;        // GPIO that triggered (0 = PRG button)
  int8_t margin;       // dB to the runner-up, kNoMargin if none
  uint8_t flags;
  uint8_t role;  // Role of the sender (Start or Split)
  uint8_t reserved[5];
};

static const uint8_t kConfigEntriesPerFrame = 3;

struct ConfigEntry {
  uint8_t wireId;  // which setting
  uint32_t value;  // raw 32-bit value (float bits for float settings)
};

struct ConfigValuesBody {
  uint16_t configHash;  // the configuration these values belong to
  uint8_t total;        // how many values make up the full configuration
  uint8_t count;        // valid entries in this frame (1..3)
  ConfigEntry entries[kConfigEntriesPerFrame];
};

struct DumpRequestBody {
  uint8_t target[6];
  uint8_t reserved[2];
};

static const uint8_t kLogChunkTextSize = 17;
static const uint8_t kLogChunkLast = 0x01;  // final chunk of the dump

struct LogChunkBody {
  uint8_t len;  // valid bytes in text
  uint8_t flags;
  char text[kLogChunkTextSize];  // not NUL-terminated
};
#pragma pack(pop)

static_assert(sizeof(FrameHeader) == kFrameHeaderSize, "header size");
static_assert(sizeof(AckBody) == kShortBodySize, "ack body size");
static_assert(sizeof(TimeSyncBody) == kShortBodySize, "sync body size");
static_assert(sizeof(SyncRequestBody) == kShortBodySize, "sync request body size");
static_assert(sizeof(SyncReplyBody) == kShortBodySize, "sync reply body size");
static_assert(sizeof(CrossingBody) == kLongBodySize, "crossing body size");
static_assert(sizeof(ConfigValuesBody) == kLongBodySize, "config body size");
static_assert(sizeof(DumpRequestBody) == kShortBodySize, "dump request body size");
static_assert(sizeof(LogChunkBody) == kLongBodySize, "log chunk body size");

// Body size of a frame type, or 0 if the type is unknown.
size_t frameBodySize(uint8_t type);

// Sets the key for the frame check (call once at boot). Until then the
// default password is used.
void frameSetPassword(const char* password);
// Two bytes derived from the key, shown at boot and on the setup page so
// units can be compared without showing the password.
uint16_t frameKeyFingerprint();

// Builds a complete frame (header + body + check) into out. body may be
// shorter than the type's body size; the rest is zero-filled. Returns the
// frame length, or 0 if the type is unknown or out is too small.
size_t encodeFrame(FrameType type, const uint8_t* src, uint16_t seq, const void* body,
                   size_t bodyLen, uint8_t* out, size_t outCap);

enum class DecodeResult : uint8_t {
  Ok,
  BadLength,      // length matches no frame size, or not the size of its type
  OldFirmware,    // looks like a frame from firmware before 1.5
  OtherProtocol,  // some other protocol version
  UnknownType,
  BadCheck,  // damaged, or another system / another system password
};

struct DecodedFrame {
  FrameHeader header;
  uint8_t body[kLongBodySize];
  size_t bodyLen;
};

DecodeResult decodeFrame(const uint8_t* data, size_t len, DecodedFrame* out);
const char* decodeResultName(DecodeResult result);
