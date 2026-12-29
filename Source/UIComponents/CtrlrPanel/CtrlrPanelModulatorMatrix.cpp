#include "stdafx.h"
#include "CtrlrPanelModulatorMatrix.h"
#include "CtrlrFuzzyMatch.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanelEditor.h"

namespace
{
    constexpr int flagColumnWidth = 62;

    Identifier flagProperty (int column)
    {
        switch (column)
        {
            case CtrlrPanelModulatorMatrix::excludeColumn: return Ids::modulatorExcludeFromSnapshot;
            case CtrlrPanelModulatorMatrix::staticColumn:  return Ids::modulatorIsStatic;
            default:                                       return Ids::modulatorValueSaveToFile;
        }
    }

    // A box of the table. It is reused for other rows, so it asks for its modulator when clicked.
    struct FlagButton : public ToggleButton
    {
        WeakReference<CtrlrModulator> modulator;
        int column = 0;

        void clicked() override
        {
            if (modulator == nullptr)
                return;

            modulator->getOwnerPanel().getUndoManager()->beginNewTransaction ("Set flag of " + modulator->getName());
            CtrlrPanelModulatorMatrix::setFlag (*modulator, column, getToggleState());
        }
    };
}

CtrlrPanelModulatorMatrix::CtrlrPanelModulatorMatrix (CtrlrPanelEditor &_owner)
    : owner (_owner), panelTree (_owner.getOwner().getPanelTree())
{
    searchField.setTextToShowWhenEmpty ("Filter modulators...", Colours::grey);
    searchField.onTextChange = [this] { refresh(); };
    addAndMakeVisible (searchField);

    const std::pair<const char *, const char *> columns[] = {
        { "Exclude", "Leave the modulator out of snapshots" },
        { "Static", "The modulator has no MIDI message (this also excludes it from snapshots)" },
        { "Save", "Save the value in patch files" }
    };

    auto &header = table.getHeader();
    header.addColumn ("Modulator", nameColumn, 100, 40, -1, TableHeaderComponent::visible);

    for (int i = 0; i < 3; ++i)
    {
        const int column = excludeColumn + i;
        header.addColumn (columns[i].first, column, flagColumnWidth, flagColumnWidth, flagColumnWidth, TableHeaderComponent::visible);
        allButtons[i].setButtonText ("All");
        allButtons[i].setTooltip (String (columns[i].second) + ": all modulators in the list on, or off if they all are");
        allButtons[i].onClick = [this, column] { toggleAll (column); };
        addAndMakeVisible (allButtons[i]);
    }

    table.setModel (this);
    table.setHeaderHeight (24);
    table.setRowHeight (22);
    addAndMakeVisible (table);

    panelTree.addListener (this);
    refresh();
}

CtrlrPanelModulatorMatrix::~CtrlrPanelModulatorMatrix()
{
    panelTree.removeListener (this);
    table.setModel (nullptr);
}

bool CtrlrPanelModulatorMatrix::getFlag (const CtrlrModulator &modulator, int column)
{
    return modulator.getProperty (flagProperty (column), column == saveColumn);
}

void CtrlrPanelModulatorMatrix::setFlag (CtrlrModulator &modulator, int column, bool shouldBeOn)
{
    if (column == saveColumn && shouldBeOn)
    {
        modulator.removeProperty (Ids::modulatorValueSaveToFile); // on is the default: nothing in the panel file
        return;
    }

    modulator.setProperty (flagProperty (column), shouldBeOn, true);

    if (column == staticColumn && shouldBeOn)
        modulator.setProperty (Ids::modulatorExcludeFromSnapshot, true, true);
}

void CtrlrPanelModulatorMatrix::toggleAll (int column)
{
    Array<CtrlrModulator *> targets;
    bool allOn = true;

    for (auto &m : listed)
    {
        // A static modulator is never in a snapshot, whatever its Exclude box says
        if (m == nullptr || (column == excludeColumn && m->isStatic()))
            continue;

        targets.add (m);
        allOn = allOn && getFlag (*m, column);
    }

    owner.getOwner().getUndoManager()->beginNewTransaction ("Set flags");

    for (auto *m : targets)
        setFlag (*m, column, ! allOn);
}

