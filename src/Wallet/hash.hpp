#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Tomulo {
namespace Kas {

void sha256(const uint8_t* data, size_t length, uint8_t out[32]);
void sha512(const uint8_t* data, size_t length, uint8_t out[64]);
void ripemd160(const uint8_t* data, size_t length, uint8_t out[20]);
void hmacSha512(const uint8_t* key, size_t keyLength, const uint8_t* data, size_t dataLength, uint8_t out[64]);
// PBKDF2-HMAC-SHA512. outLength may be longer than 64.
void pbkdf2Sha512(const uint8_t* password, size_t passwordLength, const uint8_t* salt, size_t saltLength,
                  int rounds, uint8_t* out, size_t outLength);
// BLAKE3 keyed with a 32-byte key, 32-byte output. The Hoosat sighash and transaction id use this.
void blake3Keyed(const uint8_t key[32], const uint8_t* data, size_t length, uint8_t out[32]);

std::string hexEncode(const uint8_t* data, size_t length);
bool hexDecode(const std::string& text, std::vector<uint8_t>& out);
bool randomBytes(uint8_t* out, size_t length);
void wipe(void* data, size_t length);
void wipe(std::string& text);

} // namespace Kas
} // namespace Tomulo
