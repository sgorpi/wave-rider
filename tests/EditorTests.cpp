/*  Wave Rider — tests for the editor
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/ParameterHelpers.h"

#include <PluginEditor.h>
#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <ui/EditorState.h>
#include <ui/RoutingHint.h>

#include <set>

// The editor: every parameter has a control, and the controls follow the state.

namespace
{
    using Group = Randomiser::Group;

    /** Opens the editor the way a host does, and closes it again at the end. */
    struct OpenEditor
    {
        explicit OpenEditor (PluginProcessor& p)
            : plugin (p),
              editor (dynamic_cast<PluginEditor*> (p.createEditorIfNeeded()))
        {
            REQUIRE (editor != nullptr);
        }

        ~OpenEditor()
        {
            plugin.editorBeingDeleted (editor);
            delete editor;
        }

        PluginProcessor& plugin;
        PluginEditor* editor;
    };

    juce::Component* findById (juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            return &root;

        for (auto* child : root.getChildren())
            if (auto* found = findById (*child, id))
                return found;

        return nullptr;
    }

    int countById (juce::Component& root, const juce::String& id)
    {
        int count = root.getComponentID() == id ? 1 : 0;

        for (auto* child : root.getChildren())
            count += countById (*child, id);

        return count;
    }

    template <typename T>
    T* findChild (juce::Component& root)
    {
        if (auto* match = dynamic_cast<T*> (&root))
            return match;

        for (auto* child : root.getChildren())
            if (auto* found = findChild<T> (*child))
                return found;

        return nullptr;
    }

    /** Visible once the editor is on screen: the component and all its
        parents below the editor, which is not on the desktop in the tests. */
    bool isShowing (juce::Component& c)
    {
        for (auto* p = &c; p->getParentComponent() != nullptr; p = p->getParentComponent())
            if (!p->isVisible())
                return false;

        return true;
    }

    void settle()
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
    }
}

TEST_CASE ("Every parameter has exactly one control in the editor", "[editor]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& editor = *open.editor;

    int count = 0;

    for (auto* p : plugin.getParameters())
    {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);
        REQUIRE (withId != nullptr);
        INFO (withId->paramID);
        CHECK (countById (editor, withId->paramID) == 1);
        ++count;
    }

    CHECK (count == numParameters);
}

TEST_CASE ("Controls that depend on a mode show and hide", "[editor]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& editor = *open.editor;

    SECTION ("Position in Free mode and Cycles in Note mode")
    {
        auto* position = findById (editor, "slot2PosMs");
        auto* cycles = findById (editor, "slot2PosCycles");
        REQUIRE (position != nullptr);
        REQUIRE (cycles != nullptr);

        CHECK (isShowing (*position));
        CHECK_FALSE (isShowing (*cycles));

        setParam (plugin, "slot2Mode", 1.0f);
        CHECK_FALSE (isShowing (*position));
        CHECK (isShowing (*cycles));
        CHECK (position->getBounds() == cycles->getBounds());

        setParam (plugin, "slot2Mode", 0.0f);
        CHECK (isShowing (*position));
    }

    SECTION ("Link disables Inject but not the inject depths")
    {
        auto* inject = findById (editor, "slot3InjectMs");
        REQUIRE (inject != nullptr);
        CHECK (inject->isEnabled());

        setParam (plugin, "slot3InjectLink", 1.0f);
        CHECK_FALSE (inject->isEnabled());

        for (const auto* id : { "slot3InjectLfo1Depth", "slot3InjectLfo2Depth", "slot3InjectEnvDepth" })
            CHECK (findById (editor, id)->isEnabled());

        // Other slots are not affected.
        CHECK (findById (editor, "slot1InjectMs")->isEnabled());
    }

    SECTION ("an LFO shows Rate without Sync and Division with it")
    {
        auto* rate = findById (editor, "lfo2RateHz");
        auto* division = findById (editor, "lfo2Division");
        REQUIRE (rate != nullptr);
        REQUIRE (division != nullptr);

        CHECK (isShowing (*rate));
        CHECK_FALSE (isShowing (*division));

        setParam (plugin, "lfo2Sync", 1.0f);
        CHECK_FALSE (isShowing (*rate));
        CHECK (isShowing (*division));
        CHECK (isShowing (*findById (editor, "lfo1RateHz")));
    }

    SECTION ("Link greys out Inject")
    {
        auto* link = dynamic_cast<ui::Toggle*> (findById (editor, "slot2InjectLink"));
        REQUIRE (link != nullptr);
        CHECK (findById (editor, "slot2InjectMs")->isEnabled());

        link->triggerClick();
        settle();
        CHECK (plugin.apvts.getRawParameterValue ("slot2InjectLink")->load() > 0.5f);
        CHECK (link->getToggleState());
        CHECK_FALSE (findById (editor, "slot2InjectMs")->isEnabled());

        link->triggerClick();
        settle();
        CHECK (plugin.apvts.getRawParameterValue ("slot2InjectLink")->load() < 0.5f);
        CHECK (findById (editor, "slot2InjectMs")->isEnabled());
    }

    SECTION ("every other control is showing")
    {
        for (auto* p : plugin.getParameters())
        {
            const auto id = dynamic_cast<juce::AudioProcessorParameterWithID*> (p)->paramID;

            if (id.endsWith ("PosCycles") || id.endsWith ("Division"))
                continue;

            INFO (id);
            CHECK (isShowing (*findById (editor, id)));
        }
    }
}

TEST_CASE ("Modes set before the editor opens show the right controls", "[editor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1Mode", 1.0f);
    setParam (plugin, "slot1InjectLink", 1.0f);
    setParam (plugin, "lfo1Sync", 1.0f);

    OpenEditor open (plugin);
    auto& editor = *open.editor;

    CHECK_FALSE (isShowing (*findById (editor, "slot1PosMs")));
    CHECK (isShowing (*findById (editor, "slot1PosCycles")));
    CHECK_FALSE (findById (editor, "slot1InjectMs")->isEnabled());
    CHECK_FALSE (isShowing (*findById (editor, "lfo1RateHz")));
    CHECK (isShowing (*findById (editor, "lfo1Division")));
}

TEST_CASE ("Controls follow the parameters and set them", "[editor]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& editor = *open.editor;

    SECTION ("a knob")
    {
        auto* knob = dynamic_cast<ui::Knob*> (findById (editor, "slot4PosMs"));
        REQUIRE (knob != nullptr);

        setParam (plugin, "slot4PosMs", 3.5f);
        CHECK (std::abs (knob->getSlider().getValue() - 3.5) < 1.0e-4);

        knob->getSlider().setValue (-7.0, juce::sendNotificationSync);
        CHECK (std::abs (plugin.apvts.getRawParameterValue ("slot4PosMs")->load() + 7.0f) < 1.0e-4f);
    }

    SECTION ("Lookback, which only the editor can reach")
    {
        auto* choice = dynamic_cast<ui::Choice*> (findById (editor, params::id::lookback));
        REQUIRE (choice != nullptr);
        auto& box = choice->getBox();
        REQUIRE (box.getNumItems() == 3);
        CHECK (box.getSelectedItemIndex() == 0);

        box.setSelectedItemIndex (2, juce::sendNotificationSync);
        CHECK (juce::roundToInt (plugin.apvts.getRawParameterValue (params::id::lookback)->load()) == 2);

        setParam (plugin, params::id::lookback, 1.0f);
        CHECK (box.getSelectedItemIndex() == 1);
    }

    SECTION ("a toggle")
    {
        auto* toggle = dynamic_cast<juce::Button*> (findById (editor, params::id::bypass));
        REQUIRE (toggle != nullptr);

        setParam (plugin, params::id::bypass, 1.0f);
        CHECK (toggle->getToggleState());

        toggle->triggerClick();
        settle();
        CHECK (plugin.apvts.getRawParameterValue (params::id::bypass)->load() < 0.5f);
    }
}

