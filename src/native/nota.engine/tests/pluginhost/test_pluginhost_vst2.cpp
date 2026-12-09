// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "fixtures/mock_clap.h"
#include "fixtures/test_plugin_common.h"

#include "nota/core/Utf8Path.h"
#include "nota/dsp/Device.h"
#include "nota/dsp/Instrument.h"
#include "nota/dsp/PluginContracts.h"
#include "nota/dsp/rt/TransportInfo.h"
#include "nota/pluginhost/PluginHostBackendRegistry.h"
#include "nota/pluginhost/PluginHostModule.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "fixtures/x11_error_trap.h"

using namespace nota::plugin_test;

TEST_CASE("Plugin host: VST2 builtin hosting backend registered")
{
    nota::pluginhost::registerBuiltinHostBackends();
    const auto formats = nota::pluginhost::PluginHostBackendRegistry::instance().listFormats();
    bool hasVst2 = false;
    bool hasVst3 = false;
    for (const auto &f : formats) {
        if (f.id == "VST2" && f.isFileBased)
            hasVst2 = true;
        if (f.id == "VST3" && f.isFileBased)
            hasVst3 = true;
    }
    CHECK(hasVst2);
    CHECK(hasVst3);
}

#if defined(NOTA_TEST_VST2_PROBE_DIR)

namespace
{

struct Vst2Probe {
    std::string path;
    nota::dsp::PluginDescriptor desc;
};

std::optional<Vst2Probe> loadVst2Probe()
{
    const std::filesystem::path probeDir(NOTA_TEST_VST2_PROBE_DIR);
    if (!std::filesystem::exists(probeDir))
        return std::nullopt;

    std::string probePath;
    for (const auto &entry : std::filesystem::directory_iterator(probeDir)) {
        probePath = entry.path().string();
        break;
    }
    if (probePath.empty())
        return std::nullopt;

    Vst2Probe probe;
    probe.path = probePath;
    auto &d = probe.desc;
    d.identifier = "VST2-Nota VST2 Probe-1-4e563250";
    d.name = "Nota VST2 Probe";
    d.formatName = "VST2";
    d.format = nota::dsp::PluginFormatKind::Vst2;
    d.fileOrIdentifier = probePath;
    d.uniqueId = 0x4E563250;
    d.isInstrument = true;
    return probe;
}

struct LoadedProbeInstrument {
    std::shared_ptr<FakeCatalog> cat;
    std::shared_ptr<nota::pluginhost::PluginHostImpl> host;
    std::shared_ptr<nota::dsp::Instrument> inst;
};

LoadedProbeInstrument loadProbeInstrument(const Vst2Probe &probe)
{
    LoadedProbeInstrument loaded;
    loaded.cat = std::make_shared<FakeCatalog>();
    loaded.cat->addEntry(probe.desc);
    loaded.host = nota::pluginhost::createPluginHost(loaded.cat);
    loaded.inst = loaded.host->createInstrumentById(probe.desc.identifier, 48000.0, 256);
    REQUIRE(loaded.inst != nullptr);
    waitLoaded(*loaded.host, [&] {
        return loaded.inst->pluginLoadState();
    });
    return loaded;
}

void primeProbeState(nota::dsp::Instrument &inst)
{
    inst.pluginParamSet(1, 0.8f);
    nota::dsp::TransportInfo ti{};
    ti.bpm = 135.0;
    ti.isPlaying = true;
    inst.setTransportInfo(ti);
    inst.noteOn(69, 1.0f);
}

} // namespace

TEST_CASE("Plugin host: VST2 probe parameters and long-block rendering")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    const auto loaded = loadProbeInstrument(*probe);

    SECTION("two parameters are exposed with stable names and ids")
    {
        CHECK(loaded.inst->pluginParamCount() == 2);
        CHECK(loaded.inst->pluginParamName(0) == "Work");
        CHECK(loaded.inst->pluginParamName(1) == "Gain");
        CHECK(loaded.inst->pluginParamIndexOfId("vst2-p1") == 1);
    }
    SECTION("long blocks are split across process calls (1024 > maxBlock 256)")
    {
        primeProbeState(*loaded.inst);

        std::vector<float> audio(2 * 1024, 0.0f);
        loaded.inst->render(audio.data(), 1024);
        float peak = 0.0f;
        for (float s : audio)
            peak = std::max(peak, std::abs(s));
        CHECK(peak > 1e-3f);
    }
}

