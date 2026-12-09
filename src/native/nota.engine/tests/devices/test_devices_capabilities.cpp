// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.
//
// Tests for nota::devices module: registration, slugs, capabilities, racks & DSP self-tests.

#include "nota/devices/DeviceIds.h"
#include "nota/devices/Register.h"
#include "nota/devices/racks/DrumRack.h"
#include "nota/devices/racks/MidiRack.h"
#include "nota/devices/racks/RackDevice.h"
#include "nota/devices/racks/RackInstrument.h"
#include "nota/dsp/DeviceRegistry.h"
#include "nota/dsp/MidiTypes.h"
#include "nota/dsp/capabilities/IMosaicInstrument.h"
#include "nota/dsp/capabilities/IRhythmInstrument.h"
#include "nota/dsp/capabilities/ISampleInstrument.h"
#include "nota/dsp/capabilities/ISlotAnnotationDevice.h"
#include "nota/dsp/capabilities/IWavetableInstrument.h"
#include "nota/media/SampleBuffer.h"
#include <nota/math/Constants.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace
{

using namespace nota::devices;
using nota::dsp::DeviceRegistry;
namespace caps = nota::dsp::capabilities;

static constexpr int kFXCount = 28u;
static constexpr int kInstrumentCount = 19u;
static constexpr int kChainFXCount = 27u;
static constexpr int kMIDICount = 7u;

TEST_CASE("Devices: Capabilities: ISlotAnnotationDevice (Eq)")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    auto eq = DeviceRegistry::createAudioEffect(static_cast<int32_t>(AudioEffectKind::Eq));
    REQUIRE(eq != nullptr);
    auto *ann = dynamic_cast<caps::ISlotAnnotationDevice *>(eq.get());
    REQUIRE(ann != nullptr);
    SECTION("Eq exposes 8 slot annotations")
    {
        CHECK(ann->slotAnnotationCount() == 8);
    }
    ann->setSlotAnnotationText(0, "Body", "Warm low shelf");
    SECTION("Eq slot label preserved")
    {
        CHECK(ann->slotAnnotationLabel(0) == "Body");
    }
    SECTION("Eq slot note preserved")
    {
        CHECK(ann->slotAnnotationNote(0) == "Warm low shelf");
    }
    SECTION("Eq annotation survives state round-trip")
    {
        const auto state = eq->getState();
        auto eq2 = DeviceRegistry::createAudioEffect(static_cast<int32_t>(AudioEffectKind::Eq));
        eq2->setState(state.data(), static_cast<int32_t>(state.size()));
        auto *ann2 = dynamic_cast<caps::ISlotAnnotationDevice *>(eq2.get());
        REQUIRE(ann2 != nullptr);
        CHECK(ann2->slotAnnotationLabel(0) == "Body");
    }
}

TEST_CASE("Devices: Capabilities: IMosaicInstrument")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    setMosaicRoot("samples", "/tmp/nonexistent-samples");
    auto mos = DeviceRegistry::createInstrument(static_cast<int32_t>(InstrumentKind::Mosaic));
    auto *mcap = dynamic_cast<caps::IMosaicInstrument *>(mos.get());
    REQUIRE(mcap != nullptr);
    mcap->setProgram("mosaic 1\n");
    SECTION("Mosaic stores program text")
    {
        CHECK(!mcap->programText().empty());
    }
}

