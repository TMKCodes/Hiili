#include "parcelledger.hpp"

#include "Game/crafting.hpp"
#include "Game/market.hpp"
#include "Wallet/parcelpay.hpp"
#include "Wallet/wallet_internal.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace Tomulo {
namespace {

bool parseU64(const std::string& text, uint64_t& value) {
    if (text.empty() || text.size() > 20) return false;
    uint64_t result = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        uint64_t digit = static_cast<uint64_t>(c - '0');
        if (result > (UINT64_MAX - digit) / 10) return false;
        result = result * 10 + digit;
    }
    value = result;
    return true;
}

bool parseI64(const std::string& text, int64_t& value) {
    uint64_t magnitude = 0;
    if (!text.empty() && text[0] == '-') {
        if (!parseU64(text.substr(1), magnitude) || magnitude > static_cast<uint64_t>(INT64_MAX)) return false;
        value = -static_cast<int64_t>(magnitude);
        return true;
    }
    if (!parseU64(text, magnitude) || magnitude > static_cast<uint64_t>(INT64_MAX)) return false;
    value = static_cast<int64_t>(magnitude);
    return true;
}

bool parseFloat(const std::string& text, float& value) {
    if (text.empty() || text.size() > 24) return false;
    char* end = nullptr;
    double parsed = std::strtod(text.c_str(), &end);
    if (end == nullptr || *end != '\0' || !std::isfinite(parsed) || std::fabs(parsed) > 1.0e7) return false;
    value = static_cast<float>(parsed);
    return true;
}

bool parseKas(const std::string& text, uint64_t& sompi) {
    bool all = false;
    std::string error;
    return Kas::parseKasAmount(text, all, sompi, error) && !all;
}

std::string floatText(float value) {
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%.3f", static_cast<double>(value));
    return buffer;
}

bool validName(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    for (char c : name) {
        if (static_cast<unsigned char>(c) <= ' ' || c == 0x7f) return false;
    }
    return true;
}

bool validTxid(const std::string& txid) {
    if (txid.size() != 64) return false;
    for (char c : txid) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

bool validAddress(const std::string& address) {
    std::vector<uint8_t> script;
    uint16_t version = 0;
    std::string error;
    return address.size() < 128 && Kas::addressScript(address, script, version, error);
}

// The one output paying script (at least price): its index, or -1 (none, or more than one).
int paymentOutput(const Net::ParcelTx& tx, const std::vector<uint8_t>& script, uint16_t version, uint64_t price) {
    int found = -1;
    for (size_t i = 0; i < tx.outputs.size(); i++) {
        const Net::ParcelTx::Output& output = tx.outputs[i];
        if (output.version != version || output.script != script) continue;
        if (found >= 0) return -2;
        if (output.amount < price) return -1;
        found = static_cast<int>(i);
    }
    return found;
}

} // namespace

// ---- ParcelConfig ------------------------------------------------------------------------------------------------------

bool ParcelConfig::load(const std::string& file, std::string& error) {
    std::ifstream in(file);
    if (!in) {
        error = "cannot read " + file;
        return false;
    }
    // What the parcel and coin sales of 1.8.0 and before were set with: read past (an older parcels.cfg has them all).
    static const std::string retiredKeys[] = {
        "enabled",      "payment-address", "follow-price",  "usd-per-m2",     "price-refresh-minutes", "price-max-age-minutes", "price-max-jump",
        "price-digits", "min-kas-per-m2",  "max-kas-per-m2", "price-source",  "kas-per-m2",            "round-to",              "radii",
        "invoice-minutes", "coins-enabled", "coin-packs",   "usd-per-coin",   "kas-per-coin"};
    retired.clear();
    std::string line;
    int number = 0;
    while (std::getline(in, line)) {
        number++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        std::istringstream words(line);
        std::string key;
        if (!(words >> key)) continue;
        std::vector<std::string> values;
        std::string value;
        while (words >> value) values.push_back(value);
        const std::string where = file + " line " + std::to_string(number) + ": ";
        auto one = [&](std::string& out) {
            if (values.size() != 1) {
                error = where + key + " takes one value";
                return false;
            }
            out = values[0];
            return true;
        };
        std::string text;
        uint64_t number64 = 0;
        if (std::find(std::begin(retiredKeys), std::end(retiredKeys), key) != std::end(retiredKeys)) {
            if (std::find(retired.begin(), retired.end(), key) == retired.end()) retired.push_back(key);
        } else if (key == "require-accounts" || key == "market-enabled") {
            if (!one(text)) return false;
            if (text != "0" && text != "1") {
                error = where + key + " is 0 or 1";
                return false;
            }
            (key == "market-enabled" ? marketEnabled : requireAccounts) = text == "1";
        } else if (key == "binding-change") {
            if (!one(text)) return false;
            if (!parseKas(text, number64) || number64 > 1000000000ull * Parcels::SompiPerKas) {
                error = where + key + " is an KAS amount (up to 8 decimals)";
                return false;
            }
            if (number64 < Parcels::SompiPerKas / 5) {
                error = where + "binding-change must be at least 0.2 KAS (Kaspa rejects smaller outputs)";
                return false;
            }
            bindingChange = number64;
        } else if (key == "confirmations" || key == "claim-pending-minutes" || key == "claim-hours") {
            if (!one(text)) return false;
            const uint64_t low = 1;
            const uint64_t high = key == "confirmations" ? 1000000 : (key == "claim-hours" ? 720 : 1440);
            if (!parseU64(text, number64) || number64 < low || number64 > high) {
                error = where + key + " is a whole number from " + std::to_string(low) + " to " + std::to_string(high);
                return false;
            }
            if (key == "confirmations") confirmations = static_cast<uint32_t>(number64);
            else if (key == "claim-pending-minutes") claimPendingMinutes = static_cast<uint32_t>(number64);
            else claimHours = static_cast<uint32_t>(number64);
        } else if (key == "api") {
            if (!one(text)) return false;
            if ((text.compare(0, 7, "http://") != 0 && text.compare(0, 8, "https://") != 0) || text.size() > 400) {
                error = where + "api is an http:// or https:// address";
                return false;
            }
            api = text;
        } else if (key == "spawn-exclusion") {
            if (!one(text)) return false;
            float meters = 0.0f;
            if (!parseFloat(text, meters) || meters < 0.0f || meters > 4096.0f) {
                error = where + "spawn-exclusion is meters from 0 to 4096";
                return false;
            }
            spawnExclusion = meters;
        } else {
            error = where + "unknown setting " + key;
            return false;
        }
    }
    return true;
}

