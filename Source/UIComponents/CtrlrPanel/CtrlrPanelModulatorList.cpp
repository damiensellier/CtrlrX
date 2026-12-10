#include "stdafx.h"
#include "CtrlrManager/CtrlrManager.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel/CtrlrPanelCanvas.h"
#include "CtrlrPanelModulatorList.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrFuzzyMatch.h"

namespace {
// The column layouts of "Reset columns to default". defaultColumns is the one in use; the column
// picker highlights its columns.
struct DefaultColumn
{
        const char *identifier;
        int width;
};

using ColumnLayout = std::vector<DefaultColumn>;

// @damiensellier default basic laytout
const ColumnLayout defaultColumnsDamien = {
    {"name", 100},
    {"vstIndex", 60},
    {"modulatorValue", 60},
    {"uiType", 100},
    {"componentRectangle", 80},
    {"componentGroupName", 60},
    {"componentTabName", 60},
    {"midiMessageType", 60},
    {"midiMessageCtrlrNumber", 60},
    {"midiMessageSysExFormula", 100},
};

// @dnaldoog default layout
[[maybe_unused]] const ColumnLayout defaultColumnsDnaldoog = {
    {"name", 100},
    {"modulatorValue", 60},
    {"vstIndex", 60},
    {"uiType", 100},
    {"componentRectangle", 80},
    {"componentGroupName", 60},
    {"componentTabName", 60},
    {"midiMessageType", 60},
    {"midiMessageCtrlrNumber", 60},
    {"midiMessageSysExFormula", 100},
    {"modulatorCustomIndex", 60},
};

// @dobo365 default layout (its code named the modulatorVstExported column "vstExported")
[[maybe_unused]] const ColumnLayout defaultColumnsDobo365 = {
    {"name", 100},
    {"modulatorValue", 60},
    {"vstIndex", 60},
    {"modulatorVstExported", 40},
    {"midiMessageType", 60},
    {"midiMessageCtrlrNumber", 60},
    {"uiType", 100},
    {"componentRectangle", 80},
    {"componentGroupName", 60},
    {"componentIsLocked", 40},
    {"componentDisabled", 40},
};

const ColumnLayout &defaultColumns = defaultColumnsDamien;

bool isDefaultColumn(const String &identifier)
{
    for (const auto &column : defaultColumns)
        if (identifier == column.identifier)
            return true;
    return false;
}

// Every column of the list with a tick box, a search box (Enter ticks the top match) and
// "Sort visible" (ticked columns first). Thanks to @dnaldoog
class ColumnPickerComponent : public Component, private TextEditor::Listener, private ListBoxModel
{
    public:
        ColumnPickerComponent(StringArray columnNames, std::function<bool(int)> isVisibleFn,
                              std::function<void(int)> toggleFn)
            : names(std::move(columnNames)), isColumnVisible(std::move(isVisibleFn)), toggleColumn(std::move(toggleFn))
        {
            addAndMakeVisible(searchBox);
            searchBox.setTextToShowWhenEmpty("Search columns...", Colours::grey);
            searchBox.addListener(this);
            searchBox.setEscapeAndReturnKeysConsumed(true);

            addAndMakeVisible(listBox);
            listBox.setModel(this);
            listBox.setRowHeight(22);

            addAndMakeVisible(checkedFirstButton);
            checkedFirstButton.setClickingTogglesState(true);
            checkedFirstButton.setWantsKeyboardFocus(false);
            checkedFirstButton.onClick = [this] {
                rebuildFilter();
                searchBox.grabKeyboardFocus();
            };
            rebuildFilter();
            setSize(320, 360);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced(6);
            auto top = r.removeFromTop(26);
            checkedFirstButton.setBounds(top.removeFromRight(96));
            top.removeFromRight(4);
            searchBox.setBounds(top);
            r.removeFromTop(4);
            listBox.setBounds(r);
        }

        void parentHierarchyChanged() override
        {
            Component::SafePointer<ColumnPickerComponent> safe(this);
            MessageManager::callAsync([safe] {
                if (safe != nullptr && safe->isShowing())
                    safe->searchBox.grabKeyboardFocus();
            });
        }

    private:
        void textEditorTextChanged(TextEditor &) override
        {
            rebuildFilter();
        }

        void textEditorReturnKeyPressed(TextEditor &) override
        {
            // Enter toggles the top match, so "type, Enter" works without the mouse
            if (filtered.size() > 0)
                toggleRow(0);
        }

        void textEditorEscapeKeyPressed(TextEditor &) override
        {
            if (auto *box = findParentComponentOfClass<CallOutBox>())
                box->dismiss();
            else if (auto *w = findParentComponentOfClass<DocumentWindow>())
                w->closeButtonPressed();
        }

        int getNumRows() override
        {
            return filtered.size();
        }

        String getNameForRow(int row) override
        {
            return isPositiveAndBelow(row, filtered.size()) ? names[filtered[row]] : String();
        }

