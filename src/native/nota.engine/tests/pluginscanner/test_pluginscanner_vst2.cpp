// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

#include <catch2/catch_test_macros.hpp>

#include "fixtures/test_plugin_common.h"

#include "nota/dsp/PluginContracts.h"
#include "nota/pluginscanner/IPluginFormatBackend.h"
#include "nota/pluginscanner/PluginFormatRegistry.h"
#include "nota/pluginscanner/PluginScannerModule.h"

#include "nota/core/Utf8Path.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

using namespace nota::plugin_test;

TEST_CASE("VST2: builtin format backend registered")
{
    nota::pluginscanner::registerBuiltinFormatBackends();
    const auto formats = nota::pluginscanner::PluginFormatRegistry::instance().listFormats();
    bool hasVst2 = false;
    for (const auto& f : formats) {
        if (f.id == "VST2" && f.kind == nota::dsp::PluginFormatKind::Vst2 && f.isFileBased) hasVst2 = true;
    }
    CHECK(hasVst2);
}

TEST_CASE("VST2: custom scan path stays isolated from VST3")
{
    ScopedTempDir tmp("nota-test-pluginscanner-isolation");
    nota::pluginscanner::registerBuiltinFormatBackends();
    auto cat = nota::pluginscanner::createCatalog(&nota::pluginscanner::PluginFormatRegistry::instance(), tmp.path.string());

    const std::string customVst2 = (tmp.path / "custom-vst2").string();
    std::filesystem::create_directories(customVst2);

    cat->loadScanPathsOnce();
    const int32_t vst3Before = cat->scanPathCountFor("VST3");
    const int32_t vst2Before = cat->scanPathCountFor("VST2");

    REQUIRE(cat->addScanPathFor("VST2", customVst2));

    SECTION("VST2 path count increases by one")
    {
        CHECK(cat->scanPathCountFor("VST2") == vst2Before + 1);
    }
    SECTION("VST3 paths are untouched")
    {
        CHECK(cat->scanPathCountFor("VST3") == vst3Before);
    }
    SECTION("VST2 paths are persisted in their own file")
    {
        CHECK(std::filesystem::exists(tmp.path / "scanpaths-vst2.txt"));
    }
}

#if defined(NOTA_TEST_VST2_PROBE_DIR) && defined(NOTA_TEST_SCANWORKER)

TEST_CASE("VST2: scanning the probe plug-in through the scan worker")
{
    const std::filesystem::path probeDir(NOTA_TEST_VST2_PROBE_DIR);
    if (!std::filesystem::exists(probeDir) || !std::filesystem::exists(NOTA_TEST_SCANWORKER)) {
        WARN("VST2 probe directory or scan worker not found; test skipped");
        return;
    }

    ScopedTempDir tmp("nota-test-pluginscanner-isolation");
    nota::pluginscanner::registerBuiltinFormatBackends();
    auto scanCat =
        nota::pluginscanner::createCatalog(&nota::pluginscanner::PluginFormatRegistry::instance(), tmp.path.string());
    auto scanner = nota::pluginscanner::createScanner(
        scanCat, &nota::pluginscanner::PluginFormatRegistry::instance(), NOTA_TEST_SCANWORKER);
    const int32_t found = scanner->scanDirectory(probeDir.string());

    SECTION("scan finds at least one plug-in")
    {
        CHECK(found >= 1);
    }
    SECTION("probe plug-in is catalogued with VST2 metadata")
    {
        nota::dsp::PluginDescriptor d;
        bool foundProbe = false;
        for (int32_t i = 0; i < scanCat->count(); ++i) {
            if (scanCat->descriptorAt(i, d) && d.formatName == "VST2" && d.name == "Nota VST2 Probe") {
                foundProbe = true;
                break;
            }
        }
        REQUIRE(foundProbe);
        CHECK(d.format == nota::dsp::PluginFormatKind::Vst2);
        CHECK(d.isInstrument);
        CHECK_FALSE(d.identifier.empty());
    }
}

#endif // NOTA_TEST_VST2_PROBE_DIR && NOTA_TEST_SCANWORKER

