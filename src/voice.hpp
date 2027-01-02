// Listening and speaking. Uses C/C++ libraries directly: no whisper-cli or espeak-ng binary.
#pragma once
#include <cpr/cpr.h>
#include "desktop.hpp"

#include <espeak/speak_lib.h>
#include <pulse/error.h>
#include <pulse/simple.h>
#include <sndfile.h>
#include <whisper.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <csignal>
#include <memory>
#include <thread>
#include <vector>

namespace {

// --- Capture: PipeWire/PulseAudio through libpulse-simple, 16 kHz mono 16-bit PCM ---
inline std::vector<int16_t> record_pcm(int seconds, bool interactive) {
    pa_sample_spec spec{PA_SAMPLE_S16LE, 16000, 1};
    int err = 0;
    std::unique_ptr<pa_simple, decltype(&pa_simple_free)> rec(
        pa_simple_new(nullptr, "kurod", PA_STREAM_RECORD, nullptr, "kurod mic", &spec, nullptr, nullptr, &err),
        pa_simple_free);
    if (!rec) throw std::runtime_error("cannot record audio: " + std::string(pa_strerror(err)));

    std::atomic<bool> stop{false};
    std::vector<int16_t> pcm;
    std::thread reader([&] {
        int16_t buf[1600];  // 100 ms
        while (!stop.load()) {
            if (pa_simple_read(rec.get(), buf, sizeof buf, &err) < 0) break;
            pcm.insert(pcm.end(), buf, buf + 1600);
        }
    });
    if (interactive && isatty(0)) {
        std::cout << "Listening... press Enter to stop." << std::flush;
        std::string ignored;
        std::getline(std::cin, ignored);
    } else {
        std::this_thread::sleep_for(std::chrono::seconds(std::max(1, seconds)));
    }
    stop.store(true);
    reader.join();
    if (pcm.empty()) throw std::runtime_error("recording failed: " + std::string(pa_strerror(err)));
    return pcm;
}

inline void write_wav(const std::string& path, const std::vector<int16_t>& pcm) {
    SF_INFO info{};
    info.samplerate = 16000;
    info.channels = 1;
    info.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16;
    SNDFILE* file = sf_open(path.c_str(), SFM_WRITE, &info);
    if (!file) throw std::runtime_error("cannot write " + path + ": " + sf_strerror(nullptr));
    sf_write_short(file, pcm.data(), static_cast<sf_count_t>(pcm.size()));
    sf_close(file);
}

inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

using WhisperCtx = std::unique_ptr<whisper_context, decltype(&whisper_free)>;

inline WhisperCtx load_whisper(const std::string& model) {
    if (!fs::exists(model))
        throw std::runtime_error("whisper model not found: " + model +
                                 " (set voice.model or KUROD_WHISPER_MODEL)");
    whisper_context_params cparams = whisper_context_default_params();
    cparams.use_gpu = false;
    WhisperCtx ctx(whisper_init_from_file_with_params(model.c_str(), cparams), whisper_free);
    if (!ctx) throw std::runtime_error("cannot load whisper model: " + model);
    return ctx;
}

// --- Speech-to-text: whisper.cpp in-process (or optional external command/API) ---
inline std::string transcribe(const json& voice, const std::vector<int16_t>& pcm) {
    const std::string wav = env("XDG_RUNTIME_DIR").empty()
                                ? env("HOME") + "/kurod.wav"
                                : env("XDG_RUNTIME_DIR") + "/kurod.wav";

    // Optional overrides, if configured in config.json.
    if (voice.contains("stt_command")) {
        write_wav(wav, pcm);
        setenv("KUROD_WAV", wav.c_str(), 1);
        FILE* p = popen(voice.at("stt_command").get<std::string>().c_str(), "r");
        if (!p) throw std::runtime_error("cannot run stt_command");
        std::string text;
        char buf[1024];
        while (std::fgets(buf, sizeof buf, p)) text += buf;
        pclose(p);
        fs::remove(wav);
        return trim(text);
    }
    if (voice.contains("stt") && voice.at("stt").contains("url")) {
        write_wav(wav, pcm);
        const json& stt = voice.at("stt");
        cpr::Header headers;
        if (stt.contains("key_env"))
            headers["Authorization"] = "Bearer " + env(stt.at("key_env").get<std::string>().c_str());
        cpr::Response r = cpr::Post(
            cpr::Url{stt.at("url").get<std::string>() + "/audio/transcriptions"}, headers,
            cpr::Multipart{{"file", cpr::File{wav}}, {"model", stt.at("model").get<std::string>()}},
            cpr::Timeout{60000});
        fs::remove(wav);
        if (r.status_code != 200)
            throw std::runtime_error("speech-to-text failed: " + r.error.message + r.text);
        return trim(json::parse(r.text).at("text").get<std::string>());
    }

    // Default: local whisper.cpp. Load the model once and reuse it.
    std::string model = env("KUROD_WHISPER_MODEL");
    if (model.empty()) model = voice.value("model", env("HOME") + "/models/ggml-base.en.bin");
    static std::string loaded_model;
    static WhisperCtx ctx(nullptr, whisper_free);
    if (!ctx || loaded_model != model) {
        ctx = load_whisper(model);
        loaded_model = model;
    }

    // Skip near-silence: whisper otherwise tends to hallucinate on empty audio.
    double power = 0;
    for (int16_t s : pcm) power += static_cast<double>(s) * s;
    if (pcm.size() < 100 || std::sqrt(power / pcm.size()) < 200) return "";

    std::vector<float> samples;
    samples.reserve(pcm.size());
    for (int16_t s : pcm) samples.push_back(s / 32768.0f);

    whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    params.print_realtime = false;
    params.print_progress = false;
    params.print_special = false;
    params.no_timestamps = true;
    params.n_threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) / 2);
    std::string language = voice.value("language", "en");
    params.language = (language.empty() || language == "auto") ? nullptr : language.c_str();
    if (whisper_full(ctx.get(), params, samples.data(), static_cast<int>(samples.size())) != 0)
        throw std::runtime_error("whisper transcription failed");

    std::string text;
    for (int i = 0; i < whisper_full_n_segments(ctx.get()); ++i) {
        const char* seg = whisper_full_get_segment_text(ctx.get(), i);
        if (seg) text += seg;
    }
    return trim(text);
}

