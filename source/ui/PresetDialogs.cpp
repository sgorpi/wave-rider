/*  Wave Rider — the preset librarian's overlays and dialogs
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "PresetDialogs.h"

#include "../presets/PresetLibrary.h"
#include "Controls.h"
#include "OceanLookAndFeel.h"

namespace ui
{
    namespace
    {
        constexpr int padding = 18;
        constexpr int titleHeight = 30;
        constexpr int fieldHeight = 26;
        constexpr int labelWidth = 70;
        constexpr int buttonWidth = 96;
        constexpr int buttonHeight = 28;

        const juce::Colour cardFill { 0xff0a2a47 };

        void styleLabel (juce::Label& label)
        {
            label.setFont (juce::FontOptions (12.5f));
            label.setColour (juce::Label::textColourId, colours::dimText);
            label.setJustificationType (juce::Justification::centredLeft);
        }

        void styleEditor (juce::TextEditor& editor)
        {
            editor.setFont (juce::FontOptions (14.0f));
            editor.setIndents (6, 5);
            editor.setSelectAllWhenFocused (true);
        }
    }

    //==============================================================================
    Overlay::Overlay (const juce::String& overlayTitle, int width, int height)
        : title (overlayTitle),
          cardWidth (width),
          cardHeight (height)
    {
        setWantsKeyboardFocus (true);
        setAccent (*this, colours::foam);

        // Clicks on the fields come here too, see mouseDown.
        addMouseListener (this, true);
    }

    juce::Rectangle<int> Overlay::getCardBounds() const
    {
        return getLocalBounds().withSizeKeepingCentre (cardWidth, cardHeight);
    }

    void Overlay::paint (juce::Graphics& g)
    {
        // The editor behind stays visible but out of reach.
        g.fillAll (colours::depthBottom.withAlpha (0.72f));

        const auto card = getCardBounds().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.fillRoundedRectangle (card.translated (0.0f, 4.0f).expanded (2.0f), 12.0f);
        g.setColour (cardFill);
        g.fillRoundedRectangle (card, 10.0f);
        g.setColour (OceanLookAndFeel::accentOf (*this).withAlpha (0.6f));
        g.drawRoundedRectangle (card.reduced (0.5f), 10.0f, 1.2f);

        g.setColour (OceanLookAndFeel::accentOf (*this));
        g.setFont (juce::Font (juce::FontOptions (15.0f)).boldened());
        g.drawText (title, getCardBounds().reduced (padding, 0).withTrimmedTop (10).removeFromTop (titleHeight - 6), juce::Justification::centredLeft);
    }

    void Overlay::resized()
    {
        layoutCard (getCardBounds().reduced (padding, 0).withTrimmedTop (titleHeight + 6).withTrimmedBottom (padding));
    }

    bool Overlay::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::escapeKey)
        {
            cancel();
            return true;
        }

        if (key == juce::KeyPress::returnKey)
        {
            confirm();
            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::tabKey)
        {
            moveFocus (key.getModifiers().isShiftDown() ? -1 : 1);
            return true;
        }

        // Keys stop here, so that none reach the editor behind.
        return true;
    }

    void Overlay::mouseDown (const juce::MouseEvent& e)
    {
        // A click on a text field: make sure the focus ends up there, see
        // requestFocus. Anything else (a drop-down opening its menu, a
        // button) stops the asking, so as not to fight it.
        const auto fields = getFocusOrder();

        for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        {
            if (std::find (fields.begin(), fields.end(), c) == fields.end())
                continue;

            if (dynamic_cast<juce::TextEditor*> (c) != nullptr)
            {
                requestFocus (*c);
                return;
            }

            break;
        }

        focusTarget = nullptr;
        stopTimer();
    }

    void Overlay::focusFirstField()
    {
        const auto fields = getFocusOrder();
        requestFocus (fields.empty() ? static_cast<juce::Component&> (*this) : *fields.front());
    }

    int Overlay::indexOfFocusedField()
    {
        const auto fields = getFocusOrder();

        for (size_t i = 0; i < fields.size(); ++i)
            if (fields[i]->hasKeyboardFocus (true))
                return (int) i;

        // Not yet arrived: count the one on its way.
        for (size_t i = 0; i < fields.size(); ++i)
            if (fields[i] == focusTarget.getComponent())
                return (int) i;

        return -1;
    }

    void Overlay::moveFocus (int delta)
    {
        const auto fields = getFocusOrder();

        if (fields.empty())
            return;

        const auto count = (int) fields.size();
        const auto current = indexOfFocusedField();
        const auto next = current < 0 ? (delta > 0 ? 0 : count - 1) : ((current + delta) % count + count) % count;
        requestFocus (*fields[(size_t) next]);
    }

    void Overlay::requestFocus (juce::Component& component)
    {
        focusTarget = &component;
        focusRetryUntilMs = juce::Time::getMillisecondCounter() + focusRetryMs;
        tryFocus();
        startTimer (15);
    }

    void Overlay::tryFocus()
    {
        if (auto* target = focusTarget.getComponent(); target != nullptr && target->isShowing() && ! target->hasKeyboardFocus (false))
            target->grabKeyboardFocus();
    }

    void Overlay::timerCallback()
    {
        tryFocus();

        if (juce::Time::getMillisecondCounter() >= focusRetryUntilMs)
        {
            stopTimer();
            focusTarget = nullptr;
        }
    }

    void Overlay::styleButton (juce::TextButton& button, bool primary)
    {
        button.getProperties().set (OceanLookAndFeel::primaryProperty, primary);
        button.setWantsKeyboardFocus (false);
    }

    //==============================================================================
    PresetNameDialog::PresetNameDialog (Mode dialogMode, const Fields& initial, const juce::StringArray& userFolders)
        : Overlay (dialogMode == Mode::saveAs ? "Save preset as" : "Rename preset", 440, dialogMode == Mode::saveAs ? 252 : 130),
          mode (dialogMode),
          folders (userFolders),
          confirmButton (dialogMode == Mode::saveAs ? "Save" : "Rename")
    {
        for (auto* label : { &nameLabel, &authorLabel, &commentLabel, &folderLabel })
            styleLabel (*label);

        for (auto* editor : { &nameEditor, &authorEditor, &commentEditor })
        {
            styleEditor (*editor);
            editor->onReturnKey = [this] { confirm(); };
            editor->onEscapeKey = [this] { cancel(); };
        }

        // The comment wraps over two lines; Return still means Save.
        commentEditor.setMultiLine (true, true);
        commentEditor.setReturnKeyStartsNewLine (false);
        commentEditor.setScrollbarsShown (false);

        nameEditor.setText (initial.name, false);
        nameEditor.onTextChange = [this] { updateConfirmButton(); };
        nameEditor.setTooltip ("The file name. Characters a file name can't hold are left out.");
        authorEditor.setText (initial.author, false);
        commentEditor.setText (initial.comment, false);
        commentEditor.setTooltip ("Shown as the preset's tooltip in the menu.");

        folderBox.addItem ("(top level)", 1);

        for (int i = 0; i < folders.size(); ++i)
            folderBox.addItem (folders[i], i + 2);

        const auto folderIndex = folders.indexOf (initial.folder);
        folderBox.setSelectedId (folderIndex >= 0 ? folderIndex + 2 : 1, juce::dontSendNotification);
        folderBox.setTooltip ("Subfolders are made in your file browser, in the preset folder.");

        styleButton (confirmButton, true);
        styleButton (cancelButton, false);
        confirmButton.onClick = [this] { confirm(); };
        cancelButton.onClick = [this] { cancel(); };

        addAndMakeVisible (nameLabel);
        addAndMakeVisible (nameEditor);

        if (mode == Mode::saveAs)
        {
            for (auto* c : std::initializer_list<juce::Component*> { &authorLabel, &authorEditor, &commentLabel, &commentEditor, &folderLabel, &folderBox })
                addAndMakeVisible (c);
        }

        addAndMakeVisible (confirmButton);
        addAndMakeVisible (cancelButton);

        updateConfirmButton();
    }

    PresetNameDialog::Fields PresetNameDialog::getFields() const
    {
        Fields fields;
        fields.name = nameEditor.getText().trim();
        fields.author = authorEditor.getText().trim();
        fields.comment = commentEditor.getText().trim();

        const auto id = folderBox.getSelectedId();
        fields.folder = id >= 2 ? folders[id - 2] : juce::String();
        return fields;
    }

    void PresetNameDialog::updateConfirmButton()
    {
        confirmButton.setEnabled (PresetLibrary::legalName (nameEditor.getText()).isNotEmpty());
    }

    void PresetNameDialog::confirm()
    {
        // The name itself, not the button: a text change reaches the button
        // as a message, so its state can lag behind a typed Return.
        if (PresetLibrary::legalName (nameEditor.getText()).isEmpty())
            return;

        if (onConfirm != nullptr)
            onConfirm (getFields());
    }

    void PresetNameDialog::cancel()
    {
        if (onCancel != nullptr)
            onCancel();
    }

    std::vector<juce::Component*> PresetNameDialog::getFocusOrder()
    {
        if (mode == Mode::rename)
            return { &nameEditor };

        return { &nameEditor, &authorEditor, &commentEditor, &folderBox };
    }

    void PresetNameDialog::layoutCard (juce::Rectangle<int> area)
    {
        const auto row = [&area] (int height, juce::Label& label, juce::Component& field) {
            auto r = area.removeFromTop (height);
            area.removeFromTop (8);
            label.setBounds (r.removeFromLeft (labelWidth).withHeight (fieldHeight));
            field.setBounds (r);
        };

        row (fieldHeight, nameLabel, nameEditor);

        if (mode == Mode::saveAs)
        {
            row (fieldHeight, authorLabel, authorEditor);
            row (46, commentLabel, commentEditor);
            row (fieldHeight, folderLabel, folderBox);
        }

        auto buttons = area.removeFromBottom (buttonHeight);
        confirmButton.setBounds (buttons.removeFromRight (buttonWidth));
        buttons.removeFromRight (8);
        cancelButton.setBounds (buttons.removeFromRight (buttonWidth));
    }

    //==============================================================================
    MessageDialog::MessageDialog (const juce::String& dialogTitle,
        const juce::String& text,
        const juce::String& confirmText,
        const juce::String& cancelText,
        int width,
        int height)
        : Overlay (dialogTitle, width, height),
          message (text),
          confirmButton (confirmText),
          cancelButton (cancelText)
    {
        messageLabel.setText (message, juce::dontSendNotification);
        messageLabel.setFont (juce::FontOptions (14.0f));
        messageLabel.setColour (juce::Label::textColourId, colours::text);
        messageLabel.setJustificationType (juce::Justification::topLeft);
        messageLabel.setBorderSize ({});

        styleButton (confirmButton, true);
        styleButton (cancelButton, false);
        confirmButton.onClick = [this] { confirm(); };
        cancelButton.onClick = [this] { cancel(); };

        addAndMakeVisible (messageLabel);
        addAndMakeVisible (confirmButton);
        addChildComponent (cancelButton);
        cancelButton.setVisible (cancelText.isNotEmpty());
    }

    void MessageDialog::confirm()
    {
        if (onConfirm != nullptr)
            onConfirm();
    }

    void MessageDialog::cancel()
    {
        // A note with only OK: Escape means OK.
        if (! hasCancelButton())
            confirm();
        else if (onCancel != nullptr)
            onCancel();
    }

    void MessageDialog::layoutCard (juce::Rectangle<int> area)
    {
        auto buttons = area.removeFromBottom (buttonHeight);
        confirmButton.setBounds (buttons.removeFromRight (buttonWidth));
        buttons.removeFromRight (8);
        cancelButton.setBounds (buttons.removeFromRight (buttonWidth));

        messageLabel.setBounds (area.withTrimmedBottom (8));
    }
}