        void paintListBoxItem(int row, Graphics &g, int w, int h, bool selected) override
        {
            if (!isPositiveAndBelow(row, filtered.size()))
                return;
            const int idx = filtered[row];

            if (isDefaultColumn(names[idx]))
                g.fillAll(Colours::steelblue.withAlpha(0.25f));

            if (selected)
                g.fillAll(findColour(TextEditor::highlightColourId).withAlpha(0.4f));

            getLookAndFeel().drawTickBox(g, *this, 4.0f, (h - 14) * 0.5f, 14.0f, 14.0f, isColumnVisible(idx), true,
                                         false, false);

            g.setColour(findColour(TextEditor::textColourId));
            g.setFont(FontOptions(13.0f));
            g.drawText(names[idx], 26, 0, w - 30, h, Justification::centredLeft, true);
        }

        void listBoxItemClicked(int row, const MouseEvent &) override
        {
            toggleRow(row);
            searchBox.grabKeyboardFocus(); // typing and Escape go on working after a click
        }

        void toggleRow(int row)
        {
            if (!isPositiveAndBelow(row, filtered.size()))
                return;
            toggleColumn(filtered[row]);
            listBox.repaint();
        }

        void rebuildFilter()
        {
            filtered.clear();
            const String query = searchBox.getText().trim();

            if (query.isEmpty()) {
                for (int i = 0; i < names.size(); ++i)
                    filtered.add(i);
            }
            else {
                std::vector<std::pair<double, int>> scored;

                for (int i = 0; i < names.size(); ++i) {
                    const double score = CtrlrFuzz::scoreMatch(query, names[i]);
                    if (score > 0.0)
                        scored.push_back({score, i});
                }
                std::stable_sort(scored.begin(), scored.end(), [](auto &a, auto &b) { return a.first > b.first; });
                for (auto &s : scored)
                    filtered.add(s.second);
            }

            if (checkedFirstButton.getToggleState())
                std::stable_partition(filtered.begin(), filtered.end(),
                                      [this](int idx) { return isColumnVisible(idx); });
            listBox.updateContent();
            listBox.repaint();
        }

        StringArray names;
        Array<int> filtered; // indices into `names` (== column index, columnId = index + 1)
        std::function<bool(int)> isColumnVisible;
        std::function<void(int)> toggleColumn;
        TextButton checkedFirstButton{"Sort visible"};
        TextEditor searchBox;
        ListBox listBox;
};

// The picker in a window of its own, on Linux: there a call-out box closed when "Sort visible"
// was clicked (X11 and Wayland).
class ColumnPickerWindow : public DocumentWindow
{
    public:
        ColumnPickerWindow(std::unique_ptr<Component> content, std::function<void()> onCloseFn)
            : DocumentWindow("Visible columns", Colours::darkgrey, DocumentWindow::closeButton),
              onClose(std::move(onCloseFn))
        {
            setUsingNativeTitleBar(true);
            setContentOwned(content.release(), true);
            setResizable(true, false);
            setAlwaysOnTop(true);
        }

        void closeButtonPressed() override
        {
            if (onClose)
                onClose();
        }

    private:
        std::function<void()> onClose;
};
} // namespace

/* ********************************************************************************** */
CtrlrPanelModulatorList::CtrlrPanelModulatorList (CtrlrPanel &_owner) // Updated v5.6.36. Thanks to @dnaldoog
    : owner(_owner),
      modulatorList (nullptr), 
      modulatorListTree(owner)
{
    owner.setProperty (Ids::uiPanelModulatorListViewTree, false);

    // Added v8.0.100 The search row: filters the list and the tree. Thanks to @dnaldoog
    addAndMakeVisible (searchLabel);
    searchLabel.setFont (FontOptions (12.0f));
    addAndMakeVisible (searchField);
    searchField.addListener (this);
    searchField.setTextToShowWhenEmpty ("Type to search...", Colours::grey);
    addAndMakeVisible (clearSearchButton);
    clearSearchButton.onClick = [this] {
        searchField.clear();
        textEditorTextChanged (searchField);
    };

    // Instantiate and configure TableListBox once
    addAndMakeVisible (modulatorList = new TableListBox ("Modulator List", this));
    modulatorList->setName(L"modulatorList");
    modulatorList->getHeader().addListener(this);
    modulatorList->getHeader().setStretchToFitActive(true);
    modulatorList->setMultipleSelectionEnabled(true);
    modulatorList->setHeaderHeight(20);
    
    // Configure TreeView
    addAndMakeVisible(&modulatorListTree);
    modulatorListTree.setVisible(false);
    
    // Restore or reset columns configuration
    if (owner.getProperty(Ids::panelModulatorListColumns).toString() != COMBO_ITEM_NONE) {
        restoreColumns(owner.getProperty(Ids::panelModulatorListColumns));
    } else {
        resetToDefaults();
    }
    owner.addPanelListener (this);

    // Start the timer to poll for selection changes every 200ms
    startTimer (200); 

    setSize (600, 400);
    refresh();
}