TEST_CASE ("The random section drives the randomiser", "[editor][random]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& random = open.editor->getPanel().getRandomControls();

    SECTION ("the controls start from the stored settings")
    {
        CHECK (random.getAmountSlider().getValue() == 25.0);
        CHECK (random.getGroupToggle (Group::position).getToggleState());
        CHECK_FALSE (random.getGroupToggle (Group::tone).getToggleState());
        CHECK (random.getSlotToggle (4).getToggleState());
        CHECK_FALSE (random.getAllToggle().getToggleState());
        CHECK_FALSE (random.getUndoButton().isEnabled());
    }

    SECTION ("the controls store the settings")
    {
        random.getAmountSlider().setValue (70.0, juce::sendNotificationSync);
        random.getGroupToggle (Group::tone).setToggleState (true, juce::sendNotificationSync);
        random.getSlotToggle (2).setToggleState (false, juce::sendNotificationSync);

        const auto settings = plugin.randomiser.getSettings();
        CHECK (settings.amountPercent == 70.0f);
        CHECK (settings.groups.test ((size_t) Group::tone));
        CHECK_FALSE (settings.slots.test (1));

        random.getAllToggle().setToggleState (true, juce::sendNotificationSync);
        CHECK (plugin.randomiser.getSettings().groups.all());
    }

    SECTION ("Randomise moves the knobs and Undo moves them back")
    {
        auto* position = plugin.apvts.getParameter ("slot1PosMs");
        auto* knob = dynamic_cast<ui::Knob*> (findById (*open.editor, "slot1PosMs"));
        REQUIRE (knob != nullptr);
        const auto before = position->getValue();

        random.getRandomiseButton().triggerClick();
        settle();
        CHECK (position->getValue() != before);
        CHECK (std::abs (knob->getSlider().getValue() - position->convertFrom0to1 (position->getValue())) < 1.0e-4);
        CHECK (random.getUndoButton().isEnabled());

        random.getUndoButton().triggerClick();
        settle();
        CHECK (std::abs (position->getValue() - before) < 1.0e-6f);
        CHECK_FALSE (random.getUndoButton().isEnabled());
    }

    SECTION ("the settings follow a state load while the editor is open")
    {
        PluginProcessor other;
        auto settings = other.randomiser.getSettings();
        settings.amountPercent = 60.0f;
        settings.groups.set ((size_t) Group::fit);
        settings.slots.reset (2);
        other.randomiser.setSettings (settings);

        const auto data = stateOf (other);
        plugin.setStateInformation (data.getData(), (int) data.getSize());
        settle();

        CHECK (random.getAmountSlider().getValue() == 60.0);
        CHECK (random.getGroupToggle (Group::fit).getToggleState());
        CHECK_FALSE (random.getSlotToggle (3).getToggleState());
    }
}

TEST_CASE ("Depth knobs are small, every other knob is main size", "[editor]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    int depths = 0;

    for (auto* p : plugin.getParameters())
    {
        const auto id = dynamic_cast<juce::AudioProcessorParameterWithID*> (p)->paramID;

        if (auto* knob = dynamic_cast<ui::Knob*> (findById (*open.editor, id)))
        {
            INFO (id);
            const auto isDepth = id.endsWith ("Depth");
            CHECK ((knob->getKnobSize() == ui::Knob::Size::depth) == isDepth);
            CHECK (knob->getWidth() == (isDepth ? ui::knobSize::depthWidth : ui::knobSize::mainWidth));
            depths += isDepth ? 1 : 0;
        }
    }

    CHECK (depths == 4 * 10);
}

TEST_CASE ("The randomiser options open in a call-out inside the editor", "[editor][random]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& panel = open.editor->getPanel();
    auto& random = panel.getRandomControls();

    CHECK_FALSE (random.isOptionsOpen());

    SECTION ("the options button opens it; ticking keeps it open and stores the settings")
    {
        random.getOptionsButton().triggerClick();
        settle();
        REQUIRE (random.isOptionsOpen());

        auto* callOut = random.getOptionsCallOut();
        REQUIRE (callOut != nullptr);
        CHECK (callOut->getParentComponent() == &panel);
        CHECK_FALSE (callOut->isOnDesktop());
        CHECK (random.getOptions().getParentComponent() == callOut);
        CHECK (panel.getLocalBounds().contains (callOut->getBounds()));

        random.getGroupToggle (Group::tone).triggerClick();
        random.getSlotToggle (3).triggerClick();
        settle();
        CHECK (random.isOptionsOpen());

        const auto stored = plugin.apvts.state.getChildWithName (Randomiser::settingsType);
        REQUIRE (stored.isValid());
        CHECK ((bool) stored.getProperty (Randomiser::getKey (Group::tone)));
        CHECK (plugin.randomiser.getSettings().groups.test ((size_t) Group::tone));
        CHECK_FALSE (plugin.randomiser.getSettings().slots.test (2));

        random.closeOptions();
        settle();
        CHECK_FALSE (random.isOptionsOpen());
        CHECK (random.getOptions().getParentComponent() == nullptr);

        // The settings stay in view, and it opens again.
        CHECK (random.getGroupToggle (Group::tone).getToggleState());
        random.getOptionsButton().triggerClick();
        settle();
        CHECK (random.isOptionsOpen());
    }

    SECTION ("a right click on Randomise opens it without randomising")
    {
        auto& button = random.getRandomiseButton();
        const auto before = plugin.apvts.getParameter ("slot1PosMs")->getValue();
        const auto centre = button.getLocalBounds().getCentre().toFloat();
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent rightClick (juce::Desktop::getInstance().getMainMouseSource(), centre, juce::ModifierKeys::rightButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &button, &button, now, centre, now, 1, false);

        static_cast<juce::Component&> (button).mouseDown (rightClick); // protected in Button
        static_cast<juce::Component&> (button).mouseUp (rightClick);
        settle();

        CHECK (random.isOptionsOpen());
        CHECK (plugin.apvts.getParameter ("slot1PosMs")->getValue() == before);
        CHECK_FALSE (plugin.randomiser.canUndo());
    }

    // Closing the editor with the call-out open leaks nothing (the leak detector checks).
}

TEST_CASE ("The large scope opens over the Modulation section", "[editor][scope]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48000.0, 512);

    {
        OpenEditor open (plugin);
        auto& editor = *open.editor;
        auto& panel = editor.getPanel();
        auto& strip = panel.getGlobalSection().getScopeStrip();
        auto& large = panel.getScopeSection();

        CHECK_FALSE (panel.isLargeScopeOpen());
        CHECK_FALSE (isShowing (large));
        CHECK (isShowing (*findById (editor, "glideMs")));

        strip.getExpandButton().triggerClick();
        settle();
        CHECK (panel.isLargeScopeOpen());
        CHECK (isShowing (large));
        CHECK (strip.getExpandButton().getToggleState());
        CHECK (large.getBounds() == panel.getModulationSection().getBounds());
        CHECK_FALSE (isShowing (*findById (editor, "glideMs")));

        // Global and the slots stay usable.
        for (const auto* id : { "mix", "polyWindowMs", "slot1PosMs", "slot4CeilingDb", "evalDriveDb" })
        {
            INFO (id);
            CHECK (isShowing (*findById (editor, id)));
        }

        // Both scopes draw the same snapshot from one feed.
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;

        for (int b = 0; b < 10; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    buffer.setSample (ch, i, 0.3f * std::sin ((float) (b * 512 + i) * 0.05f));

            plugin.processBlock (buffer, midi);
        }

        CHECK (panel.getScopeFeed().update());
        CHECK (strip.getScopeView().getSnapshot() != nullptr);
        CHECK (strip.getScopeView().getSnapshot() == large.getScopeView().getSnapshot());

        // Freeze in the large view holds the strip too.
        large.getFreezeButton().triggerClick();
        settle();
        CHECK (strip.getScopeView().isFrozen());
        large.getFreezeButton().triggerClick();
        settle();
        CHECK_FALSE (strip.getScopeView().isFrozen());

        // The close button, then the strip's button.
        large.getCloseButton().triggerClick();
        settle();
        CHECK_FALSE (panel.isLargeScopeOpen());
        CHECK_FALSE (strip.getExpandButton().getToggleState());
        CHECK (isShowing (*findById (editor, "glideMs")));

        strip.getExpandButton().triggerClick();
        settle();
        CHECK (panel.isLargeScopeOpen());
        strip.getExpandButton().triggerClick();
        settle();
        CHECK_FALSE (panel.isLargeScopeOpen());

        strip.getExpandButton().triggerClick();
        settle();
        REQUIRE (panel.isLargeScopeOpen());
    }

    // Not saved: it opens closed.
    OpenEditor again (plugin);
    CHECK_FALSE (again.editor->getPanel().isLargeScopeOpen());
}

