# kurod
Native, compositor-aware AI daemon and layer-shell overlay for Wayland. Local-first &amp; BYOK.

## development
**Step 1: one prompt in, one reply out. Works with any OpenAI-compatible API.**

Build with CMake (requires libcurl and nlohmann-json):

    cmake -S . -B build
    cmake --build build

#### Local (Ollama, default)

    ollama pull llama3.2
    ./build/kurod "what is a layer-shell surface?"

#### Bring your own key

    export KUROD_BASE_URL=https://api.openai.com/v1
    export KUROD_API_KEY=your-key
    export KUROD_MODEL=your-model
    ./build/kurod "hello"
