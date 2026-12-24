#pragma once

#include "JuceHeader.h"

#include <optional>

// Added v8.0.100. The window of an exported (restricted) instance: its mode (uiViewPortMode), its
// size when it opens, how it may be resized, and the zoom of a Scaled panel. The plugin editor,
// the standalone window and the panel editor take these rules from here, and tests can check them
// without an exported instance.
struct CtrlrViewPortOptions
{
    // Scrollable: resizable, scroll bars. Fixed: the panel's size, not resizable. Scaled: the panel
    // is zoomed to the window, which keeps the panel's aspect ratio. Legacy: the four properties of
    // 5.6.28 (uiViewPortResizable, uiViewPortShowScrollBars, uiViewPortEnableFixedAspectRatio,
    // uiViewPortFixedAspectRatio); the panel scales itself from luaViewPortResized, if it wants to.
    enum class Mode
    {
        Scrollable,
        Fixed,
        Scaled,
        Legacy
    };

    static Mode modeFromString(const juce::String &text); // an unknown text is Scrollable
    static juce::String modeToString(Mode mode);

    // The mode of a panel saved before uiViewPortMode. Legacy when it has the four properties of
    // Legacy and was saved by 5.6.29 or later (panelLegacyMode: uiPanelLegacyMode after the load);
    // else migratedMode().
    static Mode modeAtLoad(const juce::ValueTree &savedEditor, bool panelLegacyMode);

    // The one of the three new modes that comes closest to the four properties of Legacy.
    static Mode migratedMode(const juce::ValueTree &savedEditor);

    Mode mode = Mode::Scrollable;
    bool resizeLimits = false;
    int minWidth = 0;
    int minHeight = 0;
    int maxWidth = 0;
    int maxHeight = 0;
    int startWidth = 0;  // uiViewPortWidth: the start size in Scrollable; 0 = none chosen
    int startHeight = 0; // uiViewPortHeight
    int canvasWidth = 800;
    int canvasHeight = 600;
    double zoom = 1.0;     // the saved uiPanelZoom
    int menuBarHeight = 0; // 0: no menu bar
    bool fitWindowToCanvasOnOpen = true; // Scaled standalone: open at the canvas size, not the remembered one
    bool autoFitToDisplay = true;        // Scaled standalone: shrink the window to the display
    bool legacyResizable = true;         // Legacy: uiViewPortResizable
    bool legacyScrollBars = true;        // Legacy: uiViewPortShowScrollBars
    bool legacyFixedAspectRatio = false; // Legacy: uiViewPortEnableFixedAspectRatio
    double legacyAspectRatio = 1.5;      // Legacy: uiViewPortFixedAspectRatio

    // menuBarHeight: the height of the menu bar when the panel shows it.
    static CtrlrViewPortOptions fromEditorTree(const juce::ValueTree &uiPanelEditor, int menuBarHeight);

    bool resizable() const { return mode == Mode::Legacy ? legacyResizable : mode != Mode::Fixed; }
    bool scrollBars() const { return mode == Mode::Legacy ? legacyScrollBars : mode == Mode::Scrollable; }
    bool scaled() const { return mode == Mode::Scaled; }

    // The canvas at its saved zoom, plus the menu bar.
    juce::Point<int> panelSize() const;

    // The size of the window's content (panel and menu bar) when it opens. remembered: the size the
    // user left it at, if the window has one.
    juce::Point<int> startSize(std::optional<juce::Point<int>> remembered) const;

    // The same for the standalone window, with the two Scaled options. display: the size its content
    // can have on the display (the work area without the window's frame).
    juce::Point<int> standaloneStartSize(std::optional<juce::Point<int>> remembered, juce::Point<int> display) const;

    // Scaled: the zoom at which the canvas fits a panel area of this size (the menu bar not
    // included).
    double zoomFor(int panelWidth, int panelHeight) const;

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

    // start: the start size; a Scaled window's minimum is never larger.
    WindowRules windowRules(std::optional<juce::Point<int>> start = std::nullopt) const;

    // Window: a juce::AudioProcessorEditor or a juce::ResizableWindow. Call it after the window has
    // its start size: the limits are applied to it.
    template <typename Window> static void apply(const WindowRules &rules, Window &window)
    {
        window.setResizable(rules.resizable, rules.resizable); // a window that isn't resizable gets no corner grip

        //if (auto* constrainer = getConstrainer()) // According to GoodWeather, auto* returns type warning in VS.
        if (auto constrainer = window.getConstrainer()) // Updated v.5.6.31. Though auto* stresses better the intent that var is a pointer.
        {
            if (rules.aspectRatio > 0.0)
                constrainer->setFixedAspectRatio(rules.aspectRatio);

            if (rules.maxWidth >= 0)
                window.setResizeLimits(rules.minWidth, rules.minHeight, rules.maxWidth, rules.maxHeight);
            else if (rules.minWidth >= 0)
                constrainer->setMinimumSize(rules.minWidth, rules.minHeight);

            window.setBoundsConstrained(window.getBounds());
        }
    }
};
