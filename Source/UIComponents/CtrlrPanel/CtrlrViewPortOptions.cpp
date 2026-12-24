#include "stdafx.h"
#include "CtrlrViewPortOptions.h"
#include "CtrlrIDs.h"
#include "CtrlrMacros.h"

CtrlrViewPortOptions::Mode CtrlrViewPortOptions::modeFromString(const juce::String &text)
{
    if (text == "Fixed")
        return Mode::Fixed;
    if (text == "Scaled")
        return Mode::Scaled;
    if (text == "Legacy")
        return Mode::Legacy;
    return Mode::Scrollable;
}

juce::String CtrlrViewPortOptions::modeToString(Mode mode)
{
    switch (mode)
    {
    case Mode::Fixed:
        return "Fixed";
    case Mode::Scaled:
        return "Scaled";
    case Mode::Legacy:
        return "Legacy";
    case Mode::Scrollable:
        break;
    }
    return "Scrollable";
}

CtrlrViewPortOptions::Mode CtrlrViewPortOptions::modeAtLoad(const juce::ValueTree &savedEditor, bool panelLegacyMode)
{
    // A panel older than 5.6.29 has no luaViewPortResized that could depend on them.
    if (!panelLegacyMode
        && savedEditor.hasProperty(Ids::uiViewPortResizable)
        && savedEditor.hasProperty(Ids::uiViewPortShowScrollBars)
        && savedEditor.hasProperty(Ids::uiViewPortEnableFixedAspectRatio)
        && savedEditor.hasProperty(Ids::uiViewPortFixedAspectRatio))
        return Mode::Legacy;
    return migratedMode(savedEditor);
}

CtrlrViewPortOptions::Mode CtrlrViewPortOptions::migratedMode(const juce::ValueTree &savedEditor)
{
    if (!(bool)savedEditor.getProperty(Ids::uiViewPortResizable, true))
        return Mode::Fixed;
    if ((bool)savedEditor.getProperty(Ids::uiViewPortEnableFixedAspectRatio, false))
        return Mode::Scaled; // what a panel did with the ratio and a luaViewPortResized method
    return Mode::Scrollable;
}

CtrlrViewPortOptions CtrlrViewPortOptions::fromEditorTree(const juce::ValueTree &ed, int menuBarHeight)
{
    CtrlrViewPortOptions o;
    o.mode = modeFromString(ed.getProperty(Ids::uiViewPortMode).toString());
    o.resizeLimits = ed.getProperty(Ids::uiViewPortEnableResizeLimits, false);
    o.minWidth = ed.getProperty(Ids::uiViewPortMinWidth, 0);
    o.minHeight = ed.getProperty(Ids::uiViewPortMinHeight, 0);
    o.maxWidth = ed.getProperty(Ids::uiViewPortMaxWidth, 0);
    o.maxHeight = ed.getProperty(Ids::uiViewPortMaxHeight, 0);
    o.startWidth = ed.getProperty(Ids::uiViewPortWidth, 0);
    o.startHeight = ed.getProperty(Ids::uiViewPortHeight, 0);

    const auto canvas = VAR2RECT(ed.getProperty(Ids::uiPanelCanvasRectangle, "0 0 800 600"));
    o.canvasWidth = canvas.getWidth() > 0 ? canvas.getWidth() : 800;
    o.canvasHeight = canvas.getHeight() > 0 ? canvas.getHeight() : 600;

    const double savedZoom = ed.getProperty(Ids::uiPanelZoom, 1.0);
    o.zoom = savedZoom >= MINZOOM && savedZoom <= MAXZOOM ? savedZoom : 1.0;
    o.menuBarHeight = juce::jmax(0, menuBarHeight);
    o.fitWindowToCanvasOnOpen = ed.getProperty(Ids::uiViewPortFitWindowToCanvasOnOpen, true);
    o.autoFitToDisplay = ed.getProperty(Ids::uiViewPortAutoFitToDisplay, true);
    o.legacyResizable = ed.getProperty(Ids::uiViewPortResizable, true);
    o.legacyScrollBars = ed.getProperty(Ids::uiViewPortShowScrollBars, true);
    o.legacyFixedAspectRatio = ed.getProperty(Ids::uiViewPortEnableFixedAspectRatio, false);
    o.legacyAspectRatio = ed.getProperty(Ids::uiViewPortFixedAspectRatio, 1.5);
    return o;
}

juce::Point<int> CtrlrViewPortOptions::panelSize() const
{
    return {juce::roundToInt(canvasWidth * zoom), juce::roundToInt(canvasHeight * zoom) + menuBarHeight};
}

