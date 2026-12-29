#include "menu_model.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace starctx {

std::string to_lower_ascii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

std::string format_bytes(uint64_t bytes) {
    char buf[64];
    if (bytes < 1024ull) {
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    } else if (bytes < 1024ull * 1024ull) {
        std::snprintf(buf, sizeof(buf), "%.1f KB", bytes / 1024.0);
    } else if (bytes < 1024ull * 1024ull * 1024ull) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", bytes / (1024.0 * 1024.0));
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0));
    }
    return std::string(buf);
}

static std::string path_basename(const std::string& p) {
    size_t pos = p.find_last_of("\\/");
    if (pos == std::string::npos) return p;
    if (pos + 1 == p.size() && pos > 0) {
        size_t prev = p.find_last_of("\\/", pos - 1);
        return (prev == std::string::npos) ? p.substr(0, pos) : p.substr(prev + 1, pos - prev - 1);
    }
    return p.substr(pos + 1);
}

static std::string path_dirname(const std::string& p) {
    size_t pos = p.find_last_of("\\/");
    if (pos == std::string::npos) return ".";
    return p.substr(0, pos);
}

static std::string path_stem(const std::string& name) {
    size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot == 0) return name;
    return name.substr(0, dot);
}

static std::string path_ext(const std::string& name) {
    size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= name.size()) return "";
    return to_lower_ascii(name.substr(dot + 1));
}

std::string SelectionContext::primary_extension() const {
    if (paths.empty()) return "";
    return path_ext(path_basename(paths.front()));
}

std::string SelectionContext::summary_header() const {
    if (kind == ContextKind::Desktop) {
        return "Desktop Background";
    }
    if (kind == ContextKind::Taskbar) {
        return "Shell Taskbar";
    }
    if (kind == ContextKind::Background) {
        std::string leaf = directory.empty() ? "Folder" : path_basename(directory);
        return leaf + " (Background)";
    }
    if (paths.size() == 1) {
        std::string leaf = path_basename(paths.front());
        if (total_bytes > 0) {
            return leaf + "  -  " + format_bytes(total_bytes);
        }
        return leaf;
    }
    if (paths.size() > 1) {
        std::string s = std::to_string(paths.size()) + " items";
        if (total_bytes > 0) s += "  -  " + format_bytes(total_bytes);
        return s;
    }
    return "Local Shell Context";
}

static void replace_all(std::string& str, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = str.find(from, pos)) != std::string::npos) {
        str.replace(pos, from.size(), to);
        pos += to.size();
    }
}

std::string expand_template(const std::string& tmpl, const SelectionContext& ctx) {
    std::string out = tmpl;
    std::string first_path = ctx.paths.empty() ? ctx.directory : ctx.paths.front();
    std::string dir = !ctx.directory.empty() ? ctx.directory : path_dirname(first_path);
    std::string name = path_basename(first_path);
    std::string stem = path_stem(name);
    std::string ext = path_ext(name);

    std::string paths_quoted;
    for (size_t i = 0; i < ctx.paths.size(); ++i) {
        if (i > 0) paths_quoted += ' ';
        paths_quoted += '"';
        paths_quoted += ctx.paths[i];
        paths_quoted += '"';
    }
    if (paths_quoted.empty() && !dir.empty()) {
        paths_quoted = "\"" + dir + "\"";
    }

    // POSIX / WSL path conversion helper
    std::string posix_path = first_path;
    for (char& c : posix_path) if (c == '\\') c = '/';
    if (posix_path.size() >= 2 && posix_path[1] == ':' && std::isalpha(static_cast<unsigned char>(posix_path[0]))) {
        char drv = static_cast<char>(std::tolower(static_cast<unsigned char>(posix_path[0])));
        posix_path = std::string("/mnt/") + drv + posix_path.substr(2);
    }

    replace_all(out, "{paths_quoted}", paths_quoted);
    replace_all(out, "{path}", first_path);
    replace_all(out, "{posix_path}", posix_path);
    replace_all(out, "{dir}", dir);
    replace_all(out, "{name}", name);
    replace_all(out, "{stem}", stem);
    replace_all(out, "{ext}", ext);
    replace_all(out, "{count}", std::to_string(ctx.paths.size()));
    replace_all(out, "{shell}", ctx.host_process.empty() ? ctx.active_local_shell : ctx.host_process);
    return out;
}

