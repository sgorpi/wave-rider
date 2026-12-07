/*  Wave Rider — the preset librarian's overlays and dialogs
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/*  The preset librarian's overlays: Save As, Rename, and the confirms and
    notes. Each covers the whole MainPanel with a dimmed background and a
    card in the middle, in the Ocean look. They are components inside the
    editor, not separate windows: a modal loop is not allowed in a plugin,
    and some hosts handle extra windows badly.

    docs/presets.md, "Behaviour"; docs/architecture.md, "Presets", "Parts".
*/
namespace ui
{
    class Overlay;

    /** Shows overlays above everything else, as a stack: a confirm can sit on
        top of the dialog that asked for it, and Cancel goes back to it. */
    class OverlayHost
    {
    public:
        virtual ~OverlayHost() = default;

        virtual void showOverlay (std::unique_ptr<Overlay> overlay) = 0;

        /** Hides the overlay at once. It is deleted later, so this may be
            called from inside one of its own callbacks. */
        virtual void closeOverlay (Overlay& overlay) = 0;

        /** The overlay on top, or nullptr. */
        virtual Overlay* getTopOverlay() const = 0;
    };

    /** A dimmed cover with a card in the middle. Escape cancels, Return
        confirms, Tab and Shift+Tab cycle through the fields. */
    class Overlay : public juce::Component,
                    private juce::Timer
    {
    public:
        Overlay (const juce::String& title, int cardWidth, int cardHeight);

        /** What Escape and a Cancel button do. */
        virtual void cancel() = 0;

        /** What Return does. */
        virtual void confirm() = 0;

        /** The fields that take keyboard input, in Tab order. */
        virtual std::vector<juce::Component*> getFocusOrder() { return {}; }

        /** Gives the first field (or the overlay itself, if it has none) the
            keyboard focus. */
        void focusFirstField();

        /** Moves the focus to the next (+1) or previous (-1) field, wrapping around. */
        void moveFocus (int delta);

        /** Gives `component` the keyboard focus, and keeps asking for it for
            a short while.

            A plugin window inside a Linux host gets the system's keyboard
            focus only some time after the click that asked for it. Until
            then, JUCE drops a focus request, and when the focus does arrive
            it goes back to whichever component had it last, not the field
            that was clicked. Asking again until the window's focus has
            settled puts it where the user wanted it. */
        void requestFocus (juce::Component& component);

        /** The component the overlay is still trying to focus, if any. */
        juce::Component* getFocusTarget() const noexcept { return focusTarget.getComponent(); }

        const juce::String& getTitle() const noexcept { return title; }

        /** The card, centred in the overlay. */
        juce::Rectangle<int> getCardBounds() const;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void mouseDown (const juce::MouseEvent&) override;

    protected:
        /** Lay out the card's content inside `area`, below the title. */
        virtual void layoutCard (juce::Rectangle<int> area) = 0;

        static void styleButton (juce::TextButton& button, bool primary);

    private:
        /** How long requestFocus keeps asking. */
        static constexpr juce::uint32 focusRetryMs = 1000;

        int indexOfFocusedField();
        void timerCallback() override;
        void tryFocus();

        juce::String title;
        int cardWidth, cardHeight;

        juce::Component::SafePointer<juce::Component> focusTarget;
        juce::uint32 focusRetryUntilMs = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Overlay)
    };

    /** Save As (name, author, comment and folder) or Rename (name only). */
    class PresetNameDialog : public Overlay
    {
    public:
        enum class Mode
        {
            saveAs,
            rename
        };

        struct Fields
        {
            juce::String name;
            juce::String author;
            juce::String comment;
            juce::String folder; // relative subfolder with '/', empty for the top level
        };

        /** `folders` are the existing user subfolders; the top level is added. */
        PresetNameDialog (Mode mode, const Fields& initial, const juce::StringArray& folders);

        std::function<void (const Fields&)> onConfirm;
        std::function<void()> onCancel;

        Fields getFields() const;

        void cancel() override;
        std::vector<juce::Component*> getFocusOrder() override;

        /** Presses the confirm button, if the name is usable. */
        void confirm() override;

        // For the tests.
        Mode getMode() const noexcept { return mode; }
        juce::TextEditor& getNameEditor() noexcept { return nameEditor; }
        juce::TextEditor& getAuthorEditor() noexcept { return authorEditor; }
        juce::TextEditor& getCommentEditor() noexcept { return commentEditor; }
        juce::ComboBox& getFolderBox() noexcept { return folderBox; }
        juce::TextButton& getConfirmButton() noexcept { return confirmButton; }
        juce::TextButton& getCancelButton() noexcept { return cancelButton; }

    private:
        void layoutCard (juce::Rectangle<int> area) override;
        void updateConfirmButton();

        Mode mode;
        juce::StringArray folders;

        juce::Label nameLabel { {}, "Name" }, authorLabel { {}, "Author" }, commentLabel { {}, "Comment" }, folderLabel { {}, "Folder" };
        juce::TextEditor nameEditor, authorEditor, commentEditor;
        juce::ComboBox folderBox;
        juce::TextButton confirmButton, cancelButton { "Cancel" };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetNameDialog)
    };

    /** A question with a confirm and a cancel button, or a note with only OK. */
    class MessageDialog : public Overlay
    {
    public:
        /** An empty `cancelText` leaves out the cancel button. */
        MessageDialog (const juce::String& title,
            const juce::String& message,
            const juce::String& confirmText,
            const juce::String& cancelText = {},
            int cardWidth = 400,
            int cardHeight = 150);

        std::function<void()> onConfirm;
        std::function<void()> onCancel;

        void cancel() override;
        void confirm() override;

        // For the tests.
        const juce::String& getMessage() const noexcept { return message; }
        juce::TextButton& getConfirmButton() noexcept { return confirmButton; }
        juce::TextButton& getCancelButton() noexcept { return cancelButton; }
        bool hasCancelButton() const noexcept { return cancelButton.isVisible(); }

    private:
        void layoutCard (juce::Rectangle<int> area) override;

        juce::String message;
        juce::Label messageLabel;
        juce::TextButton confirmButton, cancelButton;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MessageDialog)
    };
}