bool ParcelConfig::writeTemplate(const std::string& file, std::string& error) {
    std::ofstream out(file, std::ios::trunc);
    if (!out) {
        error = "cannot write " + file;
        return false;
    }
    ParcelConfig defaults;
    out << "# Hiili land parcels and market stalls. Parcels are not sold: monsters and bosses seldom drop one, and an admin\n"
           "# gives them (/give parcel <radius> [player]).\n"
           "# On market stalls players sell lots of goods for KAS (Kaspa), paid from the buyer's wallet in the game straight to\n"
           "# the seller's: the server never has the KAS, it only reads the chain to see the payment. Restart the server after\n"
           "# changing this file.\n"
           "#\n"
           "# 1 to let lots on market stalls be bought, 0 not to.\n"
           "market-enabled 1\n"
           "# How deep a payment must be before the goods are handed over, in DAA score (about 10 per second).\n"
           "confirmations " << defaults.confirmations << "\n"
           "# The Kaspa REST API the server reads (the public proxy, or your own node with the same API).\n"
           "api " << defaults.api << "\n"
           "# claim-pending-minutes: drop a claim that was never seen on the chain (broadcast failed) and free its payment id so\n"
           "# a retry works. claim-hours: how long a seen payment is looked for.\n"
           "claim-pending-minutes " << defaults.claimPendingMinutes << "\n"
           "claim-hours " << defaults.claimHours << "\n"
           "# No parcel within this many meters of the middle of the world (where players start and come back after dying).\n"
           "spawn-exclusion 48\n"
           "# KAS a payment must send back to the payer's own (linked) address: it ties the payment to the player. At least 0.2\n"
           "# (Kaspa rejects smaller outputs).\n"
           "binding-change 0.5\n"
           "# 1: stall sales only with accounts (--no-accounts lets anyone use any name, so anyone could claim as anyone).\n"
           "require-accounts 1\n";
    out.flush();
    if (!out) {
        error = "failed writing " + file;
        return false;
    }
    return true;
}

// ---- ParcelLedger ------------------------------------------------------------------------------------------------------

ParcelLedger::ParcelLedger(const ParcelConfig& config, const std::string& path) : config(config), path(path) {}

