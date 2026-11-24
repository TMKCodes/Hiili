#include "videorecorder.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace Tomulo {
    // A program run with its standard input from a pipe we write (or from nowhere), and its output to the game's console.
    struct VideoRecorder::Child {
#ifdef _WIN32
        HANDLE process = nullptr;
        HANDLE input = nullptr;

        // Windows takes one command line and the program splits it again: quote what has spaces or quotes in it.
        static std::string quote(const std::string& argument) {
            if (!argument.empty() && argument.find_first_of(" \t\"") == std::string::npos) {
                return argument;
            }
            std::string quoted = "\"";
            size_t backslashes = 0;
            for (char c : argument) {
                if (c == '\\') {
                    backslashes++;
                    continue;
                }
                quoted.append(c == '"' ? backslashes * 2 + 1 : backslashes, '\\');
                backslashes = 0;
                quoted += c;
            }
            quoted.append(backslashes * 2, '\\');
            return quoted + "\"";
        }
        bool start(const std::vector<std::string>& arguments, bool withInput) {
            std::string commandLine;
            for (const std::string& argument : arguments) {
                commandLine += (commandLine.empty() ? "" : " ") + quote(argument);
            }
            SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
            HANDLE readEnd = nullptr;
            if (withInput) {
                if (!CreatePipe(&readEnd, &input, &inherit, 1 << 20)) {
                    return false;
                }
                // Only ffmpeg's end goes to ffmpeg: with ours too, it would never see the end of the input.
                SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0);
            }
            STARTUPINFOA startup{};
            startup.cb = sizeof(startup);
            startup.dwFlags = STARTF_USESTDHANDLES;
            startup.hStdInput = readEnd;
            startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
            startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
            PROCESS_INFORMATION info{};
            std::vector<char> line(commandLine.begin(), commandLine.end());
            line.push_back('\0');
            // No window of its own: its messages go to the game's console, if there is one. The encoder (the one fed through a
            // pipe) runs ahead of ordinary programs: the game, the one in front, would otherwise have the processor before it.
            const DWORD flags = CREATE_NO_WINDOW | (withInput ? ABOVE_NORMAL_PRIORITY_CLASS : 0);
            const BOOL started = CreateProcessA(nullptr, line.data(), nullptr, nullptr, TRUE, flags, nullptr, nullptr, &startup, &info);
            if (readEnd != nullptr) {
                CloseHandle(readEnd);
            }
            if (!started) {
                closeInput();
                return false;
            }
            CloseHandle(info.hThread);
            process = info.hProcess;
            return true;
        }
        bool write(const uint8_t* data, size_t size) {
            while (size > 0) {
                DWORD written = 0;
                if (input == nullptr || !WriteFile(input, data, static_cast<DWORD>(std::min<size_t>(size, 1u << 30)), &written, nullptr)) {
                    return false;
                }
                data += written;
                size -= written;
            }
            return true;
        }
        // Puts the program ahead of the game on the graphics card. A game drawing as fast as it can keeps the card fully busy,
        // and the encoder's own work there (taking each picture in for the card's encoder) then waited behind it for seconds
        // at a time: the video froze while the game ran on (out at sea, the water filling the screen, nearly all of it).
        // Only once the program has opened the card (false until then: asked again later).
        bool raiseGpuPriority() {
            using SetPriority = LONG(APIENTRY*)(HANDLE, int);
            static const SetPriority set = [] {
                HMODULE gdi = GetModuleHandleA("gdi32.dll");
                if (gdi == nullptr) {
                    gdi = LoadLibraryA("gdi32.dll");
                }
                return gdi != nullptr ? reinterpret_cast<SetPriority>(reinterpret_cast<void*>(GetProcAddress(gdi, "D3DKMTSetProcessSchedulingPriorityClass"))) : nullptr;
            }();
            // (D3DKMT_SCHEDULINGPRIORITYCLASS_HIGH; realtime would need an administrator.)
            constexpr int High = 4;
            return set == nullptr || process == nullptr || set(process, High) == 0;
        }
        void closeInput() {
            if (input != nullptr) {
                CloseHandle(input);
                input = nullptr;
            }
        }
        // Closes the input (the end of the video) and waits for the program to finish; its exit code, -1 if it didn't run.
        int wait() {
            closeInput();
            if (process == nullptr) {
                return -1;
            }
            WaitForSingleObject(process, INFINITE);
            DWORD code = 1;
            GetExitCodeProcess(process, &code);
            CloseHandle(process);
            process = nullptr;
            return static_cast<int>(code);
        }