CtrlrPanelModulatorList::~CtrlrPanelModulatorList() // Updated v5.6.36. Thanks to @dnaldoog
{
    columnPickerWindow.reset();
    if (columnPicker != nullptr)
        if (auto *box = columnPicker->findParentComponentOfClass<CallOutBox>())
            box->dismiss();

    saveColumnState();
    
    owner.removePanelListener (this);
    
    if (modulatorList != nullptr)
        modulatorList->getHeader().removeListener(this);
    
    deleteAndZero (modulatorList);
}

void CtrlrPanelModulatorList::paint (Graphics& g)
{
}

void CtrlrPanelModulatorList::resized()
{
    auto area = getLocalBounds().reduced (4);

    auto searchRow = area.removeFromTop (24);
    searchLabel.setBounds (searchRow.removeFromLeft (110));
    searchRow.removeFromLeft (4);
    searchField.setBounds (searchRow.removeFromLeft (200));
    searchRow.removeFromLeft (4);
    clearSearchButton.setBounds (searchRow.removeFromLeft (60));
    area.removeFromTop (6);

    modulatorList->setBounds (area);
    modulatorListTree.setBounds (area);
}

void CtrlrPanelModulatorList::resetToDefaults()
{
	modulatorList->getHeader().removeAllColumns();
	
	// The layouts are tables at the top of this file; defaultColumns is the one in use
	for (const auto &column : defaultColumns)
	{
		const int index = getColumnIdForIdentifier (column.identifier);
		if (index >= 0)
			modulatorList->getHeader().addColumn (column.identifier, index+1, column.width);
	}

	saveColumnState(); // Added v5.6.36. Thanks to @dnaldoog
}

void CtrlrPanelModulatorList::visibilityChanged()
{
}

void CtrlrPanelModulatorList::mouseDown (const MouseEvent& e)
{
	// A click outside a cell's label selects its row too, and the list takes the
	// keyboard focus back from the search box. Thanks to @dnaldoog
	int rowNumber = -1;
	if (Label *label = dynamic_cast <Label*>(e.eventComponent))
	{
		rowNumber = label->getProperties().getWithDefault ("rowNumber", -1);
	}
	else
	{
		const Point<int> pos = e.getEventRelativeTo (modulatorList).getPosition();
		rowNumber = modulatorList->getRowContainingPosition (pos.x, pos.y);
	}

	if (rowNumber >= 0)
	{
		modulatorList->grabKeyboardFocus();
		modulatorList->selectRowsBasedOnModifierKeys (rowNumber, e.mods, false);
	}
}

void CtrlrPanelModulatorList::mouseUp (const MouseEvent& e)
{
}

void CtrlrPanelModulatorList::copyModulatorList()
{
	masterModulatorList.clear();

	for (int i=0; i<owner.getNumModulators(); i++)
	{
		masterModulatorList.set (i, owner.getModulatorByIndex(i));
	}

	applyFuzzyFilter();
}

void CtrlrPanelModulatorList::modulatorChanged (CtrlrModulator *modulatorThatChanged)
{
	_DBG("modulatorChanged fired for: " + (modulatorThatChanged ? modulatorThatChanged->getName() : "null"));
	    if (owner.getEditor() && owner.getEditor()->getCanvas())
    {
        // Get the current selection from the canvas
        SelectedItemSet<CtrlrComponent*>& selection = owner.getEditor()->getCanvas()->getSelection();
        SparseSet<int> rowsToSelect;

        for (int i = 0; i < copyOfModulatorList.size(); ++i)
        {
            if (CtrlrModulator* m = copyOfModulatorList[i])
            {
                if (m->getComponent() && selection.isSelected(m->getComponent()))
                {
                    rowsToSelect.addRange(Range<int>(i, i + 1));
                }
            }
        }

        // Set the selection without triggering a callback loop
        modulatorList->setSelectedRows(rowsToSelect, dontSendNotification);

        // Logic to scroll: TableListBox doesn't always expose scroll methods directly,
        // so we access the internal ListBox if the selection isn't empty.
        if (rowsToSelect.size() > 0)
        {
            int firstRow = rowsToSelect.getRange(0).getStart();
            
            // This is the most compatible way to force a scroll in JUCE 6 TableListBox:
            modulatorList->selectRow(firstRow, true, true);
        }
    }
}

void CtrlrPanelModulatorList::modulatorAdded (CtrlrModulator *modulatorThatWasAdded)
{
	refresh();
}

void CtrlrPanelModulatorList::modulatorRemoved (CtrlrModulator *modulatorRemoved)
{
	refresh();
}

File CtrlrPanelModulatorList::getModListFile(const String &suffix)
{
	return (File::getSpecialLocation(File::tempDirectory).getChildFile(owner.getProperty(Ids::panelUID).toString() + ".modlist." + suffix));
}