TEST_CASE ("Editor settings survive closing the editor and reloading the session", "[editor]")
{
    PluginProcessor plugin;
    juce::MemoryBlock data;

    {
        OpenEditor open (plugin);
        auto& scope = open.editor->getPanel().getScopeSection();

        auto& strip = open.editor->getPanel().getGlobalSection().getScopeStrip();

        CHECK (scope.getScopeView().getRateHz() == Catch::Approx (ui::editorState::defaultScopeRateHz));
        CHECK (scope.getRateBox().getText() == "Slow");
        CHECK_FALSE (scope.getFreezeButton().getToggleState());
        CHECK (strip.getModeBox().getText() == "Live");
        CHECK (scope.getScopeView().getFeed().getMode() == ui::ScopeMode::live);

        open.editor->setSize (960, 488);
        scope.getFreezeButton().triggerClick();
        REQUIRE (scope.getRateBox().getItemText (0) == "Very slow");
        scope.getRateBox().setSelectedItemIndex (0, juce::sendNotificationSync);
        REQUIRE (strip.getModeBox().getItemText (1) == "Step");
        strip.getModeBox().setSelectedItemIndex (1, juce::sendNotificationSync);
        open.plugin.randomiser.setSettings ({ 40.0f, Randomiser::Settings::defaultGroups(), std::bitset<4> ("0011") });
        settle();

        CHECK (scope.getScopeView().isFrozen());
        CHECK (scope.getScopeView().getRateHz() == Catch::Approx (0.5));
        CHECK ((double) ui::editorState::get (plugin.apvts.state).getProperty (ui::editorState::scopeRateHz) == Catch::Approx (0.5));
        CHECK (scope.getScopeView().getFeed().getMode() == ui::ScopeMode::step);
        CHECK (ui::editorState::get (plugin.apvts.state).getProperty (ui::editorState::scopeMode).toString() == "Step");
        data = stateOf (plugin);
    }

    const auto checkRestored = [] (PluginProcessor& p) {
        OpenEditor open (p);
        auto& scope = open.editor->getPanel().getScopeSection();

        CHECK (open.editor->getWidth() == 960);
        CHECK (open.editor->getHeight() == 488);
        CHECK (scope.getFreezeButton().getToggleState());
        CHECK (scope.getScopeView().isFrozen());
        CHECK (scope.getRateBox().getSelectedItemIndex() == 0);
        CHECK (scope.getScopeView().getRateHz() == Catch::Approx (0.5));
        CHECK (open.editor->getPanel().getGlobalSection().getScopeStrip().getModeBox().getText() == "Step");
        CHECK (scope.getScopeView().getFeed().getMode() == ui::ScopeMode::step);
        CHECK (open.editor->getPanel().getRandomControls().getAmountSlider().getValue() == 40.0);
        CHECK_FALSE (open.editor->getPanel().getRandomControls().getSlotToggle (4).getToggleState());
    };

    SECTION ("reopened") { checkRestored (plugin); }

    SECTION ("in a new instance")
    {
        PluginProcessor restored;
        restored.setStateInformation (data.getData(), (int) data.getSize());
        checkRestored (restored);
    }
}

TEST_CASE ("The scope mode follows a state load while the editor is open", "[editor][scope]")
{
    PluginProcessor other;
    ui::editorState::get (other.apvts.state).setProperty (ui::editorState::scopeMode, "Step", nullptr);
    const auto data = stateOf (other);

    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& strip = open.editor->getPanel().getGlobalSection().getScopeStrip();
    REQUIRE (strip.getModeBox().getText() == "Live");

    plugin.setStateInformation (data.getData(), (int) data.getSize());
    settle();

    CHECK (strip.getModeBox().getText() == "Step");
    CHECK (strip.getScopeView().getFeed().getMode() == ui::ScopeMode::step);
}

TEST_CASE ("Scope Off closes the large view, stops the capture and is saved", "[editor][scope]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    juce::MemoryBlock data;

    const auto captureActive = [&buffer, &midi] (PluginProcessor& p) {
        buffer.clear();
        p.processBlock (buffer, midi);
        return p.getScope().isActive();
    };

    {
        OpenEditor open (plugin);
        auto& panel = open.editor->getPanel();
        auto& strip = panel.getGlobalSection().getScopeStrip();

        CHECK (captureActive (plugin));
        strip.getExpandButton().triggerClick();
        settle();
        REQUIRE (panel.isLargeScopeOpen());

        REQUIRE (strip.getModeBox().getItemText (2) == "Off");
        strip.getModeBox().setSelectedItemIndex (2, juce::sendNotificationSync);
        settle();

        CHECK (strip.getScopeView().getFeed().getMode() == ui::ScopeMode::off);
        CHECK (ui::editorState::get (plugin.apvts.state).getProperty (ui::editorState::scopeMode).toString() == "Off");
        CHECK_FALSE (panel.isLargeScopeOpen());
        CHECK_FALSE (strip.getExpandButton().getToggleState());
        CHECK_FALSE (strip.getExpandButton().isEnabled());
        CHECK (isShowing (*findById (*open.editor, "glideMs")));
        CHECK_FALSE (captureActive (plugin));

        strip.getExpandButton().triggerClick();
        settle();
        CHECK_FALSE (panel.isLargeScopeOpen());

        data = stateOf (plugin);
    }

    PluginProcessor restored;
    restored.prepareToPlay (48000.0, 512);
    restored.setStateInformation (data.getData(), (int) data.getSize());

    OpenEditor open (restored);
    auto& strip = open.editor->getPanel().getGlobalSection().getScopeStrip();
    CHECK (strip.getModeBox().getText() == "Off");
    CHECK (strip.getScopeView().getFeed().getMode() == ui::ScopeMode::off);
    CHECK_FALSE (strip.getExpandButton().isEnabled());
    CHECK_FALSE (captureActive (restored));

    strip.getModeBox().setSelectedItemIndex (0, juce::sendNotificationSync);
    settle();
    CHECK (strip.getExpandButton().isEnabled());
    CHECK (captureActive (restored));
}

TEST_CASE ("A state load with scope Off closes an open large view", "[editor][scope]")
{
    PluginProcessor other;
    ui::editorState::get (other.apvts.state).setProperty (ui::editorState::scopeMode, "Off", nullptr);
    const auto data = stateOf (other);

    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& panel = open.editor->getPanel();
    auto& strip = panel.getGlobalSection().getScopeStrip();
    strip.getExpandButton().triggerClick();
    settle();
    REQUIRE (panel.isLargeScopeOpen());

    plugin.setStateInformation (data.getData(), (int) data.getSize());
    settle();

    CHECK (strip.getModeBox().getText() == "Off");
    CHECK_FALSE (panel.isLargeScopeOpen());
    CHECK_FALSE (strip.getExpandButton().isEnabled());
}

TEST_CASE ("Saved scope modes load by name; an unknown one gives Live", "[editor][scope]")
{
    for (const auto& [name, index] : { std::pair { "Live", 0 }, std::pair { "Step", 1 }, std::pair { "Off", 2 }, std::pair { "Response", 0 }, std::pair { "", 0 } })
    {
        INFO (name);
        juce::ValueTree state ("Parameters");
        ui::editorState::get (state).setProperty (ui::editorState::scopeMode, name, nullptr);
        CHECK (ui::editorState::getScopeModeIndex (state) == index);
    }

    juce::ValueTree none ("Parameters");
    CHECK (ui::editorState::getScopeModeIndex (none) == 0);
}

TEST_CASE ("A size saved with another aspect ratio keeps its width", "[editor]")
{
    PluginProcessor plugin;
    auto editorState = ui::editorState::get (plugin.apvts.state);
    editorState.setProperty (ui::editorState::width, 930, nullptr);
    editorState.setProperty (ui::editorState::height, 600, nullptr);

    OpenEditor open (plugin);
    CHECK (open.editor->getWidth() == 930);
    CHECK (open.editor->getHeight() == juce::roundToInt (930.0 * ui::MainPanel::height / ui::MainPanel::width));
}

