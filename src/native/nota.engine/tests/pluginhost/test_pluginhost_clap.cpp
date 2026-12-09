// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

#include <catch2/catch_test_macros.hpp>

#include "fixtures/mock_clap.h"
#include "fixtures/test_plugin_common.h"

#include "nota/dsp/Device.h"
#include "nota/dsp/Instrument.h"
#include "nota/dsp/PluginContracts.h"
#include "nota/pluginhost/PluginHostBackendRegistry.h"
#include "nota/pluginhost/PluginHostModule.h"

#include <cmath>
#include <memory>
#include <vector>

#include "fixtures/x11_error_trap.h"

using namespace nota::plugin_test;

namespace {

nota::dsp::PluginDescriptor makeMockSynthDescriptor() {
    nota::dsp::PluginDescriptor clapDesc;
    clapDesc.identifier = "CLAP-MockSynth-1";
    clapDesc.name = "MockSynth";
    clapDesc.formatName = "CLAP";
    clapDesc.format = nota::dsp::PluginFormatKind::Clap;
    clapDesc.isInstrument = true;
    return clapDesc;
}

} // namespace

TEST_CASE("Plugin host: CLAP injected custom backend without SDK coupling") {
    auto cat = std::make_shared<FakeCatalog>();
    const auto clapDesc = makeMockSynthDescriptor();
    cat->addEntry(clapDesc);

    nota::pluginhost::PluginHostBackendRegistry registry;
    registry.registerBackend(std::make_shared<MockClapHostBackend>());
    REQUIRE(registry.listFormats().size() == 1);
    CHECK(registry.find("CLAP") != nullptr);

    auto host = nota::pluginhost::createPluginHost(cat, &registry);
    REQUIRE(host != nullptr);

    SECTION("instrument render mixes the mock output") {
        auto inst = host->createInstrumentById(clapDesc.identifier, 48000.0, 256);
        REQUIRE(inst != nullptr);
        waitLoaded(*host, [&] { return inst->pluginLoadState(); });

        inst->noteOn(60, 0.8f);
        std::vector<float> audio(2 * 256, 0.0f);
        inst->render(audio.data(), 256);
        CHECK(std::abs(audio[0] - 0.1f) < 1e-5f);
        CHECK(inst->latencySamples() == 12);
    }
    SECTION("parameter set is tracked and clones keep the value") {
        auto inst = host->createInstrumentById(clapDesc.identifier, 48000.0, 256);
        REQUIRE(inst != nullptr);
        waitLoaded(*host, [&] { return inst->pluginLoadState(); });

        inst->pluginParamSet(0, 0.75f);
        CHECK(inst->lastTouchedPluginParam() == 0);
        auto cloned = inst->clone();
        REQUIRE(cloned != nullptr);
        waitLoaded(*host, [&] { return cloned->pluginLoadState(); });
        CHECK(std::abs(cloned->pluginParamGet(0) - 0.75f) < 1e-5f);
    }
    SECTION("effect processing mode on a stereo buffer") {
        auto fx = host->createEffectById(clapDesc.identifier, 48000.0, 256);
        REQUIRE(fx != nullptr);
        waitLoaded(*host, [&] { return fx->pluginLoadState(); });

        fx->pluginParamSet(0, 0.25f);
        std::vector<float> fxBuf(2 * 128, 0.8f);
        fx->process(fxBuf.data(), 128);
        CHECK(std::abs(fxBuf[0] - 0.2f) < 1e-5f);
    }
}

TEST_CASE("Plugin host: CLAP native editor lifecycle is best-effort") {
    if (!hasDesktopDisplay()) {
        WARN("No desktop display on this machine; CLAP editor lifecycle skipped");
        return;
    }

    auto cat = std::make_shared<FakeCatalog>();
    const auto clapDesc = makeMockSynthDescriptor();
    cat->addEntry(clapDesc);

    MockClapInstance::EditorCounters counters;
    nota::pluginhost::PluginHostBackendRegistry edRegistry;
    edRegistry.registerBackend(std::make_shared<MockClapHostBackend>(true, &counters));
    auto edHost = nota::pluginhost::createPluginHost(cat, &edRegistry);
    REQUIRE(edHost != nullptr);
    auto edInst = edHost->createInstrumentById(clapDesc.identifier, 48000.0, 256);
    REQUIRE(edInst != nullptr);
    waitLoaded(*edHost, [&] { return edInst->pluginLoadState(); });

    edInst->openEditor();
    CHECK(edInst->editorOpen());
    CHECK(counters.attachCount == 1);
    CHECK(counters.lastParentHandle != nullptr);

    edInst->closeEditor();
    CHECK_FALSE(edInst->editorOpen());
    CHECK(counters.detachCount == 1);

    edInst->openEditor();
    CHECK(edInst->editorOpen());
    CHECK(counters.attachCount == 2);
    edInst->closeEditor();
    CHECK(counters.detachCount == 2);

    edHost->pumpMessageThreadIfNeeded();

#if defined(NOTA_TEST_HAS_X11)
    if (gTrappedX11Errors > 0) {
        WARN("X11: " << gTrappedX11Errors << " async error(s) trapped during the CLAP editor lifecycle "
                     << "(e.g. BadWindow) — window-manager quirk, not a Nota failure; tests keep running");
    }
#endif
}
