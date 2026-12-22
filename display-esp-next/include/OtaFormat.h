#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include "OtaPublicKey.h"

#pragma pack(push, 1)
struct OtaHeader {
  char magic[4];           // SCU1
  char target[4];          // DISP oder SENS
  uint32_t imageSize;      // little endian
  uint8_t imageSha256[32];
  uint8_t signature[256];  // RSA-2048 ueber die ersten 44 Byte
};

struct OtaBleStatus {
  uint8_t phase;           // 0 bereit, 1 Header, 2 Daten, 3 fertig, 4 Fehler
  uint8_t error;
  uint32_t received;
  uint32_t expected;
};
#pragma pack(pop)

static_assert(sizeof(OtaHeader) == 300, "OTA-Paketkopf");
static_assert(sizeof(OtaBleStatus) == 10, "OTA-Status");

inline bool otaHeaderValid(const OtaHeader& header, const char target[4], size_t maxSize) {
  if (memcmp(header.magic, "SCU1", 4) || memcmp(header.target, target, 4) ||
      header.imageSize < 1024 || header.imageSize > maxSize) return false;
  uint8_t digest[32];
  const mbedtls_md_info_t* sha = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (!sha || mbedtls_md(sha, reinterpret_cast<const uint8_t*>(&header), 44, digest) != 0) return false;
  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  const int parsed = mbedtls_pk_parse_public_key(
      &key, reinterpret_cast<const uint8_t*>(kOtaPublicKey), sizeof(kOtaPublicKey));
  const bool valid = parsed == 0 &&
      mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, digest, sizeof(digest),
                        header.signature, sizeof(header.signature)) == 0;
  mbedtls_pk_free(&key);
  return valid;
}

class OtaDigest {
 public:
  OtaDigest() { mbedtls_md_init(&context_); }
  ~OtaDigest() { mbedtls_md_free(&context_); }
  bool begin() {
    mbedtls_md_free(&context_);
    mbedtls_md_init(&context_);
    const mbedtls_md_info_t* sha = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return sha && mbedtls_md_setup(&context_, sha, 0) == 0 &&
           mbedtls_md_starts(&context_) == 0;
  }
  bool add(const uint8_t* data, size_t length) {
    return mbedtls_md_update(&context_, data, length) == 0;
  }
  bool matches(const uint8_t expected[32]) {
    uint8_t actual[32];
    return mbedtls_md_finish(&context_, actual) == 0 && memcmp(actual, expected, 32) == 0;
  }
 private:
  mbedtls_md_context_t context_{};
};