TEST_CASE ("The note light flashes for a while after each note-on", "[editor]")
{
    juce::uint32 count = 5;
    ui::NoteLight light ([&count] { return count; });

    // Notes from before the light existed are not shown.
    light.poll (1000);
    CHECK_FALSE (light.isLit());

    ++count;
    light.poll (2000);
    CHECK (light.isLit());
    light.poll (2000 + ui::NoteLight::flashMs - 1);
    CHECK (light.isLit());
    light.poll (2000 + ui::NoteLight::flashMs);
    CHECK_FALSE (light.isLit());

    // A note during the flash starts it again; the counter may wrap.
    count = 0xffffffff;
    light.poll (3000);
    count = 0;
    light.poll (3050);
    light.poll (3050 + ui::NoteLight::flashMs - 1);
    CHECK (light.isLit());
}

TEST_CASE ("The note light follows the processor's note-ons", "[editor]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48000.0, 64);
    OpenEditor open (plugin);
    auto& light = open.editor->getPanel().getModulationSection().getNoteLight();

    juce::AudioBuffer<float> buffer (2, 64);
    buffer.clear();
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 3);

    const auto before = plugin.getNoteOnCount();
    plugin.processBlock (buffer, midi);
    CHECK (plugin.getNoteOnCount() == before + 1);

    light.poll (juce::Time::getMillisecondCounter());
    CHECK (light.isLit());
}

namespace
{
    struct FakeRouting : ui::routingHint::Services
    {
        explicit FakeRouting (ui::routingHint::Host h, std::set<juce::String>& flags) : host (h), dismissed (flags) {}

        ui::routingHint::Host getHost() const override { return host; }
        bool isDismissed (ui::routingHint::Host h) const override { return dismissed.count (ui::routingHint::getFlagKey (h)) > 0; }
        void dismiss (ui::routingHint::Host h) override { dismissed.insert (ui::routingHint::getFlagKey (h)); }

        ui::routingHint::Host host;
        std::set<juce::String>& dismissed;
    };
}

TEST_CASE ("The routing hint shows once per host with hard MIDI routing", "[editor][routinghint]")
{
    using Host = ui::routingHint::Host;

    std::set<juce::String> flags; // what the settings file would hold
    PluginProcessor plugin;

    const auto openWith = [&] (Host host) {
        OpenEditor open (plugin);
        auto& panel = open.editor->getPanel();
        panel.showRoutingHintIfNeeded (std::make_unique<FakeRouting> (host, flags));
        auto* dialog = dynamic_cast<ui::MessageDialog*> (panel.getTopOverlay());

        if (dialog != nullptr)
        {
            CHECK (dialog->getTitle() == ui::routingHint::getTitle (host));
            CHECK (dialog->getMessage() == ui::routingHint::getSteps (host));
            CHECK_FALSE (dialog->hasCancelButton());
            CHECK (panel.getLocalBounds().contains (dialog->getCardBounds() + dialog->getPosition()));
            dialog->getConfirmButton().triggerClick();
            settle();
            CHECK (panel.getTopOverlay() == nullptr);
        }

        return dialog != nullptr;
    };

    SECTION ("no hint in other hosts")
    {
        CHECK_FALSE (openWith (Host::other));
        CHECK (flags.empty());
    }

    SECTION ("Got it stores the flag, and the hint does not come back")
    {
        for (const auto host : { Host::abletonLive, Host::logic, Host::flStudio })
        {
            CHECK (ui::routingHint::getSteps (host).isNotEmpty());
            CHECK (openWith (host));
            CHECK (flags.count (ui::routingHint::getFlagKey (host)) == 1);
            CHECK_FALSE (openWith (host));
        }

        CHECK (flags.size() == 3);
    }

    SECTION ("a hint not dismissed comes back")
    {
        OpenEditor open (plugin);
        open.editor->getPanel().showRoutingHintIfNeeded (std::make_unique<FakeRouting> (Host::abletonLive, flags));
        CHECK (open.editor->getPanel().getTopOverlay() != nullptr);
        CHECK (flags.empty());
    }
}

TEST_CASE ("The editor keeps its aspect ratio and limits", "[editor]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& editor = *open.editor;

    CHECK (editor.getWidth() == ui::MainPanel::width);
    CHECK (editor.getHeight() == ui::MainPanel::height);
    CHECK (editor.isResizable());

    auto* constrainer = editor.getConstrainer();
    REQUIRE (constrainer != nullptr);
    CHECK (constrainer->getFixedAspectRatio() > 0.0);

    // A resize from the host or the corner goes through the constrainer.
    juce::Rectangle<int> tooSmall (0, 0, 100, 100);
    constrainer->checkBounds (tooSmall, editor.getBounds(), {}, false, false, true, true);
    CHECK (tooSmall.getWidth() >= juce::roundToInt (ui::MainPanel::width * PluginEditor::minScale));
    CHECK (std::abs ((double) tooSmall.getWidth() / tooSmall.getHeight() - (double) ui::MainPanel::width / ui::MainPanel::height) < 0.01);

    CHECK (PluginEditor::minScale == 0.75);
    CHECK (PluginEditor::maxScale == 2.0);
    juce::Rectangle<int> tooLarge (0, 0, 10000, 10000);
    constrainer->checkBounds (tooLarge, editor.getBounds(), {}, false, false, true, true);
    CHECK (tooLarge.getWidth() <= juce::roundToInt (ui::MainPanel::width * PluginEditor::maxScale));

    // The panel is scaled to fill the editor.
    editor.setSize (ui::MainPanel::width * 3 / 2, ui::MainPanel::height * 3 / 2);
    const auto panelArea = editor.getLocalArea (&editor.getPanel(), editor.getPanel().getLocalBounds());
    CHECK (std::abs (panelArea.getWidth() - editor.getWidth()) <= 1);
    CHECK (std::abs (panelArea.getHeight() - editor.getHeight()) <= 1);
}

TEST_CASE ("The scope draws what the processor publishes", "[editor][scope]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;

    const auto play = [&] (int blocks) {
        for (int b = 0; b < blocks; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    buffer.setSample (ch, i, 0.3f * std::sin ((float) (b * 512 + i) * 0.05f));

            plugin.processBlock (buffer, midi);
        }
    };

    {
        OpenEditor open (plugin);
        auto& scope = open.editor->getPanel().getScopeSection().getScopeView();

        CHECK (scope.getSnapshot() == nullptr);
        play (10);
        CHECK (scope.update());
        REQUIRE (scope.getSnapshot() != nullptr);
        CHECK (scope.getSnapshot()->numSamples > 0);

        // Paints without trouble, with data and frozen.
        auto image = open.editor->createComponentSnapshot (open.editor->getLocalBounds());
        CHECK (image.isValid());

        scope.setFrozen (true);
        play (10);
        CHECK_FALSE (scope.update());
    }

    // Opening and closing many times leaves no viewer registered.
    for (int i = 0; i < 20; ++i)
        OpenEditor again (plugin);

    plugin.getScope().getExchange().fetch();
    play (20);
    CHECK_FALSE (plugin.getScope().getExchange().fetch());
}