void CtrlrPanelModulatorMatrix::setFilter (const String &text)
{
    searchField.setText (text, false);
    refresh();
}

StringArray CtrlrPanelModulatorMatrix::getListedNames() const
{
    StringArray names;
    for (auto &m : listed)
        if (m != nullptr)
            names.add (m->getName());
    return names;
}

void CtrlrPanelModulatorMatrix::refresh()
{
    const String query = searchField.getText().trim();
    std::vector<std::pair<double, CtrlrModulator *>> found;

    for (auto *m : owner.getOwner().getModulators())
    {
        const double score = query.isEmpty() ? 1.0 : CtrlrFuzz::scoreMatch (query, m->getName());
        if (score > 0.0)
            found.push_back ({ score, m });
    }

    std::stable_sort (found.begin(), found.end(), [] (const auto &a, const auto &b) { return a.first > b.first; });

    listed.clearQuick();
    for (const auto &f : found)
        listed.add (f.second);

    table.updateContent();
    table.repaint();
}

void CtrlrPanelModulatorMatrix::handleAsyncUpdate()
{
    if (isVisible()) // else visibilityChanged() does it
        refresh();
}

void CtrlrPanelModulatorMatrix::visibilityChanged()
{
    if (isVisible())
        refresh();
}

void CtrlrPanelModulatorMatrix::valueTreePropertyChanged (ValueTree &tree, const Identifier &property)
{
    if (tree.hasType (Ids::modulator)
        && (property == Ids::name || property == Ids::modulatorIsStatic || property == Ids::modulatorExcludeFromSnapshot
            || property == Ids::modulatorValueSaveToFile))
        triggerAsyncUpdate();
}

void CtrlrPanelModulatorMatrix::valueTreeChildAdded (ValueTree &, ValueTree &child)
{
    if (child.hasType (Ids::modulator))
        triggerAsyncUpdate();
}

void CtrlrPanelModulatorMatrix::valueTreeChildRemoved (ValueTree &, ValueTree &child, int)
{
    if (child.hasType (Ids::modulator))
        triggerAsyncUpdate();
}

int CtrlrPanelModulatorMatrix::getNumRows()
{
    return listed.size();
}

void CtrlrPanelModulatorMatrix::paintRowBackground (Graphics &g, int row, int, int, bool isSelected)
{
    const Colour background = findColour (ListBox::backgroundColourId);
    g.fillAll (isSelected ? findColour (TextEditor::highlightColourId) : row % 2 == 1 ? background.contrasting (0.05f) : background);
}

void CtrlrPanelModulatorMatrix::paintCell (Graphics &g, int row, int column, int width, int height, bool)
{
    if (column != nameColumn || listed[row] == nullptr)
        return;

    g.setColour (findColour (ListBox::textColourId));
    g.setFont (13.0f);
    g.drawText (listed[row]->getName(), 5, 0, width - 10, height, Justification::centredLeft, true);
}

Component *CtrlrPanelModulatorMatrix::refreshComponentForCell (int row, int column, bool, Component *existing)
{
    if (column == nameColumn || listed[row] == nullptr)
    {
        delete existing;
        return nullptr;
    }

    auto *button = dynamic_cast<FlagButton *> (existing);
    if (button == nullptr)
        button = new FlagButton();

    CtrlrModulator &m = *listed[row];
    const bool impliedByStatic = column == excludeColumn && m.isStatic();
    button->modulator = &m;
    button->column = column;
    button->setToggleState (impliedByStatic || getFlag (m, column), dontSendNotification);
    button->setEnabled (! impliedByStatic);
    return button;
}

void CtrlrPanelModulatorMatrix::resized()
{
    auto area = getLocalBounds();
    searchField.setBounds (area.removeFromTop (26).reduced (2));

    auto buttons = area.removeFromTop (22);
    const int scrollBar = table.getViewport() != nullptr ? table.getViewport()->getScrollBarThickness() : 0;
    const int nameWidth = jmax (40, getWidth() - 3 * flagColumnWidth - scrollBar);
    buttons.removeFromLeft (nameWidth);
    for (auto &b : allButtons)
        b.setBounds (buttons.removeFromLeft (flagColumnWidth).reduced (2, 1));

    table.setBounds (area);
    table.getHeader().setColumnWidth (nameColumn, nameWidth);
}