inline std::string listen(const json& voice) {
    return transcribe(voice, record_pcm(voice.value("listen_seconds", 5), isatty(0)));
}

// --- Text-to-speech: libespeak synthesized PCM played through libpulse-simple ---
inline pa_simple* g_sink = nullptr;

inline int espeak_playback(short* wav, int numsamples, espeak_EVENT*) {
    if (!g_sink || numsamples <= 0 || !wav) return 0;
    int err = 0;
    if (pa_simple_write(g_sink, wav, static_cast<size_t>(numsamples) * sizeof(short), &err) < 0) return 1;
    return 0;
}

inline int init_espeak() {
    static int rate = espeak_Initialize(AUDIO_OUTPUT_SYNCHRONOUS, 0, nullptr, 0);
    if (rate < 0) throw std::runtime_error("cannot initialize espeak");
    espeak_SetSynthCallback(espeak_playback);
    return rate;
}

inline void speak(const json& voice, const std::string& text) {
    if (text.empty()) return;
    if (voice.contains("tts_command")) {
        if (FILE* p = popen(voice.at("tts_command").get<std::string>().c_str(), "w")) {
            fwrite(text.data(), 1, text.size(), p);
            pclose(p);
        }
        return;
    }

    int rate = init_espeak();
    std::string name = voice.value("voice", "default");
    if (espeak_SetVoiceByName(name.c_str()) != EE_OK) espeak_SetVoiceByName("default");

    pa_sample_spec spec{PA_SAMPLE_S16LE, static_cast<uint32_t>(rate), 1};
    int err = 0;
    std::unique_ptr<pa_simple, decltype(&pa_simple_free)> sink(
        pa_simple_new(nullptr, "kurod", PA_STREAM_PLAYBACK, nullptr, "kurod voice", &spec, nullptr, nullptr, &err),
        pa_simple_free);
    if (!sink) throw std::runtime_error("cannot open audio output: " + std::string(pa_strerror(err)));

    g_sink = sink.get();
    espeak_ERROR res = espeak_Synth(text.c_str(), text.size() + 1, 0, POS_CHARACTER, 0,
                                    espeakCHARS_AUTO, nullptr, nullptr);
    if (res == EE_OK) pa_simple_drain(sink.get(), &err);
    g_sink = nullptr;
    if (res != EE_OK) throw std::runtime_error("espeak synthesis failed");
}

}  // namespace