// Not run by default: renders the editor to a PNG for a look at the layout.
//   WAVE_RIDER_SCREENSHOT=/path/to/file.png ./build/Tests "[.layoutshot]"
// WAVE_RIDER_SCREENSHOT_OVERLAY=saveas, rename or replace opens that preset overlay;
// scope opens the large scope, random the randomiser options.
// WAVE_RIDER_SCREENSHOT_SCOPE_MODE=Live, Step or Off picks the scope's mode.
TEST_CASE ("Editor layout screenshot", "[.layoutshot]")
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("WAVE_RIDER_SCREENSHOT", {});
    REQUIRE (path.isNotEmpty());

    PluginProcessor plugin;
    plugin.prepareToPlay (48000.0, 512);

    setParam (plugin, "slot2On", 1.0f);
    setParam (plugin, "slot2PosMs", 0.4f);
    setParam (plugin, "slot2InjectMs", 1.0f);
    setParam (plugin, "slot3On", 1.0f);
    setParam (plugin, "slot3PosMs", -1.2f);
    setParam (plugin, "slot3Mode", 0.0f);
    setParam (plugin, "slot3InjectLink", 1.0f);
    setParam (plugin, "slot4Mode", 1.0f);
    setParam (plugin, "slot1Lfo1Depth", 12.0f);
    setParam (plugin, "lfo2Sync", 1.0f);
    setParam (plugin, params::id::lookback, 1.0f);

    OpenEditor open (plugin);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    juce::Random random (1);

    if (const auto mode = ui::editorState::scopeModeNames.indexOf (juce::SystemStats::getEnvironmentVariable ("WAVE_RIDER_SCREENSHOT_SCOPE_MODE", {})); mode >= 0)
        open.editor->getPanel().getGlobalSection().getScopeStrip().getModeBox().setSelectedItemIndex (mode, juce::sendNotificationSync);

    for (int b = 0; b < 40; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
            {
                const auto t = (float) (b * 512 + i) / 48000.0f;
                buffer.setSample (ch, i, 0.5f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * t) + 0.2f * std::sin (juce::MathConstants<float>::twoPi * 1370.0f * t) + 0.02f * (random.nextFloat() - 0.5f));
            }

        plugin.processBlock (buffer, midi);
        open.editor->getPanel().getScopeSection().getScopeView().update();
    }

    if (const auto overlay = juce::SystemStats::getEnvironmentVariable ("WAVE_RIDER_SCREENSHOT_OVERLAY", {}); overlay.isNotEmpty())
    {
        auto& bar = open.editor->getPanel().getGlobalSection().getPresetBar();

        if (overlay == "scope")
        {
            open.editor->getPanel().showLargeScope (true);
        }
        else if (overlay == "random")
        {
            open.editor->getPanel().getRandomControls().openOptions();
            settle();
        }
        else if (overlay == "rename")
        {
            // Rename needs a user preset; a throwaway root holds one.
            const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("WaveRiderScreenshot", {});
            plugin.presetLibrary.setRootFolder (root);
            REQUIRE (plugin.currentPreset.saveAs ("Tidal Flange", "Sgorpi", {}, {}));
            bar.openRename();
            root.deleteRecursively();
        }
        else
        {
            bar.openSaveAs();

            // The question Save As asks over itself when the name is taken.
            if (overlay == "replace")
                open.editor->getPanel().showOverlay (std::make_unique<ui::MessageDialog> ("Replace preset", "'Init' exists. Replace?", "Replace", "Cancel"));
        }
    }

    const auto scale = (float) juce::SystemStats::getEnvironmentVariable ("WAVE_RIDER_SCREENSHOT_SCALE", "1").getDoubleValue();
    auto image = open.editor->createComponentSnapshot (open.editor->getLocalBounds(), true, scale);
    juce::File file (path);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    REQUIRE (juce::PNGImageFormat().writeImageToStream (image, stream));
}

//==============================================================================
// The preset row and its overlays. docs/presets.md, "Librarian controls".

namespace
{
    using presets::Identity;

    /** A temporary `<Documents>/Wave Rider` with its own trash, removed afterwards. */
    /** The factory presets in menu order, Init first. The tests walk the real
        list, so they don't change when the factory set does. */
    juce::StringArray factoryNames (const PluginProcessor& plugin)
    {
        juce::StringArray names;

        for (const auto& entry : plugin.presetLibrary.getFactoryPresets())
            names.add (entry.identity.name);

        return names;
    }

    struct PresetRoot
    {
        explicit PresetRoot (PluginProcessor& plugin)
        {
            folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("WaveRiderPresetUiTests", {});
            REQUIRE (folder.createDirectory().wasOk());
            REQUIRE (trash().createDirectory().wasOk());

            plugin.presetLibrary.setRootFolder (folder);
            plugin.presetLibrary.moveToTrash = [this] (const juce::File& f) {
                trashed.add (f.getFileName());
                return f.moveFileTo (trash().getChildFile (f.getFileName()));
            };
        }

        ~PresetRoot() { folder.deleteRecursively(); }

        juce::File presets() const { return folder.getChildFile ("Presets"); }
        juce::File trash() const { return folder.getChildFile ("Trash"); }

        /** A user preset with `mix` at `mix` and everything else at its default. */
        juce::File write (const juce::String& relative, float mix, const juce::String& comment = {}) const
        {
            const auto file = presets().getChildFile (relative);
            REQUIRE (file.getParentDirectory().createDirectory().wasOk());
            REQUIRE (file.replaceWithText ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<WaveRiderPreset presetVersion=\"1\" stateVersion=\"" + juce::String (PluginProcessor::stateVersion) + "\" name=\""
                                           + file.getFileNameWithoutExtension() + "\" author=\"Test\" comment=\"" + comment + "\"><p id=\"mix\" v=\""
                                           + juce::String (mix) + "\"/></WaveRiderPreset>\n"));
            return file;
        }

        juce::File folder;
        juce::StringArray trashed;
    };

    float mixOf (const juce::File& file)
    {
        const auto xml = presets::readFile (file);
        REQUIRE (xml != nullptr);

        for (auto* p : xml->getChildIterator())
            if (p->getStringAttribute ("id") == "mix")
                return (float) p->getDoubleAttribute ("v");

        FAIL ("no mix in " << file.getFullPathName());
        return 0.0f;
    }

    /** Rounded: the range mapping can move a value in the last bits. In
        double, because fast math may divide by 1000 as a multiplication by
        0.001, which is not exact in float. */
    float mixOf (PluginProcessor& plugin)
    {
        return (float) (std::round (plugin.apvts.getRawParameterValue ("mix")->load() * 1000.0) / 1000.0);
    }

    ui::PresetBar& presetBarOf (PluginEditor& editor)
    {
        return editor.getPanel().getGlobalSection().getPresetBar();
    }

    template <typename T>
    T& topOverlay (PluginEditor& editor)
    {
        auto* overlay = dynamic_cast<T*> (editor.getPanel().getTopOverlay());
        REQUIRE (overlay != nullptr);
        REQUIRE (overlay->isVisible());
        REQUIRE (overlay->getParentComponent() == &editor.getPanel());
        return *overlay;
    }

    int overlayCount (PluginEditor& editor)
    {
        int count = 0;

        for (auto* child : editor.getPanel().getChildren())
            if (dynamic_cast<ui::Overlay*> (child) != nullptr)
                ++count;

        return count;
    }

    /** The top-level items of a menu: text, enabled, ticked, header, has a submenu, tooltip. */
    struct MenuLine
    {
        juce::String text;
        int id = 0;
        bool enabled = true, ticked = false, header = false, submenu = false;
        juce::String tooltip;
        const juce::PopupMenu* subMenu = nullptr;
    };

    std::vector<MenuLine> linesOf (const juce::PopupMenu& menu)
    {
        std::vector<MenuLine> lines;

        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        {
            const auto& item = it.getItem();

            if (item.isSeparator)
                continue;

            MenuLine line;
            line.text = item.text;
            line.id = item.itemID;
            line.enabled = item.isEnabled;
            line.ticked = item.isTicked;
            line.header = item.isSectionHeader;
            line.submenu = item.subMenu != nullptr;
            line.subMenu = item.subMenu.get();

            if (auto* tip = dynamic_cast<juce::TooltipClient*> (item.customComponent.get()))
                line.tooltip = tip->getTooltip();

            lines.push_back (line);
        }

        return lines;
    }

    const MenuLine* findLine (const std::vector<MenuLine>& lines, const juce::String& text)
    {
        for (const auto& line : lines)
            if (line.text == text)
                return &line;

        return nullptr;
    }
}

TEST_CASE ("The preset row shows the name and the modified flag", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    OpenEditor open (plugin);
    auto& bar = presetBarOf (*open.editor);

    CHECK (plugin.currentPreset.getShownIdentity().name == "Init");
    CHECK_FALSE (plugin.currentPreset.isShownModified());
    CHECK (bar.getNameBox().getTitle() == "Preset: Init");

    setParam (plugin, "mix", 40.0f);
    bar.refresh();
    CHECK (plugin.currentPreset.isShownModified());
    CHECK (bar.getNameBox().getTitle() == "Preset: Init (modified)");

    // The timer follows on its own.
    plugin.currentPreset.loadInit();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (250);
    CHECK_FALSE (bar.getNameBox().getTitle().contains ("modified"));
}

