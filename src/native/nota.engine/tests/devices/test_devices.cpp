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

TEST_CASE("Devices: Device registration")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }
    registerBuiltinDevices(); // idempotent
    SECTION("devices still registered after second call")
    {
        REQUIRE(builtinDevicesRegistered());
    }
}

TEST_CASE("Devices: FX registration and slugs")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    const auto fxKinds = DeviceRegistry::audioEffectKinds();
    SECTION(std::to_string(kFXCount) + " audio effect kinds registered")
    {
        CHECK(fxKinds.size() == kFXCount);
    }

    for (const int32_t k : fxKinds) {
        DYNAMIC_SECTION("FX " << k)
        {
            const auto slug = audioEffectSlug(k);
            SECTION("fx slug non-empty")
            {
                REQUIRE(!slug.empty());
            }
            SECTION("fx slug round-trip")
            {
                CHECK(audioEffectKindFromSlug(slug) == k);
            }
            auto dev = DeviceRegistry::createAudioEffect(k);
            SECTION("createAudioEffect returns device")
            {
                REQUIRE(dev != nullptr);
                dev->setSampleRate(48000.0, 256);
                std::vector<float> buf(256u * 2u, 0.0f);
                dev->process(buf.data(), 256);
                for (float v : buf) {
                    SECTION("fx render finite")
                    {
                        CHECK(std::isfinite(v));
                    }
                }
            }
        }
    }
}

TEST_CASE("Devices: Instrument registration and slugs")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }
    const auto instKinds = DeviceRegistry::instrumentKinds();

    SECTION(std::to_string(kInstrumentCount) + " instrument kinds registered")
    {
        CHECK(instKinds.size() == kInstrumentCount);
    }

    for (const int32_t k : instKinds) {
        DYNAMIC_SECTION("FX " << k)
        {
            const auto slug = instrumentSlug(k);
            SECTION("instrument slug non-empty")
            {
                REQUIRE(!slug.empty());
            }
            SECTION("instrument slug round-trip")
            {
                CHECK(instrumentKindFromSlug(slug) == k);
            }
            auto inst = DeviceRegistry::createInstrument(k);
            SECTION("createInstrument returns instrument")
            {
                REQUIRE(inst != nullptr);
                inst->setSampleRate(48000.0);
                inst->noteOn(60, 0.8f);
                std::vector<float> buf(256u * 2u, 0.0f);
                inst->render(buf.data(), 256);
                inst->noteOff(60);
                inst->allNotesOff();
                for (float v : buf) {
                    SECTION("instrument render finite")
                    {
                        CHECK(std::isfinite(v));
                    }
                }
            }
        }
    }
}

TEST_CASE("Devices: MIDI effect registration and slugs")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    const auto midiKinds = DeviceRegistry::midiEffectKinds();
    SECTION(std::to_string(kMIDICount) + " MIDI effect kinds registered")
    {
        CHECK(midiKinds.size() == kMIDICount);
    }

    for (const int32_t k : midiKinds) {
        DYNAMIC_SECTION("FX " << k)
        {
            const auto slug = midiEffectSlug(k);
            SECTION("midi effect slug non-empty")
            {
                REQUIRE(!slug.empty());
            }
            SECTION("midi effect slug round-trip")
            {
                CHECK(midiEffectKindFromSlug(slug) == k);
            }
            auto md = DeviceRegistry::createMidiEffect(k);
            SECTION("createMidiEffect returns device")
            {
                REQUIRE(md != nullptr);

                md->setSampleRate(48000.0, 256);
                nota::dsp::MidiEv in[2] = {{0, true, 60, 0.9f, 0.0f}, {128, false, 60, 0.0f, 0.0f}};
                nota::dsp::MidiEv out[32] = {};
                int nOut = 0;
                md->process(in, 2, out, nOut, 32, 256, 0.0, 24000.0, false);
                SECTION("midi process output count bounded")
                {
                    CHECK((nOut >= 0 && nOut <= 32));
                }
                md->reset();
            }
        }
    }
}