#if defined(NOTA_TEST_VST2_PROBE_DIR)

TEST_CASE("VST2: non-ASCII UTF-8 path discovery, probe and catalog round-trip")
{
    ScopedTempDir tmp("nota-test-pluginscanner-isolation");
    nota::pluginscanner::registerBuiltinFormatBackends();

    const auto probeSrcDir = nota::core::utf8ToPath(NOTA_TEST_VST2_PROBE_DIR);
    std::filesystem::path probeSrc;
    std::error_code ec;
    if (std::filesystem::is_directory(probeSrcDir, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(probeSrcDir, ec)) {
            const auto ext = nota::core::pathToUtf8(entry.path().extension());
            if (ext == ".vst" || ext == ".dll" || ext == ".so") {
                probeSrc = entry.path();
                break;
            }
        }
    }
    if (probeSrc.empty()) {
        WARN("VST2 probe plug-in not found; test skipped");
        return;
    }

    const auto utf8Dir = tmp.path / nota::core::utf8ToPath("VST2_Café_żółć");
    std::filesystem::create_directories(utf8Dir, ec);
    const auto utf8Plugin =
        utf8Dir / nota::core::utf8ToPath("Nota_Café_żółć" + nota::core::pathToUtf8(probeSrc.extension()));
    std::filesystem::copy(probeSrc, utf8Plugin,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    INFO(ec.message());
    REQUIRE_FALSE(static_cast<bool>(ec));

    auto vst2 = nota::pluginscanner::PluginFormatRegistry::instance().find("VST2");
    REQUIRE(vst2 != nullptr);
    const auto found = vst2->discoverCandidates({nota::core::pathToUtf8(utf8Dir)}, "");
    REQUIRE(found.size() == 1);

    SECTION("candidate exists")
    {
        CHECK(vst2->candidateExists(found[0]));
    }
    SECTION("timestamp matches the file modification time")
    {
        const auto mtime = std::filesystem::last_write_time(utf8Plugin, ec);
        INFO(ec.message());
        REQUIRE_FALSE(static_cast<bool>(ec));
        const int64_t expectedTs = static_cast<int64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(mtime.time_since_epoch()).count());
        const int64_t actualTs = vst2->candidateTimestampMs(found[0]);
        CHECK(actualTs != 0);
        CHECK(actualTs == expectedTs);
    }
    SECTION("display name keeps non-ASCII characters")
    {
        CHECK(vst2->candidateDisplayName(found[0]) == "Nota_Café_żółć");
    }
    SECTION("probe result survives a catalog save/reload in a non-ASCII config dir")
    {
        std::vector<nota::dsp::PluginDescriptor> descs;
        REQUIRE(vst2->probeInWorker(found[0], descs));
        REQUIRE_FALSE(descs.empty());
        CHECK(descs[0].fileOrIdentifier == found[0]);

        const auto utf8Cfg = tmp.path / nota::core::utf8ToPath("cfg_Café_żółć");
        std::filesystem::create_directories(utf8Cfg, ec);
        auto utf8Cat = nota::pluginscanner::createCatalog(
            &nota::pluginscanner::PluginFormatRegistry::instance(), nota::core::pathToUtf8(utf8Cfg));
        utf8Cat->addDescriptor(descs[0]);
        utf8Cat->save();
        CHECK(std::filesystem::exists(utf8Cfg / "plugins.xml", ec));

        auto reloadedUtf8Cat = nota::pluginscanner::createCatalog(
            &nota::pluginscanner::PluginFormatRegistry::instance(), nota::core::pathToUtf8(utf8Cfg));
        reloadedUtf8Cat->loadOnce();
        REQUIRE(reloadedUtf8Cat->count() == 1);
        nota::dsp::PluginDescriptor reloadedDesc;
        REQUIRE(reloadedUtf8Cat->descriptorAt(0, reloadedDesc));
        CHECK(reloadedDesc.fileOrIdentifier == found[0]);
    }
}

#endif // NOTA_TEST_VST2_PROBE_DIR