TEST_CASE ("Previous and next walk the preset list and wrap around", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    root.write ("Bright.wrpreset", 20.0f);
    root.write ("Flange 10.wrpreset", 30.0f);
    root.write ("Flange 2.wrpreset", 40.0f);
    root.write ("Bass/Deep.wrpreset", 50.0f);

    OpenEditor open (plugin);
    auto& bar = presetBarOf (*open.editor);

    const auto current = [&plugin] {
        const auto identity = plugin.currentPreset.getIdentity();
        return identity.source == presets::Source::user ? identity.path : identity.name;
    };

    // Clicks, as the user makes them; a click is delivered as a message.
    const auto click = [] (juce::Button& button) {
        button.triggerClick();
        settle();
    };

    // The factory presets after Init, then the user presets.
    const auto factory = factoryNames (plugin);
    REQUIRE (factory[0] == "Init");

    for (int i = 1; i < factory.size(); ++i)
    {
        click (bar.getNextButton());
        CHECK (current() == factory[i]);
    }

    click (bar.getNextButton());
    CHECK (current() == "Bright.wrpreset");
    CHECK (mixOf (plugin) == 20.0f);

    click (bar.getNextButton());
    CHECK (current() == "Flange 2.wrpreset");
    click (bar.getNextButton());
    CHECK (current() == "Flange 10.wrpreset");
    click (bar.getNextButton());
    CHECK (current() == "Bass/Deep.wrpreset");
    CHECK (mixOf (plugin) == 50.0f);

    click (bar.getNextButton());
    CHECK (current() == "Init");
    CHECK (mixOf (plugin) == 100.0f);

    click (bar.getPreviousButton());
    CHECK (current() == "Bass/Deep.wrpreset");
    click (bar.getPreviousButton());
    CHECK (current() == "Flange 10.wrpreset");

    CHECK_FALSE (plugin.currentPreset.isModified());
    CHECK (overlayCount (*open.editor) == 0);
}

TEST_CASE ("A preset whose file is gone is not loaded and says so", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    const auto file = root.write ("Gone.wrpreset", 20.0f);
    OpenEditor open (plugin);
    auto& bar = presetBarOf (*open.editor);

    const auto menu = bar.createPresetMenu();
    REQUIRE (file.deleteFile());

    const auto lines = linesOf (menu);
    const auto* gone = findLine (lines, "Gone");
    REQUIRE (gone != nullptr);
    bar.handlePresetMenuResult (gone->id);

    CHECK (plugin.currentPreset.getIdentity().name == "Init");
    auto& note = topOverlay<ui::MessageDialog> (*open.editor);
    CHECK (note.getMessage().contains ("'Gone'"));
    CHECK_FALSE (note.hasCancelButton());

    note.getConfirmButton().triggerClick();
    settle();
    CHECK (overlayCount (*open.editor) == 0);
}

TEST_CASE ("The preset menu has Factory and User headings and ticks the current preset", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    OpenEditor open (plugin);
    auto& bar = presetBarOf (*open.editor);

    const auto factory = factoryNames (plugin);
    const auto numFactory = (size_t) factory.size();
    REQUIRE (factory[0] == "Init");

    SECTION ("No user presets yet")
    {
        const auto lines = linesOf (bar.createPresetMenu());
        REQUIRE (lines.size() == numFactory + 3);
        CHECK ((lines[0].header && lines[0].text == "Factory"));
        CHECK ((lines[1].text == "Init" && lines[1].ticked));

        for (size_t i = 1; i < numFactory; ++i)
            CHECK ((lines[i + 1].text == factory[(int) i] && !lines[i + 1].ticked && !lines[i + 1].header));

        const auto& userHeader = lines[numFactory + 1];
        const auto& empty = lines[numFactory + 2];
        CHECK ((userHeader.header && userHeader.text == "User"));
        CHECK ((empty.text == "No user presets yet" && !empty.enabled));

        bar.handlePresetMenuResult (empty.id); // can't be chosen, but must do nothing
        CHECK (overlayCount (*open.editor) == 0);
    }

    SECTION ("User presets, subfolders as submenus, comments as tooltips")
    {
        root.write ("Top.wrpreset", 20.0f, "A comment");
        root.write ("Bass/Deep.wrpreset", 30.0f);
        root.write ("Bass/Sub/Deeper.wrpreset", 40.0f);
        root.write ("Pads/Wide.wrpreset", 50.0f);

        const auto menu = bar.createPresetMenu();
        const auto lines = linesOf (menu);

        juce::StringArray texts;

        for (const auto& line : lines)
            texts.add (line.text);

        CHECK (texts.joinIntoString ("|") == "Factory|" + factory.joinIntoString ("|") + "|User|Top|Bass|Pads");
        CHECK (findLine (lines, "Top")->tooltip == "A comment");
        CHECK (findLine (lines, "Init")->ticked);

        const auto* bass = findLine (lines, "Bass");
        REQUIRE (bass->submenu);
        CHECK_FALSE (bass->ticked);

        const auto bassLines = linesOf (*bass->subMenu);
        REQUIRE (bassLines.size() == 2);
        CHECK (bassLines[0].text == "Deep");
        CHECK ((bassLines[1].text == "Sub" && bassLines[1].submenu));

        const auto deeper = linesOf (*bassLines[1].subMenu);
        REQUIRE (deeper.size() == 1);
        CHECK (deeper[0].text == "Deeper");

        // Choosing an item loads it; the menu then ticks it and its folders.
        bar.handlePresetMenuResult (deeper[0].id);
        CHECK (plugin.currentPreset.getIdentity().path == "Bass/Sub/Deeper.wrpreset");
        CHECK (mixOf (plugin) == 40.0f);

        const auto after = linesOf (bar.createPresetMenu());
        CHECK_FALSE (findLine (after, "Init")->ticked);
        CHECK (findLine (after, "Bass")->ticked);
        CHECK_FALSE (findLine (after, "Pads")->ticked);
    }
}

TEST_CASE ("The more menu offers Rename and Delete for user presets only", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    root.write ("Mine.wrpreset", 20.0f);
    OpenEditor open (plugin);
    auto& bar = presetBarOf (*open.editor);

    const auto enabled = [&bar] (const juce::String& text) {
        const auto lines = linesOf (bar.createMoreMenu());
        const auto* line = findLine (lines, text);
        REQUIRE (line != nullptr);
        return line->enabled;
    };

    const juce::String dots { juce::CharPointer_UTF8 ("\xe2\x80\xa6") };

    CHECK (enabled ("Save As" + dots));
    CHECK_FALSE (enabled ("Rename" + dots));
    CHECK_FALSE (enabled ("Delete" + dots));
    CHECK (enabled ("Import" + dots));
    CHECK (enabled ("Export" + dots));
    CHECK (enabled ("Show preset folder"));
    CHECK (enabled ("Init"));

    bar.load (Identity::user ("Mine", "Mine.wrpreset"));
    CHECK (enabled ("Rename" + dots));
    CHECK (enabled ("Delete" + dots));

    SECTION ("Init in the more menu loads Init")
    {
        bar.handleMoreMenuResult (ui::PresetBar::initItem);
        CHECK (plugin.currentPreset.getIdentity().name == "Init");
        CHECK (mixOf (plugin) == 100.0f);
    }

    SECTION ("An unavailable folder is named and Show preset folder is disabled")
    {
        // A plain file where the root folder should be: nothing can be made below it.
        const auto blocker = root.folder.getChildFile ("blocked");
        REQUIRE (blocker.replaceWithText ("x"));
        plugin.presetLibrary.setRootFolder (blocker.getChildFile ("Wave Rider"));

        const auto lines = linesOf (bar.createMoreMenu());
        CHECK ((lines.front().header && lines.front().text == "Presets folder unavailable"));
        CHECK_FALSE (findLine (lines, "Show preset folder")->enabled);
    }
}

