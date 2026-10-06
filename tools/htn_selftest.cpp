#include "Wallet/hash.hpp"
#include "Wallet/wallet_internal.hpp"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

namespace {

int fails = 0;

void expect(bool ok, const char* name) {
    if (ok) {
        std::cout << "ok " << name << std::endl;
        return;
    }
    std::cout << "FAIL " << name << std::endl;
    fails++;
}

void expectText(const std::string& got, const char* want, const char* name) {
    if (got == want) {
        std::cout << "ok " << name << std::endl;
        return;
    }
    std::cout << "FAIL " << name << "\n  got  " << got << "\n  want " << want << std::endl;
    fails++;
}

std::string hexOf(const uint8_t* data, size_t length) { return Tomulo::Htn::hexEncode(data, length); }

} // namespace

int main() {
    Tomulo::Htn::initSecp();
    uint8_t digest[64];
    Tomulo::Htn::sha256(reinterpret_cast<const uint8_t*>(""), 0, digest);
    expectText(hexOf(digest, 32), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 empty");
    Tomulo::Htn::sha256(reinterpret_cast<const uint8_t*>("abc"), 3, digest);
    expectText(hexOf(digest, 32), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");
    Tomulo::Htn::sha512(reinterpret_cast<const uint8_t*>(""), 0, digest);
    expectText(hexOf(digest, 64), "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e", "sha512 empty");
    Tomulo::Htn::ripemd160(reinterpret_cast<const uint8_t*>(""), 0, digest);
    expectText(hexOf(digest, 20), "9c1185a5c5e9fc54612808977ee8f548b2258d31", "ripemd160 empty");
    Tomulo::Htn::ripemd160(reinterpret_cast<const uint8_t*>("abc"), 3, digest);
    expectText(hexOf(digest, 20), "8eb208f7e05d987a9b044a8e98c6b087f15a0bfc", "ripemd160 abc");

    uint8_t key[32], nonce[24];
    std::memset(key, 0x01, 32);
    std::memset(nonce, 0x02, 24);
    const char* plain = "hoosat-wallet";
    std::vector<uint8_t> sealed;
    expect(Tomulo::Htn::xchachaSeal(key, nonce, reinterpret_cast<const uint8_t*>(plain), 13, sealed) && sealed.size() == 24 + 13 + 16, "aead seal");
    expectText(hexOf(sealed.data() + 24, sealed.size() - 24), "a409599ccb03d13ac10d0df4069eb5ec2d9f004afa0d7ba8d112e21f42", "aead vector");
    std::string opened, error;
    expect(Tomulo::Htn::xchachaOpen(key, sealed.data(), sealed.size(), opened, error) && opened == plain, "aead open");

    std::string xpub, receive, change, receiveScript, changeScript, sighash, txid;
    expect(Tomulo::Htn::referenceVector(xpub, receive, change, receiveScript, changeScript, sighash, txid, error), "reference");
    if (!error.empty()) std::cout << error << std::endl;
    expectText(xpub, "kpub2JSci5UuMxrpZk5KV8UhQ5j4eBYe4WmgahxirQ1jcdjatLr1jJg5YoYpHmByYFHvJBPVubmdvXbQG4Gmy2koq9bYBLFYoGvD5NSrCCffFAr", "xpub");
    expectText(receive, "hoosat:qpp5c48p4ryt4v7nufd44udfddgn9yt2ddac0sk6w4pprajx8ftjsnhmgwf76", "receive");
    expectText(change, "hoosat:qz3l6ml2nra9lw53p730qk90zvahm02hfm0v7rtt59hyg5p2f3y4whvjgcn7k", "change");
    expectText(receiveScript, "20434c54e1a8c8bab3d3e25b5af1a96b5132916a6b7b87c2da754211f6463a5728ac", "receive script");
    expectText(changeScript, "20a3fd6fea98fa5fba910fa2f058af133b7dbd574edecf0d6ba16e44502a4c4957ac", "change script");
    expectText(sighash, "7900fdf8b84ed8874826290b8cb7d552f89b659afe724ca6e4051b89d933d037", "sighash");
    expectText(txid, "dbd1cf1b8e82fadee8c492fe8434d51c9a5b4227469e81d17ff7966fab5eec9a", "txid");

    const char* temp = std::getenv("TEMP");
    std::string fixture = temp != nullptr ? std::string(temp) + "\\htn-wallet-fixture.json" : std::string();
    if (!fixture.empty() && Tomulo::Htn::fileExists(fixture)) {
        Tomulo::Htn::KeysDocument document;
        std::string mnemonic;
        expect(Tomulo::Htn::readKeysDocument(fixture, document, error), "read htnwallet file");
        expect(Tomulo::Htn::decryptMnemonic(document, "test-password", mnemonic, error), "decrypt htnwallet file");
        expectText(mnemonic, "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon art", "fixture phrase");
        Tomulo::Htn::wipe(mnemonic);
    } else {
        std::cout << "skip fixture (no TEMP file)" << std::endl;
    }

    std::string phrase;
    expect(Tomulo::Htn::makeMnemonic(phrase, error) && Tomulo::Htn::normalizeMnemonic(phrase, error), "new phrase");
    Tomulo::Htn::Account account;
    expect(Tomulo::Htn::deriveAccount(phrase, account, error), "derive new phrase");
    std::vector<uint8_t> cipher, salt;
    expect(Tomulo::Htn::encryptMnemonic(phrase, "test-password", cipher, salt, error), "encrypt new phrase");
    Tomulo::Htn::KeysDocument ours;
    ours.cipher = cipher;
    ours.salt = salt;
    ours.xpub = account.xpub;
    std::string round;
    const char* tempDir = std::getenv("TEMP");
    if (tempDir != nullptr) {
        ours.lastUsedExternal = 1;
        ours.lastUsedInternal = 1;
        std::string written = std::string(tempDir) + "\\htn-cpp-wallet.json";
        expect(Tomulo::Htn::writeKeysDocument(written, ours, error), "write keys file");
        std::cout << "CPPKEYS " << written << std::endl;
    }
    expect(Tomulo::Htn::decryptMnemonic(ours, "test-password", round, error) && round == phrase, "round trip phrase");
    expect(!Tomulo::Htn::decryptMnemonic(ours, "wrong-password", round, error) && error == "wrong password", "wrong password");
    account.wipe();
    Tomulo::Htn::wipe(phrase);
    Tomulo::Htn::wipe(round);

    expectText(Tomulo::Htn::formatSompi(100000000), "1", "format 1");
    expectText(Tomulo::Htn::formatSompi(50000000), "0.5", "format half");
    expectText(Tomulo::Htn::formatSompi(1), "0.00000001", "format sompi");
    bool sendAll = false;
    uint64_t sompi = 0;
    expect(Tomulo::Htn::parseHtnAmount("1.5", sendAll, sompi, error) && !sendAll && sompi == 150000000, "parse 1.5");
    expect(Tomulo::Htn::parseHtnAmount("all", sendAll, sompi, error) && sendAll, "parse all");

    Tomulo::Htn::shutdownSecp();
    std::cout << (fails == 0 ? "all checks passed" : "checks failed") << std::endl;
    return fails == 0 ? 0 : 1;
}
