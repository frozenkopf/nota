// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

// Helpers partagés par test_pluginhost_{clap,vst2,vst3}.cpp (Catch2).
#pragma once

#include <catch2/catch_test_macros.hpp>

#include "nota/dsp/PluginContracts.h"
#include "nota/pluginhost/PluginHostModule.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace nota::plugin_test {

class FakeCatalog final : public nota::dsp::IPluginCatalog {
  public:
    void addEntry(nota::dsp::PluginDescriptor desc) { entries_.push_back(std::move(desc)); }

    int32_t count() const override { return static_cast<int32_t>(entries_.size()); }

    int32_t indexOfId(const char* identifier) const override {
        if (identifier == nullptr) return -1;
        for (size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].identifier == identifier) return static_cast<int32_t>(i);
        }
        return -1;
    }

    std::string descLine(int32_t index) const override {
        if (index < 0 || index >= count()) return {};
        return entries_[static_cast<size_t>(index)].name;
    }

    std::string idAt(int32_t index) const override {
        if (index < 0 || index >= count()) return {};
        return entries_[static_cast<size_t>(index)].identifier;
    }

    bool descriptorAt(int32_t index, nota::dsp::PluginDescriptor& out) const override {
        if (index < 0 || index >= count()) return false;
        out = entries_[static_cast<size_t>(index)];
        return true;
    }

    bool descriptorOfId(const char* identifier, nota::dsp::PluginDescriptor& out) const override {
        const int32_t idx = indexOfId(identifier);
        return idx >= 0 && descriptorAt(idx, out);
    }

    std::vector<nota::dsp::PluginFormatDescriptor> supportedFormats() const override { return {}; }
    std::vector<std::string> scanPathsFor(const std::string&) const override { return {}; }
    bool addScanPathFor(const std::string&, const std::string&) override { return false; }
    bool removeScanPathFor(const std::string&, int32_t) override { return false; }
    int32_t scanPathCountFor(const std::string&) const override { return 0; }
    std::string scanPathAtFor(const std::string&, int32_t) const override { return {}; }
    bool isScanPathRemovedFor(const std::string&, const std::string&) const override { return false; }
    int32_t restoreDefaultScanPaths(const char*) override { return 0; }
    int32_t failedCount() const override { return 0; }
    void clearFailed() override {}

  private:
    std::vector<nota::dsp::PluginDescriptor> entries_;
};

inline bool hasDesktopDisplay() noexcept {
#if defined(__APPLE__) || defined(_WIN32)
    return true;
#else
    return std::getenv("DISPLAY") != nullptr || std::getenv("WAYLAND_DISPLAY") != nullptr;
#endif
}

// Attend la fin des chargements de plug-ins du host, puis exige l'état repos (0).
inline void waitLoaded(nota::pluginhost::PluginHostImpl& host, const std::function<int32_t()>& getState) {
    for (int i = 0; i < 100 && getState() != 0; ++i) {
        (void)host.servicePluginLoads();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(getState() == 0);
}

} // namespace nota::plugin_test
