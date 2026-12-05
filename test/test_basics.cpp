// Formatting, calendar time, CRC, frame encoding and sequence tracking.

#include "civil_time.h"
#include "crc32.h"
#include "protocol.h"
#include "seq_tracker.h"
#include "sha256.h"
#include "test_main.h"
#include "text_format.h"
#include "unit_role.h"
#include "version.h"

TEST(format_race_time) {
  char buf[16];
  formatRaceTime(0, buf, sizeof(buf));
  CHECK_STR(buf, "00.00");
  formatRaceTime(14004, buf, sizeof(buf));
  CHECK_STR(buf, "14.00");
  formatRaceTime(14005, buf, sizeof(buf));
  CHECK_STR(buf, "14.01");
  formatRaceTime(59996, buf, sizeof(buf));
  CHECK_STR(buf, "01:00.00");
  formatRaceTime(83456, buf, sizeof(buf));
  CHECK_STR(buf, "01:23.46");
}

TEST(format_margin_and_tag) {
  char buf[16];
  formatMargin(340, buf, sizeof(buf));
  CHECK_STR(buf, "0.34");
  formatMargin(0, buf, sizeof(buf));
  CHECK_STR(buf, "0.00");
  formatMargin(12345, buf, sizeof(buf));
  CHECK_STR(buf, "12.35");
  formatRacerTag(1, 22, false, buf, sizeof(buf));
  CHECK_STR(buf, " 22");
  formatRacerTag(1, 22, true, buf, sizeof(buf));
  CHECK_STR(buf, " *22");
  formatRacerTag(0, 0, true, buf, sizeof(buf));
  CHECK_STR(buf, "");
}

TEST(mac_round_trip) {
  uint8_t mac[6] = {0x70, 0xAF, 0x09, 0xD4, 0x3B, 0xC0};
  char text[13];
  macToStr(mac, text);
  CHECK_STR(text, "70AF09D43BC0");
  uint8_t back[6];
  CHECK(macFromStr("70af09d43bc0", back));
  CHECK(macEquals(mac, back));
  CHECK(!macFromStr("70AF09D43BC", back));
  CHECK(!macFromStr("70AF09D43BCG", back));
}

TEST(enum_names_round_trip) {
  MatchMode m;
  CHECK(parseMatchMode("NOCHIP", &m));
  CHECK_STR(matchModeName(m), "NOCHIP");
  CHECK(!parseMatchMode("nochip", &m));
  TimingMode t;
  CHECK(parseTimingMode("PARASLALOM", &t));
  CHECK_STR(timingModeName(t), "PARASLALOM");
  CHECK_STR(roleName(Role::Finish), "MASTER");
  CHECK_STR(statusName(ResultStatus::Estimated), "ESTIMATED");
}

TEST(crc32_known_value) {
  const char* text = "123456789";
  CHECK_EQ(crc32((const uint8_t*)text, 9), 0xCBF43926u);
  uint32_t part = crc32Update(0, (const uint8_t*)text, 4);
  CHECK_EQ(crc32Update(part, (const uint8_t*)text + 4, 5), 0xCBF43926u);
}

static const uint8_t kSrc[6] = {1, 2, 3, 4, 5, 6};

TEST(frame_sizes) {
  CHECK_EQ(kShortFrameSize, 22);
  CHECK_EQ(kLongFrameSize, 33);
  for (uint8_t t = 1; t <= 8; t++) CHECK(frameBodySize(t) != 0);
  CHECK_EQ(frameBodySize(0), 0);
  CHECK_EQ(frameBodySize(9), 0);
}

TEST(frame_round_trip_crossing) {
  CrossingBody body;
  memset(&body, 0, sizeof(body));
  body.syncedTime = 123456789u;
  body.major = 1;
  body.minor = 22;
  body.rssi = -61;
  body.candidates = 3;
  body.lane = 5;
  body.margin = 9;
  body.flags = kCrossHasBeacon;
  body.role = (uint8_t)Role::Split;

  uint8_t buf[kMaxFrameSize];
  size_t len = encodeFrame(FrameType::Crossing, kSrc, 77, &body, sizeof(body), buf, sizeof(buf));
  CHECK_EQ(len, kLongFrameSize);
  CHECK_EQ(buf[0], LORA_PROTOCOL_VERSION);

  DecodedFrame frame;
  CHECK(decodeFrame(buf, len, &frame) == DecodeResult::Ok);
  CHECK_EQ(frame.header.type, (int)FrameType::Crossing);
  CHECK_EQ(frame.header.seq, 77);
  CHECK(macEquals(frame.header.src, kSrc));
  CrossingBody out;
  memcpy(&out, frame.body, sizeof(out));
  CHECK_EQ(out.syncedTime, 123456789u);
  CHECK_EQ(out.minor, 22);
  CHECK_EQ(out.rssi, -61);
  CHECK_EQ(out.role, (int)Role::Split);
}