const bool CtrlrPanelModulatorList::isComponentOffPanel(const int indexInModulatorCopy)
{
	CtrlrModulator *m = copyOfModulatorList[indexInModulatorCopy];

	if (m)
	{
		CtrlrComponent *c		= m->getComponent();
		CtrlrPanelEditor *ed	= owner.getEditor();
		if (c && ed)
		{
			if (ed->getCanvas()->getBounds().contains (c->getBounds()))
			{
				return (false);
			}
		}
	}
	return (true);
}

void CtrlrPanelModulatorList::refresh()
{
    copyModulatorList();
    modulatorList->updateContent();
        // JUCE 6 quirk: updateContent() alone doesn't force the internal Viewport
    // to recalculate row positions after a deletion, causing rows to visually
    // overlap. A 1px bounds nudge triggers resized() and fixes the layout.
    // Force the internal ListBox to fully recalculate its layout
    modulatorList->setModel(nullptr);
    modulatorList->setModel(this);
    modulatorList->updateContent();
    
    modulatorList->repaint();
}

const Identifier CtrlrPanelModulatorList::getColumnCtrlrId(const int columnId)
{
	return (owner.getCtrlrManagerOwner().getIDManager().getObjectTree().getChild(columnId).getProperty(Ids::name).toString());
}

const String CtrlrPanelModulatorList::getValueStringForColumn (CtrlrModulator *m, const Identifier columnName)
{
	if (m == nullptr)
		return ("");

	if (m->getObjectTree().hasProperty (columnName))
	{
		return (m->getObjectTree().getProperty(columnName));
	}
	else if (m->getComponent() && m->getComponent()->getObjectTree().hasProperty(columnName))
	{
		return (m->getComponent()->getObjectTree().getProperty(columnName));
	}
	else if (m->getMidiMessagePtr() && m->getMidiMessage().getObjectTree().hasProperty(columnName))
	{
		return (m->getMidiMessage().getObjectTree().getProperty(columnName));
	}
	return ("");
}

Value CtrlrPanelModulatorList::getValueForColumn (CtrlrModulator *m, const Identifier columnName)
{
	if (m->getObjectTree().hasProperty (columnName))
	{
		return (m->getObjectTree().getPropertyAsValue(columnName, 0));
	}
	else if (m->getComponent() && m->getComponent()->getObjectTree().hasProperty(columnName))
	{
		return (m->getComponent()->getObjectTree().getPropertyAsValue(columnName, 0));
	}
	else if (m->getMidiMessagePtr() && m->getMidiMessage().getObjectTree().hasProperty(columnName))
	{
		return (m->getMidiMessage().getObjectTree().getPropertyAsValue(columnName, 0));
	}

	return (Value());
}

const int CtrlrPanelModulatorList::getColumnIdForIdentifier (const String &columnName)
{
	ValueTree id = owner.getCtrlrManagerOwner().getIDManager().getObjectTree().getChildWithProperty (Ids::name, columnName);
	if (id.isValid())
	{
		return (owner.getCtrlrManagerOwner().getIDManager().getObjectTree().indexOf(id));
	}

	return (-1);
}

int CtrlrPanelModulatorList::getNumRows()
{
	return (copyOfModulatorList.size());
}

void CtrlrPanelModulatorList::paintRowBackground (Graphics& g, int rowNumber, int width, int height, bool rowIsSelected)
{
    if (rowIsSelected) // Updated v5.6.36
    {
		Colour rowBackgroundColour = findColour (TextButton::buttonOnColourId);
		
		// 1. Fill the background base
		g.fillAll (rowBackgroundColour);
		
		// 2. Override the macro by passing your dynamic color as the 3rd argument and the others for the gradient
		gui::drawSelectionRectangle (g, width, height, rowBackgroundColour, 1.0f, 1.0f, 0.0f, 0.0f); // updated v5.6.36. Removes the stuborn blue gradient at the end of the selected row for @dobo365
    }
}

