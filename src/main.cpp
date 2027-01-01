#include <cpr/cpr.h>           // sends HTTP requests
#include <nlohmann/json.hpp>   // reads and writes JSON
#include <cstdlib>
#include <iostream>
#include <string>

using json = nlohmann::json;

int main() {
    // Settings. These two are for a local Ollama.
    std::string url = "http://localhost:11434/v1/chat/completions";
    std::string model = "llama3.2";

    // Read the question.
    std::string prompt;
    std::cout << "You: ";
    std::getline(std::cin, prompt);

    // Build the JSON to send.
    json request;
    request["model"] = model;
    request["messages"][0]["role"] = "user";
    request["messages"][0]["content"] = prompt;

    // Headers. The API key is only needed for online providers.
    cpr::Header headers;
    headers["Content-Type"] = "application/json";

    const char* key = std::getenv("KUROD_API_KEY");
    if (key != nullptr) {
        headers["Authorization"] = "Bearer " + std::string(key);
    }

    cpr::Response response = cpr::Post(cpr::Url{url}, headers, cpr::Body{request.dump()});

    // 200 means Majestic,  Anything else is bomboclat.
    if (response.status_code != 200) {
        std::cout << "Error " << response.status_code << ": "
                  << response.error.message << response.text << "\n";
        return 1;
    }

    // Pull the reply text out of the JSON.
    json reply = json::parse(response.text);
    std::string answer = reply["choices"][0]["message"]["content"];
    std::cout << "AI: " << answer << "\n";
}