bool ParcelLedger::load(std::string& error) {
    if (path.empty()) return true;
    std::ifstream in(path);
    if (!in) return true;
    std::string line;
    int number = 0;
    bool header = false;
    // Payments for parcels and coin packs that were being checked (transaction id, what to say), and whether the file has
    // anything else of those sales the next save leaves out.
    std::vector<std::pair<std::string, std::string>> retiredClaims;
    bool retiredLines = false;
    notes.clear();
    while (std::getline(in, line)) {
        number++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream words(line);
        std::vector<std::string> v;
        std::string word;
        while (words >> word) v.push_back(word);
        const std::string where = path + " line " + std::to_string(number) + ": ";
        if (!header) {
            if (v.size() != 2 || v[0] != "tomulo-parcels" || v[1] != "1") {
                error = where + "not a parcels file";
                return false;
            }
            header = true;
            continue;
        }
        uint64_t a = 0, b = 0;
        bool ok = false;
        if (v[0] == "next-parcel" && v.size() == 2 && parseU64(v[1], a) && a > 0 && a < 0xffffffffull) {
            nextParcel = static_cast<uint32_t>(a);
            ok = true;
        } else if (v[0] == "next-invoice" && v.size() == 2 && parseU64(v[1], a) && a > 0 && a < 0xffffffffull) {
            nextInvoice = static_cast<uint32_t>(a);
            ok = true;
        } else if (v[0] == "link" && v.size() == 4 && validAddress(v[1]) && validAddress(v[2]) && validName(v[3])) {
            links.push_back(Link{v[3], v[1], v[2]});
            ok = true;
        } else if (v[0] == "spent" && v.size() == 2 && validTxid(v[1])) {
            spentIds.insert(v[1]);
            ok = true;
        } else if (v[0] == "parcel" && v.size() == 11) {
            Record record;
            uint64_t id = 0, tier = 0, activeFlag = 0, shirt = 0;
            ok = parseU64(v[1], id) && id > 0 && id < 0xffffffffull && parseU64(v[2], tier) && tier < 256 && parseFloat(v[3], record.radius) &&
                 record.radius >= Parcels::MinRadius && record.radius <= Parcels::MaxGrownRadius && parseU64(v[4], activeFlag) && activeFlag <= 1 &&
                 parseFloat(v[5], record.x) && parseFloat(v[6], record.z) && parseI64(v[7], record.granted) && parseU64(v[8], shirt) &&
                 shirt < 256 && validTxid(v[9]) && validName(v[10]);
            if (ok) {
                record.id = static_cast<uint32_t>(id);
                record.tier = static_cast<uint8_t>(tier);
                record.active = activeFlag == 1;
                record.shirt = static_cast<uint8_t>(shirt);
                record.txid = v[9];
                record.owner = v[10];
                parcels.push_back(record);
                spentIds.insert(record.txid);
                nextParcel = std::max(nextParcel, record.id + 1);
            }
        } else if (v[0] == "merged" && v.size() == 3 && parseU64(v[1], a) && parseU64(v[2], b)) {
            // After the parcel lines (save writes them so).
            for (Record& record : parcels) {
                if (record.id == a && !record.active && a != b) {
                    record.mergedInto = static_cast<uint32_t>(b);
                    ok = true;
                }
            }
        } else if (v[0] == "coins" && v.size() == 6) {
            CoinGrant grant;
            uint64_t invoiceId = 0, count = 0;
            ok = parseU64(v[1], invoiceId) && invoiceId < 0xffffffffull && parseU64(v[2], count) && count > 0 && count <= 0xffffffffull &&
                 parseI64(v[3], grant.granted) && validTxid(v[4]) && validName(v[5]);
            if (ok) {
                grant.invoice = static_cast<uint32_t>(invoiceId);
                grant.coins = static_cast<uint32_t>(count);
                grant.txid = v[4];
                grant.owner = v[5];
                coins.push_back(grant);
                spentIds.insert(grant.txid);
            }
        } else if (v[0] == "sale" && v.size() == 11) {
            SaleGrant grant;
            uint64_t invoiceId = 0, stall = 0, lot = 0, kind = 0, count = 0;
            ok = parseU64(v[1], invoiceId) && invoiceId > 0 && invoiceId < 0xffffffffull && parseI64(v[2], grant.granted) && validTxid(v[3]) && validName(v[4]) &&
                 parseU64(v[5], grant.price) && parseU64(v[6], stall) && parseU64(v[7], lot) && lot < 0xffffffffull && parseU64(v[8], kind) && kind < 65536 &&
                 parseU64(v[9], count) && count > 0 && count <= 0xffffffffull && validName(v[10]);
            if (ok) {
                grant.invoice = static_cast<uint32_t>(invoiceId);
                grant.txid = v[3];
                grant.buyer = v[4];
                grant.sale.stall = stall;
                grant.sale.lot = static_cast<uint32_t>(lot);
                grant.sale.kind = static_cast<Terrain::ItemKind>(kind);
                grant.sale.count = static_cast<uint32_t>(count);
                grant.sale.seller = v[10];
                sales.push_back(grant);
                saleInvoices.insert(grant.invoice);
                spentIds.insert(grant.txid);
                nextInvoice = std::max(nextInvoice, grant.invoice + 1);
            }
        } else if (v[0] == "sale-claim" && v.size() == 20) {
            Claim claim;
            uint64_t invoiceId = 0, index = 0, bindIndex = 0, stall = 0, lot = 0, kind = 0, count = 0;
            ok = parseU64(v[1], invoiceId) && invoiceId > 0 && invoiceId < 0xffffffffull && parseU64(v[2], claim.price) && claim.price > 0 && validTxid(v[3]) &&
                 parseU64(v[4], index) && index < 0xffffffffull && parseU64(v[5], claim.amount) && claim.amount >= claim.price && parseU64(v[6], claim.floorDaa) &&
                 parseI64(v[7], claim.created) && parseI64(v[8], claim.deadline) && validName(v[9]) && (v[10] == "seen" || v[10] == "pending") &&
                 validAddress(v[11]) && validAddress(v[12]) && parseU64(v[13], bindIndex) && bindIndex < 0xffffffffull && parseU64(v[14], claim.bindAmount) &&
                 parseU64(v[15], stall) && parseU64(v[16], lot) && lot < 0xffffffffull && parseU64(v[17], kind) && kind < 65536 && parseU64(v[18], count) && count > 0 &&
                 count <= 0xffffffffull && validName(v[19]);
            if (ok) {
                claim.invoice = static_cast<uint32_t>(invoiceId);
                claim.txid = v[3];
                claim.index = static_cast<uint32_t>(index);
                claim.owner = v[9];
                claim.sighted = v[10] == "seen";
                claim.sale.payTo = v[11];
                claim.bindAddress = v[12];
                claim.bindIndex = static_cast<uint32_t>(bindIndex);
                claim.sale.stall = stall;
                claim.sale.lot = static_cast<uint32_t>(lot);
                claim.sale.kind = static_cast<Terrain::ItemKind>(kind);
                claim.sale.count = static_cast<uint32_t>(count);
                claim.sale.seller = v[19];
                claims.push_back(claim);
                nextInvoice = std::max(nextInvoice, claim.invoice + 1);
            }
        } else if (v[0] == "rate" && v.size() == 3) {
            // The KAS/USD rate parcel and coin prices followed (1.8.0 and before): nothing uses it now.
            ok = true;
            retiredLines = true;
        } else if (v[0] == "claim" && (v.size() == 12 || v.size() == 13 || v.size() == 14)) {
            // claim <invoice> <tier> <radius> <price> <txid> <output> <amount> <floor daa> <created> <deadline> <player>
            // [seen|pending] [coins:<n>]: a payment for a parcel or a coin pack being checked when they were sold (1.8.0 and
            // before). Not checked any more (the server has no payment address now): it goes, and the log says so.
            uint64_t invoiceId = 0, amount = 0;
            ok = parseU64(v[1], invoiceId) && invoiceId > 0 && invoiceId < 0xffffffffull && validTxid(v[5]) && parseU64(v[7], amount) && validName(v[11]);
            if (ok) {
                const std::string what = v.size() == 14 ? std::string("coin pack (") + v[13] + ")" : "radius " + v[3] + " parcel";
                retiredClaims.push_back({v[5], v[11] + "'s payment for a " + what + ", invoice " + v[1] + ", " + Parcels::formatKas(amount) + " KAS, transaction " +
                                                   v[5] + (v.size() >= 13 && v[12] == "seen" ? " (seen on the chain)" : " (never seen on the chain)")});
                nextInvoice = std::max(nextInvoice, static_cast<uint32_t>(invoiceId) + 1);
                retiredLines = true;
            }
        }
        (void)b;
        if (!ok) {
            error = where + "can't read this line";
            return false;
        }
    }
    // A claim whose payment was given meanwhile (saved together, but be safe) is done.
    claims.erase(std::remove_if(claims.begin(), claims.end(), [&](const Claim& claim) { return spentIds.count(claim.txid) != 0; }), claims.end());
    for (const auto& retired : retiredClaims) {
        if (spentIds.count(retired.first) == 0) notes.push_back(retired.second);
    }
    // (Saved again without them.)
    if (retiredLines) changed = true;
    return true;
}

