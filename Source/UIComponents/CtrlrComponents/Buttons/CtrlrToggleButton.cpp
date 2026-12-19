#include "stdafx.h"
#include "CtrlrToggleButton.h"
#include "CtrlrValueMap.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrIDs.h"
#include "CtrlrPanel/CtrlrPanel.h"

void CtrlrRadioButtonLookAndFeel::drawToggleButton (Graphics &g, ToggleButton &button, bool shouldDrawButtonAsHighlighted, bool)
{
    auto bounds = button.getLocalBounds().toFloat();
    bounds.removeFromLeft (5.0f); // so that the outer stroke is not clipped

    const auto fontSize = jmin (15.0f, bounds.getHeight() * 0.75f);
    const auto radioBounds = bounds.removeFromLeft (fontSize).withSizeKeepingCentre (fontSize, fontSize);

    Colour rimAndDot = button.findColour (ToggleButton::tickColourId);
    const Colour text = button.findColour (ToggleButton::textColourId);
    const Colour fill = button.findColour (TextButton::buttonColourId);

    if (shouldDrawButtonAsHighlighted)
        rimAndDot = rimAndDot.brighter (0.2f);
    if (! button.isEnabled())
        rimAndDot = rimAndDot.withAlpha (0.3f);

    g.setColour (fill);
    g.fillEllipse (radioBounds);
    g.setColour (rimAndDot);
    g.drawEllipse (radioBounds, 1.5f);

    if (button.getToggleState())
        g.fillEllipse (radioBounds.reduced (3.5f));

    if (button.getButtonText().isNotEmpty())
    {
        g.setColour (text.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
        g.setFont (FontOptions (fontSize));
        bounds.removeFromLeft (6.0f); // gap between the circle and the text
        g.drawFittedText (button.getButtonText(), bounds.toNearestInt(), Justification::centredLeft, 1);
    }
}

CtrlrToggleButton::CtrlrToggleButton (CtrlrModulator &owner)
    : CtrlrComponent(owner),
      ctrlrButton (0)
{
	valueMap = std::make_unique<CtrlrValueMap>();
    addAndMakeVisible (ctrlrButton = new ToggleButton ("ctrlrButton"));
    ctrlrButton->setButtonText ("Button");
    ctrlrButton->addListener (this);

	ctrlrButton->setBufferedToImage (true);
	setProperty (Ids::uiToggleButtonText, "Button");
	setProperty (Ids::uiButtonTrueValue, 1);
	setProperty (Ids::uiButtonFalseValue, 0);
	owner.setProperty (Ids::modulatorMax, 1);
	owner.setProperty (Ids::modulatorMin, 0);
    
    setProperty (Ids::uiButtonLookAndFeel, "Default");
    setProperty (Ids::uiButtonIsRadioButton, false);

    if ( owner.getOwnerPanel().getEditor()->getProperty(Ids::uiPanelLookAndFeel) == "V3"
        || owner.getOwnerPanel().getEditor()->getProperty(Ids::uiPanelLookAndFeel) == "V2"
        || owner.getOwnerPanel().getEditor()->getProperty(Ids::uiPanelLookAndFeel) == "V1" )
    {
        setProperty (Ids::uiButtonTextColourOn, "0xff000000");
        setProperty (Ids::uiButtonColourOff, "0xff0000ff");
        setProperty (Ids::uiToggleButtonFocusOutline, "0x00000000");
        setProperty (Ids::uiToggleButtontickColour, "0x00000000");
    }
    else if (owner.getOwnerPanel().getEditor()->getProperty(Ids::uiPanelLookAndFeel) == "V4 Light") // Because V4 Light scheme returns white on white colours
    {
        setProperty (Ids::uiButtonTextColourOn, "0xff000000"); // Text colour
        setProperty (Ids::uiButtonColourOff, "0x80000000"); // V2 specific Colour
        setProperty (Ids::uiToggleButtonFocusOutline, "0x60000000"); // Tick box colour
        setProperty (Ids::uiToggleButtontickColour, "0xff000000"); // Tick colour
    }
    else
    {
        // Updated v8.0.100. The panel's colours. LookAndFeel::findColour() read the toggle's own
        // LookAndFeel_V4 base, which has JUCE's Dark scheme whatever the panel uses.
        const LookAndFeel &panelLookAndFeel = owner.getOwnerPanel().getEditor()->getLookAndFeel();
        setProperty (Ids::uiButtonTextColourOn, (String)panelLookAndFeel.findColour(ToggleButton::textColourId).toString()); // Text colour
        setProperty (Ids::uiButtonColourOff, (String)panelLookAndFeel.findColour(ToggleButton::textColourId).withAlpha(0.7f).toString()); // V2 specific Colour
        setProperty (Ids::uiToggleButtonFocusOutline, (String)panelLookAndFeel.findColour(ToggleButton::tickDisabledColourId).withAlpha(0.5f).toString()); // Tick colour
        setProperty (Ids::uiToggleButtontickColour, (String)panelLookAndFeel.findColour(ToggleButton::tickColourId).toString()); // Tick colour
    }
    setSize (88, 48);
}

CtrlrToggleButton::~CtrlrToggleButton()
{
    deleteAndZero (ctrlrButton);
}

//==============================================================================
void CtrlrToggleButton::paint (Graphics& g)
{
}

void CtrlrToggleButton::resized()
{
    ctrlrButton->setBounds (0, 0, getWidth() - 0, getHeight() - 0);
}

void CtrlrToggleButton::buttonClicked (Button* buttonThatWasClicked)
{
    if (isInternal())
	{
		owner.getOwnerPanel().performInternalComponentFunction(this);
		return;
	}

	if (!owner.getOwnerPanel().checkRadioGroup(this, buttonThatWasClicked->getToggleState()))
		return;

    if (buttonThatWasClicked == ctrlrButton)
    {
		setComponentValue (ctrlrButton->getToggleState(), true);
    }
}

void CtrlrToggleButton::mouseDown (const MouseEvent& e)
{
    CtrlrComponent::mouseDown(e);
}


void CtrlrToggleButton::setComponentValue (const double newValue, const bool sendChangeMessage)
{
	if (!owner.getOwnerPanel().checkRadioGroup(this, ctrlrButton->getToggleState()))
		return;

	if (ctrlrButton->getClickingTogglesState())
	{
		ctrlrButton->setToggleState (newValue ? true : false, dontSendNotification);
	}

	if (sendChangeMessage)
	{
		owner.getProcessor().setValueGeneric (CtrlrModulatorValue(newValue, CtrlrModulatorValue::changedByGUI), true);
	}
}

void CtrlrToggleButton::setComponentMidiValue (const int newValue, const bool sendChangeMessage)
{
	if (!owner.getOwnerPanel().checkRadioGroup(this, ctrlrButton->getToggleState()))
		return;

	if (ctrlrButton->getClickingTogglesState())
	{
		ctrlrButton->setToggleState (valueMap->getIndexForValue(newValue) ? true : false, dontSendNotification);
	}

	if (sendChangeMessage)
	{
		owner.getProcessor().setValueGeneric (CtrlrModulatorValue(newValue, CtrlrModulatorValue::changedByGUI), true);
	}
}

double CtrlrToggleButton::getComponentMaxValue()
{
	return (1);
}

bool CtrlrToggleButton::getToggleState()
{
	return (ctrlrButton->getToggleState());
}

double CtrlrToggleButton::getComponentValue()
{
	if (ctrlrButton->getToggleState())
	{
		return (1);
	}
	else
	{
		return (0);
	}
}

int CtrlrToggleButton::getComponentMidiValue()
{
	return (valueMap->getMappedValue(ctrlrButton->getToggleState()));
}

void CtrlrToggleButton::valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property)
{
	if (property == Ids::componentRadioGroupId)
	{
		ctrlrButton->setToggleState (false, dontSendNotification);
	}
    else if (property == Ids::uiButtonIsRadioButton)
    {
        applyRadioStyle();

        if (restoreStateInProgress == false)
        {
            // The property pane renames the colour rows in the radio style. Rebuild it after this
            // change, which may come from one of its own rows.
            Component::SafePointer<CtrlrToggleButton> safeThis (this);
            MessageManager::callAsync ([safeThis]() {
                if (safeThis != nullptr)
                    safeThis->updatePropertiesPanel();
            });
        }
    }
    else if (property == Ids::uiButtonLookAndFeel)
    {
        String LookAndFeelType = getProperty(property);
        setOwnLookAndFeel(CtrlrToggleButton::getLookAndFeelFromComponentProperty(LookAndFeelType)); // Updates the current component LookAndFeel
        
        updatingLookAndFeel = true; // Set guard flag

        CtrlrToggleButton::resetLookAndFeelOverrides(); // Retrieves LookAndFeel colours from selected ColourScheme
        
        updatingLookAndFeel = false; // Clear guard flag
    }
	if (property == Ids::uiButtonTextColourOn)
	{
		ctrlrButton->setColour (ToggleButton::textColourId, VAR2COLOUR(getProperty(Ids::uiButtonTextColourOn)));
	}
    if (property == Ids::uiButtonColourOff)
    {
        ctrlrButton->setColour (TextButton::buttonColourId, VAR2COLOUR(getProperty(Ids::uiButtonColourOff)));
    }
    else if (property == Ids::uiToggleButtontickColour)
    {
        ctrlrButton->setColour (ToggleButton::tickColourId, VAR2COLOUR(getProperty(Ids::uiToggleButtontickColour)));
    }
	else if (property == Ids::uiToggleButtonFocusOutline)
    {
        ctrlrButton->setColour (ToggleButton::tickDisabledColourId, VAR2COLOUR(getProperty(Ids::uiToggleButtonFocusOutline)));
        ctrlrButton->setColour (TextEditor::focusedOutlineColourId, VAR2COLOUR(getProperty(Ids::uiToggleButtonFocusOutline)));
    }
    else if (property == Ids::uiToggleButtonText)
    {
        ctrlrButton->setButtonText (getProperty(Ids::uiToggleButtonText));
    }
    else if (property == Ids::uiButtonTrueValue || property == Ids::uiButtonFalseValue)
    {
        valueMap->setPair (0, getProperty(Ids::uiButtonFalseValue), "");
        valueMap->setPair (1, getProperty(Ids::uiButtonTrueValue), "");
        owner.getProcessor().setValueMap (*valueMap);
    }
	else
	{
		CtrlrComponent::valueTreePropertyChanged(treeWhosePropertyHasChanged, property);
	}

	if (restoreStateInProgress == false)
	{
		resized();
	}
}