Component* CtrlrPanelModulatorList::refreshComponentForCell (int rowNumber, int columnId, bool isRowSelected, Component* existingComponentToUpdate)
{
	WeakReference<CtrlrModulator> m = copyOfModulatorList[rowNumber];

	if (m.wasObjectDeleted() || m == nullptr)
	{
		refresh();
		return (nullptr);
	}

	Label *label = (Label*)existingComponentToUpdate;

	if (label == 0)
	{
		label = new Label ();
		label->setFont (Font(12));
		label->setEditable (false, true, false);
		label->setJustificationType (Justification::centred);
		label->addMouseListener (this, false);
        
        label->setColour (TextEditor::highlightColourId, findColour(TextEditor::highlightColourId));
        label->setColour (TextEditor::textColourId, findColour(TextEditor::textColourId)); // Added v5.6.31
        label->setColour (TextEditor::backgroundColourId, findColour(TextEditor::backgroundColourId)); // Added v5.6.31
        label->setColour (TextEditor::highlightedTextColourId, findColour(TextEditor::highlightedTextColourId)); // Added v5.6.31
        label->setColour (TextEditor::outlineColourId, findColour(TextEditor::outlineColourId)); // Added v5.6.31
        label->setColour (TextEditor::focusedOutlineColourId, findColour(TextEditor::focusedOutlineColourId)); // Added v5.6.31
        label->setColour (TextEditor::shadowColourId, findColour(TextEditor::shadowColourId)); // Added v5.6.31
	}

	//label->setColour (Label::textColourId, isRowSelected ? Colours::white : Colours::black);
    label->setColour (Label::textColourId, isRowSelected ? findColour(TextButton::textColourOnId) : findColour(Label::textColourId)); // Added v5.6.31
    label->setColour (Label::backgroundColourId, isRowSelected ? findColour(TextButton::buttonOnColourId) : findColour(Label::backgroundColourId)); // Added v5.6.31
    
	label->getTextValue().referTo(Value());
	label->setText (getValueStringForColumn (m, getColumnCtrlrId (columnId-1)), dontSendNotification);
	label->getProperties().set ("rowNumber", rowNumber);
	label->getTextValue().referTo(getValueForColumn(m,getColumnCtrlrId(columnId-1)));
	return (label);
}

void CtrlrPanelModulatorList::sortOrderChanged (int newSortColumnId, bool isForwards)
{
	sortColumnId	= newSortColumnId;
	isSortedForward	= isForwards;
	if (newSortColumnId != 0)
	{
		CtrlrModulatorListSorter sorter(owner, getColumnCtrlrId(newSortColumnId-1), isForwards);
		copyOfModulatorList.sort (sorter);
		modulatorList->updateContent();
	}

	owner.setProperty (Ids::panelModulatorListColumns, modulatorList->getHeader().toString());
}

void CtrlrPanelModulatorList::selectedRowsChanged (int lastRowSelected)
{
	SparseSet<int> selected = modulatorList->getSelectedRows();

	if (selected.size() <= 0)
		return;

	owner.getEditor()->getCanvas()->getSelection().deselectAll();

	for (int i=0; i<selected.size(); i++)
	{
		if (copyOfModulatorList[selected[i]].wasObjectDeleted())
		{
			continue;
		}
		else
		{
			CtrlrComponent *c = copyOfModulatorList[selected[i]]->getComponent();
			owner.getEditor()->getCanvas()->getSelection().addToSelection (c);
		}
	}
}

/** Sorter */
CtrlrModulatorListSorter::CtrlrModulatorListSorter(CtrlrPanel &_owner, const Identifier &attributeToSort_, bool forwards)
	: attributeToSort (attributeToSort_), direction (forwards ? 1 : -1), owner(_owner)
{
}

int CtrlrModulatorListSorter::compareElements (CtrlrModulator *first, CtrlrModulator *second) const
{
	int result = 0;

	if ((bool)owner.getProperty (Ids::panelModulatorListSortOption))
	{
		result = CtrlrPanelModulatorList::getValueStringForColumn (first, attributeToSort.toString()).compareNatural (CtrlrPanelModulatorList::getValueStringForColumn (second, attributeToSort.toString()));
	}
	else
	{

		const int f = CtrlrPanelModulatorList::getValueStringForColumn (first, attributeToSort.toString()).getIntValue();
		const int s = CtrlrPanelModulatorList::getValueStringForColumn (second, attributeToSort.toString()).getIntValue();

		if (f > s)
			result = 1;
		if (f < s)
			result = -1;
		if (f == s)
			result = 0;
	}

	return direction * result;
}

void CtrlrPanelModulatorList::makeVisibleItem()
{
	SparseSet<int> rows = modulatorList->getSelectedRows();

		for (int i=0; i<rows.size(); i++)
		{
			CtrlrModulator *m = copyOfModulatorList [rows[i]];

			if (m)
			{
				CtrlrComponent *c = m->getComponent();
				if (c)
				{
					c->setTopLeftPosition (0,0);

					if (c->getWidth() == 0)
						c->setSize (32, c->getHeight());

					if (c->getHeight() == 0)
						c->setSize (c->getWidth(), 32);
				}
			}
		}
}

ValueTree &CtrlrPanelModulatorList::getIdTree()
{
	return (owner.getCtrlrManagerOwner().getIDManager().getObjectTree());
}