TEST_CASE ("Save As writes a user preset and makes it current", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    REQUIRE (root.presets().getChildFile ("Bass").createDirectory().wasOk());
    OpenEditor open (plugin);
    auto& editor = *open.editor;
    auto& bar = presetBarOf (editor);

    setParam (plugin, "mix", 35.0f);
    bar.handleMoreMenuResult (ui::PresetBar::saveAsItem);

    auto& dialog = topOverlay<ui::PresetNameDialog> (editor);
    CHECK (dialog.getMode() == ui::PresetNameDialog::Mode::saveAs);
    CHECK (dialog.getNameEditor().getText() == "Init");
    CHECK (dialog.getAuthorEditor().getText().isEmpty());
    CHECK (dialog.getFolderBox().getNumItems() == 2); // top level and Bass
    CHECK (dialog.getBounds() == editor.getPanel().getLocalBounds());

    // An empty or unusable name can't be saved.
    dialog.getNameEditor().setText ("  ", true);
    settle();
    CHECK_FALSE (dialog.getConfirmButton().isEnabled());
    dialog.confirm();
    CHECK (&topOverlay<ui::PresetNameDialog> (editor) == &dialog);

    dialog.getNameEditor().setText ("Low: Tide", true);
    settle();
    dialog.getAuthorEditor().setText ("Someone", false);
    dialog.getCommentEditor().setText ("Deep and slow.", false);
    dialog.getFolderBox().setSelectedId (2);
    CHECK (dialog.getConfirmButton().isEnabled());
    dialog.getConfirmButton().triggerClick();
    settle();

    CHECK (overlayCount (editor) == 0);

    const auto identity = plugin.currentPreset.getIdentity();
    CHECK (identity.source == presets::Source::user);
    CHECK (identity.path == "Bass/" + PresetLibrary::legalName ("Low: Tide") + ".wrpreset");
    CHECK_FALSE (plugin.currentPreset.isModified());

    const auto file = root.presets().getChildFile (identity.path);
    REQUIRE (file.existsAsFile());
    CHECK (mixOf (file) == 35.0f);

    const auto metadata = plugin.presetLibrary.readMetadata (identity);
    REQUIRE (metadata.has_value());
    CHECK (metadata->author == "Someone");
    CHECK (metadata->comment == "Deep and slow.");
    CHECK (plugin.presetLibrary.getLastAuthor() == "Someone");

    // The next Save As starts from the last author, the current comment and folder.
    bar.openSaveAs();
    auto& again = topOverlay<ui::PresetNameDialog> (editor);
    CHECK (again.getAuthorEditor().getText() == "Someone");
    CHECK (again.getCommentEditor().getText() == "Deep and slow.");
    CHECK (again.getFolderBox().getText() == "Bass");

    // Escape cancels.
    again.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    CHECK (overlayCount (editor) == 0);
    settle();
}

TEST_CASE ("Tab cycles the fields of a dialog and wraps around", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    OpenEditor open (plugin);
    auto& editor = *open.editor;
    auto& bar = presetBarOf (editor);

    // Without a window on screen nothing gets the real focus; the overlay's
    // focus target is where it is trying to put it.
    const auto tab = [&editor] (bool shift) {
        auto* overlay = editor.getPanel().getTopOverlay();
        REQUIRE (overlay != nullptr);
        CHECK (overlay->keyPressed (juce::KeyPress (juce::KeyPress::tabKey, shift ? juce::ModifierKeys::shiftModifier : 0, 0)));
        return overlay->getFocusTarget();
    };

    SECTION ("Save As")
    {
        bar.openSaveAs();
        auto& dialog = topOverlay<ui::PresetNameDialog> (editor);
        CHECK (dialog.getFocusTarget() == &dialog.getNameEditor());

        CHECK (tab (false) == &dialog.getAuthorEditor());
        CHECK (tab (false) == &dialog.getCommentEditor());
        CHECK (tab (false) == &dialog.getFolderBox());
        CHECK (tab (false) == &dialog.getNameEditor());
        CHECK (tab (true) == &dialog.getFolderBox());
        CHECK (tab (true) == &dialog.getCommentEditor());

        // Tab is not typed into a field.
        CHECK (dialog.getCommentEditor().getText() == "Start here.");
    }

    SECTION ("Rename has one field")
    {
        root.write ("Mine.wrpreset", 20.0f);
        bar.load (Identity::user ("Mine", "Mine.wrpreset"));
        bar.openRename();
        auto& dialog = topOverlay<ui::PresetNameDialog> (editor);
        CHECK (tab (false) == &dialog.getNameEditor());
        CHECK (tab (true) == &dialog.getNameEditor());
    }

    SECTION ("A question takes the keys itself")
    {
        bar.importFiles ({ root.folder.getChildFile ("missing.wrpreset") });
        auto& note = topOverlay<ui::MessageDialog> (editor);
        CHECK (note.getFocusTarget() == &note);
        CHECK (tab (false) == &note);
    }

    settle();
}

TEST_CASE ("Save As asks before replacing and Cancel goes back to the dialog", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    const auto existing = root.write ("Taken.wrpreset", 20.0f);
    OpenEditor open (plugin);
    auto& editor = *open.editor;
    auto& bar = presetBarOf (editor);

    setParam (plugin, "mix", 65.0f);
    bar.openSaveAs();
    auto& dialog = topOverlay<ui::PresetNameDialog> (editor);
    dialog.getNameEditor().setText ("Taken", true);
    dialog.confirm();

    auto& question = topOverlay<ui::MessageDialog> (editor);
    CHECK (question.getMessage() == "'Taken' exists. Replace?");
    CHECK (question.hasCancelButton());
    CHECK (overlayCount (editor) == 2);

    question.getCancelButton().triggerClick();
    settle();
    CHECK (&topOverlay<ui::PresetNameDialog> (editor) == &dialog);
    CHECK (dialog.getNameEditor().getText() == "Taken");
    CHECK (mixOf (existing) == 20.0f);

    dialog.confirm();
    topOverlay<ui::MessageDialog> (editor).getConfirmButton().triggerClick();
    settle();

    CHECK (overlayCount (editor) == 0);
    CHECK (mixOf (existing) == 65.0f);
    CHECK (plugin.currentPreset.getIdentity().path == "Taken.wrpreset");
    CHECK_FALSE (plugin.currentPreset.isModified());
}

TEST_CASE ("Save overwrites a user preset and opens Save As on a factory preset", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    const auto file = root.write ("Mine.wrpreset", 20.0f, "Kept");
    OpenEditor open (plugin);
    auto& editor = *open.editor;
    auto& bar = presetBarOf (editor);

    bar.load (Identity::user ("Mine", "Mine.wrpreset"));
    setParam (plugin, "mix", 75.0f);
    CHECK (plugin.currentPreset.isModified());

    bar.getSaveButton().triggerClick();
    settle();
    CHECK (overlayCount (editor) == 0);
    CHECK (mixOf (file) == 75.0f);
    CHECK (plugin.presetLibrary.readMetadata (plugin.currentPreset.getIdentity())->comment == "Kept");
    CHECK_FALSE (plugin.currentPreset.isModified());

    bar.loadInit();
    bar.save();
    CHECK (topOverlay<ui::PresetNameDialog> (editor).getMode() == ui::PresetNameDialog::Mode::saveAs);
}

TEST_CASE ("Rename renames the file and keeps the modified flag", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    const auto file = root.write ("Old.wrpreset", 20.0f);
    root.write ("Other.wrpreset", 30.0f);
    OpenEditor open (plugin);
    auto& editor = *open.editor;
    auto& bar = presetBarOf (editor);

    bar.load (Identity::user ("Old", "Old.wrpreset"));
    setParam (plugin, "mix", 55.0f);

    SECTION ("A new name")
    {
        bar.handleMoreMenuResult (ui::PresetBar::renameItem);
        auto& dialog = topOverlay<ui::PresetNameDialog> (editor);
        CHECK (dialog.getMode() == ui::PresetNameDialog::Mode::rename);
        CHECK_FALSE (dialog.getAuthorEditor().isVisible());
        CHECK (dialog.getNameEditor().getText() == "Old");

        dialog.getNameEditor().setText ("New", true);
        dialog.confirm();

        CHECK (overlayCount (editor) == 0);
        CHECK_FALSE (file.exists());
        const auto renamed = root.presets().getChildFile ("New.wrpreset");
        REQUIRE (renamed.existsAsFile());
        CHECK (mixOf (renamed) == 20.0f); // the sound was not saved
        CHECK (plugin.currentPreset.getIdentity().path == "New.wrpreset");
        CHECK (plugin.currentPreset.isModified());
    }

    SECTION ("A taken name asks first")
    {
        bar.openRename();
        auto& dialog = topOverlay<ui::PresetNameDialog> (editor);
        dialog.getNameEditor().setText ("Other", true);
        dialog.confirm();

        auto& question = topOverlay<ui::MessageDialog> (editor);
        CHECK (question.getMessage() == "'Other' exists. Replace?");
        question.confirm();

        CHECK (overlayCount (editor) == 0);
        CHECK_FALSE (file.exists());
        CHECK (mixOf (root.presets().getChildFile ("Other.wrpreset")) == 20.0f);
        CHECK (plugin.currentPreset.getIdentity().name == "Other");
    }

    settle();
}