bool ParcelLedger::save(std::string& error) {
    if (path.empty()) {
        changed = false;
        return true;
    }
    const std::string temporary = path + ".tmp";
    {
        std::ofstream out(temporary, std::ios::trunc);
        if (!out) {
            error = "cannot write " + temporary;
            return false;
        }
        out << "tomulo-parcels 1\n"
               "# Land parcels, linked wallets and KAS payments for market stall lots (see parcels.cfg). Written by the server: don't\n"
               "# edit it while the server runs.\n"
               "# parcel <id> <tier> <radius> <active> <x> <z> <granted> <shirt> <txid> <owner>, spent <txid> (a payment that\n"
               "# counted), link <receive> <change> <player>, merged <parcel> <into> (a parcel used up extending the active parcel\n"
               "# into: its area is in that one's radius), coins <invoice> <coins> <granted> <txid> <player> (coins bought while\n"
               "# they were sold), sale <invoice> <granted> <txid> <buyer> <price> <stall uid> <lot> <kind> <count> <seller> (a lot\n"
               "# paid for at a market stall), sale-claim <invoice> <price> <txid> <output> <amount> <floor daa> <created> <deadline>\n"
               "# <buyer> <seen|pending> <paid address> <buyer's address> <its output> <its amount> <stall uid> <lot> <kind> <count>\n"
               "# <seller> (one being checked).\n";
        out << "next-parcel " << nextParcel << "\n";
        out << "next-invoice " << nextInvoice << "\n";
        for (const Link& link : links) out << "link " << link.receive << " " << link.change << " " << link.owner << "\n";
        for (const Record& r : parcels) {
            out << "parcel " << r.id << " " << static_cast<int>(r.tier) << " " << floatText(r.radius) << " " << (r.active ? 1 : 0) << " "
                << floatText(r.x) << " " << floatText(r.z) << " " << r.granted << " " << static_cast<int>(r.shirt) << " " << r.txid << " "
                << r.owner << "\n";
        }
        for (const Record& r : parcels) {
            if (r.mergedInto != 0) out << "merged " << r.id << " " << r.mergedInto << "\n";
        }
        for (const CoinGrant& g : coins) out << "coins " << g.invoice << " " << g.coins << " " << g.granted << " " << g.txid << " " << g.owner << "\n";
        for (const SaleGrant& g : sales) {
            out << "sale " << g.invoice << " " << g.granted << " " << g.txid << " " << g.buyer << " " << g.price << " " << g.sale.stall << " " << g.sale.lot << " "
                << static_cast<int>(g.sale.kind) << " " << g.sale.count << " " << g.sale.seller << "\n";
        }
        for (const std::string& id : spentIds) out << "spent " << id << "\n";
        for (const Claim& c : claims) {
            out << "sale-claim " << c.invoice << " " << c.price << " " << c.txid << " " << c.index << " " << c.amount << " " << c.floorDaa << " " << c.created
                << " " << c.deadline << " " << c.owner << (c.sighted ? " seen " : " pending ") << c.sale.payTo << " " << c.bindAddress << " " << c.bindIndex << " "
                << c.bindAmount << " " << c.sale.stall << " " << c.sale.lot << " " << static_cast<int>(c.sale.kind) << " " << c.sale.count << " " << c.sale.seller << "\n";
        }
        out.flush();
        if (!out) {
            error = "failed writing " + temporary;
            return false;
        }
    }
#ifdef _WIN32
    if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "cannot replace " + path + " (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
#else
    if (std::rename(temporary.c_str(), path.c_str()) != 0) {
        error = "cannot replace " + path;
        return false;
    }
#endif
    changed = false;
    return true;
}

