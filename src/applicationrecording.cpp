#include "application.hpp"
#include "Audio/audio.hpp"

#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <thread>

namespace Tomulo {
    namespace {
        const char* RecordingsFolder = "recordings";

        // recordings/Hiili-2026-10-10_18-30-05.mp4: sorts by when it was made, and never overwrites an earlier one.
        std::string newRecordingPath() {
            const std::time_t now = std::time(nullptr);
            char stamp[32] = {};
            std::strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
            std::string path = std::string(RecordingsFolder) + "/Hiili-" + stamp;
            std::error_code error;
            for (int n = 2; std::filesystem::exists(path + ".mp4", error); n++) {
                path = std::string(RecordingsFolder) + "/Hiili-" + stamp + "-" + std::to_string(n);
            }
            return path + ".mp4";
        }
    }

    std::string Application::recordingClock() const {
        const long seconds = static_cast<long>(recordSeconds);
        std::ostringstream text;
        text << seconds / 60 << ":" << (seconds % 60 < 10 ? "0" : "") << seconds % 60;
        return text.str();
    }

    void Application::startRecording() {
        if (videoRecorder.isRecording()) {
            return;
        }
        const std::string ffmpeg = Tomulo::VideoRecorder::findFfmpeg();
        if (ffmpeg.empty()) {
            showMessage("Recording needs ffmpeg", 6.0);
            std::cout << "Recording needs ffmpeg: install it (Windows: winget install Gyan.FFmpeg) or put ffmpeg.exe next to the game." << std::endl;
            return;
        }
        uint32_t width = 0, height = 0;
        bool bgra = false;
        if (!renderer->getCaptureFormat(width, height, bgra) || !renderer->setCapturing(true)) {
            showMessage("This display can't be recorded", 6.0);
            return;
        }
        std::error_code folderError;
        std::filesystem::create_directories(RecordingsFolder, folderError);
        const std::string path = newRecordingPath();
        std::string error;
        // The game's own sound (the mixer's output: music and effects, nothing else on the computer) goes in too.
        if (!videoRecorder.start(ffmpeg, path, width, height, bgra, error, Tomulo::Audio::sampleRate())) {
            renderer->setCapturing(false);
            showMessage("Recording failed: " + error, 6.0);
            std::cout << "Recording failed: " << error << std::endl;
            return;
        }
        std::cout << "Recording " << width << "x" << height << " at " << Tomulo::VideoRecorder::FramesPerSecond << " fps with " << videoRecorder.getEncoder()
                  << " to " << path << std::endl;
        recordSeconds = 0.0;
        recordFramesAsked = 0;
        recordAudio.clear();
        Tomulo::Audio::setCapture(true);
        recordPaused = false;
        // Back to the game: the recording starts once the menu is gone from the picture.
        menuOpen = false;
        recordHoldFrames = 2;
        updateTitle();
    }

    void Application::stopRecording(const std::string& reason) {
        if (!videoRecorder.isRecording()) {
            return;
        }
        // The pictures still on their way from the GPU belong to the video too.
        renderer->setCapturing(false);
        collectRecordedFrames();
        writeRecordedAudio(true);
        Tomulo::Audio::setCapture(false);
        recordAudio.clear();
        videoRecorder.stop();
        recordPixels.clear();
        recordPixels.shrink_to_fit();
        std::cout << "Recording stopped" << (reason.empty() ? "" : ": " + reason) << " after " << recordingClock() << std::endl;
        showMessage(reason.empty() ? "Recording stopped, saving the video" : "Recording stopped: " + reason, 4.0);
    }

