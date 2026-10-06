#include "hash.hpp"

#include "blake3.h"

#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <fstream>
#endif

namespace Tomulo {
namespace Htn {
namespace {

uint32_t rotr32(uint32_t value, int bits) { return (value >> bits) | (value << (32 - bits)); }
uint64_t rotr64(uint64_t value, int bits) { return (value >> bits) | (value << (64 - bits)); }
uint32_t rotl32(uint32_t value, int bits) { return (value << bits) | (value >> (32 - bits)); }

uint32_t loadBE32(const uint8_t* p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
uint64_t loadBE64(const uint8_t* p) {
    return (uint64_t)loadBE32(p) << 32 | loadBE32(p + 4);
}
uint32_t loadLE32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
void storeBE32(uint8_t* p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}
void storeBE64(uint8_t* p, uint64_t value) {
    storeBE32(p, (uint32_t)(value >> 32));
    storeBE32(p + 4, (uint32_t)value);
}
void storeLE32(uint8_t* p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

void sha256Block(uint32_t state[8], const uint8_t block[64]) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = loadBE32(block + 4 * i);
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
        uint32_t t2 = (rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

void sha512Block(uint64_t state[8], const uint8_t block[128]) {
    static const uint64_t k[80] = {
        0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
        0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
        0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
        0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
        0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
        0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
        0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
        0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
        0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
        0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
        0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
        0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
        0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
        0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
        0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
        0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
        0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
        0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
        0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
        0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL};
    uint64_t w[80];
    for (int i = 0; i < 16; i++) w[i] = loadBE64(block + 8 * i);
    for (int i = 16; i < 80; i++) {
        uint64_t s0 = rotr64(w[i - 15], 1) ^ rotr64(w[i - 15], 8) ^ (w[i - 15] >> 7);
        uint64_t s1 = rotr64(w[i - 2], 19) ^ rotr64(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint64_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint64_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 80; i++) {
        uint64_t t1 = h + (rotr64(e, 14) ^ rotr64(e, 18) ^ rotr64(e, 41)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
        uint64_t t2 = (rotr64(a, 28) ^ rotr64(a, 34) ^ rotr64(a, 39)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

uint32_t ripemdF(int round, uint32_t x, uint32_t y, uint32_t z) {
    switch (round) {
    case 0: return x ^ y ^ z;
    case 1: return (x & y) | (~x & z);
    case 2: return (x | ~y) ^ z;
    case 3: return (x & z) | (y & ~z);
    default: return x ^ (y | ~z);
    }
}

void ripemdBlock(uint32_t state[5], const uint8_t block[64]) {
    static const int rl[80] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
        7, 4, 13, 1, 10, 6, 15, 3, 12, 0, 9, 5, 2, 14, 11, 8,
        3, 10, 14, 4, 9, 15, 8, 1, 2, 7, 0, 6, 13, 11, 5, 12,
        1, 9, 11, 10, 0, 8, 12, 4, 13, 3, 7, 15, 14, 5, 6, 2,
        4, 0, 5, 9, 7, 12, 2, 10, 14, 1, 3, 8, 11, 6, 15, 13};
    static const int rr[80] = {
        5, 14, 7, 0, 9, 2, 11, 4, 13, 6, 15, 8, 1, 10, 3, 12,
        6, 11, 3, 7, 0, 13, 5, 10, 14, 15, 8, 12, 4, 9, 1, 2,
        15, 5, 1, 3, 7, 14, 6, 9, 11, 8, 12, 2, 10, 0, 4, 13,
        8, 6, 4, 1, 3, 11, 15, 0, 5, 12, 2, 13, 9, 7, 10, 14,
        12, 15, 10, 4, 1, 5, 8, 7, 6, 2, 13, 14, 0, 3, 9, 11};
    static const int sl[80] = {
        11, 14, 15, 12, 5, 8, 7, 9, 11, 13, 14, 15, 6, 7, 9, 8,
        7, 6, 8, 13, 11, 9, 7, 15, 7, 12, 15, 9, 11, 7, 13, 12,
        11, 13, 6, 7, 14, 9, 13, 15, 14, 8, 13, 6, 5, 12, 7, 5,
        11, 12, 14, 15, 14, 15, 9, 8, 9, 14, 5, 6, 8, 6, 5, 12,
        9, 15, 5, 11, 6, 8, 13, 12, 5, 12, 13, 14, 11, 8, 5, 6};
    static const int sr[80] = {
        8, 9, 9, 11, 13, 15, 15, 5, 7, 7, 8, 11, 14, 14, 12, 6,
        9, 13, 15, 7, 12, 8, 9, 11, 7, 7, 12, 7, 6, 15, 13, 11,
        9, 7, 15, 11, 8, 6, 6, 14, 12, 13, 5, 14, 13, 13, 7, 5,
        15, 5, 8, 11, 14, 14, 6, 14, 6, 9, 12, 9, 12, 5, 15, 8,
        8, 5, 12, 9, 12, 5, 14, 6, 8, 13, 6, 5, 15, 13, 11, 11};
    static const uint32_t kl[5] = {0, 0x5a827999, 0x6ed9eba1, 0x8f1bbcdc, 0xa953fd4e};
    static const uint32_t kr[5] = {0x50a28be6, 0x5c4dd124, 0x6d703ef3, 0x7a6d76e9, 0};
    uint32_t x[16];
    for (int i = 0; i < 16; i++) x[i] = loadLE32(block + 4 * i);
    uint32_t al = state[0], bl = state[1], cl = state[2], dl = state[3], el = state[4];
    uint32_t ar = al, br = bl, cr = cl, dr = dl, er = el;
    for (int i = 0; i < 80; i++) {
        uint32_t t = rotl32(al + ripemdF(i / 16, bl, cl, dl) + x[rl[i]] + kl[i / 16], sl[i]) + el;
        al = el;
        el = dl;
        dl = rotl32(cl, 10);
        cl = bl;
        bl = t;
        t = rotl32(ar + ripemdF(4 - i / 16, br, cr, dr) + x[rr[i]] + kr[i / 16], sr[i]) + er;
        ar = er;
        er = dr;
        dr = rotl32(cr, 10);
        cr = br;
        br = t;
    }
    uint32_t t = state[1] + cl + dr;
    state[1] = state[2] + dl + er;
    state[2] = state[3] + el + ar;
    state[3] = state[4] + al + br;
    state[4] = state[0] + bl + cr;
    state[0] = t;
}

} // namespace

void sha256(const uint8_t* data, size_t length, uint8_t out[32]) {
    uint32_t state[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                         0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    size_t offset = 0;
    while (length - offset >= 64) {
        sha256Block(state, data + offset);
        offset += 64;
    }
    uint8_t block[64];
    size_t rest = length - offset;
    std::memcpy(block, data + offset, rest);
    block[rest] = 0x80;
    if (rest >= 56) {
        std::memset(block + rest + 1, 0, 64 - rest - 1);
        sha256Block(state, block);
        std::memset(block, 0, 64);
    } else {
        std::memset(block + rest + 1, 0, 56 - (rest + 1));
    }
    uint64_t bits = (uint64_t)length * 8;
    for (int i = 0; i < 8; i++) block[63 - i] = (uint8_t)(bits >> (8 * i));
    sha256Block(state, block);
    for (int i = 0; i < 8; i++) storeBE32(out + 4 * i, state[i]);
}

void sha512(const uint8_t* data, size_t length, uint8_t out[64]) {
    uint64_t state[8] = {0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
                         0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL};
    size_t offset = 0;
    while (length - offset >= 128) {
        sha512Block(state, data + offset);
        offset += 128;
    }
    uint8_t block[128];
    size_t rest = length - offset;
    std::memcpy(block, data + offset, rest);
    block[rest] = 0x80;
    if (rest >= 112) {
        std::memset(block + rest + 1, 0, 128 - rest - 1);
        sha512Block(state, block);
        std::memset(block, 0, 128);
    } else {
        std::memset(block + rest + 1, 0, 112 - (rest + 1));
    }
    uint64_t bits = (uint64_t)length * 8;
    std::memset(block + 112, 0, 8);
    for (int i = 0; i < 8; i++) block[127 - i] = (uint8_t)(bits >> (8 * i));
    sha512Block(state, block);
    for (int i = 0; i < 8; i++) storeBE64(out + 8 * i, state[i]);
}

void ripemd160(const uint8_t* data, size_t length, uint8_t out[20]) {
    uint32_t state[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
    size_t offset = 0;
    while (length - offset >= 64) {
        ripemdBlock(state, data + offset);
        offset += 64;
    }
    uint8_t block[64];
    size_t rest = length - offset;
    std::memcpy(block, data + offset, rest);
    block[rest] = 0x80;
    if (rest >= 56) {
        std::memset(block + rest + 1, 0, 64 - rest - 1);
        ripemdBlock(state, block);
        std::memset(block, 0, 64);
    } else {
        std::memset(block + rest + 1, 0, 56 - (rest + 1));
    }
    uint64_t bits = (uint64_t)length * 8;
    for (int i = 0; i < 8; i++) block[56 + i] = (uint8_t)(bits >> (8 * i));
    ripemdBlock(state, block);
    for (int i = 0; i < 5; i++) storeLE32(out + 4 * i, state[i]);
}

void hmacSha512(const uint8_t* key, size_t keyLength, const uint8_t* data, size_t dataLength, uint8_t out[64]) {
    uint8_t used[128];
    std::memset(used, 0, sizeof(used));
    if (keyLength > 128) {
        sha512(key, keyLength, used);
    } else {
        std::memcpy(used, key, keyLength);
    }
    uint8_t ipad[128], opad[128];
    for (int i = 0; i < 128; i++) {
        ipad[i] = used[i] ^ 0x36;
        opad[i] = used[i] ^ 0x5c;
    }
    std::vector<uint8_t> inner(128 + dataLength);
    std::memcpy(inner.data(), ipad, 128);
    if (dataLength > 0) std::memcpy(inner.data() + 128, data, dataLength);
    uint8_t innerHash[64];
    sha512(inner.data(), inner.size(), innerHash);
    uint8_t outer[192];
    std::memcpy(outer, opad, 128);
    std::memcpy(outer + 128, innerHash, 64);
    sha512(outer, 192, out);
    wipe(used, sizeof(used));
    wipe(inner.data(), inner.size());
    wipe(innerHash, sizeof(innerHash));
}

void pbkdf2Sha512(const uint8_t* password, size_t passwordLength, const uint8_t* salt, size_t saltLength,
                  int rounds, uint8_t* out, size_t outLength) {
    uint32_t block = 1;
    size_t written = 0;
    while (written < outLength) {
        std::vector<uint8_t> first(saltLength + 4);
        if (saltLength > 0) std::memcpy(first.data(), salt, saltLength);
        first[saltLength] = (uint8_t)(block >> 24);
        first[saltLength + 1] = (uint8_t)(block >> 16);
        first[saltLength + 2] = (uint8_t)(block >> 8);
        first[saltLength + 3] = (uint8_t)block;
        uint8_t u[64], t[64];
        hmacSha512(password, passwordLength, first.data(), first.size(), u);
        std::memcpy(t, u, 64);
        for (int round = 1; round < rounds; round++) {
            hmacSha512(password, passwordLength, u, 64, u);
            for (int i = 0; i < 64; i++) t[i] ^= u[i];
        }
        size_t take = outLength - written;
        if (take > 64) take = 64;
        std::memcpy(out + written, t, take);
        written += take;
        block++;
        wipe(u, sizeof(u));
        wipe(t, sizeof(t));
    }
}

void blake3Keyed(const uint8_t key[32], const uint8_t* data, size_t length, uint8_t out[32]) {
    blake3_hasher hasher;
    blake3_hasher_init_keyed(&hasher, key);
    blake3_hasher_update(&hasher, data, length);
    blake3_hasher_finalize(&hasher, out, 32);
    wipe(&hasher, sizeof(hasher));
}

std::string hexEncode(const uint8_t* data, size_t length) {
    static const char digits[] = "0123456789abcdef";
    std::string text(length * 2, '0');
    for (size_t i = 0; i < length; i++) {
        text[i * 2] = digits[data[i] >> 4];
        text[i * 2 + 1] = digits[data[i] & 0x0f];
    }
    return text;
}

bool hexDecode(const std::string& text, std::vector<uint8_t>& out) {
    if (text.size() % 2 != 0) return false;
    out.resize(text.size() / 2);
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < out.size(); i++) {
        int hi = nibble(text[i * 2]), lo = nibble(text[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

bool randomBytes(uint8_t* out, size_t length) {
#ifdef _WIN32
    return BCryptGenRandom(nullptr, out, (ULONG)length, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    std::ifstream file("/dev/urandom", std::ios::binary);
    file.read(reinterpret_cast<char*>(out), (std::streamsize)length);
    return file.gcount() == (std::streamsize)length;
#endif
}

void wipe(void* data, size_t length) {
    if (data == nullptr || length == 0) return;
#ifdef _WIN32
    SecureZeroMemory(data, length);
#else
    volatile uint8_t* bytes = static_cast<volatile uint8_t*>(data);
    while (length-- > 0) *bytes++ = 0;
#endif
}

void wipe(std::string& text) {
    if (!text.empty()) wipe(&text[0], text.size());
    text.clear();
}

} // namespace Htn
} // namespace Tomulo