#else
        pid_t pid = -1;
        int input = -1;

        bool start(const std::vector<std::string>& arguments, bool withInput) {
            // A write to an ffmpeg that has quit fails (and the recording reports it) instead of killing the game.
            std::signal(SIGPIPE, SIG_IGN);
            int pipeEnds[2] = {-1, -1};
            if (withInput && pipe(pipeEnds) != 0) {
                return false;
            }
            std::vector<char*> argv;
            for (const std::string& argument : arguments) {
                argv.push_back(const_cast<char*>(argument.c_str()));
            }
            argv.push_back(nullptr);
            pid = fork();
            if (pid == 0) {
                const int from = withInput ? pipeEnds[0] : open("/dev/null", O_RDONLY);
                dup2(from, STDIN_FILENO);
                if (withInput) {
                    close(pipeEnds[0]);
                    close(pipeEnds[1]);
                }
                execvp(argv[0], argv.data());
                _exit(127);
            }
            if (withInput) {
                close(pipeEnds[0]);
                input = pipeEnds[1];
                if (pid < 0) {
                    closeInput();
                }
            }
            return pid > 0;
        }
        bool write(const uint8_t* data, size_t size) {
            while (size > 0) {
                const ssize_t written = input < 0 ? -1 : ::write(input, data, size);
                if (written < 0) {
                    if (errno == EINTR) {
                        continue;
                    }
                    return false;
                }
                data += written;
                size -= static_cast<size_t>(written);
            }
            return true;
        }
        // (Windows only: see there.)
        bool raiseGpuPriority() {
            return true;
        }
        void closeInput() {
            if (input >= 0) {
                close(input);
                input = -1;
            }
        }
        int wait() {
            closeInput();
            if (pid <= 0) {
                return -1;
            }
            int status = 0;
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
            }
            pid = -1;
            return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }
#endif
    };

    namespace {
#ifdef _WIN32
        const char* FfmpegName = "ffmpeg.exe";
        const char PathSeparator = ';';
#else
        const char* FfmpegName = "ffmpeg";
        const char PathSeparator = ':';
#endif

        std::filesystem::path executableDirectory() {
#ifdef _WIN32
            char buffer[MAX_PATH] = {};
            const DWORD length = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
            return length > 0 && length < MAX_PATH ? std::filesystem::path(buffer).parent_path() : std::filesystem::path();
#else
            std::error_code error;
            const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", error);
            return error ? std::filesystem::path() : self.parent_path();
#endif
        }

        // The folders of a PATH-style list.
        std::vector<std::string> splitPath(const std::string& list) {
            std::vector<std::string> folders;
            size_t begin = 0;
            while (begin <= list.size()) {
                size_t end = list.find(PathSeparator, begin);
                if (end == std::string::npos) {
                    end = list.size();
                }
                if (end > begin) {
                    folders.push_back(list.substr(begin, end - begin));
                }
                begin = end + 1;
            }
            return folders;
        }

#ifdef _WIN32
        // The user's PATH as saved now: a game started before ffmpeg was installed (e.g. from an older console) still
        // finds it there, though its own PATH is the one it inherited.
        std::string savedUserPath() {
            char buffer[32768] = {};
            DWORD size = sizeof(buffer);
            if (RegGetValueA(HKEY_CURRENT_USER, "Environment", "Path", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, buffer, &size) != ERROR_SUCCESS) {
                return std::string();
            }
            char expanded[32768] = {};
            const DWORD length = ExpandEnvironmentStringsA(buffer, expanded, sizeof(expanded));
            return length > 0 && length <= sizeof(expanded) ? std::string(expanded) : std::string(buffer);
        }
#endif

        struct EncoderChoice {
            std::string name;
            std::vector<std::string> options;
            // The pixel format it takes.
            std::string format;
        };

        // The encoders in the order they're tried: the graphics card's first (they cost the game next to nothing), then x264
        // on the processor, which every ffmpeg build has. bitsPerSecond is for the hardware ones, which are given a bit rate
        // (high: this is footage to edit, e.g. into a trailer); x264 keeps a constant quality instead.
        std::vector<EncoderChoice> encoderChoices(uint64_t bitsPerSecond) {
            const std::string rate = std::to_string(bitsPerSecond);
            const std::string peak = std::to_string(bitsPerSecond * 3 / 2);
            const std::string buffer = std::to_string(bitsPerSecond * 2);
            return {
                {"h264_nvenc", {"-c:v", "h264_nvenc", "-preset", "p5", "-b:v", rate, "-maxrate", peak, "-bufsize", buffer}, "nv12"},
                {"h264_amf", {"-c:v", "h264_amf", "-quality", "quality", "-b:v", rate, "-maxrate", peak, "-bufsize", buffer}, "nv12"},
                {"h264_qsv", {"-c:v", "h264_qsv", "-preset", "medium", "-b:v", rate, "-maxrate", peak, "-bufsize", buffer}, "nv12"},
                {"libx264", {"-c:v", "libx264", "-preset", "veryfast", "-crf", "18"}, "yuv420p"},
            };
        }

        // Does ffmpeg have this encoder, and does it work here (the graphics card's needs the right card and driver)?
        // A few frames of black, encoded and thrown away.
        bool encoderWorks(const std::string& ffmpeg, const EncoderChoice& choice) {
            std::vector<std::string> arguments = {ffmpeg, "-hide_banner", "-loglevel", "quiet", "-nostdin", "-f", "lavfi", "-i", "color=c=black:s=640x360:r=60",
                "-frames:v", "5", "-vf", "format=" + choice.format};
            arguments.insert(arguments.end(), choice.options.begin(), choice.options.end());
            arguments.insert(arguments.end(), {"-f", "null", "-"});
            VideoRecorder::Child probe;
            return probe.start(arguments, false) && probe.wait() == 0;
        }
    }

    VideoRecorder::~VideoRecorder() {
        stop();
        join();
    }

    std::string VideoRecorder::findFfmpeg() {
        std::vector<std::filesystem::path> candidates;
        const std::filesystem::path home = executableDirectory();
        if (!home.empty()) {
            candidates.push_back(home / FfmpegName);
            candidates.push_back(home / "ffmpeg" / "bin" / FfmpegName);
            candidates.push_back(home / "ffmpeg" / FfmpegName);
        }
        std::string paths;
        if (const char* path = std::getenv("PATH")) {
            paths = path;
        }
#ifdef _WIN32
        paths += PathSeparator + savedUserPath();
#endif
        for (const std::string& folder : splitPath(paths)) {
            candidates.push_back(std::filesystem::path(folder) / FfmpegName);
        }
        for (const std::filesystem::path& candidate : candidates) {
            std::error_code error;
            if (std::filesystem::is_regular_file(candidate, error)) {
                return candidate.string();
            }
        }
        return std::string();
    }

    bool VideoRecorder::start(const std::string& ffmpeg, const std::string& path, uint32_t width, uint32_t height, bool bgra, std::string& error, int audioRate) {
        stop();
        join();
        // H.264 in 4:2:0 needs even sizes: an odd last row or column is cropped off.
        if (width < 2 || height < 2) {
            error = "the picture is too small";
            return false;
        }
        const uint64_t bitsPerSecond = static_cast<uint64_t>(width) * height * FramesPerSecond / 4;
        // Which encoder works is found out once per ffmpeg (trying them takes a moment).
        static std::map<std::string, std::string> workingEncoder;
        const std::vector<EncoderChoice> choices = encoderChoices(bitsPerSecond);
        auto found = workingEncoder.find(ffmpeg);
        if (found == workingEncoder.end()) {
            std::string name;
            for (const EncoderChoice& choice : choices) {
                if (encoderWorks(ffmpeg, choice)) {
                    name = choice.name;
                    break;
                }
            }
            found = workingEncoder.emplace(ffmpeg, name).first;
        }
        const EncoderChoice* choice = nullptr;
        for (const EncoderChoice& candidate : choices) {
            if (candidate.name == found->second) {
                choice = &candidate;
            }
        }
        if (choice == nullptr) {
            error = "ffmpeg has no H.264 encoder that works here";
            return false;
        }

        const std::string size = std::to_string(width) + "x" + std::to_string(height);
        // The game's picture is sRGB; the video is marked (and converted) as BT.709, what players expect of HD video.
        std::vector<std::string> arguments = {ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
            "-f", "rawvideo", "-pix_fmt", bgra ? "bgra" : "rgba", "-video_size", size, "-framerate", std::to_string(FramesPerSecond), "-i", "-",
            "-vf", "crop=trunc(iw/2)*2:trunc(ih/2)*2,scale=out_color_matrix=bt709:out_range=tv,format=" + choice->format};
        arguments.insert(arguments.end(), choice->options.begin(), choice->options.end());
        arguments.insert(arguments.end(), {"-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv",
            "-movflags", "+faststart", audioRate > 0 ? path + ".video.mp4" : path});
        if (audioRate > 0) {
            audioFile = std::fopen((path + ".audio.wav").c_str(), "wb");
            if (audioFile != nullptr) {
                // The header's sizes are put in when it is closed (closeAudio).
                const uint8_t header[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                    static_cast<uint8_t>(audioRate), static_cast<uint8_t>(audioRate >> 8), static_cast<uint8_t>(audioRate >> 16), static_cast<uint8_t>(audioRate >> 24),
                    static_cast<uint8_t>(audioRate * 4), static_cast<uint8_t>((audioRate * 4) >> 8), static_cast<uint8_t>((audioRate * 4) >> 16), static_cast<uint8_t>((audioRate * 4) >> 24),
                    4, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0};
                std::fwrite(header, 1, sizeof(header), audioFile);
            }
        }
        Child* started = new Child();
        if (!started->start(arguments, true)) {
            delete started;
            error = "could not start " + ffmpeg;
            return false;
        }
        child = started;
        this->path = path;
        ffmpegPath = ffmpeg;
        this->audioRate = audioFile != nullptr ? audioRate : 0;
        videoPath = this->audioRate > 0 ? path + ".video.mp4" : path;
        audioPath = this->audioRate > 0 ? path + ".audio.wav" : std::string();
        audioWritten = 0;
        this->width = width;
        this->height = height;
        encoder = choice->name;
        recording = true;
        stopping = false;
        finished = false;
        finishedTaken = false;
        failed = false;
        framesWritten = 0;
        framesDropped = 0;
        longestWait = 0.0;
        gpuPriorityRaised = false;
        gpuPriorityTries = 0;
        queue.clear();
        writer = std::thread(&VideoRecorder::writeLoop, this);
        return true;
    }

    bool VideoRecorder::isRecording() const {
        return recording;
    }
    uint32_t VideoRecorder::getWidth() const {
        return width;
    }
    uint32_t VideoRecorder::getHeight() const {
        return height;
    }
    const std::string& VideoRecorder::getEncoder() const {
        return encoder;
    }

    std::vector<uint8_t> VideoRecorder::takeSpare() {
        std::lock_guard<std::mutex> lock(mutex);
        if (spares.empty()) {
            return std::vector<uint8_t>();
        }
        std::vector<uint8_t> spare = std::move(spares.back());
        spares.pop_back();
        return spare;
    }

    void VideoRecorder::pushAudio(const int16_t* samples, size_t frames) {
        if (!recording || audioFile == nullptr || frames == 0) {
            return;
        }
        std::fwrite(samples, sizeof(int16_t) * 2, frames, audioFile);
        audioWritten += frames;
    }

    uint64_t VideoRecorder::audioFrames() const {
        return audioWritten;
    }

    void VideoRecorder::closeAudio() {
        if (audioFile == nullptr) {
            return;
        }
        const uint64_t bytes = std::min<uint64_t>(audioWritten * 4, 0xFFFFFFFFull - 36);
        auto put = [&](long at, uint32_t value) {
            const uint8_t le[4] = {static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 24)};
            std::fseek(audioFile, at, SEEK_SET);
            std::fwrite(le, 1, 4, audioFile);
        };
        put(4, static_cast<uint32_t>(36 + bytes));
        put(40, static_cast<uint32_t>(bytes));
        std::fclose(audioFile);
        audioFile = nullptr;
    }

    bool VideoRecorder::mux() {
        // The picture as it is, the sound into AAC: one .mp4. Both start at the recording's start and run on its clock.
        Child muxer;
        if (!muxer.start({ffmpegPath, "-hide_banner", "-loglevel", "error", "-y", "-i", videoPath, "-i", audioPath, "-map", "0:v:0", "-map", "1:a:0",
                             "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", path}, false)) {
            return false;
        }
        return muxer.wait() == 0;
    }

    void VideoRecorder::push(std::vector<uint8_t>&& pixels, uint32_t repeat) {
        if (!recording || repeat == 0) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (queue.size() >= MaxQueued || pixels.size() != static_cast<size_t>(width) * height * 4) {
                // The encoder is behind: the last picture waiting lasts longer instead, so the video keeps its length (and
                // stays with the sound).
                if (!queue.empty()) {
                    queue.back().repeat += repeat;
                }
                framesDropped += repeat;
                if (spares.size() < MaxSpares) {
                    spares.push_back(std::move(pixels));
                }
                return;
            }
            queue.push_back(Frame{std::move(pixels), repeat});
        }
        wake.notify_one();
    }

    void VideoRecorder::stop() {
        if (!recording) {
            return;
        }
        recording = false;
        closeAudio();
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_one();
    }

    bool VideoRecorder::takeFinished(bool& ok, std::string& path, uint64_t& frames, uint64_t& dropped) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (!finished || finishedTaken) {
                return false;
            }
            finishedTaken = true;
            ok = !failed;
            frames = framesWritten;
            dropped = framesDropped;
        }
        path = this->path;
        join();
        return true;
    }

    void VideoRecorder::join() {
        if (writer.joinable()) {
            writer.join();
        }
        delete child;
        child = nullptr;
    }

    void VideoRecorder::writeLoop() {
        while (true) {
            Frame frame;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this] { return !queue.empty() || stopping; });
                if (queue.empty()) {
                    break;
                }
                frame = std::move(queue.front());
                queue.pop_front();
            }
            // After a failed write (ffmpeg quit) the rest are only drained.
            bool wrote = !failed;
            for (uint32_t i = 0; i < frame.repeat && wrote; i++) {
                const auto before = std::chrono::steady_clock::now();
                wrote = child->write(frame.pixels.data(), frame.pixels.size());
                const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
                longestWait = std::max(longestWait, waited);
            }
            // (Asked once ffmpeg has the card open: by its first frames, so a few tries at most.)
            if (!gpuPriorityRaised && gpuPriorityTries < 600) {
                gpuPriorityTries++;
                gpuPriorityRaised = child->raiseGpuPriority();
            }
            std::lock_guard<std::mutex> lock(mutex);
            if (wrote) {
                framesWritten += frame.repeat;
            } else {
                failed = true;
                framesDropped += frame.repeat;
            }
            if (spares.size() < MaxSpares) {
                spares.push_back(std::move(frame.pixels));
            }
        }
        // The end of the input tells ffmpeg to finish the file.
        const int code = child->wait();
        bool muxFailed = false;
        uint64_t written = 0;
        {
            std::lock_guard<std::mutex> lock(mutex);
            written = framesWritten;
        }
        if (written == 0) {
            // No pictures: no video (ffmpeg leaves a file of a few hundred bytes), and no sound left over either.
            std::error_code ignored;
            std::filesystem::remove(videoPath, ignored);
            std::filesystem::remove(path, ignored);
            if (!audioPath.empty()) std::filesystem::remove(audioPath, ignored);
            std::cerr << "Recording: no pictures were recorded; nothing saved" << std::endl;
            std::lock_guard<std::mutex> lock(mutex);
            failed = true;
            finished = true;
            return;
        }
        if (code == 0 && audioRate > 0) {
            std::error_code ignored;
            if (mux()) {
                std::filesystem::remove(videoPath, ignored);
                std::filesystem::remove(audioPath, ignored);
            } else {
                // Without the sound, then: the picture where the video should be, the sound left next to it.
                muxFailed = true;
                std::filesystem::rename(videoPath, path, ignored);
                std::cerr << "Recording: putting the sound in failed; the sound is in " << audioPath << std::endl;
            }
        }
        std::lock_guard<std::mutex> lock(mutex);
        if (code != 0) {
            failed = true;
            std::cerr << "Recording: ffmpeg exited with code " << code << std::endl;
        }
        (void)muxFailed;
        finished = true;
    }
}