    void Application::updateRecording(double frameSeconds) {
        // A stopped recording's file is finished (ffmpeg has written the end of it) a moment after it stopped.
        bool ok = false;
        std::string path;
        uint64_t frames = 0, dropped = 0;
        if (videoRecorder.takeFinished(ok, path, frames, dropped)) {
            if (ok) {
                std::cout << "Video saved: " << std::filesystem::absolute(path).string() << " (" << frames << " frames";
                if (dropped > 0) {
                    std::cout << ", " << dropped << " repeated: the encoder couldn't keep up, held up for up to "
                              << static_cast<int>(videoRecorder.longestEncoderWait() * 1000.0 + 0.5) << " ms at once";
                }
                std::cout << ")" << std::endl;
                showMessage("Video saved: " + path, 6.0);
            } else if (frames == 0) {
                std::cout << "Recording: no pictures were recorded, so no video was saved" << std::endl;
                showMessage("No video saved: the recording had no pictures", 6.0);
            } else {
                showMessage("Saving the video failed", 6.0);
            }
        }
        if (!videoRecorder.isRecording()) {
            return;
        }
        // The menu is never in the video: it pauses the recording.
        bool paused = menuOpen;
        if (paused) {
            recordHoldFrames = 2;
        } else if (recordHoldFrames > 0) {
            // The frame a menu closes on still shows it (it is hidden the frame after).
            recordHoldFrames--;
            paused = true;
        }
        renderer->setCaptureOverlays(hudInVideo);
        const long shownSeconds = static_cast<long>(recordSeconds);
        if (!paused) {
            // The video runs at a steady rate whatever the game's: this frame lasts until the next one, so it fills the video's
            // frames up to now (none when the game draws faster than the video, several when slower).
            recordSeconds += frameSeconds;
            const uint64_t due = static_cast<uint64_t>(std::floor(recordSeconds * Tomulo::VideoRecorder::FramesPerSecond)) + 1;
            if (due > recordFramesAsked) {
                renderer->requestCapture(static_cast<uint32_t>(due - recordFramesAsked));
                recordFramesAsked = due;
            }
        }
        if (paused) {
            // Paused, the sound of the pause is not in the video either.
            std::vector<int16_t> dropped;
            Tomulo::Audio::takeCaptured(dropped);
        } else {
            writeRecordedAudio(false);
        }
        if (paused != recordPaused || static_cast<long>(recordSeconds) != shownSeconds) {
            recordPaused = paused;
            updateTitle();
        }
    }

    void Application::writeRecordedAudio(bool last) {
        // The sound follows the picture's clock (recordSeconds, which the video's frames are counted by): what the mixer made
        // is written as it comes, and only when it has drifted off by more than the mixer's buffers (it runs on the sound
        // card's clock, or there is no sound device and it makes nothing) is some left out, or silence put in.
        Tomulo::Audio::takeCaptured(recordAudio);
        const int rate = Tomulo::Audio::sampleRate();
        const int64_t due = static_cast<int64_t>(std::llround(recordSeconds * rate));
        const int64_t written = static_cast<int64_t>(videoRecorder.audioFrames());
        int64_t waiting = static_cast<int64_t>(recordAudio.size() / 2);
        const int64_t slack = rate / 8;
        if (written + waiting > due + slack || (last && written + waiting > due)) {
            const int64_t extra = written + waiting - due;
            recordAudio.erase(recordAudio.begin(), recordAudio.begin() + static_cast<size_t>(std::min(extra, waiting) * 2));
            waiting = static_cast<int64_t>(recordAudio.size() / 2);
        }
        if (written + waiting < due - slack || (last && written + waiting < due)) {
            const std::vector<int16_t> silence(static_cast<size_t>(due - written - waiting) * 2, 0);
            recordAudio.insert(recordAudio.begin(), silence.begin(), silence.end());
        }
        videoRecorder.pushAudio(recordAudio.data(), recordAudio.size() / 2);
        recordAudio.clear();
    }

    void Application::collectRecordedFrames() {
        uint32_t width = 0, height = 0, repeat = 0;
        bool bgra = false;
        bool resized = false;
        while (renderer->takeCapturedFrame(recordPixels, width, height, repeat, bgra)) {
            if (!videoRecorder.isRecording()) {
                continue;
            }
            // One video has one size: a new window size or render scale ends it.
            if (width != videoRecorder.getWidth() || height != videoRecorder.getHeight()) {
                resized = true;
                continue;
            }
            videoRecorder.push(std::move(recordPixels), repeat);
            recordPixels = videoRecorder.takeSpare();
        }
        if (resized && renderer->isCapturing()) {
            stopRecording("the picture size changed");
        }
    }

    void Application::finishRecording() {
        stopRecording();
        // Quitting: wait for ffmpeg to write the end of the file, so it can be played.
        bool ok = false;
        std::string path;
        uint64_t frames = 0, dropped = 0;
        // (Up to two minutes: putting the sound into a long video takes a while.)
        for (int i = 0; i < 12000 && !videoRecorder.takeFinished(ok, path, frames, dropped); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (!path.empty()) {
            std::cout << (ok ? "Video saved: " : "Saving the video failed: ") << std::filesystem::absolute(path).string() << std::endl;
        }
    }
}
