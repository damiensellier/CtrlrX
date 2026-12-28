#include "stdafx.h"
#include "CtrlrManager/CtrlrManager.h"
#include "CtrlrUtilities.h"
#include "CtrlrProcessor.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrMIDIMon.h"

namespace
{
    const Colour outMonitorColour (Colours::powderblue);
    const Colour inMonitorColour (Colours::palegreen);

    // All types of the filter menu (a set bit hides the type)
    const int allFilters = Filter_NoteOn | Filter_NoteOff | Filter_AftertouchPoly | Filter_Control | Filter_Program
                           | Filter_Sysex | Filter_ChannelPressure | Filter_PitchWheel | Filter_ActiveSense | Filter_Clock;

    // Updated v8.0.100. Colours by @dnaldoog. The background is the same in every theme, so the text is too:
    // the theme's own text colour is white in the dark ones
    void setMonitorColours (CodeEditorComponent &editor, Colour background)
    {
        editor.setColour (CodeEditorComponent::backgroundColourId, background);
        editor.setColour (CodeEditorComponent::defaultTextColourId, Colours::black);
        editor.setColour (CodeEditorComponent::highlightColourId, Colours::white.withAlpha (0.7f));
        editor.setColour (CodeEditorComponent::lineNumberTextId, Colours::black);
        editor.setColour (CodeEditorComponent::lineNumberBackgroundId, Colours::antiquewhite);
        editor.setColour (CaretComponent::caretColourId, Colours::black);
    }
}

void MidiMonitorEditor::addPopupMenuItems (PopupMenu &menuToAddTo, const MouseEvent *mouseClickEvent)
{
    CodeEditorComponent::addPopupMenuItems (menuToAddTo, mouseClickEvent);
    menuToAddTo.addSeparator();
    menuToAddTo.addItem (ClearMonitorID, "Clear");
}

void MidiMonitorEditor::performPopupMenuAction (int menuItemID)
{
    if (menuItemID == ClearMonitorID)
        getDocument().replaceAllContent (String());
    else
        CodeEditorComponent::performPopupMenuAction (menuItemID);
}

// Added v8.0.100. insertTextAtCaret() wrote into the text after a click, and over a selection
void MidiMonitorEditor::appendLine (const String &line)
{
    getDocument().insertText (getDocument().getNumCharacters(), line + "\n");

    if (getHighlightedRegion().isEmpty())
        moveCaretToEnd (false); // Keep the new data in view
}

CtrlrMIDIMon::CtrlrMIDIMon (CtrlrManager &_owner)
    : owner(_owner), managerTree(_owner.getManagerTree()), logIn(false), logOut(false),
      resizer (0),
      outMon (0),
      inMon (0),
      outLabel(0),
      inLabel(0)
{
    addAndMakeVisible (resizer = new StretchableLayoutResizerBar (&layoutManager, 1, false));

    addAndMakeVisible (outMon = new MidiMonitorEditor (outputDocument));
    outMon->setName (L"outMon");

    addAndMakeVisible (inMon = new MidiMonitorEditor (inputDocument));
    inMon->setName (L"inMon");
	
    addAndMakeVisible(outLabel = new Label("outLabel", "MIDI OUT"));
    outLabel->setFont(Font(14, Font::bold));
    outLabel->setJustificationType(Justification::centred);
    outLabel->setColour(Label::backgroundColourId, Colours::black);
    outLabel->setColour(Label::textColourId, Colours::white);

    addAndMakeVisible(inLabel = new Label("inLabel", "MIDI IN"));
    inLabel->setFont(Font(14, Font::bold));
    inLabel->setJustificationType(Justification::centred);
    inLabel->setColour(Label::backgroundColourId, Colours::black);
    inLabel->setColour(Label::textColourId, Colours::white);

	layoutManager.setItemLayout (0, -0.001, -1.0, -0.49);
 	layoutManager.setItemLayout (1, -0.001, -0.01, -0.01);
 	layoutManager.setItemLayout (2, -0.001, -1.0, -0.49);

	owner.getCtrlrLog().addListener (this);
	// Added v8.0.100. The defaults are set before the manager listens to its properties, so the log had none:
	// the monitor stayed empty until an item of its View menu was changed
	owner.getCtrlrLog().setMidiLogOptions (owner.getProperty (Ids::ctrlrLogOptions));
	managerTree.addListener (this);
	owner.getProcessorOwner()->addChangeListener (this); // it tells when another panel is active

	inMon->setFont ( Font(owner.getFontManager().getDefaultMonoFontName(), 12, Font::bold) );
	setMonitorColours (*inMon, inMonitorColour);
	outMon->setFont ( Font(owner.getFontManager().getDefaultMonoFontName(), 12, Font::bold) );
	setMonitorColours (*outMon, outMonitorColour);

    updateDeviceLabels();
    setSize (500, 400);
}

