#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Game/continuumworld.hpp"

namespace Tomulo {
    // Stores Hiili's Continuum world (Game/continuumworld.hpp: every item kind and every statue standing in the world) on
    // Walrus when asked (update), on a thread of its own so the game never waits for it. Each update stores only what changed: a
    // statue's model and voxels once (the same file is not stored twice), a statue's own record and a gallery chunk when what
    // they say changed, and the main record when anything did, each naming the version before it (origin.supersedes). The
    // walrus:<blob id> of the latest main record is how other games load the world (kept in <folder>/latest.txt, told by
    // /continuum world); its chunks and every statue's own record are reached from it. Walrus testnet's
    // public publisher pays for the storage itself: no wallet, no key, nothing signed. Without a publisher the files are only
    // written to the folder. What was stored is remembered in <folder>/state.json.
    // The beasts go along the same way: each one in the mobs folder (<id>/record.json and mob.glb, made from the client's
    // looks and textures, which the server does not have: sent by an admin's game, Server::handleContinuumBeasts, or
    // exported by hiili_continuummobs) is checked, its model stored once, and its record stored again only when what it
    // says changed, into <folder>/mobs/<id>/ next to the statues' records.
    // They are records of their own: the world record does not name them (a feed over the folder lists them).
    class ContinuumPublisher {
        public:
            // Walrus testnet's public publisher (the one Continuum's own tools use) and aggregator (where anyone reads blobs).
            static constexpr const char* TestnetPublisher = "https://walrus-testnet-publisher.nodes.guru";
            static constexpr const char* TestnetAggregator = "https://aggregator.walrus-testnet.walrus.space";
            // How long Walrus keeps what is stored (epochs; a testnet epoch is about a day), and how old (days) a stored blob
            // may get before an update stores it again so it does not run out.
            static constexpr int Epochs = 53;
            static constexpr double RestoreDays = 40.0;

            ContinuumPublisher() = default;
            ~ContinuumPublisher();
            ContinuumPublisher(const ContinuumPublisher&) = delete;
            ContinuumPublisher& operator=(const ContinuumPublisher&) = delete;
            // The publisher's http(s) address (empty: nothing is stored, the files are only written), the folder the
            // world's files and state are kept in, and the folder hiili_continuummobs exported the beasts to (empty, or not
            // there: no beasts). Starts the thread.
            void start(const std::string& publisherUrl, const std::string& folder, const std::string& mobsFolder = std::string());
            bool storing() const { return !publisher.empty(); }
            const std::string& publisherUrl() const { return publisher; }

            // What the world is at the moment: the statues standing in it (in uid order), the time, and who asked (told when
            // done; empty: the server's own update).
            struct Snapshot {
                std::vector<Continuum::Statue> statues;
                int64_t unixNow = 0;
                std::string askedBy;
            };
            struct Done {
                std::string askedBy;
                bool ok = false;
                // A new version was stored (or written); false: nothing had changed.
                bool changed = false;
                // The latest main record's blob id (empty without a publisher), what the update stored, and the world's size.
                std::string blob;
                int filesStored = 0;
                int recordsStored = 0;
                int chunksStored = 0;
                int beastsStored = 0;
                size_t items = 0;
                size_t statues = 0;
                size_t beasts = 0;
                std::string error;
            };
            // Queues an update of the world as it is in the snapshot (a newer one replaces one still waiting). False: none
            // started (no thread).
            bool update(Snapshot snapshot);
            bool busy() const;
            std::vector<Done> take();
            // The latest stored version: its blob id and when it was published (empty for none yet).
            void latest(std::string& blob, std::string& published) const;
            // When the latest version was stored (Unix seconds, 0 for none yet; read from state.json at start).
            int64_t latestStoredAt() const;

            // Stores bytes on Walrus through the publisher: the blob id (already there is fine), false with a reason otherwise.
            static bool putBlob(const std::string& publisher, const std::string& bytes, const std::string& contentType, std::string& blobId, std::string& error);
        private:
            std::string publisher;
            std::string folder;
            std::string mobs;
            std::thread thread;
            mutable std::mutex mutex;
            std::condition_variable wake;
            bool waiting = false;
            bool running = false;
            Snapshot pending;
            std::vector<Done> done;
            std::string latestBlob, latestPublished;
            int64_t latestStored = 0;
            bool stopping = false;
            void loop();
            Done run(const Snapshot& snapshot);
    };
}