static bool single_glob_ci(const char* pat, const char* str) {
    const char* star_pat = nullptr;
    const char* star_str = nullptr;
    while (*str) {
        if (*pat == '*') {
            star_pat = pat++;
            star_str = str;
        } else if (*pat == '?' || std::tolower(static_cast<unsigned char>(*pat)) ==
                                  std::tolower(static_cast<unsigned char>(*str))) {
            ++pat;
            ++str;
        } else if (star_pat) {
            pat = star_pat + 1;
            str = ++star_str;
        } else {
            return false;
        }
    }
    while (*pat == '*') ++pat;
    return *pat == '\0';
}

bool glob_match_ci(const std::string& pattern_list, const std::string& filename) {
    if (pattern_list.empty() || pattern_list == "*" || pattern_list == "*.*") return true;
    std::string leaf = path_basename(filename);
    size_t start = 0;
    while (start <= pattern_list.size()) {
        size_t sep = pattern_list.find_first_of(";,", start);
        std::string tok = (sep == std::string::npos) ? pattern_list.substr(start)
                                                     : pattern_list.substr(start, sep - start);
        // trim whitespace
        while (!tok.empty() && std::isspace(static_cast<unsigned char>(tok.front()))) tok.erase(tok.begin());
        while (!tok.empty() && std::isspace(static_cast<unsigned char>(tok.back()))) tok.pop_back();
        if (!tok.empty() && single_glob_ci(tok.c_str(), leaf.c_str())) {
            return true;
        }
        if (sep == std::string::npos) break;
        start = sep + 1;
    }
    return false;
}

int fuzzy_score(const std::string& query, const std::string& candidate) {
    if (query.empty()) return 1;
    std::string q = to_lower_ascii(query);
    std::string c = to_lower_ascii(candidate);

    // Strip Win32 '&' mnemonic markers
    std::string clean;
    clean.reserve(c.size());
    for (char ch : c) if (ch != '&') clean.push_back(ch);

    // Exact prefix match gets top priority
    if (clean.rfind(q, 0) == 0) return 1000 - static_cast<int>(clean.size());
    // Substring match
    size_t sub = clean.find(q);
    if (sub != std::string::npos) {
        int word_bonus = (sub == 0 || clean[sub - 1] == ' ' || clean[sub - 1] == '-' || clean[sub - 1] == '.') ? 200 : 0;
        return 500 + word_bonus - static_cast<int>(sub * 3);
    }
    // Subsequence match
    size_t qi = 0;
    int score = 0;
    int streak = 0;
    for (size_t ci = 0; ci < clean.size() && qi < q.size(); ++ci) {
        if (clean[ci] == q[qi]) {
            ++qi;
            ++streak;
            score += 15 + streak * 5;
            if (ci == 0 || clean[ci - 1] == ' ') score += 20;
        } else {
            streak = 0;
        }
    }
    return (qi == q.size()) ? score : 0;
}

std::vector<FilterMatch> filter_menu_items(const std::vector<MenuItem>& items, const std::string& query) {
    std::vector<FilterMatch> out;
    if (query.empty()) {
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            out.push_back({i, -1, 1});
        }
        return out;
    }

    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        if (items[i].kind == ActionKind::Separator) continue;
        int sc = std::max(fuzzy_score(query, items[i].label), fuzzy_score(query, items[i].shift_label));
        if (sc > 0) {
            out.push_back({i, -1, sc});
        }
        for (int j = 0; j < static_cast<int>(items[i].children.size()); ++j) {
            const auto& ch = items[i].children[j];
            if (ch.kind == ActionKind::Separator) continue;
            int csc = std::max(fuzzy_score(query, ch.label), fuzzy_score(query, ch.shift_label));
            if (csc > 0) {
                out.push_back({i, j, csc - 10});
            }
        }
    }

    std::sort(out.begin(), out.end(), [](const FilterMatch& a, const FilterMatch& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.item_index != b.item_index) return a.item_index < b.item_index;
        return a.child_index < b.child_index;
    });
    return out;
}

} // namespace starctx
