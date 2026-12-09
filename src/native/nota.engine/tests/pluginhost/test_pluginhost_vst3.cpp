// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

#include <catch2/catch_test_macros.hpp>

#include "fixtures/test_plugin_common.h"

#include "nota/dsp/PluginContracts.h"
#include "nota/pluginhost/PluginHostModule.h"

#include <memory>

using namespace nota::plugin_test;

TEST_CASE("Plugin host: VST3 null catalog degrades gracefully")
{
    auto host = nota::pluginhost::createPluginHost(nullptr);
    REQUIRE(host != nullptr);
    CHECK(host->catalog() == nullptr);

    SECTION("instrument and effect creation fail cleanly")
    {
        CHECK(host->createInstrument(0, 48000.0, 512) == nullptr);
        CHECK(host->createEffect(0, 48000.0, 512) == nullptr);
        CHECK(host->createInstrumentById("missing", 48000.0, 512) == nullptr);
        CHECK(host->createEffectById("missing", 48000.0, 512) == nullptr);
    }
    SECTION("no pending loads to service")
    {
        CHECK(host->pendingPluginLoads() == 0);
        const auto serviced = host->servicePluginLoads();
        CHECK(serviced.changed == 0);
        CHECK(serviced.attached == 0);
    }
    SECTION("autoload scope, workgroup and message-thread helpers tolerate a null catalog")
    {
        host->setAudioWorkgroup(nullptr);
        host->setPluginAutoloadScope(true);
        host->setPluginAutoloadScope(false);
        CHECK(host->takeFrozenPluginNotice().empty());
        host->pumpMessageThreadIfNeeded();
    }
}

TEST_CASE("Plugin host: VST3 fake catalog rejects effect-only and unknown entries")
{
    auto fakeCatalog = std::make_shared<FakeCatalog>();
    nota::dsp::PluginDescriptor fxOnly;
    fxOnly.identifier = "VST3-FakeFx-0-1";
    fxOnly.name = "FakeFx";
    fxOnly.formatName = "VST3";
    fxOnly.fileOrIdentifier = "/nonexistent/FakeFx.vst3";
    fxOnly.isInstrument = false;
    fakeCatalog->addEntry(fxOnly);

    auto host = nota::pluginhost::createPluginHost(fakeCatalog);
    REQUIRE(host != nullptr);
    REQUIRE(host->catalog() == fakeCatalog);

    SECTION("asking for an instrument on an effect-only entry rejects without instantiation")
    {
        CHECK(host->createInstrument(0, 48000.0, 512) == nullptr);
        CHECK(host->createInstrumentById(fxOnly.identifier, 48000.0, 512) == nullptr);
    }
    SECTION("unknown indices and ids return null cleanly")
    {
        CHECK(host->createEffect(99, 48000.0, 512) == nullptr);
        CHECK(host->createEffectById("unknown-id", 48000.0, 512) == nullptr);
    }
}