TEST(frame_short_body_zero_padded) {
  uint8_t buf[kMaxFrameSize];
  size_t len = encodeFrame(FrameType::SyncRequest, kSrc, 0, nullptr, 0, buf, sizeof(buf));
  CHECK_EQ(len, kShortFrameSize);
  DecodedFrame frame;
  CHECK(decodeFrame(buf, len, &frame) == DecodeResult::Ok);
  for (size_t i = 0; i < frame.bodyLen; i++) CHECK_EQ(frame.body[i], 0);
}

TEST(frame_rejects_corruption) {
  AckBody body;
  memcpy(body.target, kSrc, 6);
  body.ackedSeq = 5;
  uint8_t buf[kMaxFrameSize];
  size_t len = encodeFrame(FrameType::Ack, kSrc, 0, &body, sizeof(body), buf, sizeof(buf));
  DecodedFrame frame;

  buf[12] ^= 0x01;
  CHECK(decodeFrame(buf, len, &frame) == DecodeResult::BadCheck);
  buf[12] ^= 0x01;

  // Right size for the long format, but an Ack must be short.
  uint8_t longBuf[kLongFrameSize];
  memset(longBuf, 0, sizeof(longBuf));
  memcpy(longBuf, buf, len);
  CHECK(decodeFrame(longBuf, kLongFrameSize, &frame) == DecodeResult::BadLength);

  CHECK(decodeFrame(buf, 21, &frame) == DecodeResult::BadLength);

  buf[1] = 99;
  CHECK(decodeFrame(buf, len, &frame) == DecodeResult::UnknownType);
}

TEST(frame_detects_old_firmware_and_other_protocols) {
  uint8_t buf[37];
  memset(buf, 0, sizeof(buf));
  DecodedFrame frame;
  buf[0] = 5;  // a message type of firmware before 1.5
  CHECK(decodeFrame(buf, 22, &frame) == DecodeResult::OldFirmware);
  CHECK(decodeFrame(buf, 33, &frame) == DecodeResult::OldFirmware);
  CHECK(decodeFrame(buf, 37, &frame) == DecodeResult::OldFirmware);
  buf[0] = 0xA7;
  CHECK(decodeFrame(buf, 22, &frame) == DecodeResult::OtherProtocol);
}

TEST(encode_rejects_bad_input) {
  uint8_t buf[kMaxFrameSize];
  uint8_t big[kLongBodySize + 1] = {0};
  CHECK_EQ(encodeFrame(FrameType::Ack, kSrc, 0, big, kShortBodySize + 1, buf, sizeof(buf)), 0);
  CHECK_EQ(encodeFrame(FrameType::Crossing, kSrc, 1, big, 4, buf, 20), 0);
  CHECK_EQ(encodeFrame((FrameType)42, kSrc, 1, big, 0, buf, sizeof(buf)), 0);
}

TEST(seq_basic_flow) {
  SeqState s = {0, false};
  uint16_t missing;
  CHECK(seqClassify(&s, 10, &missing) == SeqVerdict::First);
  CHECK(seqClassify(&s, 11, &missing) == SeqVerdict::InOrder);
  CHECK(seqClassify(&s, 11, &missing) == SeqVerdict::Repeat);
  CHECK(!seqIsNew(SeqVerdict::Repeat));
  CHECK(seqClassify(&s, 14, &missing) == SeqVerdict::Gap);
  CHECK_EQ(missing, 2);
  CHECK(seqClassify(&s, 3, &missing) == SeqVerdict::Restarted);
  CHECK_EQ(s.last, 3);
  CHECK(seqClassify(&s, 4, &missing) == SeqVerdict::InOrder);
}

TEST(seq_wraps_skipping_zero) {
  CHECK_EQ(seqNext(0xFFFF), 1);
  CHECK_EQ(seqNext(0), 1);
  CHECK_EQ(seqNext(41), 42);
  SeqState s = {0xFFFF, true};
  uint16_t missing;
  CHECK(seqClassify(&s, 1, &missing) == SeqVerdict::InOrder);
  s.last = 0xFFFE;
  CHECK(seqClassify(&s, 2, &missing) == SeqVerdict::Gap);
  CHECK_EQ(missing, 2);  // 0xFFFF and 1 were lost
}

TEST(format_tag_id) {
  char buf[24];
  formatTagId(1, 22, buf, sizeof(buf));
  CHECK_STR(buf, "0001:0016 (#22)");
  formatTagId(0, 0, buf, sizeof(buf));
  CHECK_STR(buf, "no tag");
}