/** Exporters */
void CtrlrPanelModulatorList::exportListItem(const int format)
{
	String result,head,body,foot;

	TableHeaderComponent &header = modulatorList->getHeader();
	if (format == 10)
	{
		head << "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01//EN\" \"http://www.w3.org/TR/html4/strict.dtd\">";
		head << "\n<HTML>\n\t<HEAD>\n\t\t<TITLE>\n\t\t\tModulator list for " + owner.getProperty(Ids::name).toString();
		head << "\n\t\t</TITLE>\n\t</HEAD>\n\n<BODY>\n";

		head << "<table>\n\t<tr>";

		for (int modulator=0; modulator<copyOfModulatorList.size(); modulator++)
		{
			body << "\n\t<tr>";

			for (int index=0; index<header.getNumColumns(true); index++)
			{
				const int columnId = header.getColumnIdOfIndex (index, false);

				if (modulator == 0)
				{
					head << "\n\t\t<th>" << header.getColumnName (columnId) << "</th>";
				}

				body << "\n\t\t<td>" << getValueStringForColumn(copyOfModulatorList[modulator], header.getColumnName (columnId)) << "</td>";
			}

			body << "\n\t</tr>";
		}

		head << "\n\t</tr>";
		foot << "\n</table>\n\n</BODY>";

		result = head + body + foot;

		File f = getModListFile("html");
		f.replaceWithText (result);
		URL u("file://" + f.getFullPathName());
		u.launchInDefaultBrowser();
	}

	if (format == 11)
	{
		for (int modulator=0; modulator<copyOfModulatorList.size(); modulator++)
		{
			for (int index=0; index<header.getNumColumns(false); index++)
			{
				const int columnId = header.getColumnIdOfIndex (index, false);

				if (modulator == 0)
				{
					head << header.getColumnName(columnId).quoted() + owner.getProperty(Ids::panelModulatorListCsvDelimiter).toString();
				}

				if (modulator == 1)
					head = head.substring (0, head.length()-1);

				result << getValueStringForColumn(copyOfModulatorList[modulator], header.getColumnName (columnId)).quoted();
				result << owner.getProperty(Ids::panelModulatorListCsvDelimiter).toString();
			}
			result << "\n";
		}

		File f = getModListFile("txt");
		f.replaceWithText (head + "\n" + result);
		f.startAsProcess();
	}

	if (format == 12)
	{
		XmlElement xml(owner.getProperty(Ids::panelModulatorListXmlRoot).toString());

		for (int modulator=0; modulator<copyOfModulatorList.size(); modulator++)
		{
			XmlElement *currentMod = new XmlElement (owner.getProperty(Ids::panelModulatorListXmlModulator).toString());

			for (int index=0; index<header.getNumColumns(false); index++)
			{
				const int columnId = header.getColumnIdOfIndex (index, false);
				currentMod->setAttribute (header.getColumnName(columnId), getValueStringForColumn(copyOfModulatorList[modulator], header.getColumnName (columnId)));
			}

			xml.addChildElement (currentMod);
		}

		File f = getModListFile("xml");
		f.replaceWithText (xml.createDocument(""));
		f.startAsProcess();
	}
}

void CtrlrPanelModulatorList::deleteSelected()
{
    if (!owner.getEditor()) return;
    if (!owner.getEditor()->getCanvas() || !owner.getEditor()->getSelection()) return;

    SparseSet<int> selected = modulatorList->getSelectedRows();
    if (selected.size() <= 0) return;

    // Stop the timer during deletion to prevent race conditions
    stopTimer();

    owner.getEditor()->getSelection()->deselectAll();

    for (int range = selected.getNumRanges() - 1; range >= 0; --range)
    {
        for (int modulator = selected.getRange(range).getEnd() - 1;
             modulator >= selected.getRange(range).getStart(); --modulator)
        {
            if (!copyOfModulatorList[modulator].wasObjectDeleted()
                && copyOfModulatorList[modulator]->getComponent())
            {
                owner.getEditor()->getCanvas()->removeComponent(
                    copyOfModulatorList[modulator]->getComponent(), false);
            }
        }
    }

    modulatorList->deselectAllRows();
    refresh(); // copyModulatorList + updateContent + repaint

    // Restart the timer after everything has settled
    startTimer(200);
}

void CtrlrPanelModulatorList::restoreColumns(const String &columnState)
{
	XmlDocument doc(columnState);
	std::unique_ptr<XmlElement> xml(doc.getDocumentElement());
	if (xml)
	{
		if (xml->hasTagName ("TABLELAYOUT"))
		{
			const int sortedColumn = xml->getIntAttribute("sortedCol");
			const bool isForwards  = xml->getBoolAttribute("sortForwards");
			forEachXmlChildElement (*xml, child)
			{
				if (child->hasTagName ("COLUMN"))
				{
					const int columnId	= child->getIntAttribute("id");
					const int width		= child->getIntAttribute("width");

					if (isPositiveAndBelow (columnId-1, getIdTree().getNumChildren()))
						modulatorList->getHeader().addColumn (getColumnCtrlrId (columnId-1).toString(), columnId, width);
				}

				modulatorList->getHeader().setSortColumnId (sortedColumn, isForwards);
			}
		}
	}

	// A saved state that doesn't parse, or has no column we know, gives the default columns
	if (modulatorList->getHeader().getNumColumns (false) == 0)
		resetToDefaults();
}

