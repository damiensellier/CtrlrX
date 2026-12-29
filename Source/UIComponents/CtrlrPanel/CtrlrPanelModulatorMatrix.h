#pragma once

#include "CtrlrMacros.h"
#include "CtrlrModulator/CtrlrModulator.h"

class CtrlrPanelEditor;

/** Added v8.0.100. The Flag Matrix tab of the panel properties, after John Goodland's v8.62: one row
    per modulator with its flags for snapshots and patch files, a search field, and a button per
    column that sets the flag of every modulator in the list. */
class CtrlrPanelModulatorMatrix : public Component,
                                  public TableListBoxModel,
                                  private ValueTree::Listener,
                                  private AsyncUpdater
{
    public:
        enum Column
        {
            nameColumn = 1,
            excludeColumn, // modulatorExcludeFromSnapshot
            staticColumn,  // modulatorIsStatic
            saveColumn     // modulatorValueSaveToFile
        };

        CtrlrPanelModulatorMatrix (CtrlrPanelEditor &_owner);
        ~CtrlrPanelModulatorMatrix() override;

        static bool getFlag (const CtrlrModulator &modulator, int column);
        /** A static modulator has no MIDI message, so setting "static" also excludes it from snapshots. */
        static void setFlag (CtrlrModulator &modulator, int column, bool shouldBeOn);
        /** Sets the flag of all listed modulators, or clears it if they all have it. */
        void toggleAll (int column);

        void setFilter (const String &text);
        StringArray getListedNames() const;

        void resized() override;
        void visibilityChanged() override;
        int getNumRows() override;
        void paintRowBackground (Graphics &g, int row, int width, int height, bool isSelected) override;
        void paintCell (Graphics &g, int row, int column, int width, int height, bool isSelected) override;
        Component *refreshComponentForCell (int row, int column, bool isSelected, Component *existing) override;

    private:
        void refresh();
        void handleAsyncUpdate() override;
        void valueTreePropertyChanged (ValueTree &tree, const Identifier &property) override;
        void valueTreeChildAdded (ValueTree &parent, ValueTree &child) override;
        void valueTreeChildRemoved (ValueTree &parent, ValueTree &child, int index) override;

        CtrlrPanelEditor &owner;
        ValueTree panelTree;
        TextEditor searchField;
        TextButton allButtons[3];
        TableListBox table;
        Array<WeakReference<CtrlrModulator>> listed;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CtrlrPanelModulatorMatrix)
};