bool ParcelLedger::link(const std::string& owner, const uint8_t challenge[32], const Net::WalletLinkMessage& message, std::string& error) {
    if (!validName(owner)) {
        error = "this name can't own land";
        return false;
    }
    if (!Kas::verifyParcelLink(challenge, owner, message.receive, message.receiveSignature.data(), error) ||
        !Kas::verifyParcelLink(challenge, owner, message.change, message.changeSignature.data(), error)) {
        error = "the wallet could not be linked: " + error;
        return false;
    }
    // An address belongs to one player: linking it here moves it (only its key can do that).
    links.erase(std::remove_if(links.begin(), links.end(),
                               [&](const Link& link) {
                                   return link.receive == message.receive || link.change == message.change || link.receive == message.change ||
                                          link.change == message.receive;
                               }),
                links.end());
    size_t mine = 0;
    for (const Link& link : links) mine += link.owner == owner ? 1 : 0;
    if (mine >= MaxLinks) {
        for (size_t i = 0; i < links.size(); i++) {
            if (links[i].owner == owner) {
                links.erase(links.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
    }
    links.push_back(Link{owner, message.receive, message.change});
    changed = true;
    return true;
}

std::string ParcelLedger::linked(const std::string& owner) const {
    for (size_t i = links.size(); i-- > 0;) {
        if (links[i].owner == owner) return links[i].receive;
    }
    return std::string();
}

bool ParcelLedger::canStart(const std::string& owner, uint64_t daa, double daaAge, int64_t now, size_t& pendingClaims, std::string& error) const {
    if (linked(owner).empty()) {
        error = "link your wallet first (unlock it)";
        return false;
    }
    if (daa == 0 || daaAge > MaxDaaAge) {
        error = "the server can't reach the Kaspa network right now. Try again in a minute";
        return false;
    }
    size_t open = 0;
    for (const Invoice& invoice : invoices) open += invoice.owner == owner && invoice.expires > now ? 1 : 0;
    if (open >= MaxInvoices) {
        error = "too many purchases started. Wait a little";
        return false;
    }
    pendingClaims = 0;
    for (const Claim& claim : claims) pendingClaims += claim.owner == owner ? 1 : 0;
    if (pendingClaims >= MaxPendingClaims) {
        error = "wait until your other purchases are done";
        return false;
    }
    return true;
}

bool ParcelLedger::saleInvoice(const std::string& buyer, const Sale& sale, uint64_t price, uint64_t daa, double daaAge, int64_t now, Net::ParcelInvoiceMessage& out,
                               std::string& error) {
    if (!config.marketEnabled) {
        error = "stall sales are off on this server";
        return false;
    }
    size_t pendingClaims = 0;
    if (!canStart(buyer, daa, daaAge, now, pendingClaims, error)) return false;
    Invoice invoice;
    invoice.sale = sale;
    invoice.sale.payTo = linked(sale.seller);
    if (invoice.sale.payTo.empty()) {
        error = "the seller has no wallet linked";
        return false;
    }
    invoice.price = price;
    invoice.id = nextInvoice++;
    if (nextInvoice == 0 || nextInvoice >= 0xfffffff0u) nextInvoice = 1;
    invoice.owner = buyer;
    invoice.floorDaa = daa > FloorMargin ? daa - FloorMargin : 0;
    invoice.expires = now + Market::HoldSeconds;
    invoices.push_back(invoice);
    changed = true;
    out = Net::ParcelInvoiceMessage();
    out.invoice = invoice.id;
    out.tier = Net::MarketTier;
    out.price = invoice.price;
    out.address = invoice.sale.payTo;
    out.seconds = static_cast<uint32_t>(Market::HoldSeconds);
    return true;
}

bool ParcelLedger::saleAlive(uint32_t invoice) const {
    for (const Invoice& open : invoices) {
        if (open.id == invoice) return true;
    }
    for (const Claim& claim : claims) {
        if (claim.invoice == invoice) return true;
    }
    return saleInvoices.count(invoice) != 0;
}

bool ParcelLedger::claim(const std::string& owner, const Net::ParcelClaimMessage& message, int64_t now, std::string& error) {
    auto found = std::find_if(invoices.begin(), invoices.end(), [&](const Invoice& invoice) { return invoice.id == message.invoice; });
    if (found == invoices.end() || found->owner != owner) {
        error = "that purchase is unknown (start again)";
        return false;
    }
    if (!config.marketEnabled) {
        error = "stall sales are off on this server";
        return false;
    }
    if (found->expires <= now) {
        error = "that purchase ran out of time (start again)";
        return false;
    }
    uint8_t id[32];
    Kas::parcelTransactionId(message.tx, id);
    if (std::memcmp(id, message.txid.data(), 32) != 0) {
        error = "the payment does not match its id";
        return false;
    }
    const std::string txid = Kas::hexEncode(id, 32);
    if (spentIds.count(txid) != 0) {
        error = "that payment was used already";
        return false;
    }
    for (const Claim& claim : claims) {
        if (claim.txid == txid && claim.sighted) {
            error = "that payment was claimed already";
            return false;
        }
    }
    const Invoice invoice = *found;
    // The seller's address is paid.
    std::vector<uint8_t> payScript;
    uint16_t payVersion = 0;
    if (!Kas::addressScript(invoice.sale.payTo, payScript, payVersion, error)) {
        error = "the seller's address can't be paid: " + error;
        return false;
    }
    const int index = paymentOutput(message.tx, payScript, payVersion, invoice.price);
    if (index == -2) {
        error = "the payment pays the address more than once";
        return false;
    }
    if (index < 0) {
        error = "the payment does not pay " + Parcels::formatKas(invoice.price) + " KAS to the seller";
        return false;
    }
    // The binding: an output to one of this player's linked addresses.
    bool bound = false;
    std::string bindAddress;
    uint32_t bindIndex = 0;
    uint64_t bindAmount = 0;
    for (const Link& link : links) {
        if (link.owner != owner) continue;
        for (const std::string& address : {link.receive, link.change}) {
            std::vector<uint8_t> script;
            uint16_t version = 0;
            std::string scriptError;
            if (!Kas::addressScript(address, script, version, scriptError)) continue;
            for (size_t i = 0; i < message.tx.outputs.size(); i++) {
                const Net::ParcelTx::Output& output = message.tx.outputs[i];
                if (static_cast<int>(i) == index || output.version != version || output.script != script || output.amount < config.bindingChange) continue;
                if (!bound) {
                    bindAddress = address;
                    bindIndex = static_cast<uint32_t>(i);
                    bindAmount = output.amount;
                }
                bound = true;
            }
        }
    }
    if (!bound) {
        error = "the payment must send at least " + Parcels::formatKas(config.bindingChange) + " KAS back to your linked wallet";
        return false;
    }
    // Only after the payment checks out: drop any unsighted claim of this tx id so a fresh invoice can always retry. (Not
    // this owner's other never-seen claims: their goods are held for them, and a failed broadcast frees them with
    // claim-pending-minutes.) Sighted claims were refused above; spent ids stay spent.
    {
        std::vector<Claim> kept;
        kept.reserve(claims.size());
        for (const Claim& existing : claims) {
            if (existing.txid == txid && !existing.sighted) continue;
            kept.push_back(existing);
        }
        if (kept.size() != claims.size()) {
            claims.swap(kept);
            changed = true;
        }
    }
    Claim claim;
    claim.invoice = invoice.id;
    claim.price = invoice.price;
    claim.sale = invoice.sale;
    claim.bindAddress = bindAddress;
    claim.bindIndex = bindIndex;
    claim.bindAmount = bindAmount;
    claim.txid = txid;
    claim.index = static_cast<uint32_t>(index);
    claim.amount = message.tx.outputs[static_cast<size_t>(index)].amount;
    claim.floorDaa = invoice.floorDaa;
    claim.created = now;
    claim.deadline = now + static_cast<int64_t>(config.claimHours) * 3600;
    claim.owner = owner;
    claims.push_back(claim);
    invoices.erase(found);
    changed = true;
    return true;
}

ParcelLedger::Claim* ParcelLedger::findClaim(uint32_t invoice) {
    for (Claim& claim : claims) {
        if (claim.invoice == invoice) return &claim;
    }
    return nullptr;
}

std::vector<ParcelLedger::Check> ParcelLedger::due(double clock) {
    std::vector<Check> list;
    for (Claim& claim : claims) {
        if (claim.asking || claim.nextCheck > clock) continue;
        claim.asking = true;
        list.push_back(Check{claim.invoice, claim.txid, claim.lookAtBind ? claim.bindAddress : claim.sale.payTo});
    }
    return list;
}

ParcelLedger::Notice ParcelLedger::notice(const Claim& claim, uint8_t state, const std::string& text) {
    Notice notice;
    notice.owner = claim.owner;
    notice.status.invoice = claim.invoice;
    notice.status.state = state;
    notice.status.confirmations = claim.confirmations;
    notice.status.text = text;
    return notice;
}

void ParcelLedger::answer(uint32_t invoice, const Chain::Lookup& lookup, double clock, int64_t now, std::vector<Notice>& notices) {
    Claim* claim = findClaim(invoice);
    if (claim == nullptr) return;
    claim->asking = false;
    const uint8_t before = claim->state;
    const uint32_t beforeConfirmations = claim->confirmations;
    if (lookup.answer == Chain::Answer::Error) {
        // Decide nothing: ask again later, less often while it keeps failing.
        claim->errors = std::min(claim->errors + 1, 8);
        claim->nextCheck = clock + std::min(5.0 * std::pow(2.0, claim->errors - 1), 120.0);
        return;
    }
    claim->errors = 0;
    if (lookup.answer == Chain::Answer::Found || lookup.answer == Chain::Answer::Mempool) {
        if (!claim->sighted) {
            claim->sighted = true;
            changed = true;
        }
    }
    if (lookup.answer == Chain::Answer::Found) {
        const Chain::Output* output = nullptr;
        const uint32_t wantIndex = claim->lookAtBind ? claim->bindIndex : claim->index;
        const uint64_t wantAmount = claim->lookAtBind ? claim->bindAmount : claim->amount;
        for (const Chain::Output& candidate : lookup.outputs) {
            if (candidate.index == wantIndex && candidate.amount == wantAmount) output = &candidate;
        }
        if (output == nullptr) {
            // Outputs of this id pay the address, but not the claimed one: can't be (the id fixes the outputs). Look again.
            claim->state = Net::ParcelStatusMessage::Waiting;
            claim->nextCheck = clock + 30.0;
        } else if (output->daa < claim->floorDaa) {
            Claim copy = *claim;
            notices.push_back(notice(copy, Net::ParcelStatusMessage::Failed, "that payment is older than the purchase"));
            claims.erase(claims.begin() + (claim - claims.data()));
            changed = true;
            return;
        } else {
            const uint64_t depth = lookup.virtualDaa > output->daa ? lookup.virtualDaa - output->daa : 0;
            claim->confirmations = static_cast<uint32_t>(std::min<uint64_t>(depth, 0xffffffffull));
            if (depth >= config.confirmations) {
                Claim copy = *claim;
                claims.erase(claims.begin() + (claim - claims.data()));
                grant(copy, now, notices);
                return;
            }
            claim->state = Net::ParcelStatusMessage::Confirming;
            claim->nextCheck = clock + 5.0;
        }
    } else if (lookup.answer == Chain::Answer::Mempool) {
        claim->state = Net::ParcelStatusMessage::Seen;
        claim->confirmations = 0;
        claim->nextCheck = clock + 4.0;
    } else {
        // Not there (yet, or no more: a block that held it left the chain, or the address's owner spent it). Keep looking
        // until the deadline.
        claim->state = Net::ParcelStatusMessage::Waiting;
        claim->confirmations = 0;
        const double age = static_cast<double>(now - claim->created);
        claim->nextCheck = clock + (age < 600.0 ? 6.0 : 60.0);
        // The seller may have spent it, so the buyer's own output is asked about too.
        claim->lookAtBind = !claim->lookAtBind;
        if (claim->lookAtBind) claim->nextCheck = clock;
        if (now >= claim->deadline) {
            Claim copy = *claim;
            notices.push_back(notice(copy, Net::ParcelStatusMessage::Failed, "the payment never arrived"));
            claims.erase(claims.begin() + (claim - claims.data()));
            changed = true;
            return;
        }
    }
    if (claim->state != before || claim->confirmations != beforeConfirmations) {
        Notice update = notice(*claim, claim->state, std::string());
        update.status.needed = config.confirmations;
        notices.push_back(update);
    }
}

void ParcelLedger::grant(const Claim& claim, int64_t now, std::vector<Notice>& notices) {
    SaleGrant saleGrant;
    saleGrant.invoice = claim.invoice;
    saleGrant.granted = now;
    saleGrant.txid = claim.txid;
    saleGrant.buyer = claim.owner;
    saleGrant.price = claim.price;
    saleGrant.sale = claim.sale;
    sales.push_back(saleGrant);
    saleInvoices.insert(claim.invoice);
    spentIds.insert(claim.txid);
    changed = true;
    Notice done = notice(claim, Net::ParcelStatusMessage::Granted,
                         std::to_string(claim.sale.count) + " " + Crafting::kindName(claim.sale.kind) + " from " + claim.sale.seller + "'s stall");
    done.status.confirmations = claim.confirmations;
    done.status.needed = config.confirmations;
    done.sale = true;
    notices.push_back(done);
}

uint32_t ParcelLedger::give(const std::string& owner, float radius, int64_t now) {
    Record record;
    record.id = nextParcel++;
    record.radius = radius;
    record.granted = now;
    char txid[65];
    std::snprintf(txid, sizeof(txid), "ad%054d%08x", 0, static_cast<unsigned>(record.id));
    record.txid = txid;
    record.owner = owner;
    parcels.push_back(record);
    spentIds.insert(record.txid);
    changed = true;
    return record.id;
}

void ParcelLedger::expire(int64_t now, std::vector<Notice>& notices) {
    size_t before = invoices.size();
    invoices.erase(std::remove_if(invoices.begin(), invoices.end(), [&](const Invoice& invoice) { return invoice.expires <= now; }), invoices.end());
    if (invoices.size() != before) changed = true;
    // Never-seen claims (broadcast failed / nothing paid): free the tx id after claim-pending-minutes so retries work.
    // Sighted claims keep looking until claim-hours (handled in answer on "not found").
    const int64_t pending = static_cast<int64_t>(config.claimPendingMinutes) * 60;
    std::vector<Claim> kept;
    kept.reserve(claims.size());
    for (const Claim& claim : claims) {
        // (Not while the chain can't be asked: the payment may well be there.)
        if (!claim.sighted && claim.errors == 0 && pending > 0 && now >= claim.created + pending) {
            notices.push_back(notice(claim, Net::ParcelStatusMessage::Failed,
                                     "the payment was not sent in time (nothing was paid; try again)"));
            changed = true;
            continue;
        }
        kept.push_back(claim);
    }
    claims.swap(kept);
}

std::vector<Net::ParcelStatusMessage> ParcelLedger::pending(const std::string& owner) const {
    std::vector<Net::ParcelStatusMessage> list;
    for (const Claim& claim : claims) {
        if (claim.owner != owner) continue;
        Net::ParcelStatusMessage status;
        status.invoice = claim.invoice;
        status.state = claim.state;
        status.confirmations = claim.confirmations;
        status.needed = config.confirmations;
        list.push_back(status);
    }
    return list;
}

std::vector<Net::OwnedParcel> ParcelLedger::owned(const std::string& owner) const {
    std::vector<Net::OwnedParcel> list;
    for (const Record& record : parcels) {
        if (record.owner != owner || record.mergedInto != 0 || list.size() >= Net::MaxOwnedParcels) continue;
        Net::OwnedParcel parcel;
        parcel.id = record.id;
        parcel.tier = record.tier;
        parcel.radius = record.radius;
        parcel.active = record.active;
        parcel.x = record.x;
        parcel.z = record.z;
        list.push_back(parcel);
    }
    return list;
}

bool ParcelLedger::activate(const std::string& owner, uint32_t id, float x, float z, uint8_t shirt, const Parcels::Map& map,
                            const std::function<bool(float, float, float)>& othersBuilt, Parcels::Parcel& made, std::string& error) {
    Record* record = nullptr;
    for (Record& candidate : parcels) {
        if (candidate.id == id) record = &candidate;
    }
    if (record == nullptr || record->owner != owner) {
        error = "that is not your parcel";
        return false;
    }
    if (record->active || record->mergedInto != 0) {
        error = "that parcel is in use already";
        return false;
    }
    if (!std::isfinite(x) || !std::isfinite(z)) {
        error = "you are nowhere";
        return false;
    }
    size_t activeCount = 0;
    for (const Record& other : parcels) activeCount += other.active ? 1 : 0;
    if (activeCount >= Parcels::MaxActive) {
        error = "this world has no room for more parcels";
        return false;
    }
    // Next to (or over) his own parcels is fine: they join into one piece of land.
    const Parcels::Parcel* neighbour = nullptr;
    Parcels::Placement placement = Parcels::checkPlacement(map, x, z, record->radius, config.spawnExclusion, owner, &neighbour);
    if (placement == Parcels::Placement::Ok && othersBuilt && othersBuilt(x, z, record->radius)) placement = Parcels::Placement::OthersBuilt;
    if (placement != Parcels::Placement::Ok) {
        error = placement == Parcels::Placement::Crowded && neighbour != nullptr ? "too close to " + neighbour->owner + "'s parcel"
                                                                                  : std::string(Parcels::placementText(placement));
        return false;
    }
    record->active = true;
    record->x = x;
    record->z = z;
    record->shirt = shirt;
    changed = true;
    made = Parcels::Parcel();
    made.id = record->id;
    made.owner = record->owner;
    made.x = x;
    made.z = z;
    made.radius = record->radius;
    made.shirt = shirt;
    return true;
}

bool ParcelLedger::extend(const std::string& owner, uint32_t id, uint32_t into, float x, float z, const Parcels::Map& map,
                          const std::function<bool(float, float, float)>& othersBuilt, Parcels::Parcel& grown, std::string& error) {
    Record* added = nullptr;
    Record* target = nullptr;
    for (Record& candidate : parcels) {
        if (candidate.id == id) added = &candidate;
        if (candidate.id == into) target = &candidate;
    }
    if (added == nullptr || added->owner != owner || target == nullptr || target->owner != owner || id == into) {
        error = "that is not your parcel";
        return false;
    }
    if (added->active || added->mergedInto != 0) {
        error = "that parcel is in use already";
        return false;
    }
    if (!target->active) {
        error = "activate a parcel first, then extend it";
        return false;
    }
    const Parcels::Parcel* now = map.find(into);
    if (now == nullptr || !std::isfinite(x) || !std::isfinite(z) || std::hypot(x - target->x, z - target->z) > target->radius + Parcels::ExtendReach) {
        error = "stand in your parcel (or next to it) to extend it";
        return false;
    }
    const float radius = Parcels::grownRadius(target->radius, added->radius);
    if (!(radius <= Parcels::MaxGrownRadius)) {
        error = "your parcel can't grow that big. Activate this one beside it instead";
        return false;
    }
    const Parcels::Parcel* neighbour = nullptr;
    Parcels::Placement placement = Parcels::checkGrowth(map, *now, radius, config.spawnExclusion, &neighbour);
    if (placement == Parcels::Placement::Ok && othersBuilt && othersBuilt(target->x, target->z, radius)) placement = Parcels::Placement::OthersBuilt;
    if (placement != Parcels::Placement::Ok) {
        std::string why = placement == Parcels::Placement::Crowded && neighbour != nullptr ? "it would come too close to " + neighbour->owner + "'s parcel"
                          : placement == Parcels::Placement::OthersBuilt                 ? "something another player built is in the way"
                                                                                         : Parcels::placementText(placement);
        char grownText[32];
        std::snprintf(grownText, sizeof(grownText), "%.1f", radius);
        error = "can't grow to radius " + std::string(grownText) + " m: " + why +
                ". Activate the new parcel on a free side of yours instead: it joins your land";
        return false;
    }
    target->radius = radius;
    added->mergedInto = target->id;
    added->x = target->x;
    added->z = target->z;
    changed = true;
    grown = *now;
    grown.radius = radius;
    return true;
}

std::vector<Parcels::Parcel> ParcelLedger::active() const {
    std::vector<Parcels::Parcel> list;
    for (const Record& record : parcels) {
        if (!record.active) continue;
        Parcels::Parcel parcel;
        parcel.id = record.id;
        parcel.owner = record.owner;
        parcel.x = record.x;
        parcel.z = record.z;
        parcel.radius = record.radius;
        parcel.shirt = record.shirt;
        list.push_back(parcel);
    }
    return list;
}

bool ParcelLedger::setShirt(const std::string& owner, uint8_t shirt) {
    bool any = false;
    for (Record& record : parcels) {
        if (record.owner == owner && record.shirt != shirt) {
            record.shirt = shirt;
            any = any || record.active;
            changed = true;
        }
    }
    return any;
}

bool ParcelLedger::forget(const std::string& owner) {
    if (owner.empty()) {
        return false;
    }
    size_t removed = 0;
    auto drop = [&](auto& list, auto&& whose) {
        const size_t before = list.size();
        list.erase(std::remove_if(list.begin(), list.end(), whose), list.end());
        removed += before - list.size();
    };
    drop(links, [&](const Link& link) { return link.owner == owner; });
    drop(invoices, [&](const Invoice& invoice) { return invoice.owner == owner; });
    drop(claims, [&](const Claim& claim) { return claim.owner == owner; });
    // (Their payments stay spent, as a parcel's or a coin pack's always is.)
    for (const Record& record : parcels) {
        if (record.owner == owner) spentIds.insert(record.txid);
    }
    drop(parcels, [&](const Record& record) { return record.owner == owner; });
    drop(coins, [&](const CoinGrant& grant) { return grant.owner == owner; });
    for (const SaleGrant& grant : sales) {
        if (grant.buyer == owner) saleInvoices.erase(grant.invoice);
    }
    drop(sales, [&](const SaleGrant& grant) { return grant.buyer == owner; });
    if (removed > 0) {
        changed = true;
    }
    return removed > 0;
}

} // namespace Tomulo
