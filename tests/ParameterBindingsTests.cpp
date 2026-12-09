/*  Wave Rider — tests for the parameter binders
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/ParameterFixture.h"
#include "helpers/ParameterHelpers.h"

#include <ParameterBindings.h>
#include <catch2/catch_test_macros.hpp>

// Each binder field must be reached by its own parameter and by no other.
// The tables below name the IDs independently of the binders.

namespace
{
    enum class Kind {
        real, // read as it is
        toggle, // >= 0.5
        index // rounded
    };

    template <typename Settings>
    struct Field
    {
        juce::String paramId;
        Kind kind;
        std::function<float (const Settings&)> get;
    };

    /** The value a field should hold for the parameter's raw value. */
    float expected (Kind kind, float raw)
    {
        switch (kind)
        {
            case Kind::real:
                return raw;
            case Kind::toggle:
                return raw >= 0.5f ? 1.0f : 0.0f;
            case Kind::index:
                return (float) juce::roundToInt (raw);
        }

        return raw;
    }

    /** Moves the parameter well away from its default. */
    void moveAwayFromDefault (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
    {
        auto* p = apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->getDefaultValue() < 0.5f ? 0.8f : 0.2f);
    }

    /** For each field in turn, on fresh parameters: move its parameter, then
        check that this field, and only this one, changed to the value read. */
    template <typename Settings, typename Bind>
    void checkEveryField (const std::vector<Field<Settings>>& fields, Bind&& bind)
    {
        for (const auto& field : fields)
        {
            INFO (field.paramId);

            ParameterFixture fixture;
            const auto binder = bind (fixture.apvts);
            const auto before = binder.read();

            moveAwayFromDefault (fixture.apvts, field.paramId);
            const auto after = binder.read();

            const auto value = expected (field.kind, getParam (fixture, field.paramId));
            CHECK (juce::exactlyEqual (field.get (after), value));
            CHECK_FALSE (juce::exactlyEqual (field.get (after), field.get (before)));

            for (const auto& other : fields)
            {
                if (other.paramId == field.paramId)
                    continue;

                INFO ("also changed: " << other.paramId);
                CHECK (juce::exactlyEqual (other.get (after), other.get (before)));
            }
        }
    }

    std::vector<Field<EvalSlot::Targets>> slotFields (int slot)
    {
        using namespace params::slot;
        using T = EvalSlot::Targets;
        const auto id = [slot] (const char* suffix) { return params::slotId (slot, suffix); };

        return {
            { id (on), Kind::toggle, [] (const T& t) { return (float) t.on; } },
            { id (mode), Kind::toggle, [] (const T& t) { return (float) t.noteMode; } },
            { id (posMs), Kind::real, [] (const T& t) { return t.positionMs; } },
            { id (posCycles), Kind::real, [] (const T& t) { return t.positionCycles; } },
            { id (lfo1Depth), Kind::real, [] (const T& t) { return t.lfo1DepthPercent; } },
            { id (lfo2Depth), Kind::real, [] (const T& t) { return t.lfo2DepthPercent; } },
            { id (envDepth), Kind::real, [] (const T& t) { return t.envDepthPercent; } },
            { id (env2Depth), Kind::real, [] (const T& t) { return t.env2DepthPercent; } },
            { id (injectMs), Kind::real, [] (const T& t) { return t.injectMs; } },
            { id (injectLfo1Depth), Kind::real, [] (const T& t) { return t.injectLfo1DepthPercent; } },
            { id (injectLfo2Depth), Kind::real, [] (const T& t) { return t.injectLfo2DepthPercent; } },
            { id (injectEnvDepth), Kind::real, [] (const T& t) { return t.injectEnvDepthPercent; } },
            { id (injectEnv2Depth), Kind::real, [] (const T& t) { return t.injectEnv2DepthPercent; } },
            { id (injectLink), Kind::toggle, [] (const T& t) { return (float) t.injectLink; } },
            { id (gainDb), Kind::real, [] (const T& t) { return t.gainDb; } },
            { id (invert), Kind::toggle, [] (const T& t) { return (float) t.invert; } },
            { id (levelLfo2Depth), Kind::real, [] (const T& t) { return t.levelLfo2DepthPercent; } },
            { id (levelEnv2Depth), Kind::real, [] (const T& t) { return t.levelEnv2DepthPercent; } },
            { id (ceilingDb), Kind::real, [] (const T& t) { return t.ceilingDb; } },
            { id (ceilingShape), Kind::toggle, [] (const T& t) { return (float) t.logCeiling; } },
            { id (tame), Kind::toggle, [] (const T& t) { return (float) t.tame; } },
        };
    }

    std::vector<Field<ModSources::LfoSettings>> lfoFields (int lfo)
    {
        using namespace params::id;
        using S = ModSources::LfoSettings;
        const auto first = lfo == 0;

        return {
            { first ? lfo1RateHz : lfo2RateHz, Kind::real, [] (const S& s) { return s.rateHz; } },
            { first ? lfo1Sync : lfo2Sync, Kind::toggle, [] (const S& s) { return (float) s.sync; } },
            { first ? lfo1Division : lfo2Division, Kind::index, [] (const S& s) { return (float) s.division; } },
            { first ? lfo1Shape : lfo2Shape, Kind::index, [] (const S& s) { return (float) s.shape; } },
            { first ? lfo1Phase : lfo2Phase, Kind::real, [] (const S& s) { return s.phaseDegrees; } },
            { first ? lfo1Restart : lfo2Restart, Kind::index, [] (const S& s) { return (float) s.restart; } },
        };
    }

    std::vector<Field<ModSources::EnvelopeSettings>> envelopeFields (int envelope)
    {
        using namespace params::id;
        using S = ModSources::EnvelopeSettings;
        const auto first = envelope == 0;

        return {
            { first ? envAttackMs : env2AttackMs, Kind::real, [] (const S& s) { return s.attackMs; } },
            { first ? envDecayMs : env2DecayMs, Kind::real, [] (const S& s) { return s.decayMs; } },
            { first ? envSustain : env2Sustain, Kind::real, [] (const S& s) { return s.sustainPercent; } },
            { first ? envReleaseMs : env2ReleaseMs, Kind::real, [] (const S& s) { return s.releaseMs; } },
            { first ? envCurve : env2Curve, Kind::real, [] (const S& s) { return s.curvePercent; } },
        };
    }
}

