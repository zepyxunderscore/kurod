# kurod
Native, compositor-aware AI daemon and layer-shell overlay for Wayland. Local-first &amp; BYOK.

## development
**Step 1: one prompt in, one reply out. Works with any OpenAI-compatible API.**

Build with CMake (requires libcurl, libespeak, libpulse-simple and libsndfile; whisper.cpp and nlohmann-json are fetched/vendored):

    cmake -S . -B build
    cmake --build build

Voice uses libespeak for speech and whisper.cpp for transcription (no `espeak-ng` or `whisper-cli` binary needed).
Download the local whisper model once (or set `voice.model` / `KUROD_WHISPER_MODEL`):

    curl -L https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en.bin -o ~/models/ggml-base.en.bin

#### Local (Ollama, default)

    ollama pull llama3.2
    ./build/kurod "what is a layer-shell surface?"

#### Bring your own key

    export KUROD_BASE_URL=https://api.openai.com/v1
    export KUROD_API_KEY=your-key
    export KUROD_MODEL=your-model
    ./build/kurod "hello"
