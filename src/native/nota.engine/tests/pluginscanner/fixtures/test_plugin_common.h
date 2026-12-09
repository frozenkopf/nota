// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

// Helpers partagés par test_pluginscanner_{clap,vst2,vst3}.cpp et test_pluginhost_{clap,vst2,vst3}.cpp.
#pragma once

#include <catch2/catch_test_macros.hpp>

#include "nota/dsp/Device.h"
#include "nota/dsp/PluginContracts.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace nota::plugin_test
{

// ------------------------------------------------------------ Système de fichiers

// Crée un dossier temporaire unique (tag + horloge) et le renvoie.
inline std::filesystem::path makeTempDir(const char *tag)
{
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = std::filesystem::temp_directory_path() / (std::string(tag) + "-" + std::to_string(stamp));
    std::filesystem::create_directories(dir);
    return dir;
}

// Dossier temporaire supprimé à la destruction, même si une assertion Catch2 échoue en cours de test.
struct ScopedTempDir {
    std::filesystem::path path;

    explicit ScopedTempDir(const char *tag) : path(makeTempDir(tag))
    {
    }
    ScopedTempDir(const ScopedTempDir &) = delete;
    ScopedTempDir &operator=(const ScopedTempDir &) = delete;

    ~ScopedTempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

// ------------------------------------------------------------ Plugin host

class FakeCatalog final : public nota::dsp::IPluginCatalog
{
  public:
    void addEntry(nota::dsp::PluginDescriptor desc)
    {
        entries_.push_back(std::move(desc));
    }

    int32_t count() const override
    {
        return static_cast<int32_t>(entries_.size());
    }

    int32_t indexOfId(const char *identifier) const override
    {
        if (identifier == nullptr)
            return -1;
        for (size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].identifier == identifier)
                return static_cast<int32_t>(i);
        }
        return -1;
    }

    std::string descLine(int32_t index) const override
    {
        if (index < 0 || index >= count())
            return {};
        return entries_[static_cast<size_t>(index)].name;
    }

    std::string idAt(int32_t index) const override
    {
        if (index < 0 || index >= count())
            return {};
        return entries_[static_cast<size_t>(index)].identifier;
    }

    bool descriptorAt(int32_t index, nota::dsp::PluginDescriptor &out) const override
    {
        if (index < 0 || index >= count())
            return false;
        out = entries_[static_cast<size_t>(index)];
        return true;
    }

    bool descriptorOfId(const char *identifier, nota::dsp::PluginDescriptor &out) const override
    {
        const int32_t idx = indexOfId(identifier);
        return idx >= 0 && descriptorAt(idx, out);
    }

    std::vector<nota::dsp::PluginFormatDescriptor> supportedFormats() const override
    {
        return {};
    }
    std::vector<std::string> scanPathsFor(const std::string &) const override
    {
        return {};
    }
    bool addScanPathFor(const std::string &, const std::string &) override
    {
        return false;
    }
    bool removeScanPathFor(const std::string &, int32_t) override
    {
        return false;
    }
    int32_t scanPathCountFor(const std::string &) const override
    {
        return 0;
    }
    std::string scanPathAtFor(const std::string &, int32_t) const override
    {
        return {};
    }
    bool isScanPathRemovedFor(const std::string &, const std::string &) const override
    {
        return false;
    }
    int32_t restoreDefaultScanPaths(const char *) override
    {
        return 0;
    }
    int32_t failedCount() const override
    {
        return 0;
    }
    void clearFailed() override
    {
    }

  private:
    std::vector<nota::dsp::PluginDescriptor> entries_;
};

inline bool hasDesktopDisplay() noexcept
{
#if defined(__APPLE__) || defined(_WIN32)
    return true;
#else
    return std::getenv("DISPLAY") != nullptr || std::getenv("WAYLAND_DISPLAY") != nullptr;
#endif
}

} // namespace nota::plugin_test