void CtrlrPanelModulatorList::switchView()
{
	if ((bool)owner.getProperty (Ids::uiPanelModulatorListViewTree) == false)
	{
		/* set to tree view */
		owner.setProperty (Ids::uiPanelModulatorListViewTree, true);
		modulatorList->setVisible (false);
		modulatorListTree.setVisible (true);
	}
	else
	{
		/* set to list view */
		owner.setProperty (Ids::uiPanelModulatorListViewTree, false);
		modulatorList->setVisible (true);
		modulatorListTree.setVisible (false);
	}
}

StringArray CtrlrPanelModulatorList::getMenuBarNames()
{
	const char* const names[] = { "File", "Edit", "View", nullptr };
	return StringArray (names);
}

PopupMenu CtrlrPanelModulatorList::getMenuForIndex(int topLevelMenuIndex, const String &menuName)
{
	PopupMenu menu;
	if (topLevelMenuIndex == 0)
	{
		menu.addItem (1, "Close");
		menu.addSectionHeader ("Export list");
		menu.addItem (10, "Export as HTML");
		menu.addItem (11, "Export as CSV");
		menu.addItem (12, "Export as XML");
	}
	else if (topLevelMenuIndex == 1) /* Edit */
	{
		menu.addItem (2, "Delete selected");
		menu.addItem (7, "Make selected visible on canvas");
	}
	else if (topLevelMenuIndex == 2) /* View */
	{
		menu.addItem (4, "Refresh view");
		menu.addItem (5, "Sort using lexicographical algorithm", true, (bool)owner.getProperty (Ids::panelModulatorListSortOption));
		menu.addItem (6, "Sort using simple numeric comparison", true, !(bool)owner.getProperty (Ids::panelModulatorListSortOption));
		menu.addSeparator();
		menu.addItem (3, (bool)owner.getProperty (Ids::uiPanelModulatorListViewTree) ? "Switch to List" : "Switch to Tree", true);
		PopupMenu m;
		for (int i=0; i<getIdTree().getNumChildren(); i++)
		{
			m.addItem (8192+i, getIdTree().getChild(i).getProperty(Ids::name), true, modulatorList->getHeader().isColumnVisible(i+1));
		}

		// Updated v8.0.100 The searchable column picker, or the classic submenu: a CtrlrX preference. Thanks to @dnaldoog
		const bool columnPickerOn = (bool)owner.getCtrlrManagerOwner().getProperty (Ids::ctrlrModulatorListColumnPicker);
		menu.addItem (15, "Searchable column picker", true, columnPickerOn);
		if (columnPickerOn)
			menu.addItem (14, "Visible columns...");
		else
			menu.addSubMenu ("Visible columns", m);
		menu.addItem (13, "Reset columns to default");
	}
	return (menu);
}

void CtrlrPanelModulatorList::menuItemSelected(int menuItemID, int topLevelMenuIndex)
{
	if (menuItemID == 1)
	{
        // close handle
        owner.getWindowManager().toggle (CtrlrPanelWindowManager::ModulatorList, false);
	}
	if (menuItemID == 2)
	{
		deleteSelected();
	}
	else if (menuItemID == 3)
	{
		switchView();
	}
	else if (menuItemID == 14)
	{
		showColumnPicker();
	}
	else if (menuItemID == 15)
	{
		CtrlrManager &manager = owner.getCtrlrManagerOwner();
		manager.setProperty (Ids::ctrlrModulatorListColumnPicker, !(bool)manager.getProperty (Ids::ctrlrModulatorListColumnPicker));
	}
	else if (menuItemID >= 8192)
	{
		handleColumnSelection(menuItemID);
	}
	else if (menuItemID == 4)
	{
		refresh();
	}
	else if (menuItemID == 5 || menuItemID == 6)
	{
		handleSortSelection (menuItemID);
	}
	else if (menuItemID == 7)
	{
		makeVisibleItem();
	}
	else if (menuItemID == 10 || menuItemID == 11 || menuItemID == 12)
	{
		exportListItem(menuItemID);
	}
	else if (menuItemID == 13)
	{
		resetToDefaults();
	}
}

void CtrlrPanelModulatorList::handleColumnSelection(const int itemId)
{
	if (modulatorList->getHeader().isColumnVisible ((itemId - 8192) + 1))
	{
		modulatorList->getHeader().removeColumn ((itemId - 8192) + 1);
	}
	else
	{
		modulatorList->getHeader().addColumn (getColumnCtrlrId(itemId - 8192).toString(), (itemId - 8192) + 1, 60);
	}

	owner.setProperty (Ids::panelModulatorListColumns, modulatorList->getHeader().toString());
}

void CtrlrPanelModulatorList::handleSortSelection(const int itemId)
{
	if (itemId == 5)
		owner.setProperty (Ids::panelModulatorListSortOption, true);
	if (itemId == 6)
		owner.setProperty (Ids::panelModulatorListSortOption, false);

	modulatorList->updateContent();
}

