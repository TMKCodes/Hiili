#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

namespace Tomulo {
    // Records the game's picture to an .mp4 (the menu's RECORD VIDEO). The frames, raw pixels read back from the GPU
    // (Renderer::takeCapturedFrame), go to ffmpeg: a separate program the game starts and feeds through a pipe, which
    // encodes them to H.264 on the graphics card when it can (NVENC, AMF, Quick Sync), else on the processor (x264).
    // The pipe is written from a thread of its own, so a slow encoder never stalls the game: frames it can't keep up
    // with are dropped (and counted) instead.
    class VideoRecorder {
        public:
            static constexpr int FramesPerSecond = 60;
            VideoRecorder() = default;
            // Finishes the file being written (waits for ffmpeg).
            ~VideoRecorder();
            VideoRecorder(const VideoRecorder&) = delete;
            VideoRecorder& operator=(const VideoRecorder&) = delete;
            // ffmpeg next to the game (ffmpeg.exe, or ffmpeg/bin/ffmpeg.exe) or on the PATH; empty when there is none.
            static std::string findFfmpeg();
            // Starts writing path (an .mp4) from frames of width x height pixels, four bytes each: B, G, R, A when bgra,
            // else R, G, B, A, top row first. False (and error says why) when ffmpeg couldn't be started. The first
            // start tries the encoders once (a fraction of a second) and keeps the first that works.
            // audioRate: with sound (pushAudio: 16-bit stereo, that many a second; 0 none). The sound is kept in a WAV file next to
            // the video while recording, and put into the .mp4 (AAC) when it is finished.
            bool start(const std::string& ffmpeg, const std::string& path, uint32_t width, uint32_t height, bool bgra, std::string& error, int audioRate = 0);
            // Sound for the video: frames of two samples (left, right), following on from the last.
            void pushAudio(const int16_t* samples, size_t frames);
            uint64_t audioFrames() const;
            // Started and not stopped yet.
            bool isRecording() const;
            // Video frames that repeated the last picture because the encoder was behind, so far.
            uint64_t droppedSoFar() const { return framesDropped; }
            uint32_t getWidth() const;
            uint32_t getHeight() const;
            // The encoder in use, e.g. "h264_amf" (the graphics card's) or "libx264" (the processor's).
            const std::string& getEncoder() const;
            // A buffer to fill with the next frame: one handed back after an earlier frame was written, so recording
            // doesn't allocate a frame's worth of memory 60 times a second. Empty when there is none yet.
            std::vector<uint8_t> takeSpare();
            // Adds a frame that lasts repeat frames of the video (more than one when the game drew slower than the video's
            // rate, so the video keeps real time).
            void push(std::vector<uint8_t>&& pixels, uint32_t repeat);
            // Ends the recording; the file is finished in the background (see takeFinished).
            void stop();
            // True once after stop, when the file is complete: ok whether ffmpeg wrote it, frames the video's length in
            // frames, dropped how many of them the encoder couldn't keep up with.
            bool takeFinished(bool& ok, std::string& path, uint64_t& frames, uint64_t& dropped);
            // The longest ffmpeg kept a frame waiting, in seconds (after takeFinished): a stall, when it is well over a frame.
            double longestEncoderWait() const { return longestWait; }
            // A program run with a pipe into its standard input: ffmpeg (videorecorder.cpp, one per platform).
            struct Child;
        private:
            struct Frame {
                std::vector<uint8_t> pixels;
                uint32_t repeat = 1;
            };
            // Frames waiting for the encoder; more are dropped (at 1080p each is 8 MB).
            static constexpr size_t MaxQueued = 12;
            static constexpr size_t MaxSpares = 4;
            void writeLoop();
            void join();

            std::string path;
            std::string encoder;
            std::string ffmpegPath;
            // With sound: the picture goes to videoPath first, the sound to audioPath; finished, both into path.
            std::string videoPath;
            std::string audioPath;
            std::FILE* audioFile = nullptr;
            int audioRate = 0;
            uint64_t audioWritten = 0;
            void closeAudio();
            bool mux();
            uint32_t width = 0;
            uint32_t height = 0;
            bool recording = false;
            Child* child = nullptr;

            std::thread writer;
            mutable std::mutex mutex;
            std::condition_variable wake;
            std::deque<Frame> queue;
            std::vector<std::vector<uint8_t>> spares;
            bool stopping = false;
            bool finished = false;
            bool finishedTaken = false;
            bool failed = false;
            uint64_t framesWritten = 0;
            uint64_t framesDropped = 0;
            // The writer thread's own (read once it has finished).
            double longestWait = 0.0;
            bool gpuPriorityRaised = false;
            int gpuPriorityTries = 0;
    };
}
