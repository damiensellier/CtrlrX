#pragma once
#include "CtrlrGenericHelp.h"
#include <JuceHeader.h>

// The help window: a Back button over a viewport that shows the help documents.
// Updated v8.0.100. One per editor, which owns it, so it closes with the editor or the app (John's
// window deleted itself and could outlive both). It shows itself in a window from
// CtrlrDialogWindow::showNonModalDialog(), placed like the other dialog windows; the close button
// hides it, and the next help it shows brings it back.
class CtrlrHelpWindow : public juce::Component
{
    public:
        explicit CtrlrHelpWindow(CtrlrGenericHelp::Sources sources = CtrlrGenericHelp::manualSources());
        ~CtrlrHelpWindow() override;

        // Shows the document (at a #section, if one is given) and brings the window to the front;
        // the first call opens it, centred around centreAround (macOS, Windows). An empty title
        // takes the document's first heading. False if there is no such document.
        bool show(const juce::String &path, const juce::String &title, juce::Component *centreAround = nullptr,
                  const juce::String &section = {});
        bool isWindowVisible() const
        {
            return window != nullptr && window->isVisible();
        }
        juce::DialogWindow *getWindow() const
        {
            return window.get();
        }
        CtrlrGenericHelp &getHelp()
        {
            return *help;
        }
        juce::Button &getBackButton()
        {
            return backButton;
        }

        void resized() override;

    private:
        void documentChanged();

        class HelpLookAndFeel : public juce::LookAndFeel_V4
        {
            public:
                int getDefaultScrollbarWidth() override
                {
                    return 14; // makes Windows scrollbar visible
                }
        };

        HelpLookAndFeel helpLookAndFeel; // before the viewport, which uses it
        juce::TextButton backButton{"Back"};
        juce::Viewport viewport;
        CtrlrGenericHelp *help; // owned by the viewport
        std::unique_ptr<juce::DialogWindow> window;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CtrlrHelpWindow)
};