TEST_CASE ("Delete moves the preset to the trash and Save then acts as Save As", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    const auto file = root.write ("Doomed.wrpreset", 20.0f);
    OpenEditor open (plugin);
    auto& editor = *open.editor;
    auto& bar = presetBarOf (editor);

    bar.load (Identity::user ("Doomed", "Doomed.wrpreset"));
    bar.handleMoreMenuResult (ui::PresetBar::deleteItem);

    auto& question = topOverlay<ui::MessageDialog> (editor);
    CHECK (question.getMessage() == "Delete 'Doomed'?");

    SECTION ("Cancel keeps it")
    {
        question.cancel();
        CHECK (file.existsAsFile());
        CHECK (root.trashed.isEmpty());
    }

    SECTION ("Delete")
    {
        question.getConfirmButton().triggerClick();
        settle();

        CHECK_FALSE (file.exists());
        CHECK (root.trashed == juce::StringArray { "Doomed.wrpreset" });
        CHECK (overlayCount (editor) == 0);

        // The sound and the name stay.
        bar.refresh();
        CHECK (plugin.currentPreset.getShownIdentity().name == "Doomed");
        CHECK (mixOf (plugin) == 20.0f);

        bar.save();
        CHECK (topOverlay<ui::PresetNameDialog> (editor).getMode() == ui::PresetNameDialog::Mode::saveAs);
    }

    settle();
}

TEST_CASE ("Import copies presets into the user folder and reports a summary", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    root.write ("Shared.wrpreset", 20.0f);
    OpenEditor open (plugin);
    auto& editor = *open.editor;
    auto& bar = presetBarOf (editor);

    const auto outside = root.folder.getChildFile ("Downloads");
    REQUIRE (outside.createDirectory().wasOk());
    const auto good = outside.getChildFile ("whatever.wrpreset");
    REQUIRE (good.replaceWithText (root.presets().getChildFile ("Shared.wrpreset").loadFileAsString()));
    const auto bad = outside.getChildFile ("bad.wrpreset");
    REQUIRE (bad.replaceWithText ("<NotAPreset/>"));

    bar.importFiles ({ good, bad });

    auto& note = topOverlay<ui::MessageDialog> (editor);
    CHECK (note.getMessage().startsWith ("1 preset imported, 1 skipped."));
    CHECK (root.presets().getChildFile ("Shared (2).wrpreset").existsAsFile());

    // Import does not load anything.
    CHECK (plugin.currentPreset.getIdentity().name == "Init");
    CHECK (mixOf (plugin) == 100.0f);

    note.confirm();
    CHECK (overlayCount (editor) == 0);

    // Nothing chosen: nothing happens.
    bar.importFiles ({});
    CHECK (overlayCount (editor) == 0);
    settle();
}

TEST_CASE ("Export writes the current sound and leaves the preset as it was", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    root.write ("Mine.wrpreset", 20.0f, "My comment");
    REQUIRE (plugin.presetLibrary.setLastAuthor ("Last"));
    OpenEditor open (plugin);
    auto& bar = presetBarOf (*open.editor);
    const auto target = root.folder.getChildFile ("out");

    SECTION ("A modified factory preset")
    {
        setParam (plugin, "mix", 45.0f);
        bar.exportTo (target);

        const auto file = target.withFileExtension (".wrpreset");
        REQUIRE (file.existsAsFile());
        CHECK (mixOf (file) == 45.0f);

        const auto xml = presets::readFile (file);
        CHECK (xml->getStringAttribute ("name") == "Init");
        CHECK (xml->getStringAttribute ("author") == "Last");
        CHECK (xml->getStringAttribute ("comment").isEmpty());
    }

    SECTION ("A user preset keeps its author and comment")
    {
        bar.load (Identity::user ("Mine", "Mine.wrpreset"));
        setParam (plugin, "mix", 45.0f);
        bar.exportTo (target);

        const auto xml = presets::readFile (target.withFileExtension (".wrpreset"));
        REQUIRE (xml != nullptr);
        CHECK (xml->getStringAttribute ("name") == "Mine");
        CHECK (xml->getStringAttribute ("author") == "Test");
        CHECK (xml->getStringAttribute ("comment") == "My comment");
    }

    CHECK (plugin.currentPreset.isModified());
    CHECK (overlayCount (*open.editor) == 0);
}

TEST_CASE ("Show preset folder creates the folder and opens it", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    OpenEditor open (plugin);
    auto& bar = presetBarOf (*open.editor);

    juce::Array<juce::File> opened;
    bar.openFolder = [&opened] (const juce::File& f) { opened.add (f); };

    REQUIRE_FALSE (root.presets().exists());
    bar.handleMoreMenuResult (ui::PresetBar::showFolderItem);

    CHECK (root.presets().isDirectory());
    CHECK (opened == juce::Array<juce::File> { root.presets() });
}

TEST_CASE ("With audio running the row shows the preset being loaded", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    root.write ("A.wrpreset", 20.0f);
    root.write ("B.wrpreset", 30.0f);
    plugin.prepareToPlay (48000.0, 128);

    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;

    const auto play = [&] (int blocks) {
        for (int b = 0; b < blocks; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 128; ++i)
                    buffer.setSample (ch, i, 0.25f * std::sin ((float) (b * 128 + i) * 0.05f));

            plugin.processBlock (buffer, midi);
            plugin.currentPreset.service();
        }
    };

    play (10);
    OpenEditor open (plugin);
    auto& bar = presetBarOf (*open.editor);

    // Two steps before the first is applied: the second starts from the
    // first. Backwards from Init, so the factory set doesn't matter: ◀ on
    // Init goes to the last user preset.
    bar.step (-1);
    REQUIRE (plugin.currentPreset.isLoadPending());
    CHECK (plugin.currentPreset.getIdentity().name == "Init");
    CHECK (plugin.currentPreset.getShownIdentity().name == "B");
    CHECK_FALSE (plugin.currentPreset.isShownModified());

    bar.step (-1);
    CHECK (plugin.currentPreset.getShownIdentity().name == "A");

    play (100);
    REQUIRE_FALSE (plugin.currentPreset.isLoadPending());
    bar.refresh();
    CHECK (plugin.currentPreset.getIdentity().name == "A");
    CHECK (plugin.currentPreset.getShownIdentity().name == "A");
    CHECK (mixOf (plugin) == 20.0f);
    CHECK_FALSE (plugin.currentPreset.isModified());
}

TEST_CASE ("Opening and closing the editor with overlays open leaks nothing", "[editor][presetui]")
{
    PluginProcessor plugin;
    PresetRoot root (plugin);
    root.write ("Taken.wrpreset", 20.0f);

    // The JUCE leak detector fails the run at exit if anything is left.
    for (int i = 0; i < 10; ++i)
    {
        OpenEditor open (plugin);
        auto& bar = presetBarOf (*open.editor);
        bar.openSaveAs();
        auto& dialog = topOverlay<ui::PresetNameDialog> (*open.editor);
        dialog.getNameEditor().setText ("Taken", true);
        dialog.confirm(); // leaves the Replace question open on top

        // One closed overlay waits for deletion when the editor goes.
        if (i % 2 == 0)
            topOverlay<ui::MessageDialog> (*open.editor).cancel();
    }

    settle();
}