TEST(civil_time_round_trip) {
  char iso[24];
  formatIsoUtc(0, iso, sizeof(iso));
  CHECK_STR(iso, "1970-01-01T00:00:00Z");

  uint32_t epoch = 0;
  CHECK(parseIsoUtc("2026-12-05T17:28:00Z", &epoch));
  CHECK_EQ(epoch, 1796491680UL);
  formatIsoUtc(epoch, iso, sizeof(iso));
  CHECK_STR(iso, "2026-12-05T17:28:00Z");
  CHECK_EQ(civilWeekday(epoch), 6);  // Saturday

  CHECK(parseIsoUtc("2000-01-01T00:00:00", &epoch));  // Z is optional
  CHECK_EQ(epoch, 946684800UL);
  CHECK_EQ(civilWeekday(epoch), 6);
  CHECK(parseIsoUtc("2028-02-29T23:59:59Z", &epoch));  // leap day
  formatIsoUtc(epoch, iso, sizeof(iso));
  CHECK_STR(iso, "2028-02-29T23:59:59Z");
  CHECK(parseIsoUtc("2099-12-31T23:59:59Z", &epoch));
  formatIsoUtc(epoch, iso, sizeof(iso));
  CHECK_STR(iso, "2099-12-31T23:59:59Z");

  // Every day of 2000..2099 survives the round trip.
  for (uint32_t day = 10957; day < 47482; day++) {
    CivilTime t = civilFromEpoch(day * 86400UL + 3661);
    CHECK(civilIsValid(t));
    CHECK_EQ(civilToEpoch(t), day * 86400UL + 3661);
  }
}

TEST(civil_time_rejects_bad_text) {
  uint32_t epoch = 0;
  CHECK(!parseIsoUtc("2026-02-29T00:00:00Z", &epoch));  // not a leap year
  CHECK(!parseIsoUtc("1999-12-31T23:59:59Z", &epoch));
  CHECK(!parseIsoUtc("2026-12-05 17:28:00", &epoch));
  CHECK(!parseIsoUtc("2026-12-05T24:00:00Z", &epoch));
  CHECK(!parseIsoUtc("2026-12-05T17:28:00+01:00", &epoch));
  CHECK(!parseIsoUtc("2026-12-05T17:28:00ZZ", &epoch));
  CHECK(!parseIsoUtc("2026-12-5T17:28:00Z", &epoch));
  CHECK(!parseIsoUtc("", &epoch));
  CHECK(!parseIsoUtc(nullptr, &epoch));
}

TEST(role_choice_parse_and_resolve) {
  RoleChoice c = RoleChoice::Auto;
  CHECK(parseRoleChoice("master", &c) && c == RoleChoice::Master);
  CHECK(parseRoleChoice("  Split ", &c) && c == RoleChoice::Split);
  CHECK(parseRoleChoice("START", &c) && c == RoleChoice::Start);
  CHECK(parseRoleChoice("auto", &c) && c == RoleChoice::Auto);
  CHECK(!parseRoleChoice("", &c));
  CHECK(!parseRoleChoice("finish", &c));
  CHECK(!parseRoleChoice("start split", &c));
  CHECK(!parseRoleChoice("masterful", &c));
  CHECK(!parseRoleChoice(nullptr, &c));
  CHECK_STR(roleChoiceName(RoleChoice::Split), "SPLIT");

  // AUTO keeps the old behaviour: MAC first, then the jumper.
  CHECK(resolveRole(RoleChoice::Auto, true, true) == Role::Finish);
  CHECK(resolveRole(RoleChoice::Auto, false, true) == Role::Split);
  CHECK(resolveRole(RoleChoice::Auto, false, false) == Role::Start);
  // A chosen role wins over both.
  CHECK(resolveRole(RoleChoice::Start, true, true) == Role::Start);
  CHECK(resolveRole(RoleChoice::Master, false, true) == Role::Finish);
  CHECK(resolveRole(RoleChoice::Split, false, false) == Role::Split);
}

static void toHex(const uint8_t* data, size_t len, char* out) {
  for (size_t i = 0; i < len; i++) sprintf(out + 2 * i, "%02x", data[i]);
}

TEST(sha256_and_hmac_known_values) {
  uint8_t d[32];
  char hex[65];
  sha256((const uint8_t*)"abc", 3, d);
  toHex(d, 32, hex);
  CHECK_STR(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  const char* two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";  // 2 blocks
  sha256((const uint8_t*)two, strlen(two), d);
  toHex(d, 32, hex);
  CHECK_STR(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

  // RFC 4231 test case 2
  HmacKey key;
  hmacSha256Init(&key, (const uint8_t*)"Jefe", 4);
  const char* msg = "what do ya want for nothing?";
  hmacSha256(key, (const uint8_t*)msg, strlen(msg), d);
  toHex(d, 32, hex);
  CHECK_STR(hex, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
}

TEST(frame_check_depends_on_system_password) {
  AckBody body;
  memcpy(body.target, kSrc, 6);
  body.ackedSeq = 7;
  uint8_t buf[kMaxFrameSize];
  DecodedFrame frame;

  frameSetPassword("club-a");
  uint16_t fingerprintA = frameKeyFingerprint();
  size_t len = encodeFrame(FrameType::Ack, kSrc, 0, &body, sizeof(body), buf, sizeof(buf));
  CHECK(decodeFrame(buf, len, &frame) == DecodeResult::Ok);

  frameSetPassword("club-b");
  CHECK(frameKeyFingerprint() != fingerprintA);
  CHECK(decodeFrame(buf, len, &frame) == DecodeResult::BadCheck);

  frameSetPassword("club-a");
  CHECK(frameKeyFingerprint() == fingerprintA);
  CHECK(decodeFrame(buf, len, &frame) == DecodeResult::Ok);
  frameSetPassword(kDefaultSystemPassword);  // leave the default for other tests
}
