// Everything kurod can DO lives in this file.
#pragma once
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

using json = nlohmann::json;
namespace fs = std::filesystem;

// Set from the config file.
inline bool ask_before_commands = true;
inline bool quiet = false;

// Ask before doing something. Only "y" means yes.
inline bool confirm(const std::string& what) {
    std::cout << "\nAllow " << what << "? [y/N] ";
    std::string answer;
    std::getline(std::cin, answer);
    return answer == "y";
}

// True if the path stays inside the current folder and has no hidden parts.
inline bool is_safe_to_read(const std::string& path) {
    fs::path rel = fs::weakly_canonical(path).lexically_relative(fs::current_path());
    if (rel.empty()) return false;
    for (const auto& part : rel) {
        std::string name = part.string();
        if (name != "." && name[0] == '.') return false;  // also catches ".."
    }
    return true;
}

inline std::string read_all(const std::string& path) {
    if (!fs::is_regular_file(path)) throw std::runtime_error("not a file: " + path);
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

inline void write_all(const std::string& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary);
    file << text;
    file.close();
    if (!file) throw std::runtime_error("cannot write " + path);
}

inline std::string run_command(const std::string& command) {
    // Pass the command in a variable so we don't have to escape quotes.
    // It gets no keyboard input and is stopped after 60 seconds.
    setenv("KUROD_CMD", command.c_str(), 1);
    FILE* pipe = popen("timeout 60 sh -c \"$KUROD_CMD\" </dev/null 2>&1", "r");
    if (!pipe) return "error: could not start command";

    std::string output;
    char buffer[4096];
    size_t n;
    while ((n = fread(buffer, 1, sizeof(buffer), pipe)) > 0) {
        if (output.size() < 20000) output.append(buffer, n);
    }
    int status = pclose(pipe);
    return output + (status == 0 ? "\n[ok]" : "\n[command failed]");
}

// Run the tool the model asked for and return the result as text.
inline std::string run_tool(const std::string& name, const json& args) {
    // dump() shows hidden characters, so you see exactly what you approve.
    const std::string shown = name + " " + args.dump(-1, ' ', false, json::error_handler_t::replace);
    if (!quiet) std::cout << "\n> " << name;

    if (name == "read_file" || name == "list_dir") {
        std::string path = args.at("path");
        if (!quiet) std::cout << " " << json(path).dump() << "\n";
        if (!is_safe_to_read(path) && !confirm(shown)) return "user said no";
        if (name == "read_file") return read_all(path);

        std::string list;
        for (const auto& entry : fs::directory_iterator(path)) {
            list += entry.path().filename().string() + (entry.is_directory() ? "/\n" : "\n");
        }
        return list.empty() ? "(empty)" : list;
    }

    // Everything below changes things, so it always asks.
    if ((ask_before_commands || name != "run_command") && !confirm(shown)) return "user said no";

    if (name == "run_command") return run_command(args.at("command"));

    if (name == "write_file") {
        write_all(args.at("path"), args.at("content"));
        return "file written";
    }

    if (name == "edit_file") {
        std::string path = args.at("path");
        std::string old_text = args.at("old_text");
        std::string new_text = args.at("new_text");
        std::string text = read_all(path);
        size_t at = text.find(old_text);
        if (old_text.empty() || at == std::string::npos) return "error: old_text not found";
        if (text.find(old_text, at + 1) != std::string::npos) return "error: old_text appears twice";
        text.replace(at, old_text.size(), new_text);
        write_all(path, text);
        return "file edited";
    }

    return "error: unknown tool";
}

// Describe one tool to the model. Every argument is a required string.
inline json tool(const std::string& name, const std::string& description,
                 std::initializer_list<const char*> arguments) {
    json params = {{"type", "object"}, {"properties", json::object()}, {"required", json::array()}};
    for (const char* a : arguments) {
        params["properties"][a] = {{"type", "string"}};
        params["required"].push_back(a);
    }
    return {{"type", "function"},
            {"function", {{"name", name}, {"description", description}, {"parameters", params}}}};
}

inline json all_tools() {
    return json::array({
        tool("list_dir", "List the files in a folder.", {"path"}),
        tool("read_file", "Read a text file.", {"path"}),
        tool("write_file", "Create or overwrite a file.", {"path", "content"}),
        tool("edit_file", "Replace text that appears exactly once in a file.", {"path", "old_text", "new_text"}),
        tool("run_command", "Run a shell command. Use it to search (grep, find) and do anything else.", {"command"}),
    });
}
