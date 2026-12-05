#pragma once
// SHA-256 and HMAC-SHA256 (FIPS 180-4, RFC 2104). Small and portable, so
// the same code runs on the units and in the host tests.

#include <stddef.h>
#include <stdint.h>

struct Sha256 {
  uint32_t state[8];
  uint64_t bitLen;
  uint8_t block[64];
  size_t blockLen;
};

void sha256Init(Sha256* ctx);
void sha256Update(Sha256* ctx, const uint8_t* data, size_t len);
void sha256Final(Sha256* ctx, uint8_t digest[32]);
void sha256(const uint8_t* data, size_t len, uint8_t digest[32]);

// HMAC with the inner and outer pads already absorbed, so each message
// costs two compressions fewer.
struct HmacKey {
  Sha256 inner;
  Sha256 outer;
};

void hmacSha256Init(HmacKey* key, const uint8_t* secret, size_t secretLen);
void hmacSha256(const HmacKey& key, const uint8_t* data, size_t len, uint8_t mac[32]);
