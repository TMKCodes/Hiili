#include "hash.hpp"

#include "monocypher.h"

#include <cstring>
#include <string>
#include <vector>

namespace Tomulo {
namespace Kas {

// Same construction as kaswallet: XChaCha20-Poly1305, nonce in front of the ciphertext and tag.
bool xchachaSeal(const uint8_t key[32], const uint8_t nonce[24], const uint8_t* plain, size_t plainLength,
                 std::vector<uint8_t>& sealed) {
    sealed.resize(24 + plainLength + 16);
    std::memcpy(sealed.data(), nonce, 24);
    crypto_aead_lock(sealed.data() + 24, sealed.data() + 24 + plainLength, key, nonce, nullptr, 0, plain, plainLength);
    return true;
}

bool xchachaOpen(const uint8_t key[32], const uint8_t* sealed, size_t sealedLength, std::string& plain, std::string& error) {
    if (sealedLength < 24 + 16) {
        error = "the wallet file is damaged";
        return false;
    }
    size_t plainLength = sealedLength - 24 - 16;
    std::vector<uint8_t> out(plainLength);
    const uint8_t* nonce = sealed;
    const uint8_t* cipher = sealed + 24;
    const uint8_t* mac = sealed + 24 + plainLength;
    if (crypto_aead_unlock(out.data(), mac, key, nonce, nullptr, 0, cipher, plainLength) != 0) {
        wipe(out.data(), out.size());
        error = "wrong password";
        return false;
    }
    plain.assign(reinterpret_cast<const char*>(out.data()), out.size());
    wipe(out.data(), out.size());
    return true;
}

} // namespace Kas
} // namespace Tomulo