void CtrlrPanelModulatorList::timerCallback()
{
    if (owner.getEditor() == nullptr) return;

    CtrlrPanelCanvas* canvas = owner.getEditor()->getCanvas();
    if (canvas == nullptr) return;

    SelectedItemSet<CtrlrComponent*>& selection = canvas->getSelection();
    juce::SparseSet<int> newSelection;

    for (int i = 0; i < copyOfModulatorList.size(); ++i)
    {
        CtrlrModulator* m = copyOfModulatorList[i].get();
        if (m == nullptr) continue; // Skip deleted/stale entries safely

        if (m->getComponent() != nullptr && selection.isSelected(m->getComponent()))
        {
            newSelection.addRange(juce::Range<int>(i, i + 1));
        }
    }

    if (newSelection != modulatorList->getSelectedRows())
    {
        modulatorList->setSelectedRows(newSelection, juce::dontSendNotification);

        if (newSelection.size() > 0)
        {
            modulatorList->selectRow(newSelection.getRange(0).getStart(), true, true);
        }

        modulatorList->repaint();
    }
}

void CtrlrPanelModulatorList::tableColumnsChanged(TableHeaderComponent *) // Added v5.6.36. Thanks to @dnaldoog
{
	saveColumnState();
}

void CtrlrPanelModulatorList::tableColumnsResized(TableHeaderComponent *t) // Added v5.6.36. Thanks to @dnaldoog
{
	saveColumnState();
}

void CtrlrPanelModulatorList::tableSortOrderChanged(TableHeaderComponent *) // Added v5.6.36. Thanks to @dnaldoog
{
	saveColumnState();
}

void CtrlrPanelModulatorList::tableColumnDraggingChanged(TableHeaderComponent *, int) // Added v5.6.36. Thanks to @dnaldoog
{
	saveColumnState();
}

void CtrlrPanelModulatorList::saveColumnState() // Added v5.6.36. Thanks to @dnaldoog
{
	const String state = modulatorList->getHeader().toString();
	
	_DBG("Saving column state:");
	_DBG(state);
	
	owner.setProperty(Ids::panelModulatorListColumns, state);
}

void CtrlrPanelModulatorList::textEditorTextChanged(TextEditor &editor)
{
    if (&editor != &searchField)
        return;

    applyFuzzyFilter();
    modulatorList->updateContent();
    modulatorList->repaint();
    modulatorListTree.setSearchFilter(searchField.getText().trim());
}

// The rows the list shows: all modulators in panel order, or with a search the
// matching ones, best match first. Thanks to @dnaldoog
void CtrlrPanelModulatorList::applyFuzzyFilter()
{
    const String query = searchField.getText().trim();
    copyOfModulatorList.clear();

    if (query.isEmpty()) {
        copyOfModulatorList.addArray(masterModulatorList);
        return;
    }

    std::vector<std::pair<double, WeakReference<CtrlrModulator>>> scored;

    for (const auto &m : masterModulatorList) {
        if (m == nullptr)
            continue;

        const double score = CtrlrFuzz::scoreMatch(query, m->getName());
        if (score > 0.0)
            scored.push_back({score, m});
    }

    std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.first > b.first; });

    for (const auto &s : scored)
        copyOfModulatorList.add(s.second);
}

// The picker's content; showColumnPicker() puts it in its window or call-out box
std::unique_ptr<Component> CtrlrPanelModulatorList::createColumnPicker()
{
    StringArray names;
    for (int i = 0; i < getIdTree().getNumChildren(); ++i)
        names.add(getIdTree().getChild(i).getProperty(Ids::name).toString());

    Component::SafePointer<CtrlrPanelModulatorList> safe(this);

    return std::make_unique<ColumnPickerComponent>(
        names, [safe](int i) { return safe != nullptr && safe->modulatorList->getHeader().isColumnVisible(i + 1); },
        [safe](int i) {
            if (safe != nullptr)
                safe->handleColumnSelection(8192 + i);
        });
}

void CtrlrPanelModulatorList::showColumnPicker()
{
#if JUCE_LINUX
    const bool useFloatingWindow = true;
#else
    const bool useFloatingWindow = false;
#endif

    // Already open as a floating window: bring it forward
    if (columnPickerWindow != nullptr) {
        columnPickerWindow->toFront(true);
        return;
    }

    Component::SafePointer<CtrlrPanelModulatorList> safe(this);

    std::unique_ptr<Component> picker = createColumnPicker();
    columnPicker = picker.get();

    if (useFloatingWindow) {
        columnPickerWindow = std::make_unique<ColumnPickerWindow>(std::move(picker), [safe] {
            // delete asynchronously, never from inside the window's own close handler
            MessageManager::callAsync([safe] {
                if (safe != nullptr)
                    safe->columnPickerWindow.reset();
            });
        });
        columnPickerWindow->centreAroundComponent(this, columnPickerWindow->getWidth(),
                                                  columnPickerWindow->getHeight());
        columnPickerWindow->setVisible(true);
        return;
    }

    CallOutBox::launchAsynchronously(std::move(picker), modulatorList->getHeader().getScreenBounds(), nullptr);
}