CtrlrMIDIMon::~CtrlrMIDIMon()
{
	owner.getProcessorOwner()->removeChangeListener (this);
	managerTree.removeListener (this);
	owner.getCtrlrLog().removeListener (this);
    deleteAndZero (resizer);
    deleteAndZero (outMon);
    deleteAndZero (inMon);
    deleteAndZero(outLabel);
    deleteAndZero(inLabel);
}

void CtrlrMIDIMon::paint (Graphics& g)
{
}

void CtrlrMIDIMon::resized()
{
    const int labelHeight = 20;  // Height for the labels

    // Get the current MIDI log options
    int opts = (int)owner.getProperty(Ids::ctrlrLogOptions);
    bool showInput = getBitOption(opts, midiLogInput);
    bool showOutput = getBitOption(opts, midiLogOutput);

    // Show/hide components based on options
    outLabel->setVisible(showOutput);
    outMon->setVisible(showOutput);
    inLabel->setVisible(showInput);
    inMon->setVisible(showInput);

    // If both are shown, use the split layout
    if (showInput && showOutput)
    {
        resizer->setVisible(true);

        int topSectionHeight = proportionOfHeight(0.4900f);
        int bottomSectionHeight = proportionOfHeight(0.4900f);

        outLabel->setBounds(0, 0, getWidth(), labelHeight);
        outMon->setBounds(0, labelHeight, getWidth(), topSectionHeight - labelHeight);

        resizer->setBounds(0, topSectionHeight, getWidth(), proportionOfHeight(0.0100f));

        int inMonStartY = proportionOfHeight(0.5000f);
        inLabel->setBounds(0, inMonStartY, getWidth(), labelHeight);
        inMon->setBounds(0, inMonStartY + labelHeight, getWidth(), bottomSectionHeight - labelHeight);
    }
    // If only output is shown
    else if (showOutput && !showInput)
    {
        resizer->setVisible(false);

        outLabel->setBounds(0, 0, getWidth(), labelHeight);
        outMon->setBounds(0, labelHeight, getWidth(), getHeight() - labelHeight);
    }
    // If only input is shown
    else if (showInput && !showOutput)
    {
        resizer->setVisible(false);

        inLabel->setBounds(0, 0, getWidth(), labelHeight);
        inMon->setBounds(0, labelHeight, getWidth(), getHeight() - labelHeight);
    }
    // If neither is shown (fallback - show both grayed out)
    else
    {
        resizer->setVisible(true);

        int topSectionHeight = proportionOfHeight(0.4900f);
        int bottomSectionHeight = proportionOfHeight(0.4900f);

        outLabel->setBounds(0, 0, getWidth(), labelHeight);
        outMon->setBounds(0, labelHeight, getWidth(), topSectionHeight - labelHeight);

        resizer->setBounds(0, topSectionHeight, getWidth(), proportionOfHeight(0.0100f));

        int inMonStartY = proportionOfHeight(0.5000f);
        inLabel->setBounds(0, inMonStartY, getWidth(), labelHeight);
        inMon->setBounds(0, inMonStartY + labelHeight, getWidth(), bottomSectionHeight - labelHeight);

        // Force them visible for the fallback case
        outLabel->setVisible(true);
        outMon->setVisible(true);
        inLabel->setVisible(true);
        inMon->setVisible(true);
    }
}

void CtrlrMIDIMon::messageLogged (CtrlrLog::CtrlrLogMessage _message) // Updated v5.6.35. MIDI filters Support. Thanks to @dnaldoog
{
	if (!isVisible())
		return;
	
	int filters = (int)owner.getProperty(Ids::ctrlrMidiFilters);
	
	// Only filter if we have actual MIDI data
	if (_message.hasMidiData && (_message.level == CtrlrLog::MidiIn || _message.level == CtrlrLog::MidiOut))
	{
		if (shouldFilterMessage(_message.midiData, filters))
		{
			DBG("Message filtered out!");
			return;
		}
	}
	
	if (_message.level == CtrlrLog::MidiIn)
	{
		inMon->appendLine(_message.message);
	}
	else if (_message.level == CtrlrLog::MidiOut)
	{
		outMon->appendLine(_message.message);
	}
}

