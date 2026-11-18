#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace Tomulo {
    // What the server reads from the Hoosat chain to check parcel payments (Server/parcelledger.hpp). Read only: the server
    // never sends a transaction and holds no key. A Backend answers synchronously (the REST one waits for the network);
    // ChainWorker runs one on its own thread so the game never waits.
    namespace Chain {
        struct Output {
            uint32_t index = 0;
            uint64_t amount = 0;
            // DAA score of the block that accepted it.
            uint64_t daa = 0;
        };
        enum class Answer : uint8_t {
            // The node could not be asked or gave a broken answer: ask again later, decide nothing.
            Error,
            // Neither unspent at the address nor in the mempool.
            NotFound,
            // In the mempool, not in a block yet.
            Mempool,
            // Unspent outputs of the transaction pay the address (outputs).
            Found
        };
        struct Lookup {
            Answer answer = Answer::Error;
            std::vector<Output> outputs;
            // The virtual DAA score when asked (0: unknown).
            uint64_t virtualDaa = 0;
            std::string error;
        };

        class Backend {
            public:
                virtual ~Backend() = default;
                virtual bool virtualDaa(uint64_t& daa, std::string& error) = 0;
                // The unspent outputs of transaction txid (hex) that pay address, with the current virtual DAA score.
                virtual Lookup lookup(const std::string& txid, const std::string& address) = 0;
        };

        // A Kaspa REST API: the public one (https://api.kaspa.org, GET /addresses/<address>/utxos, GET /transactions/<txid>,
        // GET /info/network, see https://api.kaspa.org/docs) or a server of your own with the same API.
        std::unique_ptr<Backend> makeRestBackend(const std::string& baseUrl);
        // Exposed for tests: reading the API's answers.
        bool parseDaa(const std::string& body, uint64_t& daa, std::string& error);
        // Answer::Found or NotFound from a utxos answer (outputs of txid paying address), Error if it is broken.
        Answer parseUtxos(const std::string& body, const std::string& txid, const std::string& address, std::vector<Output>& outputs,
                          std::string& error);
        // Answer::Mempool, NotFound or Error from a mempool entry answer.
        Answer parseMempool(const std::string& body, int status, std::string& error);

        // Runs a Backend on its own thread. ask() queues a question, poll() takes the answers. Questions are deduplicated.
        class Worker {
            public:
                struct Job {
                    // 0: the DAA score only. Otherwise a lookup, with what the caller wants back.
                    uint32_t tag = 0;
                    std::string txid;
                    std::string address;
                };
                struct Result {
                    Job job;
                    Lookup lookup;
                };
                explicit Worker(std::unique_ptr<Backend> backend);
                ~Worker();
                Worker(const Worker&) = delete;
                Worker& operator=(const Worker&) = delete;
                // False if that question is already waiting or the queue is full.
                bool ask(const Job& job);
                std::vector<Result> poll();
                size_t waiting() const;
            private:
                struct Shared;
                std::unique_ptr<Shared> shared;
        };
    }
}
