#pragma once

#include "JuceHeader.h"

// Added v8.0.100. How the window of an exported (restricted) instance may be resized, read from
// the panel's uiPanelEditor tree. The plugin editor and the standalone window had a copy each;
// both use these rules now, and tests can check them without an exported instance.
struct CtrlrViewPortOptions
{
        bool resizable = true;
        bool scrollBars = true;
        bool fixedAspectRatio = false;
        double aspectRatio = 1.5; // width / height; CtrlrPanelEditor keeps it at the canvas' ratio
        bool resizeLimits = false;
        int minWidth = 0;
        int minHeight = 0;
        int maxWidth = 0;
        int maxHeight = 0;

        static CtrlrViewPortOptions fromEditorTree(const juce::ValueTree &uiPanelEditor);

        // What a window of the panel gets. A size of -1 is not set (JUCE's default stays).
        struct WindowRules
        {
                bool resizable = true;
                double aspectRatio = 0.0; // 0: free
                int minWidth = -1;
                int minHeight = -1;
                int maxWidth = -1; // -1 with a minimum set: only the minimum
                int maxHeight = -1;
        };

        // startWidth, startHeight: the size of the window when it opens.
        WindowRules windowRules(int startWidth, int startHeight) const;

        // Window: a juce::AudioProcessorEditor or a juce::ResizableWindow.
        template <typename Window> static void apply(const WindowRules &rules, Window &window)
        {
            window.setResizable(rules.resizable, true);

            //if (auto* constrainer = getConstrainer()) // According to GoodWeather, auto* returns type warning in VS.
            if (auto constrainer = window.getConstrainer()) // Updated v.5.6.31. Though auto* stresses better the intent that var is a pointer.
            {
                if (rules.aspectRatio > 0.0)
                    constrainer->setFixedAspectRatio(rules.aspectRatio);

                if (rules.maxWidth >= 0)
                    window.setResizeLimits(rules.minWidth, rules.minHeight, rules.maxWidth, rules.maxHeight);
                else if (rules.minWidth >= 0)
                    constrainer->setMinimumSize(rules.minWidth, rules.minHeight);
            }
        }
};
