// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.
//
// OOP C++20 tests for nota::engine (`libnota_engine_core`), independent of the C ABI.

#include "nota/engine/NotaEngine.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace
{

TEST_CASE("Handles: audio effect removal invalidates only the removed handle")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());
    auto chain = tr.devices();
    REQUIRE(chain.isValid());

    const int32_t eqIdx = chain.add("eq");
    const int32_t compIdx = chain.add("compressor");
    // Two audio effects added
    REQUIRE(eqIdx == 0);
    REQUIRE(compIdx == 1);
    auto eq = chain.device(eqIdx);
    auto eqParam = eq.parameter(0);
    auto comp = chain.device(compIdx);
    auto compParam = comp.parameter(0);
    // Audio effect handles and parameters valid before edits
    REQUIRE(eq.isValid());
    REQUIRE(eqParam.isValid());
    REQUIRE(comp.isValid());
    REQUIRE(compParam.isValid());
    const float compTarget = 0.5f * (compParam.min() + compParam.max());
    compParam.set(compTarget);

    REQUIRE(chain.remove(0)); // Remove first audio effect

    SECTION("Removed audio effect handle and parameter invalidate")
    {
        CHECK_FALSE(eq.isValid());
        CHECK(eq.index() == -1);
        CHECK_FALSE(eqParam.isValid());
    }
    SECTION("Remaining audio effect handle and parameter track shifted index 0")
    {
        CHECK(comp.isValid());
        CHECK(comp.index() == 0);
        CHECK(compParam.isValid());
    }
    SECTION("Remaining parameter continues targeting moved audio effect")
    {
        CHECK_THAT(compParam.get(), Catch::Matchers::WithinAbs(compTarget, 1e-4));
    }
    SECTION("Remaining device handle controls compressor after removal")
    {
        comp.setBypassed(true);
        CHECK(comp.bypassed());
    }
}

TEST_CASE("Handles: audio effects follow their device across move")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());
    auto chain = tr.devices();
    REQUIRE(chain.isValid());

    REQUIRE(chain.add("eq") == 0);
    REQUIRE(chain.add("compressor") == 1);
    auto comp = chain.device(1);
    auto compParam = comp.parameter(0);
    REQUIRE(comp.isValid());
    REQUIRE(compParam.isValid());
    const float compTarget = 0.5f * (compParam.min() + compParam.max());
    compParam.set(compTarget);
    REQUIRE(chain.remove(0));
    comp.setBypassed(true);

    const int32_t eq2Idx = chain.add("eq");
    // Second audio effect added for reorder test
    REQUIRE(eq2Idx == 1);
    auto eq2 = chain.device(eq2Idx);
    auto eq2Param = eq2.parameter(0);
    REQUIRE(eq2.isValid());
    REQUIRE(eq2Param.isValid());
    const float eq2Target = eq2Param.max();
    eq2Param.set(eq2Target);

    REQUIRE(chain.move(0, 1)); // Move compressor after EQ

    SECTION("Moved device handle updates index to 1 and keeps state")
    {
        CHECK(comp.isValid());
        CHECK(comp.index() == 1);
        CHECK(comp.bypassed());
    }
    SECTION("Displaced device handle updates index to 0 and keeps state")
    {
        CHECK(eq2.isValid());
        CHECK(eq2.index() == 0);
        CHECK_FALSE(eq2.bypassed());
    }
    SECTION("Comp parameter still resolves to index 1")
    {
        CHECK_THAT(compParam.get(), Catch::Matchers::WithinAbs(compTarget, 1e-4));
    }
    SECTION("EQ2 parameter still resolves to index 0")
    {
        CHECK_THAT(eq2Param.get(), Catch::Matchers::WithinAbs(eq2Target, 1e-4));
    }
}