void CtrlrToggleButton::click()
{
	ctrlrButton->triggerClick();
}

bool CtrlrToggleButton::isToggleButton()
{
	return (true);
}

void CtrlrToggleButton::setToggleState(const bool toggleState, const bool sendChangeMessage)
{
	ctrlrButton->setToggleState (toggleState, sendChangeMessage ? sendNotification : dontSendNotification);
}



LookAndFeel *CtrlrToggleButton::getLookAndFeelFromComponentProperty(const String &lookAndFeelComponentProperty) // Updated v5.6.34
{
    if (lookAndFeelComponentProperty == "Default")
    {
        // This case still means "use the default LookAndFeel (which might be the global one)"
        // so returning nullptr is appropriate if that's the desired behavior.
        return nullptr;
    }

    // Call your new generic factory function
    // We pass 'false' for the second argument here, as 'Default' is handled separately
    // and an unknown string should likely result in nullptr to fall back to the global L&F.
    return gui::createLookAndFeelFromDescription(lookAndFeelComponentProperty, false);
}

void CtrlrToggleButton::resetLookAndFeelOverrides()
{
    if (restoreStateInProgress == false) // To prevent the props lines position stacking up to top and keep their original position
    {
        // The colours of the LookAndFeel the toggle uses (its own, or the panel's
        // for Default), not of its LookAndFeel_V4 base (JUCE's Dark scheme)
        const LookAndFeel &lookAndFeel = getLookAndFeel();
        setProperty (Ids::componentLabelColour, (String)lookAndFeel.findColour(Label::textColourId).toString());

        if (getProperty(Ids::uiButtonLookAndFeel) == "V4 Light") // Because V4 Light scheme returns white on white colours
        {
            setProperty (Ids::uiButtonTextColourOn, "0xff000000"); // Text colour
            setProperty (Ids::uiButtonColourOff, "0x80000000"); // V2 specific Colour
            setProperty (Ids::uiToggleButtonFocusOutline, "0x60000000"); // Tick box colour
            setProperty (Ids::uiToggleButtontickColour, "0xff000000"); // Tick colour
        }
        else
        {
            setProperty (Ids::uiButtonTextColourOn, (String)lookAndFeel.findColour(ToggleButton::textColourId).toString()); // Text colour
            setProperty (Ids::uiButtonColourOff, (String)lookAndFeel.findColour(ToggleButton::textColourId).withAlpha(0.7f).toString()); // V2 specific Colour
            setProperty (Ids::uiToggleButtonFocusOutline, (String)lookAndFeel.findColour(ToggleButton::tickDisabledColourId).withAlpha(0.5f).toString()); // Tick colour
            setProperty (Ids::uiToggleButtontickColour, (String)lookAndFeel.findColour(ToggleButton::tickColourId).toString()); // Tick colour
        }
		
        updatePropertiesPanel(); // Refreshes property pane
    }
}

// The radio LookAndFeel is set on the inner ToggleButton, so a LookAndFeel chosen for the toggle
// (uiButtonLookAndFeel) still gives the colours, and the radio drawing stays.
void CtrlrToggleButton::applyRadioStyle()
{
    if ((bool) getProperty (Ids::uiButtonIsRadioButton))
        ctrlrButton->setLookAndFeel (&owner.getOwnerPanel().getRadioButtonLookAndFeel());
    else
        ctrlrButton->setLookAndFeel (nullptr);
}

void CtrlrToggleButton::updatePropertiesPanel()
{
    CtrlrPanelProperties *props = owner.getCtrlrManagerOwner().getActivePanel()->getEditor(false)->getPropertiesPanel();
    if (props)
    {
        props->refreshAll(); // Needs extra code to prevent scrolling back to top on refresh
    }
}
