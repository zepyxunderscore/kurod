// Fast, fixed actions for the desktop. No shell is used, so nothing can be injected.
#pragma once
#include "tools.hpp"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <cctype>
#include <vector>

using Args = std::vector<std::string>;

// Start a program. If out is given, capture what it prints.
inline bool run(const Args& args, std::string* out = nullptr, bool wait = true) {
    int fd[2];
    if (pipe(fd) != 0) return false;
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        int null = open("/dev/null", O_RDWR);
        dup2(null, 0);
        dup2(out ? fd[1] : null, 1);
        dup2(null, 2);
        close(fd[0]);
        close(fd[1]);
        std::vector<char*> argv;
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    close(fd[1]);
    char buf[4096];
    ssize_t n;
    while (out && (n = read(fd[0], buf, sizeof buf)) > 0) out->append(buf, n);
    close(fd[0]);
    if (pid < 0) return false;
    if (!wait) return true;
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

inline std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? v : "";
}

inline std::string compositor() {
    if (!env("HYPRLAND_INSTANCE_SIGNATURE").empty()) return "hyprland";
    if (!env("NIRI_SOCKET").empty()) return "niri";
    if (!env("SWAYSOCK").empty()) return "sway";
    return "unknown";
}

inline bool installed(const std::string& program) {
    std::string path = env("PATH");
    size_t start = 0;
    while (start <= path.size()) {
        size_t end = path.find(':', start);
        if (end == std::string::npos) end = path.size();
        if (access((path.substr(start, end - start) + "/" + program).c_str(), X_OK) == 0) return true;
        start = end + 1;
    }
    return false;
}

// Collected once at start, so the model never wastes time finding this out.
inline std::string system_info() {
    std::string os = "Linux";
    std::ifstream release("/etc/os-release");
    for (std::string line; std::getline(release, line);)
        if (line.rfind("PRETTY_NAME=", 0) == 0) os = line.substr(12);

    std::string tools;
    for (const char* t : {"pacman", "apt", "dnf", "nix", "flatpak", "git", "rg", "systemctl",
                          "nmcli", "bluetoothctl", "wpctl", "brightnessctl", "playerctl",
                          "grim", "slurp", "wl-copy", "notify-send"})
        if (installed(t)) tools += std::string(t) + " ";

    return "OS: " + os + "\nCompositor: " + compositor() + "\nShell: " + env("SHELL") +
           "\nHome: " + env("HOME") + "\nWorking folder: " + fs::current_path().string() +
           "\nInstalled tools: " + tools;
}

inline std::string lower(std::string s) {
    for (char& c : s) c = std::tolower(static_cast<unsigned char>(c));
    return s;
}

// Find an installed app by name in the .desktop files and launch it.
inline std::string open_app(const std::string& wanted) {
    std::string want = lower(wanted), best;
    if (want.empty()) return "error: no app name";
    for (std::string dir : {env("HOME") + "/.local/share/applications",
                            std::string("/usr/share/applications"),
                            std::string("/var/lib/flatpak/exports/share/applications"),
                            env("HOME") + "/.local/share/flatpak/exports/share/applications"}) {
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.path().extension() != ".desktop") continue;
            std::string name, line;
            std::ifstream file(entry.path());
            while (name.empty() && std::getline(file, line))
                if (line.rfind("Name=", 0) == 0) name = lower(line.substr(5));
            std::string id = lower(entry.path().stem().string());
            if (name == want || id == want) { best = entry.path().string(); break; }
            if (best.empty() && (name.find(want) != std::string::npos || id.find(want) != std::string::npos))
                best = entry.path().string();
        }
    }
    if (best.empty()) return "error: app not installed: " + wanted;
    return run({"gio", "launch", best}) ? "ok" : "error: could not launch it";
}

inline std::string desktop(const std::string& action, const std::string& value) {
    const std::string wm = compositor();
    const bool number = !value.empty() && value.size() < 4 &&
                        std::all_of(value.begin(), value.end(), [](unsigned char c) { return std::isdigit(c); });
    Args cmd;

    if (action == "volume" || action == "brightness") {
        if (value != "up" && value != "down" && !(action == "volume" && value == "mute") && !number)
            return "error: use up, down, mute or a percentage";
        std::string step = value == "up" ? "5%+" : value == "down" ? "5%-" : value + "%";
        if (action == "brightness") cmd = {"brightnessctl", "set", step};
        else if (value == "mute") cmd = {"wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "toggle"};
        else cmd = {"wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", step};
    } else if (action == "media") {
        if (value != "play-pause" && value != "next" && value != "previous") return "error: bad media value";
        cmd = {"playerctl", value};
    } else if (action == "screenshot") {
        cmd = {"grim", env("HOME") + "/screenshot-" + std::to_string(std::time(nullptr)) + ".png"};
    } else if (action == "list_windows") {
        if (wm == "hyprland") cmd = {"hyprctl", "clients", "-j"};
        else if (wm == "niri") cmd = {"niri", "msg", "--json", "windows"};
        else if (wm == "sway") cmd = {"swaymsg", "-t", "get_tree"};
        else return "error: unsupported compositor";
        std::string out;
        return run(cmd, &out) ? out : "error: could not list windows";
    } else {
        const bool go = action == "workspace", send = action == "move_to_workspace";
        if ((go || send) && !number) return "error: value must be a workspace number";
        if (!go && !send && action != "close_window" && action != "fullscreen" && action != "toggle_float")
            return "error: unknown action";

        if (wm == "hyprland") {
            // Hyprland 0.55+ with hyprland.lua takes Lua. Older configs take plain words.
            bool lua = fs::exists(env("HOME") + "/.config/hypr/hyprland.lua");
            std::string d;
            if (go) d = lua ? "hl.dsp.focus({ workspace = " + value + " })" : "workspace";
            else if (send) d = lua ? "hl.dsp.window.move({ workspace = " + value + " })" : "movetoworkspace";
            else if (action == "close_window") d = lua ? "hl.dsp.window.close()" : "killactive";
            else if (action == "fullscreen") d = lua ? "hl.dsp.window.fullscreen()" : "fullscreen";
            else d = lua ? "hl.dsp.window.float({ action = \"toggle\" })" : "togglefloating";
            cmd = {"hyprctl", "dispatch", d};
            if (!lua && (go || send)) cmd.push_back(value);
            std::string out;
            run(cmd, &out);
            return out.rfind("ok", 0) == 0 ? "ok" : "error: " + out;
        } else if (wm == "niri") {
            std::string a = go ? "focus-workspace" : send ? "move-window-to-workspace"
                          : action == "close_window" ? "close-window"
                          : action == "fullscreen" ? "fullscreen-window" : "toggle-window-floating";
            cmd = {"niri", "msg", "action", a};
            if (go || send) cmd.push_back(value);
        } else if (wm == "sway") {
            if (go) cmd = {"swaymsg", "workspace", "number", value};
            else if (send) cmd = {"swaymsg", "move", "container", "to", "workspace", "number", value};
            else if (action == "close_window") cmd = {"swaymsg", "kill"};
            else if (action == "fullscreen") cmd = {"swaymsg", "fullscreen", "toggle"};
            else cmd = {"swaymsg", "floating", "toggle"};
        } else {
            return "error: unsupported compositor";
        }
    }
    return run(cmd) ? "ok" : "error: " + cmd[0] + " failed or is not installed";
}
