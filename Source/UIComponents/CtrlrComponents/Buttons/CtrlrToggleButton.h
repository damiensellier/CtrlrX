#ifndef __JUCER_HEADER_CTRLRTOGGLEBUTTON_CTRLRTOGGLEBUTTON_74F5E916__
#define __JUCER_HEADER_CTRLRTOGGLEBUTTON_CTRLRTOGGLEBUTTON_74F5E916__

#include "CtrlrComponents/CtrlrComponent.h"
class CtrlrValueMap;

// Added v8.0.100. The radio style of uiToggleButton (uiButtonIsRadioButton), after John Goodland's
// CustomRadioButtonLNF (v8.41): a circle with a dot. It draws with the button's own colours, so the
// toggle's colour properties drive it: tick = circle and dot, text, TextButton::buttonColourId
// (uiButtonColourOff) = the circle's fill. One per panel (CtrlrPanel::getRadioButtonLookAndFeel()).
class CtrlrRadioButtonLookAndFeel : public LookAndFeel_V4
{
public:
    void drawToggleButton (Graphics &g, ToggleButton &button, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
};

class CtrlrToggleButton  : public CtrlrComponent,
                           public Button::Listener,
                           public LookAndFeel_V4
{
public:
    //==============================================================================
    CtrlrToggleButton (CtrlrModulator &owner);
    ~CtrlrToggleButton();

    //==============================================================================
    //[UserMethods]     -- You can add your own custom methods in this section.
	void setComponentValue (const double newValue, const bool sendChangeMessage=false);
	void setComponentMidiValue (const int newValue, const bool sendChangeMessage=false);
	double getComponentValue();
	int getComponentMidiValue();
	double getComponentMaxValue();
	bool getToggleState();
	void valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property);
	void valueTreeChildrenChanged (ValueTree &treeWhoseChildHasChanged){}
	void valueTreeParentChanged (ValueTree &treeWhoseParentHasChanged){}
	void valueTreeChildAdded (ValueTree& parentTree, ValueTree& childWhichHasBeenAdded){}
    void valueTreeChildRemoved (ValueTree& parentTree, ValueTree& childWhichHasBeenRemoved, int){}
	void valueTreeChildOrderChanged (ValueTree& parentTreeWhoseChildrenHaveMoved, int, int){}
	void click();
	bool isToggleButton();
	void setToggleState(const bool toggleState, const bool sendChangeMessage=false);
    static LookAndFeel* getLookAndFeelFromComponentProperty(const String &lookAndFeelComponentProperty);
    void resetLookAndFeelOverrides();
    void updatePropertiesPanel();
    void applyRadioStyle();
	CtrlrValueMap &getValueMap() { return (*valueMap); }
	void customLookAndFeelChanged(LookAndFeelBase *customLookAndFeel = nullptr) {}

	static void wrapForLua(lua_State *L);
    //[/UserMethods]

    void paint (Graphics& g);
    void resized();
    void buttonClicked (Button* buttonThatWasClicked);
    void mouseDown (const MouseEvent& e);


    //==============================================================================
    juce_UseDebuggingNewOperator

private:
    //[UserVariables]   -- You can add your own custom variables in this section.
	std::unique_ptr<CtrlrValueMap> valueMap;
    //[/UserVariables]

    //==============================================================================
    ToggleButton* ctrlrButton;

    //==============================================================================
    // (prevent copy constructor and operator= being generated..)
    CtrlrToggleButton (const CtrlrToggleButton&);
    const CtrlrToggleButton& operator= (const CtrlrToggleButton&);
    bool updatingLookAndFeel = false;
};


#endif   // __JUCER_HEADER_CTRLRTOGGLEBUTTON_CTRLRTOGGLEBUTTON_74F5E916__