juce::Point<int> CtrlrViewPortOptions::startSize(std::optional<juce::Point<int>> remembered) const
{
    const auto panel = panelSize();

    switch (mode)
    {
    case Mode::Fixed:
        return panel;

    case Mode::Scaled:
    case Mode::Legacy: // as before the modes: uiViewPortWidth/Height are the current size
        return remembered ? *remembered : juce::Point<int>(canvasWidth, canvasHeight + menuBarHeight);

    case Mode::Scrollable:
        break;
    }

    // A start size the author chose wins at every start; larger than the panel is the panel's size.
    if (startWidth > 0 || startHeight > 0)
        return {startWidth > 0 ? juce::jmin(startWidth, panel.x) : panel.x,
                startHeight > 0 ? juce::jmin(startHeight + menuBarHeight, panel.y) : panel.y};

    return remembered ? *remembered : panel;
}

juce::Point<int> CtrlrViewPortOptions::standaloneStartSize(std::optional<juce::Point<int>> remembered,
                                                           juce::Point<int> display) const
{
    if (mode != Mode::Scaled)
        return startSize(remembered);

    // The remembered size can be older than the panel (francoisuk).
    auto size = startSize(fitWindowToCanvasOnOpen ? std::nullopt : remembered);

    if (autoFitToDisplay && display.x > 0 && display.y > menuBarHeight)
    {
        const double panelHeight = juce::jmax(1, size.y - menuBarHeight);
        const double scale = juce::jmin(1.0, (double)display.x / size.x, (display.y - menuBarHeight) / panelHeight);
        if (scale < 1.0)
            size = {juce::roundToInt(size.x * scale), juce::roundToInt(panelHeight * scale) + menuBarHeight};
    }

    return size;
}

double CtrlrViewPortOptions::zoomFor(int panelWidth, int panelHeight) const
{
    if (panelWidth <= 0 || panelHeight <= 0)
        return zoom;

    const double fit = juce::jmin((double)panelWidth / canvasWidth, (double)panelHeight / canvasHeight);
    return juce::jlimit(MINZOOM, MAXZOOM, fit);
}

CtrlrViewPortOptions::WindowRules CtrlrViewPortOptions::windowRules(std::optional<juce::Point<int>> start) const
{
    WindowRules r;
    r.resizable = resizable();

    if (mode == Mode::Scrollable)
    {
        if (resizeLimits && minWidth > 0 && minHeight > 0 && maxWidth > 0 && maxHeight > 0)
        {
            r.minWidth = minWidth;
            r.minHeight = minHeight;
            r.maxWidth = maxWidth;
            r.maxHeight = maxHeight;
        }
    }
    else if (mode == Mode::Scaled)
    {
        // The window at 100 %, menu bar included. The menu bar doesn't scale, so at other sizes a
        // few pixels beside the panel show the viewport's background.
        r.aspectRatio = (double)canvasWidth / (canvasHeight + menuBarHeight);

        if (resizeLimits && minWidth > 0 && maxWidth > 0)
        {
            r.minWidth = minWidth;
            r.minHeight = juce::roundToInt(minWidth / r.aspectRatio);
            r.maxWidth = maxWidth;
            r.maxHeight = juce::roundToInt(maxWidth / r.aspectRatio);
        }
        else
        {
            r.minWidth = juce::roundToInt(canvasWidth * 0.5); // down to half the canvas
            if (start)
                r.minWidth = juce::jmin(r.minWidth, start->x);
            r.minHeight = juce::roundToInt(r.minWidth / r.aspectRatio);
        }
    }
    else if (mode == Mode::Legacy)
    {
        const bool fourLimits = resizeLimits && minWidth > 0 && minHeight > 0 && maxWidth > 0 && maxHeight > 0;

        if (legacyFixedAspectRatio && legacyAspectRatio > 0.0)
        {
            r.aspectRatio = legacyAspectRatio;

            if (resizeLimits && minWidth > 0 && maxWidth > 0)
            {
                r.minWidth = minWidth;
                r.minHeight = juce::roundToInt(minWidth / legacyAspectRatio);
                r.maxWidth = maxWidth;
                r.maxHeight = juce::roundToInt(maxWidth / legacyAspectRatio);
            }
            else if (fourLimits)
            {
                r.minWidth = minWidth;
                r.minHeight = minHeight;
                r.maxWidth = maxWidth;
                r.maxHeight = maxHeight;
            }
            else if (!resizeLimits)
            {
                // The size of the first opening. 5.6.28 took the size the window opened at, so it
                // never got smaller again.
                r.minWidth = canvasWidth;
                r.minHeight = canvasHeight + menuBarHeight;
            }
        }
        else if (fourLimits)
        {
            r.minWidth = minWidth;
            r.minHeight = minHeight;
            r.maxWidth = maxWidth;
            r.maxHeight = maxHeight;
        }
    }

    return r;
}