bool CtrlrMIDIMon::shouldFilterMessage(const MidiMessage& m, int filterMask) // Added v5.6.35. MIDI filters Support. Thanks to @dnaldoog
{
	DBG("Checking message against filter mask: " + String(filterMask));
	if (filterMask == 0) return false;
	
	if ((filterMask & Filter_NoteOn) && m.isNoteOn())           		return true;
	if ((filterMask & Filter_NoteOff) && m.isNoteOff())         		return true;
	if ((filterMask & Filter_AftertouchPoly) && m.isAftertouch()) 		return true;
	if ((filterMask & Filter_Control) && m.isController())      		return true;
	if ((filterMask & Filter_Program) && m.isProgramChange())   		return true;
	if ((filterMask & Filter_Sysex) && m.isSysEx())             		return true;
	if ((filterMask & Filter_ChannelPressure) && m.isChannelPressure()) return true;
	if ((filterMask & Filter_PitchWheel) && m.isPitchWheel())   		return true;
	if ((filterMask & Filter_ActiveSense) && m.isActiveSense()) 		return true;
	if ((filterMask & Filter_Clock) && m.isMidiClock()) 				return true;
	
	return false;
}

StringArray CtrlrMIDIMon::getMenuBarNames()
{
	const char* const names[] = { "Window", "View", "Filter", nullptr }; // Updated v5.6.35. MIDI Message Type Filters Support. Thanks to @dnaldoog
	return StringArray (names);
}

PopupMenu CtrlrMIDIMon::getMenuForIndex(int topLevelMenuIndex, const String &menuName)
{
    PopupMenu menu;

    int opts = (int)owner.getProperty(Ids::ctrlrLogOptions);
    int filters = (int)owner.getProperty(Ids::ctrlrMidiFilters);

    if (topLevelMenuIndex == 0)
    {
        menu.addItem(ClearInputLog, "Clear Input");
        menu.addItem(ClearOutputLog, "Clear Output");
        menu.addSeparator();
        menu.addItem(CloseWindow, "Close");
    }
    else if (topLevelMenuIndex == 1)
    {
        // Use ViewMenuBase directly with the option values
        menu.addItem(ViewMenuBase + midiLogName, "Show name", true, getBitOption(opts, midiLogName));
        menu.addItem(ViewMenuBase + midiLogChannel, "Show channel", true, getBitOption(opts, midiLogChannel));
        menu.addItem(ViewMenuBase + midiLogNumber, "Show number", true, getBitOption(opts, midiLogNumber));
        menu.addItem(ViewMenuBase + midiLogValue, "Show value", true, getBitOption(opts, midiLogValue));
        menu.addItem(ViewMenuBase + midiLogRawData, "Show RAW data", true, getBitOption(opts, midiLogRawData));
        menu.addItem(ViewMenuBase + midiLogTimestamp, "Show timestamp", true, getBitOption(opts, midiLogTimestamp));
        menu.addItem(ViewMenuBase + midiLogRawDecimal, "RAW data in decimal", true, getBitOption(opts, midiLogRawDecimal));
        menu.addItem(ViewMenuBase + midiLogDevice, "Show device name", true, getBitOption(opts, midiLogDevice));
        menu.addItem(ViewMenuBase + midiLogDataSize, "Show RAW data size", true, getBitOption(opts, midiLogDataSize));
        menu.addSeparator();
        menu.addColouredItem(ViewMenuBase + midiLogOutput, "Monitor output", outMonitorColour.darker(0.6f), true, getBitOption(opts, midiLogOutput));
        menu.addColouredItem(ViewMenuBase + midiLogInput, "Monitor input", inMonitorColour.darker(0.6f), true, getBitOption(opts, midiLogInput));
    }
    else if (topLevelMenuIndex == 2)
    {

        menu.addSectionHeader("Active filters");

        // We add 10000 to the enum value to create a unique Menu ID Just add !getBitOption to fulfill Martin's request
        menu.addItem(FilterMenuBase + Filter_NoteOn, "Note On", true, !getBitOption(filters, Filter_NoteOn));
        menu.addItem(FilterMenuBase + Filter_NoteOff, "Note Off", true, !getBitOption(filters, Filter_NoteOff));
        menu.addItem(FilterMenuBase + Filter_AftertouchPoly, "Aftertouch (Poly)", true, !getBitOption(filters, Filter_AftertouchPoly));
        menu.addItem(FilterMenuBase + Filter_Control, "Control", true, !getBitOption(filters, Filter_Control));
        menu.addItem(FilterMenuBase + Filter_Program, "Program", true, !getBitOption(filters, Filter_Program));
        menu.addItem(FilterMenuBase + Filter_Sysex, "Sysex", true, !getBitOption(filters, Filter_Sysex));
        menu.addItem(FilterMenuBase + Filter_ChannelPressure, "Channel Pressure", true, !getBitOption(filters, Filter_ChannelPressure));
        menu.addItem(FilterMenuBase + Filter_PitchWheel, "Pitch Wheel", true, !getBitOption(filters, Filter_PitchWheel));
        menu.addItem(FilterMenuBase + Filter_ActiveSense, "Active Sense", true, !getBitOption(filters, Filter_ActiveSense));
        menu.addItem(FilterMenuBase + Filter_Clock, "MIDI Clock", true, !getBitOption(filters, Filter_Clock));
        menu.addSeparator();
        menu.addItem(SelectAllFilters, "Select All", true, false);  // Changed from "Clear All"
        menu.addItem(DeselectAllFilters, "Deselect All", true, false);
    }

    return menu;
}