TEST_CASE("Devices: Chain audio FX registration and slugs")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }
    const auto chainFxKinds = DeviceRegistry::chainEffectKinds();

    SECTION(std::to_string(kChainFXCount) + " chain audio effect kinds registered (EffectRack excluded)")
    {
        CHECK(chainFxKinds.size() == kChainFXCount);
    }

    // FIXME: we aren't testing the slug?
}

TEST_CASE("Devices: EffectRack registration and slugs")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }
    SECTION("EffectRack excluded from chain effect factory")
    {
        CHECK(DeviceRegistry::createChainEffect(static_cast<int32_t>(AudioEffectKind::EffectRack)) == nullptr);
    }
}

TEST_CASE("Devices: RackDevice")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    auto rackDev = std::make_shared<RackDevice>();
    SECTION("RackDevice implements IRack")
    {
        CHECK(rackDev->asRackCapability() != nullptr);
    }

    const int32_t c0 = rackDev->addChain(-1);
    SECTION("RackDevice adds chain")
    {
        CHECK(c0 == 0);
        CHECK(rackDev->chainCount() == 1);
    }

    const int32_t d0 = rackDev->addChainDevice(c0, static_cast<int32_t>(AudioEffectKind::Delay));
    SECTION("RackDevice adds chain Delay")
    {
        CHECK(d0 == 0);
        CHECK(rackDev->chainDeviceCount(c0) == 1);
    }

    SECTION("RackDevice state round-trip")
    {
        const auto blob = rackDev->getState();
        auto rackDev2 = std::make_shared<RackDevice>();
        rackDev2->setState(blob.data(), static_cast<int32_t>(blob.size()));
        CHECK(rackDev2->chainCount() == 1);
        CHECK(rackDev2->chainDeviceCount(0) == 1);
    }
}

TEST_CASE("Devices: RackInstrument")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }
    auto instRack = std::make_shared<RackInstrument>();
    const int32_t ic0 = instRack->addChain(static_cast<int32_t>(InstrumentKind::Synth));
    SECTION("RackInstrument chain Synth")
    {
        CHECK(ic0 == 0);
        CHECK(instRack->chainInstrumentKind(0) == 0);
    }
    SECTION("RackInstrument never nests inside another rack")
    {
        CHECK((instRack->addChain(static_cast<int32_t>(InstrumentKind::InstrumentRack)) == -1 ||
               instRack->chainInstrument(1) == nullptr));
    }
}

TEST_CASE("Devices: DrumRack")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    auto drumRack = std::make_shared<DrumRack>();
    const int32_t pad0 = drumRack->addChain(static_cast<int32_t>(InstrumentKind::Sampler));
    drumRack->setChainTriggerNote(pad0, 36);
    drumRack->setChainChoke(pad0, 1);
    drumRack->setSampleRate(48000.0);
    drumRack->noteOn(36, 0.9f);
    std::vector<float> out(256u * 2u, 0.0f);
    drumRack->render(out.data(), 256);
    drumRack->allNotesOff();
    SUCCEED("DrumRack noteOn/render/allNotesOff completed"); // we have no returns to test
}

TEST_CASE("Devices: MidiRack")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }
    auto midiRack = std::make_shared<MidiRack>();
    SECTION("MidiRack starts with one chain")
    {
        CHECK(midiRack->chainCount() == 1);
    }
    SECTION("MidiRack adds chain MIDI effect")
    {
        CHECK(midiRack->addChainMidiDevice(0, static_cast<int32_t>(MidiEffectKind::MidiScale)) == 0);
    }
}

TEST_CASE("Devices: Helpers")
{
    registerBuiltinDevices();
    SECTION("devices registered")
    {
        REQUIRE(builtinDevicesRegistered());
    }

    SECTION("twinParamFromV1 global index preserved")
    {
        CHECK(twinParamFromV1(0) == 0);
    }
    SECTION("twinParamFromV1 shifts post-v1 indices")
    {
        CHECK(twinParamFromV1(600) > 600);
    }
    SECTION("Reverb comb wrap self-test passes")
    {
        CHECK(reverbCombWrapSelfTest());
    }
    SECTION("Built-in FX + SIMD self-test passes")
    {
        CHECK(runBuiltinFxSelfTest());
    }
}

} // namespace
