// Listening and speaking. Only used when voice is enabled.
#pragma once
#include <cpr/cpr.h>
#include "desktop.hpp"

#include <csignal>

inline std::string listen(const json& voice) {
    std::string dir = env("XDG_RUNTIME_DIR");
    if (dir.empty()) throw std::runtime_error("XDG_RUNTIME_DIR is not set");
    std::string wav = dir + "/kurod.wav";
    fs::remove(wav);

    pid_t pid = fork();
    if (pid == 0) {
        execlp("pw-record", "pw-record", "--rate", "16000", "--channels", "1", wav.c_str(), nullptr);
        _exit(127);
    }
    if (pid < 0) throw std::runtime_error("cannot start recording");
    if (isatty(0)) {
        std::cout << "Listening... press Enter to stop." << std::flush;
        std::string ignored;
        std::getline(std::cin, ignored);
    } else {
        sleep(voice.value("listen_seconds", 5));  // started from a keybind
    }
    kill(pid, SIGINT);
    waitpid(pid, nullptr, 0);
    if (!fs::exists(wav)) throw std::runtime_error("recording failed (is pw-record installed?)");

    std::string text;
    if (voice.contains("stt_command")) {  // local speech-to-text
        setenv("KUROD_WAV", wav.c_str(), 1);
        std::string command = voice.at("stt_command");
        FILE* p = popen(command.c_str(), "r");
        if (!p) throw std::runtime_error("cannot run stt_command");
        char buf[1024];
        while (std::fgets(buf, sizeof buf, p)) text += buf;
        pclose(p);
    } else {  // any OpenAI-compatible transcription API
        const json& stt = voice.at("stt");
        cpr::Header headers;
        if (stt.contains("key_env")) headers["Authorization"] = "Bearer " + env(stt.at("key_env").get<std::string>().c_str());
        cpr::Response r = cpr::Post(cpr::Url{stt.at("url").get<std::string>() + "/audio/transcriptions"}, headers,
                                    cpr::Multipart{{"file", cpr::File{wav}}, {"model", stt.at("model").get<std::string>()}},
                                    cpr::Timeout{60000});
        if (r.status_code != 200) throw std::runtime_error("speech-to-text failed: " + r.error.message + r.text);
        text = json::parse(r.text).at("text");
    }
    fs::remove(wav);
    return text;
}

inline void speak(const json& voice, const std::string& text) {
    std::string command = voice.value("tts_command", "espeak-ng --stdin");
    if (FILE* p = popen(command.c_str(), "w")) {
        fwrite(text.data(), 1, text.size(), p);
        pclose(p);
    }
}