void CtrlrMIDIMon::menuItemSelected(int menuItemID, int topLevelMenuIndex)
{
    if (topLevelMenuIndex == 0) // Updated v5.6.31. From 1 to 0
    {
        if (menuItemID == CloseWindow)
        {
            // Handle close
            // Access the window manager through the owner (CtrlrManager)
            // and tell it to hide the MIDI Monitor window.
            owner.getWindowManager().hide(CtrlrManagerWindowManager::MidiMonWindow);
        }
        if (menuItemID == ClearInputLog)
        {
            // Handle clear input log
            inputDocument.replaceAllContent("");
        }
        if (menuItemID == ClearOutputLog)
        {
            // Handle clear output log
            outputDocument.replaceAllContent("");
        }
    }
    else if (topLevelMenuIndex == 1) // View menu
    {
        int opts = (int)owner.getProperty(Ids::ctrlrLogOptions);
        int bitToFlip = menuItemID - ViewMenuBase;  // Changed from - 10
        setBitOption(opts, bitToFlip, !getBitOption(opts, bitToFlip));
        owner.setProperty(Ids::ctrlrLogOptions, opts);
        resized();
    }
    else if (topLevelMenuIndex == 2) // Filter menu - FIXED
    {
        if (menuItemID == SelectAllFilters) // Select All Filters
        {
            owner.setProperty(Ids::ctrlrMidiFilters, 0);
            DBG("*** SELECT ALL EXECUTED *** Filter mask set to: 0");
      
        }
        else if (menuItemID == DeselectAllFilters)
        {
            owner.setProperty(Ids::ctrlrMidiFilters, allFilters);
        }

        else // Individual filter toggle
        {
            int filters = (int)owner.getProperty(Ids::ctrlrMidiFilters);
            int bitToToggle = menuItemID - FilterMenuBase; // This gives us the enum value (1, 2, 4, 8, etc.)
            DBG("Filter toggled. New filter mask: " + String(filters));
            // Toggle the bit using XOR
            filters ^= bitToToggle;

            owner.setProperty(Ids::ctrlrMidiFilters, filters);

            // Debug output to verify
            DBG("Filter toggled. Bit: " + String(bitToToggle) + " New mask: " + String(filters));
        }
    }
}

void CtrlrMIDIMon::valueTreePropertyChanged (ValueTree &, const Identifier &property)
{
    if (property == Ids::panelMidiInputDevice || property == Ids::panelMidiOutputDevice)
        triggerAsyncUpdate();
}

void CtrlrMIDIMon::changeListenerCallback (ChangeBroadcaster *)
{
    updateDeviceLabels();
}

void CtrlrMIDIMon::handleAsyncUpdate()
{
    updateDeviceLabels();
}

void CtrlrMIDIMon::updateDeviceLabels() // Added v8.0.100, after @dnaldoog's version, which reads the names once
{
    const auto deviceName = [this] (const Identifier &property)
    {
        CtrlrPanel *panel = owner.getActivePanel();
        const String name = panel != nullptr ? panel->getProperty (property).toString().trim() : String();
        return name.isEmpty() ? String (COMBO_NONE_ITEM) : name;
    };

    inLabel->setText ("MIDI IN (" + deviceName (Ids::panelMidiInputDevice) + ")", dontSendNotification);
    outLabel->setText ("MIDI OUT (" + deviceName (Ids::panelMidiOutputDevice) + ")", dontSendNotification);
}
