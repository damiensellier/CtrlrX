#pragma once

#include "CtrlrMacros.h"

class CtrlrPanel;

/** Added v8.0.100. Patch files, after John Goodland's v8.62 and v8.63: the values of a panel's
    modulators and the texts of its labels as JSON, by modulator name.

    { "header": { "panelName": "...", "UID": "..." },
      "patch":  { "<modulator>": <value>, ... },
      "labels": { "<modulator>": "<text>", ... } }

    Static modulators, and those with modulatorValueSaveToFile off, are left out. */
class CtrlrPanelPatchFile
{
    public:
        struct LoadResult
        {
            int numValues = 0, numLabels = 0;
            StringArray notLoaded; // names the panel doesn't have, or with a value that isn't a number
        };

        static var toJson (CtrlrPanel &panel);

        /** Whether the file was made by this panel (same UID; same name if either has no UID). */
        static bool isForPanel (const var &json, CtrlrPanel &panel);

        /** Fails if the JSON holds no patch. Checks the panel first: see isForPanel(). */
        static Result check (const var &json);

        /** Sets the values. Nothing is sent: MIDI output is paused meanwhile. */
        static LoadResult apply (const var &json, CtrlrPanel &panel);

        // With the dialogs, for the menu and Lua
        static void saveWithDialog (CtrlrPanel &panel);
        static void loadWithDialog (CtrlrPanel &panel);
};