TEST_CASE ("The slot tables name every slot parameter", "[bindings]")
{
    ParameterFixture fixture;

    for (int slot = 1; slot <= params::numSlots; ++slot)
    {
        const auto prefix = "slot" + juce::String (slot);
        int inLayout = 0;

        for (auto* p : fixture.getParameters())
            if (dynamic_cast<juce::AudioProcessorParameterWithID*> (p)->paramID.startsWith (prefix))
                ++inLayout;

        CHECK (slotFields (slot).size() == (size_t) inLayout);
    }
}

TEST_CASE ("Every slot field is read from its own parameter", "[bindings]")
{
    for (int index = 0; index < params::numSlots; ++index)
    {
        INFO ("slot index " << index);
        checkEveryField (slotFields (index + 1), [index] (auto& apvts) { return SlotParameters::bind (apvts, index); });
    }
}

TEST_CASE ("Every LFO field is read from its own parameter", "[bindings]")
{
    for (int index = 0; index < ModSources::numLfos; ++index)
    {
        INFO ("LFO index " << index);
        checkEveryField (lfoFields (index), [index] (auto& apvts) { return LfoParameters::bind (apvts, index); });
    }
}

TEST_CASE ("Every envelope field is read from its own parameter", "[bindings]")
{
    for (int index = 0; index < ModSources::numEnvelopes; ++index)
    {
        INFO ("envelope index " << index);
        checkEveryField (envelopeFields (index), [index] (auto& apvts) { return EnvelopeParameters::bind (apvts, index); });
    }
}

TEST_CASE ("A switch is on from 0.5 and a choice index rounds", "[bindings]")
{
    // The raw values are written directly: through the parameters a switch
    // is only ever 0 or 1 and a choice a whole index.
    ParameterFixture fixture;
    const auto slot = SlotParameters::bind (fixture.apvts, 0);
    const auto lfo = LfoParameters::bind (fixture.apvts, 0);

    auto* invert = fixture.apvts.getRawParameterValue (params::slotId (1, params::slot::invert));
    auto* sync = fixture.apvts.getRawParameterValue (params::id::lfo1Sync);
    auto* division = fixture.apvts.getRawParameterValue (params::id::lfo1Division);

    invert->store (0.49f);
    sync->store (0.49f);
    CHECK_FALSE (slot.read().invert);
    CHECK_FALSE (lfo.read().sync);

    invert->store (0.5f);
    sync->store (0.5f);
    CHECK (slot.read().invert);
    CHECK (lfo.read().sync);

    division->store (2.4f);
    CHECK (lfo.read().division == 2);

    division->store (2.6f);
    CHECK (lfo.read().division == 3);
}