TEST_CASE("Plugin host: VST2 chunk state and bank programs survive clones")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    auto loaded = loadProbeInstrument(*probe);
    primeProbeState(*loaded.inst);

    const auto saved = loaded.inst->getState();
    auto cloned = loaded.inst->clone();
    REQUIRE(cloned != nullptr);
    waitLoaded(*loaded.host, [&] {
        return cloned->pluginLoadState();
    });

    SECTION("clone preserves the VST2 chunk state")
    {
        CHECK_FALSE(saved.empty());
        CHECK_THAT(cloned->pluginParamGet(1), Catch::Matchers::WithinAbs(0.8f, 1e-5f));
    }
    SECTION("full bank chunks preserve multiple programs across clones")
    {
        auto bankInst = cloned->clone();
        REQUIRE(bankInst != nullptr);
        waitLoaded(*loaded.host, [&] {
            return bankInst->pluginLoadState();
        });

        std::array<float, 256 * 2> scratch{};
        bankInst->programChange(0);
        bankInst->render(scratch.data(), 256);
        bankInst->pluginParamSet(1, 0.8f);

        bankInst->programChange(1);
        bankInst->render(scratch.data(), 256);
        bankInst->pluginParamSet(1, 0.25f);

        auto bankClone = bankInst->clone();
        REQUIRE(bankClone != nullptr);
        waitLoaded(*loaded.host, [&] {
            return bankClone->pluginLoadState();
        });

        CHECK_THAT(bankClone->pluginParamGet(1), Catch::Matchers::WithinAbs(0.25f, 1e-5f));
        bankClone->programChange(0);
        bankClone->render(scratch.data(), 256);
        CHECK_THAT(bankClone->pluginParamGet(1), Catch::Matchers::WithinAbs(0.8f, 1e-5f));
    }
}

TEST_CASE("Plugin host: VST2 MIDI stress preserves trailing note releases")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    auto loaded = loadProbeInstrument(*probe);
    primeProbeState(*loaded.inst);

    auto midiInst = loaded.inst->clone();
    REQUIRE(midiInst != nullptr);
    waitLoaded(*loaded.host, [&] {
        return midiInst->pluginLoadState();
    });

    SECTION("dense blocks (2,600 events) still deliver the trailing noteOff")
    {
        midiInst->noteOn(69, 1.0f);
        for (int32_t i = 0; i < 2600; ++i)
            midiInst->controller(1, 0.5f);
        midiInst->noteOff(69);

        std::array<float, 256 * 2> block{};
        midiInst->render(block.data(), 256);
        block.fill(0.0f);
        midiInst->render(block.data(), 256);
        float maxTail = 0.0f;
        for (float s : block)
            maxTail = std::max(maxTail, std::abs(s));
        CHECK(maxTail < 1e-5f);
    }
    SECTION("queue overflow (>4,096 events) still delivers the trailing noteOff")
    {
        midiInst->noteOn(69, 1.0f);
        for (int32_t i = 0; i < 4500; ++i)
            midiInst->controller(1, 0.25f);
        midiInst->noteOff(69);

        std::array<float, 256 * 2> block{};
        midiInst->render(block.data(), 256);
        block.fill(0.0f);
        midiInst->render(block.data(), 256);
        float overflowTail = 0.0f;
        for (float s : block)
            overflowTail = std::max(overflowTail, std::abs(s));
        CHECK(overflowTail < 1e-5f);
    }
}

TEST_CASE("Plugin host: VST2 raw backend instance processes a dense MIDI batch")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    const auto loaded = loadProbeInstrument(*probe);
    auto vst2Backend = loaded.host->backendRegistry().find("VST2");
    REQUIRE(vst2Backend != nullptr);

    std::string err;
    auto rawVst2 = vst2Backend->createInstance(probe->desc, 48000.0, 256, &err);
    REQUIRE(rawVst2 != nullptr);
    CHECK(err.empty());
    rawVst2->prepare(48000.0, 256);

    std::vector<nota::dsp::HostedMidiEvent> bigBatch(2200);
    bigBatch[0] = {0, 3, {0x90, 69, 100, 0}};
    for (size_t i = 1; i + 1 < bigBatch.size(); ++i)
        bigBatch[i] = {0, 3, {0xB0, 1, 64, 0}};
    bigBatch.back() = {0, 3, {0x80, 69, 0, 0}};

    std::array<float, 256> chL{};
    std::array<float, 256> chR{};
    float *chans[2] = {chL.data(), chR.data()};
    rawVst2->process(chans, 2, 256, bigBatch.data(), static_cast<int32_t>(bigBatch.size()), nullptr);

    chL.fill(0.0f);
    chR.fill(0.0f);
    rawVst2->process(chans, 2, 256, nullptr, 0, nullptr);
    float maxTail = 0.0f;
    for (int32_t f = 0; f < 256; ++f) {
        maxTail = std::max(maxTail, std::abs(chL[static_cast<size_t>(f)]));
        maxTail = std::max(maxTail, std::abs(chR[static_cast<size_t>(f)]));
    }
    CHECK(maxTail < 1e-5f);

    rawVst2->release();
}

