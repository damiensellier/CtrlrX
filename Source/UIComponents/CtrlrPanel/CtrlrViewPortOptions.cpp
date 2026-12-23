#include "stdafx.h"
#include "CtrlrViewPortOptions.h"
#include "CtrlrIDs.h"

CtrlrViewPortOptions CtrlrViewPortOptions::fromEditorTree(const juce::ValueTree &ed)
{
    CtrlrViewPortOptions o;
    o.resizable = ed.getProperty(Ids::uiViewPortResizable, true);
    o.scrollBars = ed.getProperty(Ids::uiViewPortShowScrollBars, true);
    o.fixedAspectRatio = ed.getProperty(Ids::uiViewPortEnableFixedAspectRatio, false);
    o.aspectRatio = ed.getProperty(Ids::uiViewPortFixedAspectRatio, 1.5);
    o.resizeLimits = ed.getProperty(Ids::uiViewPortEnableResizeLimits, false);
    o.minWidth = ed.getProperty(Ids::uiViewPortMinWidth, 0);
    o.minHeight = ed.getProperty(Ids::uiViewPortMinHeight, 0);
    o.maxWidth = ed.getProperty(Ids::uiViewPortMaxWidth, 0);
    o.maxHeight = ed.getProperty(Ids::uiViewPortMaxHeight, 0);
    return o;
}

CtrlrViewPortOptions::WindowRules CtrlrViewPortOptions::windowRules(int startWidth, int startHeight) const
{
    WindowRules r;
    r.resizable = resizable;

    const bool allFourLimits = minWidth != 0 && minHeight != 0 && maxWidth != 0 && maxHeight != 0;

    if (fixedAspectRatio && aspectRatio > 0.0) {
        r.aspectRatio = aspectRatio;

        if (resizeLimits) {
            // With the ratio, the two widths give the limits; the heights follow from the ratio.
            // (A branch for all four limits came after this one and was never reached.)
            if (minWidth != 0 && maxWidth != 0) {
                r.minWidth = minWidth;
                r.minHeight = juce::roundToInt(minWidth / aspectRatio);
                r.maxWidth = maxWidth;
                r.maxHeight = juce::roundToInt(maxWidth / aspectRatio);
            }
        }
        else {
            r.minWidth = startWidth;
            r.minHeight = startHeight;
        }
    }
    else if (resizeLimits && allFourLimits) {
        r.minWidth = minWidth;
        r.minHeight = minHeight;
        r.maxWidth = maxWidth;
        r.maxHeight = maxHeight;
    }

    return r;
}