TEST_CASE("Devices: Capabilities: ISampleInstrument (Sampler & GrainSynth)")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    auto buf = std::make_shared<nota::media::SampleBuffer>();
    buf->channels = 1;
    buf->frames = 512;
    buf->sourceSampleRate = 48000.0;
    buf->samples.assign(512u, 0.25f);
    buf->buildPeakTable();

    auto smp = DeviceRegistry::createInstrument(static_cast<int32_t>(InstrumentKind::Sampler));
    REQUIRE(smp != nullptr);
    auto *cap = dynamic_cast<caps::ISampleInstrument *>(smp.get());
    REQUIRE(cap != nullptr);

    cap->setSample(buf, 62, true);
    SECTION("Sampler capability round-trip")
    {
        CHECK(cap->sample() == buf);
        CHECK(cap->rootNote() == 62);
        CHECK(cap->loopEnabled());
    }

    auto gr = DeviceRegistry::createInstrument(static_cast<int32_t>(InstrumentKind::GrainSynth));
    REQUIRE(gr != nullptr);
    auto *gcap = dynamic_cast<caps::ISampleInstrument *>(gr.get());
    SECTION("GrainSynth exposes ISampleInstrument")
    {
        REQUIRE(gcap != nullptr);
    }
    gcap->setSample(buf, 64, false);
    SECTION("Grain capability round-trip")
    {
        CHECK(gcap->sample() == buf);
        CHECK(gcap->rootNote() == 64);
        CHECK_FALSE(gcap->loopEnabled());
    }
}

TEST_CASE("Devices: Capabilities: IWavetableInstrument")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    auto wt = DeviceRegistry::createInstrument(static_cast<int32_t>(InstrumentKind::WavetableSynth));
    REQUIRE(wt != nullptr);
    auto *wcap = dynamic_cast<caps::IWavetableInstrument *>(wt.get());
    REQUIRE(wcap != nullptr);

    std::vector<float> sine(static_cast<size_t>(nota::dsp::WavetableAsset::kSize), 0.0f);
    for (size_t i = 0; i < sine.size(); ++i)
        sine[i] = std::sin(2.0f * nota::math::pi<float> * static_cast<float>(i) / static_cast<float>(sine.size()));
    std::shared_ptr<const nota::dsp::WavetableAsset> asset;
    const auto rc = nota::dsp::WavetableAsset::buildFromFrames(
        sine.data(), 1, "TestSine", nota::dsp::WavetableAsset::SingleCycle, asset);
    SECTION("build WavetableAsset")
    {
        CHECK(rc == nota::dsp::WavetableAsset::Ok);
        CHECK(asset != nullptr);
    }

    wcap->setWavetable(0, asset);
    SECTION("Wavetable set and selected")
    {
        CHECK(wcap->wavetable(0) == asset);
        CHECK(wcap->usesCustomWavetable(0));
    }
    SECTION("Wavetable state serialized")
    {
        const auto state = wcap->serializeState(true);
        CHECK_FALSE(state.empty());
    }
}

TEST_CASE("Devices: Capabilities: IRhythmInstrument")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    auto rh = DeviceRegistry::createInstrument(static_cast<int32_t>(InstrumentKind::RhythmMachine));
    REQUIRE(rh != nullptr);
    auto *rcap = dynamic_cast<caps::IRhythmInstrument *>(rh.get());
    REQUIRE(rcap != nullptr);
    SECTION("Rhythm exposes IRhythmInstrument")
    {
        CHECK(rcap->rhythmVoiceCount() == 8);
    }

    rcap->setKitName("Factory 909");
    SECTION("Rhythm kit name set")
    {
        CHECK(rcap->kitName() == "Factory 909");
    }

    const int32_t devIdx = rcap->addVoiceDevice(0, static_cast<int32_t>(AudioEffectKind::Eq));
    SECTION("Rhythm voice FX created via DeviceRegistry")
    {
        CHECK(devIdx == 0);
        CHECK(rcap->voiceDeviceCount(0) == 1);
        CHECK(rcap->voiceDevice(0, 0) != nullptr);
    }

    const int32_t mapIdx = rcap->addMacroMapping(0, 0, 0, 2, 100.0f, 5000.0f);
    caps::RhythmMacroMap m{};
    SECTION("Rhythm macro mapping round-trip")
    {
        CHECK(mapIdx == 0);
        CHECK(rcap->macroMapping(0, m));
        CHECK(m.device == 0);
        CHECK(m.param == 2);
    }

    SECTION("Rhythm voice FX removed")
    {
        CHECK(rcap->removeVoiceDevice(0, 0));
        CHECK(rcap->voiceDeviceCount(0) == 0);
    }
}

} // namespace
