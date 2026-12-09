// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

#include "fixtures/FakeAsioDriver.h"
#include "nota/core/ConfigFile.h"
#include "nota/dsp/rt/ExpressionTypes.h"
#include "nota/dsp/rt/MidiControllerTypes.h"
#include "nota/io/audio/AudioConfigStore.h"
#include "nota/io/audio/AudioDriverRegistry.h"
#include "nota/io/audio/AudioIoTypes.h"
#include "nota/io/audio/NullAudioDriver.h"
#include "nota/io/audio/OutputRouter.h"
#include "nota/io/audio/asio/AsioDriverApi.h"
#include "nota/io/audio/asio/AsioDriverList.h"
#include "nota/io/audio/asio/AsioSampleFormat.h"
#include "nota/io/audio/asio/AsioSession.h"
#include "nota/io/gamepad/GamepadInput.h"
#include "nota/io/gamepad/GamepadTypes.h"
#include "nota/io/gamepad/IGamepadDriver.h"
#include "nota/io/midi/MidiDriverRegistry.h"
#include "nota/io/midi/MidiParser.h"
#include "nota/io/midi/MidiTypes.h"
#include "nota/io/midi/MpeInput.h"
#include "nota/io/midi/NullMidiDriver.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace
{

using namespace nota::io::audio;
using namespace nota::io::audio::asio;
using namespace nota::io::midi;
using namespace nota::io::gamepad;
using nota::test::FakeAsioDriver;

double sampleLsb(SampleType t)
{
    switch (t) {
    case SampleType::Int16LSB:
    case SampleType::Int32LSB16:
        return 1.0 / 32768.0;
    case SampleType::Int32LSB18:
        return 1.0 / 131072.0;
    case SampleType::Int32LSB20:
        return 1.0 / 524288.0;
    case SampleType::Int24LSB:
    case SampleType::Int32LSB24:
        return 1.0 / 8388608.0;
    case SampleType::Int32LSB:
        return 1.0 / 2147483648.0;
    default:
        return 0.0;
    }
}

struct Rig {
    AsioSession session;
    FakeAsioDriver *fake = nullptr;
    bool open(FakeAsioDriver::Config cfg, AsioSession::Options opt = {}, void (*tweak)(FakeAsioDriver &) = nullptr)
    {
        auto d = std::make_unique<FakeAsioDriver>(std::move(cfg));
        fake = d.get();
        if (tweak)
            tweak(*d);
        return session.open(std::move(d), opt);
    }
};

TEST_CASE("IO: Audio Registry")
{
    registerBuiltinAudioDrivers();
    auto &reg = AudioDriverRegistry::instance();
    CHECK(reg.find("null") != nullptr);
    CHECK(reg.defaultDriver() != nullptr);
}

TEST_CASE("IO: Null Audio Driver")
{
    NullAudioDriver nullDrv;
    auto devs = nullDrv.enumerateDevices(false);
    CHECK(devs.size() == 1);
    CHECK(devs[0].uid == "null:out");
    CHECK(nullDrv.effectiveDeviceUid("missing", true) == "null:in");

    SECTION("out")
    {
        auto out = nullDrv.createOutputStream();
        REQUIRE(out);
        OutputStreamConfig cfg;
        cfg.sampleRate = 48000.0;
        cfg.bufferFrames = 512;
        CHECK(out->start([](float *, float *, int32_t) {
        },
                         cfg));
        CHECK(out->isRunning());
        CHECK(out->silentFallback());
        CHECK(out->sampleRate() == 48000.0);
        CHECK(out->bufferFrames() == 512);
        CHECK(out->createCoupledInputStream() == nullptr);
        out->stop();
        CHECK(!out->isRunning());
    }

    SECTION("in")
    {
        auto in = nullDrv.createInputStream();
        REQUIRE(in);
        CHECK(in->start([](const float *, int32_t, int32_t) {
        },
                        0, 44100.0));
        CHECK(in->isRunning());
        CHECK(in->channelCount() == 2);
        CHECK(in->channelName(0) == "Null In 1");
        in->stop();
        CHECK(!in->isRunning());
        CHECK(in->channelCount() == 0);
    }
}

TEST_CASE("IO: Enumerate ASIO Drivers")
{
    (void)enumerateAsioDrivers();
    SUCCEED("enumerateAsioDrivers");
}

TEST_CASE("IO: ASIO Formats")
{
    SECTION("LSB")
    {
        const SampleType types[] = {SampleType::Int16LSB, SampleType::Int24LSB, SampleType::Int32LSB,
                                    SampleType::Float32LSB, SampleType::Float64LSB, SampleType::Int32LSB16, SampleType::Int32LSB18,
                                    SampleType::Int32LSB20, SampleType::Int32LSB24};
        std::vector<float> src{-1.0f, -0.5f, 0.0f, 0.5f, 1.0f};
        for (int i = 0; i < 64; ++i) {
            src.push_back(0.8f * std::sin(static_cast<float>(i) * 0.37f));
        }
        const auto n = static_cast<int32_t>(src.size());
        for (SampleType t : types) {
            DYNAMIC_SECTION("Sample type: " << static_cast<int32_t>(t))
            {
                CHECK(isSupported(t));
                std::vector<uint8_t> raw(static_cast<std::size_t>(n) * 8u);
                std::vector<float> back(static_cast<std::size_t>(n) * 2u, 7.0f);
                fromFloat(src.data(), 1, t, raw.data(), n);
                toFloat(raw.data(), t, back.data(), n, 2);
                for (int32_t i = 0; i < n; ++i) {
                    CHECK(std::fabs(back[static_cast<std::size_t>(i) * 2u] - src[static_cast<std::size_t>(i)]) <=
                          sampleLsb(t) * 1.01 + 1e-7);
                }
                CHECK(back[1] == 7.0f);
            }
        }
    }
    SECTION("MSB and DSD")
    {
        for (SampleType t : {SampleType::Int16MSB, SampleType::Int24MSB, SampleType::Int32MSB, SampleType::Float32MSB,
                             SampleType::Float64MSB, SampleType::Int32MSB16, SampleType::Int32MSB24, SampleType::DSDInt8LSB1,
                             SampleType::DSDInt8MSB1, SampleType::DSDInt8NER8}) {
            DYNAMIC_SECTION("Sample type: " << static_cast<int32_t>(t))
            CHECK(!isSupported(t));
        }
    }
}

TEST_CASE("IO: ASIO Routing Stereo")
{
    for (SampleType t : {SampleType::Int32LSB, SampleType::Float32LSB}) {
        DYNAMIC_SECTION("Sample type " << static_cast<int32_t>(t))
        {
            Rig rig;
            FakeAsioDriver::Config cfg;
            cfg.inputs = 0;
            cfg.outputs = 8;
            cfg.outputType = t;
            AsioSession::Options opt;
            opt.outputPair = 2;
            CHECK(rig.open(cfg, opt));
            rig.session.setRenderCallback([](float *out, float *, int32_t n) {
                for (int32_t i = 0; i < n; ++i) {
                    out[i * 2] = 0.25f;
                    out[i * 2 + 1] = -0.5f;
                }
            });
            CHECK(rig.session.start());
            rig.fake->pump(100);
            const auto &l = rig.fake->written(2);
            const auto &r = rig.fake->written(3);
            CHECK(l.size() == 100u * 64u);
            CHECK(r.size() == l.size());
            for (std::size_t i = 0; i < l.size(); ++i) {
                CHECK(std::fabs(l[i] - 0.25f) <= sampleLsb(t));
                CHECK(std::fabs(r[i] + 0.5f) <= sampleLsb(t));
            }
            for (int32_t ch : {0, 1, 4, 5, 6, 7}) {
                DYNAMIC_SECTION("Channel " << ch)
                {
                    CHECK(!rig.fake->nonZeroBytes(ch));
                }
            }
            CHECK(rig.fake->outputReadyCalls() == 100);
            rig.session.close();
        }
    }
}

TEST_CASE("IO: ASIO Routing Mono")
{
    Rig mono;
    FakeAsioDriver::Config cfg;
    cfg.inputs = 0;
    cfg.outputs = 1;
    CHECK(mono.open(cfg));
    mono.session.setRenderCallback([](float *out, float *, int32_t n) {
        for (int32_t i = 0; i < n; ++i) {
            out[i * 2] = 0.2f;
            out[i * 2 + 1] = 0.6f;
        }
    });
    CHECK(mono.session.start());
    mono.fake->pump(4);
    const auto &m = mono.fake->written(0);
    CHECK(!m.empty());
    CHECK(std::fabs(m.front() - 0.4f) < 1e-6f);
    CHECK(std::fabs(m.back() - 0.4f) < 1e-6f);
}

TEST_CASE("IO: ASIO Routing Cue")
{
    Rig cueRig;
    FakeAsioDriver::Config cfg;
    cfg.inputs = 0;
    cfg.outputs = 6;
    CHECK(cueRig.open(cfg));
    cueRig.session.setRenderCallback([](float *main, float *cue, int32_t n) {
        for (int32_t i = 0; i < n; ++i) {
            main[i * 2] = 0.25f;
            main[i * 2 + 1] = 0.25f;
            cue[i * 2] = -0.5f;
            cue[i * 2 + 1] = -0.5f;
        }
    });
    cueRig.session.setOutputRouting(OutputRouting{0, 2, 4, 2});
    CHECK(cueRig.session.start());
    cueRig.fake->pump(2);
    CHECK(std::fabs(cueRig.fake->written(0).back() - 0.25f) < 1e-6f);
    CHECK(std::fabs(cueRig.fake->written(4).back() + 0.5f) < 1e-6f);
    CHECK(!cueRig.fake->nonZeroBytes(2));
    CHECK(!cueRig.fake->nonZeroBytes(3));
    cueRig.session.setOutputRouting(OutputRouting{0, 2, 6, 2});
    cueRig.fake->pump(1);
    CHECK(std::fabs(cueRig.fake->written(0).back() - 0.25f) < 1e-6f);
    cueRig.session.close();
}

TEST_CASE("IO: ASIO Duplex")
{
    Rig duplex;
    FakeAsioDriver::Config dcfg;

    dcfg.inputs = 4;
    dcfg.outputs = 2;
    dcfg.inputType = SampleType::Int24LSB;
    dcfg.inputSignal = [](int32_t ch, int64_t) {
        return 0.1f * static_cast<float>(ch + 1);
    };
    AsioSession::Options dopt;
    dopt.inputPair = 2;
    CHECK(duplex.open(dcfg, dopt));
    std::vector<char> order;
    float got[4]{};
    int32_t gotChannels = 0;
    const InputCallback inCb = [&](const float *s, int32_t, int32_t channels) {
        order.push_back('i');
        gotChannels = channels;
        for (int32_t c = 0; c < 4; ++c)
            got[c] = c < channels ? s[c] : -1.0f;
    };
    duplex.session.setRenderCallback([&](float *, float *, int32_t) {
        order.push_back('r');
    });
    CHECK(duplex.session.setInputCallback(&inCb));
    CHECK(duplex.session.start());
    duplex.fake->pump(3);
    CHECK((order == std::vector<char>{'i', 'r', 'i', 'r', 'i', 'r'}));
    CHECK(gotChannels == 4);
    CHECK(std::fabs(got[0] - 0.1f) < 1e-6f);
    CHECK(std::fabs(got[3] - 0.4f) < 1e-6f);
    CHECK(duplex.session.setInputCallback(nullptr));
    duplex.fake->pump(1);
    CHECK(order.size() == 7);
    duplex.session.close();
}

void checkSingleResetOnMessage(int32_t selector)
{
    Rig rig;
    REQUIRE(rig.open(FakeAsioDriver::Config{}));
    REQUIRE(rig.session.start());

    CHECK(rig.fake->sendMessage(selector) == 1);
    CHECK(rig.session.pollEvent() == AsioSession::kEventResetRequested);
    CHECK(rig.session.pollEvent() == AsioSession::kEventNone);
}

TEST_CASE("IO: ASIO reset: sample rate refused falls back to 48000")
{
    Rig rig;
    FakeAsioDriver::Config cfg;
    AsioSession::Options opt;
    opt.sampleRate = 96000.0;
    REQUIRE(rig.open(cfg, opt));
    CHECK(rig.session.sampleRateRefused());
    CHECK(rig.session.sampleRate() == 48000.0);
    CHECK(rig.session.start());
}

TEST_CASE("IO: ASIO reset: kResetRequest")
{
    checkSingleResetOnMessage(kResetRequest);
}

TEST_CASE("IO: ASIO reset: kBufferSizeChange")
{
    checkSingleResetOnMessage(kBufferSizeChange);
}

TEST_CASE("IO: ASIO reset: kLatenciesChanged")
{
    checkSingleResetOnMessage(kLatenciesChanged);
}

TEST_CASE("IO: ASIO reset: driver sample rate change")
{
    Rig rig;
    REQUIRE(rig.open(FakeAsioDriver::Config{}));
    REQUIRE(rig.session.start());

    rig.fake->changeSampleRate(44100.0);
    CHECK(rig.session.pollEvent() == AsioSession::kEventResetRequested);
    CHECK(rig.session.driverChangedRate() == 44100.0);

    rig.fake->pump(3);
    CHECK(rig.session.pollEvent() == AsioSession::kEventNone);
}

TEST_CASE("IO: ASIO reset: position discontinuity")
{
    Rig rig;
    REQUIRE(rig.open(FakeAsioDriver::Config{}));
    REQUIRE(rig.session.start());

    rig.fake->pump(3);
    CHECK(rig.session.pollEvent() == AsioSession::kEventNone);

    rig.fake->setPositionStep(64 + 37);
    rig.fake->pump(2);
    CHECK(rig.session.pollEvent() == AsioSession::kEventResetRequested);
}

TEST_CASE("IO: ASIO reset: deferred while driver panel is open")
{
    Rig rig;
    REQUIRE(rig.open(FakeAsioDriver::Config{}));
    REQUIRE(rig.session.start());

    rig.session.setWatchdogTimeout(std::chrono::milliseconds(30));
    rig.fake->setPanelOpen(true);
    rig.fake->sendMessage(kResetRequest);
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    CHECK(rig.session.pollEvent() == AsioSession::kEventNone);

    rig.fake->setPanelOpen(false);
    CHECK(rig.session.pollEvent() == AsioSession::kEventResetRequested);
}

TEST_CASE("IO: ASIO failure: InitFailed")
{
    Rig busy;
    FakeAsioDriver::Config cfg;
    cfg.initFails = true;
    REQUIRE_FALSE(busy.open(cfg));
    CHECK(busy.session.failure() == AsioSession::Failure::InitFailed);
}

TEST_CASE("IO: ASIO failure: UnsupportedFormat (Int32MSB output)")
{
    Rig msb;
    REQUIRE_FALSE(msb.open(FakeAsioDriver::Config{}, {}, [](FakeAsioDriver &d) {
        d.setOutputType(1, SampleType::Int32MSB);
    }));
    CHECK(msb.session.failure() == AsioSession::Failure::UnsupportedFormat);
}

TEST_CASE("IO: ASIO failure: NoOutputs")
{
    Rig none;
    FakeAsioDriver::Config noOut;
    noOut.outputs = 0;
    REQUIRE_FALSE(none.open(noOut));
    CHECK(none.session.failure() == AsioSession::Failure::NoOutputs);
}

TEST_CASE("IO: ASIO failure: driver stops calling back (watchdog)")
{
    Rig silent;
    REQUIRE(silent.open(FakeAsioDriver::Config{}));
    silent.session.setWatchdogTimeout(std::chrono::milliseconds(40));
    REQUIRE(silent.session.start());

    silent.fake->setStopsCallingBack(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    CHECK(silent.session.pollEvent() == AsioSession::kEventDriverFailed);
    silent.session.close();
}

TEST_CASE("IO: ASIO failure: Timeout (render callback wedged)")
{
    AsioSession stuck;
    auto drv = std::make_unique<FakeAsioDriver>(FakeAsioDriver::Config{});
    FakeAsioDriver *fake = drv.get();
    REQUIRE(stuck.open(std::move(drv), {}));

    std::atomic<bool> inRender{false};
    std::atomic<bool> release{false};
    stuck.setRenderCallback([&](float *out, float *, int32_t n) {
        inRender.store(true);
        while (!release.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::fill(out, out + static_cast<std::size_t>(n) * 2u, 0.5f);
    });
    REQUIRE(stuck.start());

    std::thread audio([fake] {
        fake->pump(1);
    });
    while (!inRender.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    stuck.close();
    CHECK(stuck.wedged()); // CHECK and not REQUIRE: we don't want the thread to be killed by an exception
    release.store(true);
    audio.join();

    REQUIRE_FALSE(fake->written(0).empty());
    CHECK(fake->written(0).front() == 0.5f);

    REQUIRE_FALSE(stuck.open(std::make_unique<FakeAsioDriver>(FakeAsioDriver::Config{}), {}));
    CHECK(stuck.failure() == AsioSession::Failure::Timeout);
}

struct TempDataDir {
    std::string saved;
    std::filesystem::path dir;

    TempDataDir()
    {
        namespace fs = std::filesystem;
        saved = nota::core::cfgfile::dataDirOverride();
        std::error_code ec;
        dir = fs::temp_directory_path(ec) /
              ("nota-test-io-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        nota::core::cfgfile::setDataDirOverride(dir.string());
    }

    ~TempDataDir()
    {
        std::error_code ec;
        nota::core::cfgfile::setDataDirOverride(saved);
        std::filesystem::remove_all(dir, ec);
    }
};

TEST_CASE("IO: Config store: AudioConfig round-trip")
{
    TempDataDir tmp;

    AudioConfig ac;
    ac.outputDeviceUid = "dev-out";
    ac.inputDeviceUid = "dev-in";
    ac.sampleRate = 96000.0;
    ac.bufferFrames = 128;
    ac.asioDriverClsid = "{11111111-2222-3333-4444-555555555555}";
    ac.asioDriverName = "Fake ASIO";
    ac.asioOutputPair = 4;
    ac.asioInputPair = 2;
    saveAudioConfig(ac);
    const AudioConfig ab = loadAudioConfig();

    SECTION("device UIDs preserved")
    {
        CHECK(ab.outputDeviceUid == "dev-out");
        CHECK(ab.inputDeviceUid == "dev-in");
    }
    SECTION("sample rate and buffer size preserved")
    {
        CHECK(ab.sampleRate == 96000.0);
        CHECK(ab.bufferFrames == 128);
    }
    SECTION("ASIO output/input pairs preserved")
    {
        CHECK(ab.asioOutputPair == 4);
        CHECK(ab.asioInputPair == 2);
    }
}

TEST_CASE("IO: Config store: MidiConfig round-trip")
{
    TempDataDir tmp;

    MidiConfig mc;
    mc.disabledInputUids = {"1234", "abcd"};
    mc.mpe = false;
    mc.mpeBendRange = 24;
    saveMidiConfig(mc);
    const MidiConfig mb = loadMidiConfig();

    SECTION("disabled input UIDs preserved")
    {
        CHECK(mb.disabledInputUids == mc.disabledInputUids);
    }
    SECTION("MPE flag preserved")
    {
        CHECK_FALSE(mb.mpe);
    }
    SECTION("MPE bend range preserved")
    {
        CHECK(mb.mpeBendRange == 24);
    }
}

struct MpeRecorder final : MpeInput::Sink {
    int notesOn = 0;
    int notesOff = 0;
    float lastBend = 0.0f;
    float lastPressure = 0.0f;
    float lastSustain = 0.0f;

    void mpeNoteOn(int32_t, float) override
    {
        ++notesOn;
    }
    void mpeNoteOff(int32_t) override
    {
        ++notesOff;
    }
    void mpeExpression(int32_t, int32_t dim, float v) override
    {
        if (dim == nota::dsp::ExprBend)
            lastBend = v;
        else if (dim == nota::dsp::ExprPressure)
            lastPressure = v;
    }
    void mpeController(int32_t ctl, float v) override
    {
        if (ctl == nota::dsp::kCtlSustain)
            lastSustain = v;
    }
};

TEST_CASE("IO: MIDI: null driver and registry")
{
    registerBuiltinMidiDrivers();
    SECTION("null driver registered")
    {
        CHECK(MidiDriverRegistry::instance().find("null") != nullptr);
    }

    NullMidiDriver nullMidi;
    auto in = nullMidi.createInput();
    auto out = nullMidi.createOutput();
    REQUIRE(in != nullptr);
    REQUIRE(out != nullptr);

    SECTION("null input opens and closes")
    {
        CHECK(in->open([](int32_t, int32_t, int32_t, int32_t, int32_t) {
        },
                       {}));
        in->close();
    }
    SECTION("null output rejects empty name")
    {
        CHECK_FALSE(out->open(""));
    }
    SECTION("null output opens a named port")
    {
        CHECK(out->open("loop"));
    }
    SECTION("null output rejects empty send")
    {
        REQUIRE(out->open("loop"));
        CHECK_FALSE(out->send(nullptr, 0));
    }
}

TEST_CASE("IO: MIDI: MidiParser")
{
    MidiParser parser;
    int notes = 0;
    int sysexLen = 0;
    const uint8_t stream[] = {0x90, 60, 100, 64, 90, 0xF0, 0x7E, 0xF8, 0x06, 0x01, 0xF7};
    parser.feed(
        stream, sizeof(stream),
        [&](int status, int, int, int) {
            if (status == 0x90)
                ++notes;
        },
        [&](const uint8_t *, int32_t len) {
            sysexLen = len;
        });

    SECTION("note-on messages parsed")
    {
        CHECK(notes == 2);
    }
    SECTION("sysex length reported")
    {
        CHECK(sysexLen == 5);
    }
}

TEST_CASE("IO: MIDI: MpeInput")
{
    MpeInput mpe;
    mpe.configure(true, 48);
    MpeRecorder rec;

    mpe.message(0xE0, 1, 0x7F, 0x7F, rec); // pitch bend max
    mpe.message(0xD0, 1, 64, 0, rec);      // channel pressure
    mpe.message(0x90, 1, 60, 127, rec);    // note-on
    mpe.message(0xB0, 1, 64, 127, rec);    // sustain

    SECTION("note-on forwarded")
    {
        CHECK(rec.notesOn == 1);
    }
    SECTION("pitch bend scaled to bend range")
    {
        CHECK(rec.lastBend > 47.0f);
    }
    SECTION("channel pressure forwarded")
    {
        CHECK(rec.lastPressure > 0.49f);
    }
    SECTION("sustain controller forwarded")
    {
        CHECK(rec.lastSustain == 1.0f);
    }
    SECTION("note-off with velocity 0")
    {
        mpe.message(0x90, 1, 60, 0, rec);
        CHECK(rec.notesOff == 1);
    }
}

class MockGamepadDriver final : public IGamepadDriver
{
  public:
    std::string_view id() const noexcept override
    {
        return "mock";
    }
    std::string_view displayName() const noexcept override
    {
        return "Mock Pad";
    }
    bool start(GamepadSink &sink) override
    {
        sink_ = &sink;
        sink_->onPadsChanged({GamepadDeviceInfo{"mock-1", "Mock Controller"}});
        sink_->onAxisValue(0, GamepadAxis::LeftX, 127);
        sink_->onAxisValue(0, GamepadAxis::RightTrigger, 80);
        sink_->onButtonEdge(0, 1, true);
        sink_->onButtonEdge(0, GamepadButton::DpadUp, false);
        return true;
    }
    void stop() override
    {
        if (sink_)
            sink_->onPadsChanged({});
        sink_ = nullptr;
    }

  private:
    GamepadSink *sink_ = nullptr;
};

TEST_CASE("IO: Gamepad")
{
    auto drv = std::make_unique<MockGamepadDriver>();
    GamepadInput gp(std::move(drv));
    gp.start();
    CHECK(gp.padCount() == 1);
    const char *uid = nullptr;
    const char *name = nullptr;
    gp.padInfo(0, &uid, &name);
    CHECK(std::string(uid) == "mock-1");
    CHECK(std::string(name) == "Mock Controller");

    SECTION("Buttons and Pad")
    {
        GamepadButtonEvent ev[4]{};
        const int32_t n = gp.pollEvents(ev, 4);
        CHECK(n == 2);
        CHECK(ev[0].pressed == 1);
        CHECK(ev[0].buttonId == 1);
        CHECK(ev[0].pad == 0);
        CHECK(ev[1].pressed == 0);
        CHECK(ev[1].buttonId == GamepadButton::DpadUp);
    }

    SECTION("Axis")
    {
        int32_t axes[GamepadAxis::Count]{};
        CHECK(gp.axisValues(0, axes, GamepadAxis::Count) == GamepadAxis::Count);
        CHECK(axes[GamepadAxis::LeftX] == 127);
        CHECK(axes[GamepadAxis::LeftY] == 64);
        CHECK(axes[GamepadAxis::RightTrigger] == 80);
    }

    gp.stop();
    CHECK(gp.padCount() == 0);
}

} // namespace