TEST_CASE("Handles: MIDI effect removal")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());
    auto chain = tr.devices();
    REQUIRE(chain.isValid());

    const int32_t m0Idx = chain.addMidiEffect("arpeggiator");
    const int32_t m1Idx = chain.addMidiEffect("arpeggiator");
    // Two MIDI effects added
    REQUIRE(m0Idx == 0);
    REQUIRE(m1Idx == 1);
    auto m0 = chain.midiEffect(m0Idx);
    auto m0Param = m0.parameter(0);
    auto m1 = chain.midiEffect(m1Idx);
    auto m1Param = m1.parameter(0);
    m1.setBypassed(true);

    REQUIRE(chain.removeMidiEffect(0)); // Removed first MIDI effect

    SECTION("Removed MIDI effect handle and parameter invalidate")
    {
        CHECK_FALSE(m0.isValid());
        CHECK(m0.index() == -1);
        CHECK_FALSE(m0Param.isValid());
    }
    SECTION("Remaining MIDI effect handle and parameter track shifted index 0")
    {
        CHECK(m1.isValid());
        CHECK(m1.index() == 0);
        CHECK(m1Param.isValid());
        CHECK(m1.bypassed());
    }
}

TEST_CASE("Handles: instrument replacement expires the saved handle")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());
    auto chain = tr.devices();
    REQUIRE(chain.isValid());

    auto oldInst = chain.instrument();
    // Saved instrument handle valid
    REQUIRE(oldInst.isValid());
    REQUIRE(chain.setInstrument("monolith")); // Replaced Volt with Monolith

    SECTION("Replaced instrument handle expires")
    {
        CHECK_FALSE(oldInst.isValid());
        CHECK(oldInst.index() == -1);
    }
    SECTION("Replacement instrument handle is valid")
    {
        CHECK(chain.instrument().isValid());
    }
}

TEST_CASE("Handles: effect rack, macro and rack chain identity")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());
    auto chain = tr.devices();
    REQUIRE(chain.isValid());

    REQUIRE(chain.add("eq") == 0);

    const int32_t rackSlot = chain.add("effect-rack");
    // Effect rack added to chain
    REQUIRE(rackSlot >= 1);
    auto rackDev = chain.device(rackSlot);
    auto fxRack = rackDev.asRack();
    auto fxMacro = fxRack.macro(0);
    // Effect rack & macro handles valid
    REQUIRE(fxRack.isValid());
    REQUIRE(fxMacro.isValid());

    const int32_t c1Idx = fxRack.addChain(-1);
    // Second rack chain added
    REQUIRE(c1Idx == 1);
    auto rc0 = fxRack.chain(0);
    auto rc1 = fxRack.chain(c1Idx);
    rc1.setName("Wet");

    REQUIRE(chain.remove(0)); // Removed earlier effect to shift EffectRack down
    const int32_t shiftedSlot = rackSlot - 1;

    SECTION("EffectRack & Macro track shifted device index")
    {
        CHECK(rackDev.index() == shiftedSlot);
        CHECK(fxRack.deviceIndex() == shiftedSlot);
        CHECK(fxMacro.deviceIndex() == shiftedSlot);
    }

    SECTION("Removing the first rack chain")
    {
        REQUIRE(fxRack.removeChain(0));

        SECTION("Removed RackChain expires")
        {
            CHECK_FALSE(rc0.isValid());
            CHECK(rc0.index() == -1);
        }
        SECTION("Surviving RackChain tracks shifted index")
        {
            CHECK(rc1.isValid());
            CHECK(rc1.index() == 0);
            CHECK(rc1.name() == "Wet");
        }
    }

    SECTION("Removing the EffectRack itself expires Rack, Macro and RackChain handles")
    {
        REQUIRE(chain.remove(shiftedSlot));
        CHECK_FALSE(rackDev.isValid());
        CHECK_FALSE(fxRack.isValid());
        CHECK_FALSE(fxMacro.isValid());
        CHECK_FALSE(rc1.isValid());
    }
}

} // namespace
