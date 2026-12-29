#pragma once
#include "menu_model.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace starctx {

struct ExtensionProfile {
    std::string name;
    std::string clsid;
    std::string dll_path;
    std::string scope; // "*", "Directory", "Directory\\Background", "MSIX/IExplorerCommand"
    uint32_t last_ms = 0;
    uint32_t peak_ms = 0;
    uint32_t invocations = 0;
    bool is_msix = false;
    ExtensionPolicy policy = ExtensionPolicy::Allow;
};

class ShellProfiler {
public:
    void record(const std::string& name, const std::string& clsid, const std::string& dll_path,
                const std::string& scope, uint32_t elapsed_ms, bool is_msix = false) {
        for (auto& e : entries_) {
            if ((!clsid.empty() && e.clsid == clsid) || (clsid.empty() && e.name == name)) {
                e.last_ms = elapsed_ms;
                if (elapsed_ms > e.peak_ms) e.peak_ms = elapsed_ms;
                e.invocations++;
                return;
            }
        }
        ExtensionProfile ep;
        ep.name = name;
        ep.clsid = clsid;
        ep.dll_path = dll_path;
        ep.scope = scope;
        ep.last_ms = elapsed_ms;
        ep.peak_ms = elapsed_ms;
        ep.invocations = 1;
        ep.is_msix = is_msix;
        entries_.push_back(std::move(ep));
    }

    std::vector<ExtensionProfile> sorted_by_latency() const {
        auto copy = entries_;
        std::sort(copy.begin(), copy.end(), [](const ExtensionProfile& a, const ExtensionProfile& b) {
            if (a.peak_ms != b.peak_ms) return a.peak_ms > b.peak_ms;
            return a.name < b.name;
        });
        return copy;
    }

    size_t count_slow(uint32_t budget_ms) const {
        size_t n = 0;
        for (const auto& e : entries_) if (e.peak_ms > budget_ms) ++n;
        return n;
    }

    const std::vector<ExtensionProfile>& entries() const { return entries_; }
    void clear() { entries_.clear(); }

private:
    std::vector<ExtensionProfile> entries_;
};

} // namespace starctx
