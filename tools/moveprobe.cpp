// hiili_moveprobe: rolls, leaps and slides (PlayerInput::moves, World::RollSpeed) on a real server, as real network clients. Checks the wire
// (the moves survive the input message, an old decoder's bits stay as they were), that the server will not take one on a client's
// word, and on the server: a roll and a leap go as far and as high as they should, the way the keys say, from standing still; the
// server ends with what the client's own prediction says; one too soon or too long is refused; another player sees them.
//
//   hiili_moveprobe HOST PORT NAME PASSWORD
//
// NAME and NAME_w are registered if they are new. No admin rights needed, and nothing in the world changes but where they stand.
// Run the server with --fixed-spawn, for the two to be in sight of each other.
#include "Game/world.hpp"
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"
#include "Terrain/terrain.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

namespace {
    using namespace Tomulo;
    int failures = 0;
    void check(bool ok, const std::string& what) {
        std::printf("  %-68s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        std::fflush(stdout);
        if (!ok) failures++;
    }
    constexpr float Step = 0.05f;

    struct Bots {
        NetClient mover;
        NetClient watcher;
        Terrain::Field* field = nullptr;
        // As the client would predict it, from where the server last had it standing.
        Transform predicted;
        float verticalSpeed = 0.0f;
        glm::vec3 push = glm::vec3(0.0f);
        // What the watcher and the mover saw of the mover's move.
        bool watcherRoll = false, watcherLeap = false, watcherSlide = false, watcherSees = false;
        double highest = -1e9;

        void pump() {
            for (NetClient* net : {&mover, &watcher}) {
                net->advanceClock(Step);
                net->service();
                net->takeWorldEvents();
            }
            const auto& seen = watcher.getEntities();
            const auto it = seen.find(mover.getPlayerId());
            if (it != seen.end()) {
                watcherSees = true;
                watcherRoll = watcherRoll || it->second.quickMove == PlayerInput::Roll;
                watcherLeap = watcherLeap || it->second.quickMove == PlayerInput::Leap;
                watcherSlide = watcherSlide || it->second.quickMove == PlayerInput::Slide;
            }
            highest = std::max(highest, mover.ownServerTransform().position.y);
        }
        void step(PlayerInput input) {
            input.yaw = Net::quantizedYaw(input.yaw);
            World::applyInput(predicted, verticalSpeed, input, Step, field, nullptr, nullptr, &push, nullptr, nullptr);
            mover.sendInput(input, nullptr);
            watcher.sendInput(PlayerInput(), nullptr);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            pump();
        }
        // Stands still till the server has told all of it, and takes where that is as the next start.
        void settle(double seconds = 0.6) {
            for (int i = 0; i < static_cast<int>(seconds / Step); i++) step(PlayerInput());
            predicted = mover.ownServerTransform();
            verticalSpeed = 0.0f;
            push = glm::vec3(0.0f);
            highest = predicted.position.y;
        }
    };
    PlayerInput keyed(uint8_t buttons, uint8_t moves, float yaw) {
        PlayerInput input;
        input.buttons = buttons;
        input.moves = moves;
        input.yaw = yaw;
        return input;
    }
    double across(const glm::dvec3& a, const glm::dvec3& b) { return glm::length(glm::dvec2(a.x - b.x, a.z - b.z)); }
    std::string number(const char* what, double value) {
        char text[96];
        std::snprintf(text, sizeof(text), "%s %.2f", what, value);
        return text;
    }

    void wire() {
        std::printf("the wire\n");
        Net::InputMessage out;
        out.firstSequence = 100;
        for (int i = 0; i < 4; i++) out.inputs.push_back(keyed(PlayerInput::Forward, i >= 2 ? PlayerInput::Roll : 0, 10.0f * static_cast<float>(i)));
        out.hasClaim = true;
        out.claim.position = glm::dvec3(1.0, 2.0, 3.0);
        out.claim.crouched = true;
        std::vector<uint8_t> bytes = Net::encode(out);
        Net::InputMessage in;
        check(Net::decode(bytes.data(), bytes.size(), in, 100, 0), "decodes");
        bool same = in.inputs.size() == 4;
        for (size_t i = 0; same && i < 4; i++) same = in.inputs[i].moves == out.inputs[i].moves && in.inputs[i].buttons == out.inputs[i].buttons;
        check(same, "a roll stays on the inputs it was on");
        check(in.hasClaim && in.claim.crouched, "the claim's own bits are as they were");
        out.inputs[3].moves = PlayerInput::Leap;
        bytes = Net::encode(out);
        check(Net::decode(bytes.data(), bytes.size(), in, 100, 0) && in.inputs[3].moves == PlayerInput::Leap, "a leap is a leap");
        out.inputs[2].moves = out.inputs[3].moves = PlayerInput::Slide;
        bytes = Net::encode(out);
        check(Net::decode(bytes.data(), bytes.size(), in, 100, 0) && in.inputs[3].moves == PlayerInput::Slide && in.inputs[2].moves == PlayerInput::Slide && in.inputs[1].moves == 0, "a slide is a slide");
        out.inputs[3].moves = PlayerInput::Leap;
        bytes = Net::encode(out);
        check(Net::decode(bytes.data(), bytes.size(), in, 100, 0) && in.inputs[3].moves == PlayerInput::Leap, "a leap out of a slide is told as a leap");
        out.inputs.clear();
        out.inputs.push_back(keyed(PlayerInput::Forward, 0, 0.0f));
        out.hasClaim = false;
        bytes = Net::encode(out);
        // (An old client's message: the byte before snapshotAck's two is 0 with no claim, as it always was.)
        check(bytes.size() >= 3 && bytes[bytes.size() - 3] == 0, "no move, no claim: the byte is 0, as an old client sends");
        std::vector<uint8_t> fromOld = bytes;
        check(Net::decode(fromOld.data(), fromOld.size(), in, 100, 0) && in.inputs[0].moves == 0, "an old client's input has no move");
    }

    void onTheServer(Bots& bots) {
        const float yaw = bots.mover.ownServerTransform().rotation.y * -1.0f;
        const uint8_t forward = PlayerInput::Forward, left = PlayerInput::Left;
        const int rollSteps = World::quickMoveSteps(PlayerInput::Roll, Step);
        const int leapSteps = World::quickMoveSteps(PlayerInput::Leap, Step);
        const auto wait = [&]() { bots.settle(World::QuickMoveCooldown); };

        std::printf("rolling\n");
        bots.settle(1.5);
        glm::dvec3 from = bots.predicted.position;
        for (int i = 0; i < rollSteps; i++) bots.step(keyed(forward, PlayerInput::Roll, yaw));
        const glm::dvec3 predicted = bots.predicted.position;
        bots.settle();
        double went = across(from, bots.mover.ownServerTransform().position);
        check(std::fabs(went - 3.78) < 0.45, number("from standing still, it rolls about 3.8 m:", went));
        const double off = glm::distance(predicted, bots.mover.ownServerTransform().position);
        check(off < 0.03, number("the server ends where the client's prediction did, off by", off));
        check(bots.watcherSees && bots.watcherRoll, bots.watcherSees ? "the other player is told it rolls" : "the other player is not even in view");

        // Too soon: the walk it asked for, no more. (Started anew, and at once.)
        wait();
        for (int i = 0; i < rollSteps; i++) bots.step(keyed(forward, PlayerInput::Roll, yaw));
        for (int i = 0; i < 4; i++) bots.step(PlayerInput());
        from = bots.mover.ownServerTransform().position;
        for (int i = 0; i < rollSteps; i++) bots.step(keyed(forward, PlayerInput::Roll, yaw));
        bots.settle();
        went = across(from, bots.mover.ownServerTransform().position);
        check(went < 2.1, number("again at once: refused, a walk's worth,", went));

        wait();
        from = bots.mover.ownServerTransform().position;
        const glm::dvec3 ahead(std::cos(glm::radians(yaw)), 0.0, std::sin(glm::radians(yaw)));
        for (int i = 0; i < rollSteps; i++) bots.step(keyed(left, PlayerInput::Roll, yaw));
        bots.settle();
        const glm::dvec3 moved = bots.mover.ownServerTransform().position - from;
        check(std::fabs(glm::dot(glm::dvec2(moved.x, moved.z), glm::dvec2(ahead.x, ahead.z))) < 0.4 && across(moved, glm::dvec3(0.0)) > 3.0,
              number("with A held it rolls to the left, all of", across(moved, glm::dvec3(0.0))));

        wait();
        // Held on too long: only for as long as a roll takes.
        from = bots.mover.ownServerTransform().position;
        for (int i = 0; i < rollSteps * 3; i++) bots.step(keyed(forward, PlayerInput::Roll, yaw));
        bots.settle();
        went = across(from, bots.mover.ownServerTransform().position);
        check(went < 8.5, number("three rolls' worth of inputs: cut to one, then a walk,", went));

        std::printf("leaping\n");
        wait();
        from = bots.mover.ownServerTransform().position;
        bots.highest = from.y;
        int inAir = 0;
        for (int i = 0; i < leapSteps; i++) {
            bots.step(keyed(i == 0 ? static_cast<uint8_t>(forward | PlayerInput::Jump) : forward, PlayerInput::Leap, yaw));
            inAir++;
            // (As the client: over when it lands.)
            if (i >= 1 && bots.verticalSpeed <= 0.0f && World::onGround(*bots.field, nullptr, bots.predicted.position)) break;
        }
        // (Told a little late: on until it has landed and the server has told so.)
        for (int i = 0; i < 12; i++) {
            bots.step(PlayerInput());
        }
        const glm::dvec3 leapPredicted = bots.predicted.position;
        const double highest = bots.highest;
        bots.settle();
        went = across(from, bots.mover.ownServerTransform().position);
        check(went > 3.5 && went < 7.5, number("it goes about 5.5 m:", went));
        std::printf("  (the ground at the end is %.2f m from the start)\n", bots.mover.ownServerTransform().position.y - from.y);
        const double rose = highest - std::max(from.y, bots.mover.ownServerTransform().position.y);
        check(rose > 0.4 && rose < 1.4, number("and about 0.6 m up:", rose));
        const double leapOff = glm::distance(leapPredicted, bots.mover.ownServerTransform().position);
        check(leapOff < 0.03, number("the server ends where the prediction did, off by", leapOff));
        check(inAir >= 6 && inAir <= 12, number("once, not twice, in the air for steps:", inAir));
        check(bots.watcherLeap, "the other player is told it leaps");

        std::printf("sliding\n");
        wait();
        from = bots.mover.ownServerTransform().position;
        const int slideSteps = World::quickMoveSteps(PlayerInput::Slide, Step);
        double slideStart = 0.0, slideEnd = 0.0;
        for (int i = 0; i < slideSteps; i++) {
            PlayerInput input = keyed(forward, PlayerInput::Slide, yaw);
            input.moveStep = static_cast<uint8_t>(i);
            const glm::dvec3 before = bots.predicted.position;
            bots.step(input);
            const double each = across(before, bots.predicted.position) / Step;
            if (i == 0) slideStart = each;
            if (i == slideSteps - 1) slideEnd = each;
        }
        for (int i = 0; i < 8; i++) bots.step(PlayerInput());
        const glm::dvec3 slidePredicted = bots.predicted.position;
        bots.settle();
        went = across(from, bots.mover.ownServerTransform().position);
        check(std::fabs(went - 4.7) < 0.6, number("it goes about 4.7 m:", went));
        check(slideStart > 7.0 && slideEnd < 3.5, number("slowing as it goes, m/s at the start", slideStart) + number(", at the end", slideEnd));
        const double slideOff = glm::distance(slidePredicted, bots.mover.ownServerTransform().position);
        check(slideOff < 0.03, number("the server ends where the prediction did (it counts the steps too), off by", slideOff));
        check(bots.watcherSlide, "the other player is told it slides");

        // A slide's first steps sprung into a leap, as the client does with Space: no more inputs in all than a leap.
        wait();
        from = bots.mover.ownServerTransform().position;
        for (int i = 0; i < 3; i++) {
            PlayerInput input = keyed(forward, PlayerInput::Slide, yaw);
            input.moveStep = static_cast<uint8_t>(i);
            bots.step(input);
        }
        int outOf = 3;
        for (int i = 0; outOf < leapSteps; i++, outOf++) {
            PlayerInput input = keyed(i == 0 ? static_cast<uint8_t>(forward | PlayerInput::Jump) : forward, PlayerInput::Leap, yaw);
            input.moveStep = static_cast<uint8_t>(outOf);
            bots.step(input);
            if (i >= 1 && bots.verticalSpeed <= 0.0f && World::onGround(*bots.field, nullptr, bots.predicted.position)) break;
        }
        for (int i = 0; i < 12; i++) bots.step(PlayerInput());
        const glm::dvec3 sprungPredicted = bots.predicted.position;
        bots.settle();
        const double sprungOff = glm::distance(sprungPredicted, bots.mover.ownServerTransform().position);
        check(sprungOff < 0.03, number("springing out of a slide: the server agrees, off by", sprungOff));

        std::printf("in a row\n");
        // A leap's landing does not spring up again, however exactly it lands; the body stays on the ground.
        wait();
        from = bots.mover.ownServerTransform().position;
        bots.step(keyed(static_cast<uint8_t>(forward | PlayerInput::Jump), PlayerInput::Leap, yaw));
        for (int i = 1; i < leapSteps; i++) bots.step(keyed(forward, PlayerInput::Leap, yaw));
        check(bots.verticalSpeed == 0.0f, number("held on past the landing, it stays down: its vertical speed", bots.verticalSpeed));
        bots.settle();
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_moveprobe HOST PORT NAME PASSWORD\n");
        return 2;
    }
    wire();

    Bots bots;
    try {
        bots.mover.connect(argv[1], static_cast<uint16_t>(std::atoi(argv[2])), argv[3], argv[4], true, 20000101, 15.0);
        bots.watcher.connect(argv[1], static_cast<uint16_t>(std::atoi(argv[2])), std::string(argv[3]) + "_w", argv[4], true, 20000101, 15.0);
    } catch (const std::exception& error) {
        std::printf("could not connect: %s\n", error.what());
        return 2;
    }
    Terrain::Field field(bots.mover.getTerrainSeed());
    bots.field = &field;
    for (int i = 0; i < 40; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        bots.pump();
    }
    bots.predicted = bots.mover.ownServerTransform();
    std::printf("the world\n");
    // (No water at either end of what we will walk, for the distances to mean what they say.)
    const glm::dvec3 at = bots.predicted.position;
    check(field.waterTopAt(at.x, static_cast<float>(at.y) + 0.1f, at.z) <= at.y, "the spawn is on dry land");
    PlayerInput rolled = keyed(PlayerInput::Forward, PlayerInput::Roll, 0.0f);
    check(!World::plausibleStep(at, rolled, Step, field, nullptr, glm::vec3(0.0f), at + glm::dvec3(0.1, 0.0, 0.0), true), "a client's word for a roll's step is not taken");
    onTheServer(bots);

    bots.mover.disconnect();
    bots.watcher.disconnect();
    if (failures != 0) {
        std::printf("%d FAILED\n", failures);
        return 1;
    }
    std::printf("all ok\n");
    return 0;
}
