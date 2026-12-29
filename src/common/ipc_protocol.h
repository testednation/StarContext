#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace starctx {

// Lightweight line-delimited UTF-8 IPC framing over Named Pipe (\\.\pipe\StarContext_IPC_v1)
// Used between StarContextHook64/32.dll (inside explorer.exe, StarDesktop.exe, file dialogs, etc.)
// and the out-of-process StarContext.exe GUI host.
struct IpcPopupRequest {
    uint32_t host_pid = 0;
    std::string host_process;
    int x = 0;
    int y = 0;
    uint32_t flags = 0;
    std::string directory;
    std::vector<std::string> paths;

    struct WireItem {
        uint32_t cmd_id = 0;
        int depth = 0;        // 0 = top-level, 1 = inside previous submenu
        bool is_separator = false;
        bool is_submenu = false;
        bool enabled = true;
        bool checked = false;
        bool is_default = false;
        std::string label;
    };
    std::vector<WireItem> menu_items;
};

struct IpcPopupResponse {
    bool handled = false;
    bool invoke_native_id = false;
    uint32_t selected_cmd_id = 0;
    uint32_t elapsed_ms = 0;
};

inline std::string ipc_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '|') out += "\\p";
        else out.push_back(c);
    }
    return out;
}

inline std::string ipc_unescape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else if (n == 'p') out.push_back('|');
            else out.push_back(n);
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

inline std::string serialize_ipc_request(const IpcPopupRequest& req) {
    std::string out = "STARCTX_REQ_V1\n";
    out += "PID|" + std::to_string(req.host_pid) + "\n";
    out += "HOST|" + ipc_escape(req.host_process) + "\n";
    out += "POS|" + std::to_string(req.x) + "|" + std::to_string(req.y) + "|" + std::to_string(req.flags) + "\n";
    if (!req.directory.empty()) out += "DIR|" + ipc_escape(req.directory) + "\n";
    for (const auto& p : req.paths) out += "PATH|" + ipc_escape(p) + "\n";
    for (const auto& it : req.menu_items) {
        out += "ITEM|" + std::to_string(it.cmd_id) + "|" + std::to_string(it.depth) + "|" +
               (it.is_separator ? "1" : "0") + "|" + (it.is_submenu ? "1" : "0") + "|" +
               (it.enabled ? "1" : "0") + "|" + (it.checked ? "1" : "0") + "|" +
               (it.is_default ? "1" : "0") + "|" + ipc_escape(it.label) + "\n";
    }
    out += "END\n";
    return out;
}

inline bool deserialize_ipc_request(const std::string& payload, IpcPopupRequest& req) {
    req = IpcPopupRequest{};
    size_t pos = 0;
    bool saw_header = false;
    while (pos < payload.size()) {
        size_t nl = payload.find('\n', pos);
        std::string line = (nl == std::string::npos) ? payload.substr(pos) : payload.substr(pos, nl - pos);
        pos = (nl == std::string::npos) ? payload.size() : nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "STARCTX_REQ_V1") { saw_header = true; continue; }
        if (line == "END") break;

        std::vector<std::string> f;
        size_t s = 0;
        while (s <= line.size()) {
            size_t b = line.find('|', s);
            f.push_back(b == std::string::npos ? line.substr(s) : line.substr(s, b - s));
            if (b == std::string::npos) break;
            s = b + 1;
        }
        if (f.empty()) continue;
        if (f[0] == "PID" && f.size() >= 2) req.host_pid = static_cast<uint32_t>(std::stoul(f[1]));
        else if (f[0] == "HOST" && f.size() >= 2) req.host_process = ipc_unescape(f[1]);
        else if (f[0] == "POS" && f.size() >= 4) {
            req.x = std::stoi(f[1]); req.y = std::stoi(f[2]);
            req.flags = static_cast<uint32_t>(std::stoul(f[3]));
        } else if (f[0] == "DIR" && f.size() >= 2) req.directory = ipc_unescape(f[1]);
        else if (f[0] == "PATH" && f.size() >= 2) req.paths.push_back(ipc_unescape(f[1]));
        else if (f[0] == "ITEM" && f.size() >= 9) {
            IpcPopupRequest::WireItem wi;
            wi.cmd_id = static_cast<uint32_t>(std::stoul(f[1]));
            wi.depth = std::stoi(f[2]);
            wi.is_separator = (f[3] == "1");
            wi.is_submenu = (f[4] == "1");
            wi.enabled = (f[5] == "1");
            wi.checked = (f[6] == "1");
            wi.is_default = (f[7] == "1");
            wi.label = ipc_unescape(f[8]);
            req.menu_items.push_back(std::move(wi));
        }
    }
    return saw_header;
}

inline std::string serialize_ipc_response(const IpcPopupResponse& res) {
    return "STARCTX_RES_V1|" + std::string(res.handled ? "1" : "0") + "|" +
           std::string(res.invoke_native_id ? "1" : "0") + "|" +
           std::to_string(res.selected_cmd_id) + "|" +
           std::to_string(res.elapsed_ms) + "\n";
}

inline bool deserialize_ipc_response(const std::string& line, IpcPopupResponse& res) {
    std::vector<std::string> f;
    size_t s = 0;
    while (s <= line.size()) {
        size_t b = line.find('|', s);
        f.push_back(b == std::string::npos ? line.substr(s) : line.substr(s, b - s));
        if (b == std::string::npos) break;
        s = b + 1;
    }
    if (f.size() < 5 || f[0] != "STARCTX_RES_V1") return false;
    res.handled = (f[1] == "1");
    res.invoke_native_id = (f[2] == "1");
    res.selected_cmd_id = static_cast<uint32_t>(std::stoul(f[3]));
    res.elapsed_ms = static_cast<uint32_t>(std::stoul(f[4]));
    return true;
}

} // namespace starctx