TEST_CASE("Plugin host: VST2 editor parameter edits and gestures notify the listener")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    const auto loaded = loadProbeInstrument(*probe);
    auto vst2Backend = loaded.host->backendRegistry().find("VST2");
    REQUIRE(vst2Backend != nullptr);

    std::string err;
    auto rawVst2 = vst2Backend->createInstance(probe->desc, 48000.0, 256, &err);
    REQUIRE(rawVst2 != nullptr);
    CHECK(err.empty());
    rawVst2->prepare(48000.0, 256);

    struct CountingListener final : public nota::pluginhost::IHostedPluginListener {
        int32_t paramCount = 0;
        int32_t lastParamIndex = -1;
        float lastParamValue = -1.0f;
        int32_t gestureBegins = 0;
        int32_t lastBeginIndex = -1;
        int32_t gestureEnds = 0;
        int32_t lastEndIndex = -1;

        void onParameterChanged(int32_t index, float normalizedValue) override
        {
            ++paramCount;
            lastParamIndex = index;
            lastParamValue = normalizedValue;
        }
        void onGestureBegin(int32_t index) override
        {
            ++gestureBegins;
            lastBeginIndex = index;
        }
        void onGestureEnd(int32_t index) override
        {
            ++gestureEnds;
            lastEndIndex = index;
        }
    } listener;

    rawVst2->setListener(&listener);
    CHECK(rawVst2->listener() == &listener);
    rawVst2->beginParamGesture(1);
    rawVst2->paramEditFromEditor(1, 0.42f);
    rawVst2->endParamGesture(1);
    rawVst2->setListener(nullptr);

    CHECK(listener.gestureBegins == 1);
    CHECK(listener.lastBeginIndex == 1);
    CHECK(listener.paramCount == 1);
    CHECK(listener.lastParamIndex == 1);
    CHECK_THAT(listener.lastParamValue, Catch::Matchers::WithinAbs(0.42f, 1e-5f));
    CHECK(listener.gestureEnds == 1);
    CHECK(listener.lastEndIndex == 1);
    CHECK_THAT(rawVst2->paramGet(1), Catch::Matchers::WithinAbs(0.42f, 1e-5f));

    // Le fallback de la classe de base (MockClapInstance) passe aussi par listener().
    MockClapInstance clapInst(probe->desc);
    CountingListener clapListener;
    clapInst.setListener(&clapListener);
    CHECK(clapInst.listener() == &clapListener);
    clapInst.beginParamGesture(0);
    clapInst.paramEditFromEditor(0, 0.33f);
    clapInst.endParamGesture(0);
    clapInst.setListener(nullptr);
    CHECK(clapListener.gestureBegins == 1);
    CHECK(clapListener.paramCount >= 1);
    CHECK(clapListener.gestureEnds == 1);
    CHECK_THAT(clapInst.paramGet(0), Catch::Matchers::WithinAbs(0.33f, 1e-5f));

    rawVst2->release();
}

TEST_CASE("Plugin host: VST2 loads plug-ins from UTF-8 non-ASCII paths")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    const auto loaded = loadProbeInstrument(*probe);
    auto vst2Backend = loaded.host->backendRegistry().find("VST2");
    REQUIRE(vst2Backend != nullptr);

    std::error_code ec;
    const auto utf8Base = std::filesystem::temp_directory_path() / "nota_vst2_host_utf8";
    std::filesystem::remove_all(utf8Base, ec);
    const auto utf8Dir = utf8Base / nota::core::utf8ToPath("VST2_Café_żółć");
    std::filesystem::create_directories(utf8Dir, ec);
    const auto srcPath = nota::core::utf8ToPath(probe->desc.fileOrIdentifier);
    const auto dstPath =
        utf8Dir / nota::core::utf8ToPath("Nota_Café_żółć" + nota::core::pathToUtf8(srcPath.extension()));
    std::filesystem::copy(srcPath, dstPath,
                          std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    REQUIRE(!ec);

    auto utf8Desc = probe->desc;
    utf8Desc.fileOrIdentifier = nota::core::pathToUtf8(dstPath);
    std::string utf8Err;
    auto utf8Inst = vst2Backend->createInstance(utf8Desc, 48000.0, 256, &utf8Err);
    REQUIRE(utf8Inst != nullptr);
    CHECK(utf8Err.empty());
    utf8Inst->prepare(48000.0, 256);

    std::array<float, 256> chL{};
    std::array<float, 256> chR{};
    float *chans[2] = {chL.data(), chR.data()};
    const nota::dsp::HostedMidiEvent on{0, 3, {0x90, 69, 100, 0}};
    utf8Inst->process(chans, 2, 256, &on, 1, nullptr);
    float utf8Peak = 0.0f;
    for (float s : chL)
        utf8Peak = std::max(utf8Peak, std::abs(s));
    CHECK(utf8Peak > 0.01f);
    utf8Inst->release();

    std::filesystem::remove_all(utf8Base, ec);
}

