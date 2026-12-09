// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

#include <catch2/catch_test_macros.hpp>

#include "fixtures/test_plugin_common.h"

#include "nota/dsp/PluginContracts.h"
#include "nota/pluginscanner/IPluginFormatBackend.h"
#include "nota/pluginscanner/PluginFormatRegistry.h"
#include "nota/pluginscanner/PluginScannerModule.h"

#include <cstdint>
#include <filesystem>
#include <string>

using namespace nota::plugin_test;

TEST_CASE("VST3: builtin format backend registered")
{
    nota::pluginscanner::registerBuiltinFormatBackends();
    const auto formats = nota::pluginscanner::PluginFormatRegistry::instance().listFormats();
    bool hasVst3 = false;
    for (const auto& f : formats) {
        if (f.id == "VST3" && f.kind == nota::dsp::PluginFormatKind::Vst3 && f.isFileBased) hasVst3 = true;
    }
    CHECK(hasVst3);
}

TEST_CASE("Scanner: state with an empty registry and a missing worker")
{
    ScopedTempDir tmp("nota-test-pluginscanner-state");
    nota::pluginscanner::PluginFormatRegistry emptyReg;
    auto cat = nota::pluginscanner::createCatalog(&emptyReg, tmp.path.string());
    auto scanner = nota::pluginscanner::createScanner(cat, &emptyReg, "/nonexistent/worker");
    REQUIRE(scanner != nullptr);

    SECTION("not scanning initially")
    {
        CHECK_FALSE(scanner->isScanning());
    }
    SECTION("scanEx with no directory and no output returns -1")
    {
        CHECK(scanner->scanEx("", nullptr, 0) == -1);
    }
    SECTION("scan fails when the worker binary is missing")
    {
        CHECK(scanner->scan(false) == -2);
    }
}

TEST_CASE("VST3: custom scan path stays isolated from VST2")
{
    ScopedTempDir tmp("nota-test-pluginscanner-isolation");
    nota::pluginscanner::registerBuiltinFormatBackends();
    auto cat = nota::pluginscanner::createCatalog(&nota::pluginscanner::PluginFormatRegistry::instance(), tmp.path.string());

    const std::string customVst3 = (tmp.path / "custom-vst3").string();
    std::filesystem::create_directories(customVst3);

    cat->loadScanPathsOnce();
    const int32_t vst3Before = cat->scanPathCountFor("VST3");
    const int32_t vst2Before = cat->scanPathCountFor("VST2");

    REQUIRE(cat->addScanPathFor("VST3", customVst3));

    SECTION("VST3 path count increases by one")
    {
        CHECK(cat->scanPathCountFor("VST3") == vst3Before + 1);
    }
    SECTION("VST2 paths are untouched")
    {
        CHECK(cat->scanPathCountFor("VST2") == vst2Before);
    }
    SECTION("VST3 paths are persisted in scanpaths.txt")
    {
        CHECK(std::filesystem::exists(tmp.path / "scanpaths.txt"));
    }
}

TEST_CASE("VST3: removed default scan paths are excluded from discovery")
{
    ScopedTempDir tmp("nota-test-pluginscanner-isolation");
    nota::pluginscanner::registerBuiltinFormatBackends();
    auto cat = nota::pluginscanner::createCatalog(&nota::pluginscanner::PluginFormatRegistry::instance(), tmp.path.string());

    cat->loadScanPathsOnce();
    if (cat->scanPathCountFor("VST3") == 0) {
        WARN("No default VST3 scan path on this machine; test skipped");
        return;
    }

    const std::string def0 = cat->scanPathAtFor("VST3", 0);
    REQUIRE(cat->removeScanPathFor("VST3", 0));

    SECTION("removed default is flagged for VST3 only")
    {
        CHECK(cat->isScanPathRemovedFor("VST3", def0));
        CHECK_FALSE(cat->isScanPathRemovedFor("VST2", def0));
    }
    SECTION("discovery skips the removed default")
    {
        const auto vst3Backend = nota::pluginscanner::PluginFormatRegistry::instance().find("VST3");
        REQUIRE(vst3Backend != nullptr);
        const auto candidates = vst3Backend->discoverCandidates(cat->scanPathsFor("VST3"), {});
        for (const auto& c : candidates) {
            CHECK(c.rfind(def0, 0) != 0);
        }
    }
    SECTION("restoreDefaultScanPaths restores it")
    {
        CHECK(cat->restoreDefaultScanPaths("VST3") == 1);
    }
}
