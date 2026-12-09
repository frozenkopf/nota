// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

#include "nota/media/AudioCodecRegistry.h"
#include "nota/media/AudioCodecTypes.h"
#include "nota/media/AudioFile.h"
#include "nota/media/AudioImport.h"
#include "nota/media/IAudioDecoder.h"
#include "nota/media/SampleAnalysis.h"
#include "nota/media/SampleBuffer.h"
#include "nota/media/StreamingAudioSource.h"
#include "nota/media/Warp.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <nota/math/Constants.h>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace
{

class MockDecoder final : public nota::media::IAudioDecoder
{
  public:
    bool open(const std::string &path) override
    {
        open_ = !path.empty();
        pos_ = 0;
        info_ = {2, 48000.0, 4800, nota::media::SampleFormat::Float32, true, "mockfmt"};
        return open_;
    }
    void close() noexcept override
    {
        open_ = false;
    }
    bool isOpen() const noexcept override
    {
        return open_;
    }
    nota::media::AudioStreamInfo info() const noexcept override
    {
        return info_;
    }
    bool seekToFrame(int64_t frame) override
    {
        pos_ = std::clamp<int64_t>(frame, 0, info_.totalFrames);
        return true;
    }
    int64_t readFrames(int64_t maxFrames, float *out) override
    {
        if (!open_ || !out || maxFrames <= 0)
            return 0;
        const int64_t n = std::min(maxFrames, info_.totalFrames - pos_);
        for (int64_t i = 0; i < n; ++i) {
            out[i * 2] = 0.25f;
            out[i * 2 + 1] = -0.25f;
        }
        pos_ += n;
        return n;
    }

  private:
    bool open_ = false;
    int64_t pos_ = 0;
    nota::media::AudioStreamInfo info_{};
};

TEST_CASE("Media: Registry and Mock Decoder")
{
    auto &reg = nota::media::AudioCodecRegistry::instance();
    CHECK(reg.supportsDecodeExtension(".WAV"));
    CHECK(reg.supportsDecodeExtension("song.flac"));
    CHECK(reg.supportsDecodeExtension("mp3"));
    CHECK(reg.supportsEncodeFormat("wav"));
    CHECK(reg.supportsEncodeFormat("flac"));
    CHECK(reg.supportsEncodeFormat("mp3"));
    CHECK(!reg.supportsDecodeExtension("ogg"));

    nota::media::AudioCodecDescriptor mockDesc;
    mockDesc.formatId = "mockfmt";
    mockDesc.displayName = "Mock Test Format";
    mockDesc.extensions = {"mck"};
    mockDesc.canDecode = true;
    reg.registerDecoder(mockDesc, [] {
        return std::make_unique<MockDecoder>();
    });
    CHECK(reg.supportsDecodeExtension("path/to/AUDIO.MCK"));

    auto buf = nota::media::decodeAudioFile("/virtual/sample.MCK");
    CHECK(buf != nullptr);
    CHECK(buf->frames == 4800);
    CHECK(buf->channels == 2);
    CHECK(std::fabs(buf->at(10, 0) - 0.25f) < 1e-6f);
    CHECK(std::fabs(buf->at(10, 1) + 0.25f) < 1e-6f);
}

namespace fs = std::filesystem;
struct CodecTestFixture {
    fs::path tmpDir;
    int32_t totalFrames;
    static constexpr int32_t kSampleRate = 44100;
    nota::media::AudioCodecRegistry &reg;
    std::vector<float> stereo;

    CodecTestFixture()
        : reg(nota::media::AudioCodecRegistry::instance())
    {
        stereo = makeMusicalTestSignal(kSampleRate, 6.0, 120.0);
        totalFrames = static_cast<int32_t>(stereo.size() / 2);
    }
    ~CodecTestFixture()
    {
        fs::remove_all(tmpDir);
    }
    std::vector<float> makeMusicalTestSignal(double sr, double seconds, double bpm)
    {
        const int64_t frames = static_cast<int64_t>(sr * seconds);
        const int64_t beatSamples = static_cast<int64_t>(sr * 60.0 / bpm);
        std::vector<float> pcm(static_cast<size_t>(frames) * 2, 0.0f);
        for (int64_t i = 0; i < frames; ++i) {
            const float t = static_cast<float>(static_cast<double>(i) / sr);
            const int64_t inBeat = i % beatSamples;
            const float beatPhase = static_cast<float>(inBeat) / static_cast<float>(sr);
            const float chordEnv = std::exp(-beatPhase * 8.0f);
            const float hitEnv = inBeat < static_cast<int64_t>(sr * 0.015)
                                     ? (1.0f - static_cast<float>(inBeat) / static_cast<float>(sr * 0.015))
                                     : 0.0f;
            const float chord = chordEnv * (0.25f * std::sin(nota::math::tau<float> * 261.63f * t) +
                                            0.20f * std::sin(nota::math::tau<float> * 329.63f * t) +
                                            0.18f * std::sin(nota::math::tau<float> * 392.00f * t));
            const float hit = 0.35f * hitEnv * std::sin(nota::math::tau<float> * 110.0f * t);
            const float sig = chord + hit;
            pcm[static_cast<size_t>(i) * 2] = sig * 0.85f;
            pcm[static_cast<size_t>(i) * 2 + 1] = sig * 0.65f;
        }
        return pcm;
    }
};

TEST_CASE("Media: Codec .wav")
{
    CodecTestFixture fixture;

    const fs::path path = fixture.tmpDir / "test_24.wav";
    SECTION("Encode")
    {
        nota::media::AudioEncodeConfig cfg;
        cfg.channels = 2;
        cfg.sampleRate = fixture.kSampleRate;
        cfg.bitsPerSample = 24;
        auto enc = fixture.reg.openEncoder("wav", path.string(), cfg);
        CHECK(enc != nullptr);
        CHECK(enc->writeFrames(fixture.stereo.data(), fixture.totalFrames));
        CHECK(enc->close());
    }
    SECTION("Decode")
    {
        auto wavBuf = nota::media::decodeAudioFile(path.string());
        CHECK((wavBuf && wavBuf->frames == fixture.totalFrames && wavBuf->channels == 2));
        CHECK((wavBuf->hasPeakTable() && wavBuf->hasRmsTable()));
        wavBuf.reset();
    }
    std::vector<float> page(8192 * 2);
    SECTION("Compare sequential and random page reads with a full gapless decode")
    {
        auto wavBuf = nota::media::decodeAudioFile(path.string());
        CHECK((wavBuf && wavBuf->frames == fixture.totalFrames && wavBuf->channels == 2));
        CHECK((wavBuf->hasPeakTable() && wavBuf->hasRmsTable()));

        auto wavDecoder = fixture.reg.openDecoder(path.string());
        CHECK(wavDecoder != nullptr);

        for (const int64_t frame :
             {int64_t{0}, int64_t{8192}, int64_t{16384}, int64_t{100000}, int64_t{32768}, int64_t{40960}}) {
            CHECK(wavDecoder->seekToFrame(frame));
            CHECK(wavDecoder->readFrames(8192, page.data()) == 8192);
            for (int64_t i = 0; i < 8192 * 2; ++i)
                CHECK(
                    std::fabs(page[static_cast<size_t>(i)] - wavBuf->samples[static_cast<size_t>(frame * 2 + i)]) < 1e-6f);
        }
        wavDecoder.reset();
        wavBuf.reset();
    }

    SECTION("Streaming round-trip")
    {
        auto wavBuf = nota::media::decodeAudioFile(path.string());
        CHECK((wavBuf && wavBuf->frames == fixture.totalFrames && wavBuf->channels == 2));
        CHECK((wavBuf->hasPeakTable() && wavBuf->hasRmsTable()));

        nota::media::AudioDecodeOptions streamOpts;
        streamOpts.policy = nota::media::SampleLoadPolicy::StreamAlways;
        auto streamBuf = nota::media::decodeAudioFile(path.string(), streamOpts);
        CHECK((streamBuf && streamBuf->isStreaming()));
        float sl = 0.0f, sr = 0.0f;
        streamBuf->source->primeAround(fixture.kSampleRate * 2);
        streamBuf->readStereo(fixture.kSampleRate * 2, sl, sr);
        CHECK(std::fabs(sl - wavBuf->at(fixture.kSampleRate * 2, 0)) < 1e-4f);

        // Incremental import job
        auto job = nota::media::AudioImportJob::open(path.string());
        CHECK(job != nullptr);
        while (!job->done()) {
            const int32_t rc = job->step(16384);
            CHECK(rc >= 0);
        }
        CHECK((job->buffer() && job->decodedFrames() == fixture.totalFrames));

        // A cached preview must finish with measured peaks and RMS while staying streamed.
        auto seeded = nota::media::AudioImportJob::open(path.string(), 0.0, streamOpts);
        CHECK(seeded != nullptr);
        const auto &measured = job->buffer();
        std::vector<float> preview(measured->peakTable.size(), 0.0f);
        CHECK(seeded->seedPeakTable(preview.data(), static_cast<int64_t>(preview.size())));
        while (!seeded->done())
            CHECK(seeded->step(10000) >= 0);
        const auto &finished = seeded->buffer();
        CHECK((finished && finished->isStreaming() && finished->frames == fixture.totalFrames));
        CHECK(finished->peakTable == measured->peakTable);
        CHECK(finished->rmsTable == measured->rmsTable);
        const auto syncReads = finished->source->runtimeStats().pagesServedSync;
        CHECK(seeded->peaks(page.data(), 2048) == 2048);
        CHECK(finished->source->runtimeStats().pagesServedSync == syncReads);
        seeded.reset();
        // Drop shared streaming buffer before removing temp files
        streamBuf.reset();
        wavBuf.reset();
    }

    SECTION("Tempo + analysis")
    {
        auto wavBuf = nota::media::decodeAudioFile(path.string());
        CHECK((wavBuf && wavBuf->frames == fixture.totalFrames && wavBuf->channels == 2));
        CHECK((wavBuf->hasPeakTable() && wavBuf->hasRmsTable()));

        // Incremental import job
        auto job = nota::media::AudioImportJob::open(path.string());
        CHECK(job != nullptr);
        while (!job->done()) {
            const int32_t rc = job->step(16384);
            CHECK(rc >= 0);
        }
        CHECK((job->buffer() && job->decodedFrames() == fixture.totalFrames));
        const double bpm = job->detectTempo();
        CHECK((bpm >= 118.0 && bpm <= 122.0));
        const auto features = nota::media::analyzeSample(*wavBuf, wavBuf->frames);
        CHECK((features.bpm >= 118.0 && features.bpm <= 122.0));
        CHECK(features.keyTonic == 0); // C
        wavBuf.reset();
    }
}

TEST_CASE("Media: Codec .flac")
{
    CodecTestFixture fixture;

    const fs::path path = fixture.tmpDir / "test_16_dither.flac";
    SECTION("Encode")
    {
        nota::media::AudioEncodeConfig cfg;
        cfg.channels = 2;
        cfg.sampleRate = fixture.kSampleRate;
        cfg.bitsPerSample = 16;
        cfg.dither = true;
        auto enc = fixture.reg.openEncoder("flac", path.string(), cfg);
        CHECK(enc != nullptr);
        CHECK(enc->writeFrames(fixture.stereo.data(), fixture.totalFrames));
        CHECK(enc->close());
    }
    SECTION("Decode")
    {
        auto flacBuf = nota::media::decodeAudioFile(path.string());
        CHECK((flacBuf && flacBuf->frames == fixture.totalFrames && flacBuf->channels == 2));
        flacBuf.reset();
    }
    SECTION("Compare sequential and random page reads with a full gapless decode")
    {
        auto flacBuf = nota::media::decodeAudioFile(path.string());
        CHECK((flacBuf && flacBuf->frames == fixture.totalFrames && flacBuf->channels == 2));

        auto flacDecoder = fixture.reg.openDecoder(path.string());
        CHECK(flacDecoder != nullptr);
        std::vector<float> page(8192 * 2);
        for (const int64_t frame :
             {int64_t{0}, int64_t{8192}, int64_t{16384}, int64_t{100000}, int64_t{32768}, int64_t{40960}}) {
            CHECK(flacDecoder->seekToFrame(frame));
            CHECK(flacDecoder->readFrames(8192, page.data()) == 8192);
            for (int64_t i = 0; i < 8192 * 2; ++i)
                CHECK(
                    std::fabs(page[static_cast<size_t>(i)] - flacBuf->samples[static_cast<size_t>(frame * 2 + i)]) < 1e-6f);
        }
        flacDecoder.reset();
        flacBuf.reset();
    }
}

TEST_CASE("Media: Codec .mp3")
{
    CodecTestFixture fixture;

    const fs::path path = fixture.tmpDir / "test_320.mp3";
    SECTION("Encode")
    {
        nota::media::AudioEncodeConfig cfg;
        cfg.channels = 2;
        cfg.sampleRate = fixture.kSampleRate;
        cfg.bitrateKbps = 320;
        auto enc = fixture.reg.openEncoder("mp3", path.string(), cfg);
        CHECK(enc != nullptr);
        CHECK(enc->writeFrames(fixture.stereo.data(), fixture.totalFrames));
        CHECK(enc->close());
    }
    SECTION("Decode")
    {
        auto mp3Buf = nota::media::decodeAudioFile(path.string());
        CHECK((mp3Buf && mp3Buf->frames > fixture.totalFrames - 4096 && mp3Buf->channels == 2));
        mp3Buf.reset();
    }
    SECTION("Compare sequential and random page reads with a full gapless decode")
    {
        auto mp3Buf = nota::media::decodeAudioFile(path.string());
        CHECK((mp3Buf && mp3Buf->frames > fixture.totalFrames - 4096 && mp3Buf->channels == 2));

        auto mp3Decoder = fixture.reg.openDecoder(path.string());
        CHECK(mp3Decoder != nullptr);
        std::vector<float> page(8192 * 2);
        for (const int64_t frame :
             {int64_t{0}, int64_t{8192}, int64_t{16384}, int64_t{100000}, int64_t{32768}, int64_t{40960}}) {
            CHECK(mp3Decoder->seekToFrame(frame));
            CHECK(mp3Decoder->readFrames(8192, page.data()) == 8192);
            for (int64_t i = 0; i < 8192 * 2; ++i)
                CHECK(
                    std::fabs(page[static_cast<size_t>(i)] - mp3Buf->samples[static_cast<size_t>(frame * 2 + i)]) < 1e-6f);
        }
        mp3Decoder.reset();
        mp3Buf.reset();
    }
}

TEST_CASE("Media: ClipWarpStream offline/RT render check (Complex + RePitch)")
{
    CodecTestFixture fixture;

    const fs::path path = fixture.tmpDir / "test_24.wav";
    SECTION("Encode test .wav")
    {
        nota::media::AudioEncodeConfig cfg;
        cfg.channels = 2;
        cfg.sampleRate = fixture.kSampleRate;
        cfg.bitsPerSample = 24;
        auto enc = fixture.reg.openEncoder("wav", path.string(), cfg);
        CHECK(enc != nullptr);
        CHECK(enc->writeFrames(fixture.stereo.data(), fixture.totalFrames));
        CHECK(enc->close());
    }
    SECTION("ClipWarpStream")
    {
        auto wavBuf = nota::media::decodeAudioFile(path.string());
        CHECK((wavBuf && wavBuf->frames == fixture.totalFrames && wavBuf->channels == 2));
        CHECK((wavBuf->hasPeakTable() && wavBuf->hasRmsTable()));

        nota::media::ClipWarpStream warp;
        warp.configure(2, nota::media::WarpMode::Complex, 0.0f, fixture.kSampleRate, fixture.kSampleRate, false);
        CHECK(warp.ready());
        const std::vector<nota::media::WarpMarker> markers{{0.0, 0.0}, {static_cast<double>(fixture.totalFrames), 8.0}};
        std::vector<float> warped(512 * 2, 0.0f);
        warp.render(warped.data(), 512, 0.0, markers, 8.0, *wavBuf, fixture.kSampleRate * 0.5, fixture.kSampleRate, 1.0f);
        float maxOut = 0.0f;
        for (float x : warped)
            maxOut = std::max(maxOut, std::fabs(x));
        CHECK(maxOut > 0.01f);
        wavBuf.reset();
    }
}

} // namespace