TEST_CASE("Plugin host: VST2 runtime IO_MODIFIED keeps delays and rejects expansion")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    const auto loaded = loadProbeInstrument(*probe);
    auto vst2Backend = loaded.host->backendRegistry().find("VST2");
    REQUIRE(vst2Backend != nullptr);

    std::string ioErr;
    auto ioVst2 = vst2Backend->createInstance(probe->desc, 48000.0, 256, &ioErr);
    REQUIRE(ioVst2 != nullptr);
    CHECK(ioErr.empty());
    ioVst2->prepare(48000.0, 256);

    auto makeIoPayload = [](int32_t inCh, int32_t outCh, int32_t tagDelay) {
        std::array<uint8_t, 16> buf{'N', 'V', '2', 'I'};
        std::memcpy(buf.data() + 4, &inCh, 4);
        std::memcpy(buf.data() + 8, &outCh, 4);
        std::memcpy(buf.data() + 12, &tagDelay, 4);
        return buf;
    };

    SECTION("unchanged layout preserves the tagged delay")
    {
        const auto sameLayout = makeIoPayload(2, 2, 64);
        ioVst2->setState(sameLayout.data(), static_cast<int32_t>(sameLayout.size()));
        CHECK(ioVst2->latencySamples() == 64);
    }
    SECTION("expanded layout is rejected and process stays memory-safe")
    {
        const auto expandedLayout = makeIoPayload(8, 8, 42);
        ioVst2->setState(expandedLayout.data(), static_cast<int32_t>(expandedLayout.size()));
        CHECK(ioVst2->latencySamples() == 123);

        std::array<float, 256> chL{};
        std::array<float, 256> chR{};
        chL.fill(0.5f);
        chR.fill(0.5f);
        float *chans[2] = {chL.data(), chR.data()};
        const nota::dsp::HostedMidiEvent on{0, 3, {0x90, 69, 100, 0}};
        ioVst2->process(chans, 2, 256, &on, 1, nullptr);
        float maxAfterReject = 0.0f;
        for (int32_t f = 0; f < 256; ++f) {
            maxAfterReject = std::max(maxAfterReject, std::abs(chL[static_cast<size_t>(f)]));
            maxAfterReject = std::max(maxAfterReject, std::abs(chR[static_cast<size_t>(f)]));
        }
        CHECK(maxAfterReject == 0.0f);
    }

    ioVst2->release();
}

TEST_CASE("Plugin host: VST2 effect processing mode on a stereo buffer")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    const auto loaded = loadProbeInstrument(*probe);

    auto fx = loaded.host->createEffectById(probe->desc.identifier, 48000.0, 256);
    REQUIRE(fx != nullptr);
    waitLoaded(*loaded.host, [&] {
        return fx->pluginLoadState();
    });

    fx->pluginParamSet(1, 0.25f);
    std::vector<float> fxBuf(2 * 128, 0.8f);
    fx->process(fxBuf.data(), 128);
    CHECK_THAT(fxBuf[0], Catch::Matchers::WithinAbs(0.2f, 1e-3f));
}

TEST_CASE("Plugin host: VST2 native editor lifecycle is best-effort")
{
    const auto probe = loadVst2Probe();
    if (!probe) {
        WARN("VST2 probe plug-in not built on this machine; test skipped");
        return;
    }
    const auto loaded = loadProbeInstrument(*probe);

    if (!hasDesktopDisplay()) {
        WARN("No desktop display on this machine; VST2 editor lifecycle skipped");
        return;
    }

    loaded.inst->openEditor();
    CHECK(loaded.inst->editorOpen());
    loaded.inst->closeEditor();
    CHECK_FALSE(loaded.inst->editorOpen());
    loaded.inst->openEditor();
    CHECK(loaded.inst->editorOpen());
    loaded.inst->closeEditor();
    CHECK_FALSE(loaded.inst->editorOpen());

#if defined(NOTA_TEST_HAS_X11)
    if (gTrappedX11Errors > 0) {
        WARN("X11: " << gTrappedX11Errors << " async error(s) trapped during the VST2 editor lifecycle "
                     << "(e.g. BadWindow) — window-manager quirk, not a Nota failure; tests keep running");
    }
#endif
}

#endif // NOTA_TEST_VST2_PROBE_DIR
