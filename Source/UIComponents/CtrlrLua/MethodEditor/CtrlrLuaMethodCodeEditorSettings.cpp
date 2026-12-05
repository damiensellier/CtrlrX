#include "stdafx.h"
#include "CtrlrLuaMethodEditor.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrManager/CtrlrManager.h"
#include "CtrlrLuaMethodCodeEditorSettings.h"
#include "CtrlrInlineUtilitiesGUI.h"

const CtrlrLuaMethodCodeEditorSettings::ColourItem CtrlrLuaMethodCodeEditorSettings::availableColours[] = {
    // Common colors first
    {"Black", Colours::black},
    {"White", Colours::white},
    {"Grey", Colours::grey},
    {"Dark Grey", Colours::darkgrey},
    {"Light Grey", Colours::lightgrey},

    // Primary colors
    {"Red", Colours::red},
    {"Green", Colours::green},
    {"Blue", Colours::blue},
    {"Yellow", Colours::yellow},
    {"Cyan", Colours::cyan},
    {"Magenta", Colours::magenta},

    // Dark variants
    {"Dark Red", Colours::darkred},
    {"Dark Green", Colours::darkgreen},
    {"Dark Blue", Colours::darkblue},
    {"Dark Cyan", Colours::darkcyan},
    {"Dark Magenta", Colours::darkmagenta},

    // Light variants
    {"Light Blue", Colours::lightblue},
    {"Light Green", Colours::lightgreen},
    {"Light Coral", Colours::lightcoral},
    {"Light Pink", Colours::lightpink},
    {"Light Yellow", Colours::lightyellow},

    // Popular web colors
    {"Orange", Colours::orange},
    {"Purple", Colours::purple},
    {"Brown", Colours::brown},
    {"Pink", Colours::pink},
    {"Gold", Colours::gold},
    {"Silver", Colours::silver},

    // Nature colors
    {"Forest Green", Colours::forestgreen},
    {"Sea Green", Colours::seagreen},
    {"Sky Blue", Colours::skyblue},
    {"Royal Blue", Colours::royalblue},
    {"Coral", Colours::coral},
    {"Salmon", Colours::salmon},

    // Distinctive colors
    {"Crimson", Colours::crimson},
    {"Indigo", Colours::indigo},
    {"Violet", Colours::violet},
    {"Turquoise", Colours::turquoise},
    {"Teal", Colours::teal},
    {"Maroon", Colours::maroon},
    {"Navy", Colours::navy},
    {"Olive", Colours::olive},

    // Warm colors
    {"Chocolate", Colours::chocolate},
    {"Sienna", Colours::sienna},
    {"Peru", Colours::peru},
    {"Tan", Colours::tan},
    {"Wheat", Colours::wheat},

    // Cool colors
    {"Steel Blue", Colours::steelblue},
    {"Slate Blue", Colours::slateblue},
    {"Cornflower Blue", Colours::cornflowerblue},
    {"Dodger Blue", Colours::dodgerblue},
    {"Deep Sky Blue", Colours::deepskyblue},

    // Specialty colors
    {"Firebrick", Colours::firebrick},
    {"Hot Pink", Colours::hotpink},
    {"Deep Pink", Colours::deeppink},
    {"Lime Green", Colours::limegreen},
    {"Yellow Green", Colours::yellowgreen},
    {"Orange Red", Colours::orangered},

    // Muted colors
    {"Dim Grey", Colours::dimgrey},
    {"Slate Grey", Colours::slategrey},
    {"Gainsboro", Colours::gainsboro},
    {"Beige", Colours::beige},
    {"Khaki", Colours::khaki},
    {"Lavender", Colours::lavender},
	
	// Default JUCE error highlight color (Crucial for a reliable highlight system)
    {"Error Default", Colour(0xffcc0000)},
};


CtrlrLuaMethodCodeEditorSettings::CtrlrLuaMethodCodeEditorSettings (CtrlrLuaMethodEditor &_owner, juce::Value& sharedSearchTabsValue_)
    : owner(_owner), sharedSearchTabsValue(sharedSearchTabsValue_),
      fontTypeface (0),
      fontBold (0),
      fontItalic (0),
      fontSize (0),
      bgColour (0), // Added v5.6.31
      lineNumbersBgColour(0), // Added v5.6.31
      lineNumbersColour(0), // Added v5.6.31
      fontTest (0),
      resetButton (0), // added JG
      openSearchTabs (0), // added JG
      autoCompleteButton (0), // added DAM
      autoCompleteOptionsButton (0) // added JG
{
    labelFont = std::make_unique<Label>("new label", TRANS("Font:")); // Added v.5.6.31
    addAndMakeVisible(labelFont.get());
    labelFont->setFont(Font(14.00f)); // Added v.5.6.31
    labelFont->setJustificationType(Justification::centredLeft); // Added v.5.6.31
    labelFont->setEditable(false, false, false); // Added v.5.6.31
    
    addAndMakeVisible (fontTypeface = new ComboBox (""));
    fontTypeface->setEditableText (false);
    fontTypeface->setJustificationType (Justification::centredLeft);
	//fontTypeface->setTextWhenNothingSelected ("");
	fontTypeface->setTextWhenNothingSelected ("<Monospaced>"); // Will set default type from Font class
    fontTypeface->setTextWhenNoChoicesAvailable (L"(no choices)");
    fontTypeface->addListener (this);

    addAndMakeVisible (fontBold = new ToggleButton (""));
    fontBold->setButtonText (L"Bold");
    fontBold->addListener (this);
	
    addAndMakeVisible (fontItalic = new ToggleButton (""));
    fontItalic->setButtonText (L"Italic");
    fontItalic->addListener (this);

    addAndMakeVisible (fontSize = new Slider (""));
    fontSize->setRange (0, 128, 1);
    fontSize->setSliderStyle (Slider::IncDecButtons);
    fontSize->setTextBoxStyle (Slider::TextBoxLeft, false, 32, 24);
    fontSize->addListener (this);
    
	addAndMakeVisible(resetToPreviousButton = new TextButton("Reset Font"));
    resetToPreviousButton->addListener(this);
    resetToPreviousButton->setColour(TextButton::buttonColourId, findColour(TextButton::buttonColourId));
	
    labelEditorBG = std::make_unique<Label>("new label", TRANS("Editor background:")); // Added v.5.6.31
    addAndMakeVisible(labelEditorBG.get());
    labelEditorBG->setFont(Font(14.00f)); // Added v.5.6.31
    labelEditorBG->setJustificationType(Justification::centredLeft); // Added v.5.6.31
    labelEditorBG->setEditable(false, false, false); // Added v.5.6.31

    labelLineNumBG = std::make_unique<Label>("new label", TRANS("Line numbers background:")); // Added v.5.6.31
    addAndMakeVisible(labelLineNumBG.get());
    labelLineNumBG->setFont(Font(14.00f)); // Added v.5.6.31
    labelLineNumBG->setJustificationType(Justification::centredLeft); // Added v.5.6.31
    labelLineNumBG->setEditable(false, false, false); // Added v.5.6.31
 
    labelLineNumFontCol = std::make_unique<Label>("new label", TRANS("Line numbers:")); // Added v.5.6.31
    addAndMakeVisible(labelLineNumFontCol.get());
    labelLineNumFontCol->setFont(Font(14.00f)); // Added v.5.6.31
    labelLineNumFontCol->setJustificationType(Justification::centredLeft); // Added v.5.6.31
    labelLineNumFontCol->setEditable(false, false, false); // Added v.5.6.31

    addAndMakeVisible (fontTest = new CodeEditorComponent (codeDocument, &luaTokeniser));

    if (!owner.getComponentTree().hasProperty(Ids::luaMethodEditorAutoComplete))
        owner.getComponentTree().setProperty(Ids::luaMethodEditorAutoComplete, true, nullptr);

    addAndMakeVisible(autoCompleteButton = new ToggleButton(""));
    autoCompleteButton->setButtonText(SharedValues::getAutoCompleteLabel());

    // Bind directly to the ValueTree property this is what persists across sessions
    autoCompleteButton->getToggleStateValue().referTo(
        owner.getComponentTree().getPropertyAsValue(Ids::luaMethodEditorAutoComplete, nullptr)
    );
    
    addAndMakeVisible(autoCompleteOptionsButton = new ToggleButton(""));
    autoCompleteOptionsButton->setButtonText(SharedValues::getAutoCompleteOptionsLabel());

    // Bind directly to the ValueTree property this is what persists across sessions
    autoCompleteOptionsButton->getToggleStateValue().referTo(
        owner.getComponentTree().getPropertyAsValue(Ids::luaMethodEditorAutoCompleteOpt, nullptr)
    );



    addAndMakeVisible(openSearchTabs = new ToggleButton(""));
    openSearchTabs->setButtonText(SharedValues::getSearchTabsLabel());
    openSearchTabs->getToggleStateValue().referTo(SharedValues::getSearchTabsValue());
	
    addAndMakeVisible(bgColour = new ColourComboBox("bgColour"));
    bgColour->setEditableText(false);
    bgColour->setJustificationType(Justification::centredLeft);
    bgColour->addListener(this);

    addAndMakeVisible(lineNumbersBgColour = new ColourComboBox("lineNumbersBgColour"));
    lineNumbersBgColour->setEditableText(false);
    lineNumbersBgColour->setJustificationType(Justification::centredLeft);
    lineNumbersBgColour->addListener(this);

    addAndMakeVisible(lineNumbersColour = new ColourComboBox("lineNumbersColour"));
    lineNumbersColour->setEditableText(false);
    lineNumbersColour->setJustificationType(Justification::centredLeft);
    lineNumbersColour->addListener(this);

    // Now that the combo boxes exist, populate them
    populateColourComboWithThumbnails(static_cast<ColourComboBox*>(bgColour));
    populateColourComboWithThumbnails(static_cast<ColourComboBox*>(lineNumbersBgColour));
    populateColourComboWithThumbnails(static_cast<ColourComboBox*>(lineNumbersColour));

    syntaxLabel = std::make_unique<Label>("syntaxLabel", TRANS("Syntax Highlighting:"));
    addAndMakeVisible(syntaxLabel.get());
    syntaxLabel->setFont(Font(14.00f));
    syntaxLabel->setJustificationType(Justification::centredLeft);
    syntaxLabel->setEditable(false, false, false);

    addAndMakeVisible(syntaxTokenType = new ComboBox("syntaxTokenType"));
    syntaxTokenType->setEditableText(false);
    syntaxTokenType->setJustificationType(Justification::centredLeft);
    syntaxTokenType->addListener(this);

    addAndMakeVisible(syntaxTokenColor = new ColourComboBox("syntaxTokenColor"));
    syntaxTokenColor->setEditableText(false);
    syntaxTokenColor->setJustificationType(Justification::centredLeft);
    syntaxTokenColor->addListener(this);

    addAndMakeVisible(resetButton = new TextButton("Defaults")); // Added JG. Updated v8.0.100 was "Reset"
    resetButton->addListener(this);
    resetButton->setColour(TextButton::buttonColourId, findColour(TextButton::buttonColourId)); // Will follow the main LnF
    resetButton->setColour(TextButton::buttonOnColourId, findColour(TextButton::buttonOnColourId)); // Will follow the main LnF
    resetButton->setColour(TextButton::textColourOffId, findColour(TextButton::textColourOffId)); // Will follow the main LnF
    resetButton->setColour(TextButton::textColourOnId, findColour(TextButton::textColourOnId)); // Will follow the main LnF

    addAndMakeVisible(okButton = new TextButton("OK"));
    okButton->addListener(this);
    okButton->setColour(TextButton::buttonColourId, findColour(TextButton::buttonColourId));

    addAndMakeVisible(applyButton = new TextButton("Apply"));
    applyButton->addListener(this);
    applyButton->setColour(TextButton::buttonColourId, findColour(TextButton::buttonColourId));

	populateSyntaxTokenCombo();
    populateColourCombo(syntaxTokenColor);

	// Set a default/fallback colour for the syntax token combo box.
    // We'll use your existing findColourIndex() function to find the ID of the 'Red' colour.
	const int defaultColourID = findColourIndex(Colours::red);
    syntaxTokenColor->setSelectedId(defaultColourID, dontSendNotification);

    // Load saved settings BEFORE setting initial selections
    loadSyntaxColorsFromSettings();

    // Set initial selection for token type
    syntaxTokenType->setSelectedId(1, dontSendNotification);

    // Update the color combo to show the color for the initially selected token
    String initialToken = getCurrentSelectedTokenType();
    if (customSyntaxColors.contains(initialToken))
    {
        Colour currentColor = customSyntaxColors[initialToken];
        syntaxTokenColor->setSelectedId(findColourIndex(currentColor), dontSendNotification);
    }
	
	codeFont = owner.getOwner().getCtrlrManagerOwner().getFontManager().getFontFromString(owner.getComponentTree().getProperty(Ids::luaMethodEditorFont, owner.getOwner().getCtrlrManagerOwner().getFontManager().getStringFromFont(Font("<Monospaced>", 14.0f, Font::plain))));
	
    labelEditorBG->setColour(TextEditor::textColourId, findColour(TextEditor::textColourId));
    labelEditorBG->setColour(TextEditor::backgroundColourId, Colour(0x00000000));
    labelLineNumBG->setColour(TextEditor::textColourId, findColour(TextEditor::textColourId));
    labelLineNumBG->setColour(TextEditor::backgroundColourId, Colour(0x00000000));
    labelLineNumFontCol->setColour(TextEditor::textColourId, findColour(TextEditor::textColourId));
    labelLineNumFontCol->setColour(TextEditor::backgroundColourId, Colour(0x00000000));
	
    Colour defaultBgColour = VAR2COLOUR(owner.getComponentTree().getProperty(Ids::luaMethodEditorBgColour, Colours::white.toString()));
    bgColour->setSelectedId(findColourIndex(defaultBgColour), dontSendNotification);
	
    Colour defaultLineNumBgColour = VAR2COLOUR(owner.getComponentTree().getProperty(Ids::luaMethodEditorLineNumbersBgColour, Colours::cornflowerblue.toString()));
	
    Colour defaultLineNumColour = VAR2COLOUR(owner.getComponentTree().getProperty(Ids::luaMethodEditorLineNumbersColour, Colours::black.toString()));
	
    lineNumbersColour->setSelectedId(findColourIndex(defaultLineNumColour), dontSendNotification);
    lineNumbersBgColour->setSelectedId(findColourIndex(defaultLineNumBgColour), dontSendNotification);
	
    fontSize->setValue(codeFont.getHeight(), dontSendNotification);
    fontBold->setToggleState(codeFont.isBold(), dontSendNotification);
    fontItalic->setToggleState(codeFont.isItalic(), dontSendNotification);
	
    owner.getOwner().getCtrlrManagerOwner().getFontManager().fillCombo(*fontTypeface);
    fontTypeface->setText(codeFont.getTypefaceName(), sendNotification);
	
	// Sample code for codeDocument
	codeDocument.replaceAllContent(
    "local function test(arg1)\n"
    "    if true then\n"
    "        return 123.456\n"
    "    end -- Comment\n"
    "    local str = 'A string'\n"
	"    local op = 1 + 2 * 3 / 4 - 5\n"
    "    local t = {1, 2, 3};\n"
    "    local err = 123_ -- Error\n"
    "end -- Enjoy!"
	);
	
    previousFont = getFont(); // This captures the initial loaded font
    resetToPreviousButton->setEnabled(false); // Start disabled
	
    originalFont = getFont();
    originalBgColour = getBgColour();
    originalLineNumbersBgColour = getLineNumbersBgColour();
    originalLineNumbersColour = getLineNumbersColour();
    originalOpenSearchTabs = openSearchTabs->getToggleState();
    originalAutoComplete = autoCompleteButton->getToggleState();
    originalAutoCompleteOpt = autoCompleteOptionsButton->getToggleState();
    
    setSize(334, 640);
    updateSyntaxColors();
}

CtrlrLuaMethodCodeEditorSettings::~CtrlrLuaMethodCodeEditorSettings()
{
    // It's critical to null out the value reference before deleting the button.
    // This prevents a crash if a juce::Value object sends an asynchronous
    // message to the button after it's been deleted.
    if (openSearchTabs)
    {
        openSearchTabs->getToggleStateValue().referTo(juce::Value());
    }
    
    if (autoCompleteButton)
    {
        autoCompleteButton->getToggleStateValue().referTo(juce::Value());
    }

    if (autoCompleteOptionsButton)
    {
        autoCompleteOptionsButton->getToggleStateValue().referTo(juce::Value());
    }
    
    // Now it's safe to delete the components.
    deleteAndZero(fontTest);
    
    deleteAndZero(fontTypeface);
    deleteAndZero(fontBold);
    deleteAndZero(fontItalic);
    deleteAndZero(resetToPreviousButton);
    deleteAndZero(fontSize);
	
    deleteAndZero(bgColour);
    deleteAndZero(lineNumbersBgColour);
    deleteAndZero(lineNumbersColour);
    
    deleteAndZero(syntaxTokenType);
    deleteAndZero(syntaxTokenColor);
    
    deleteAndZero(openSearchTabs);
    deleteAndZero(autoCompleteButton);
    deleteAndZero(autoCompleteOptionsButton);
    deleteAndZero(resetButton);
    deleteAndZero(okButton);
    deleteAndZero(applyButton);
}

void CtrlrLuaMethodCodeEditorSettings::paint (Graphics& g)
{
	// Update the main window's background colour based on the current Look and Feel
    g.fillAll(getLookAndFeel().findColour(ResizableWindow::backgroundColourId));
}

void CtrlrLuaMethodCodeEditorSettings::resized()
{
    marginLeft = 12;
    marginTop = 12;
    sampleWidth = 310;
	sampleHeight = 144; // 145
	
    if (fontTest != nullptr)
        fontTest->setBounds(marginLeft, marginTop, sampleWidth, sampleHeight);
	
	// Font type
    labelFont->setBounds(marginLeft - 4, marginTop + sampleHeight + 8, sampleWidth, 24);
    fontTypeface->setBounds(marginLeft, marginTop + sampleHeight + 24 + 8, sampleWidth, 24);
	
	//Font style
    fontBold->setBounds(marginLeft, marginTop + sampleHeight + 24 + 40, 56, 24);
    fontItalic->setBounds(marginLeft + 64, marginTop + sampleHeight + 24 + 40, 64, 24);
	
	// Font reset
    resetToPreviousButton->setBounds(marginLeft + 136, marginTop + sampleHeight + 24 + 40, 80, 24);
	
	// Font size
	fontSize->setBounds(marginLeft + 224, marginTop + sampleHeight + 24 + 40, 88, 24);
	
	// Editor background
    labelEditorBG->setBounds(marginLeft - 4, marginTop + sampleHeight + 24 + 72, sampleWidth, 24);
    bgColour->setBounds(marginLeft, marginTop + sampleHeight + 24 + 72 + 24, sampleWidth, 24);
	
	// Line numbers background
    labelLineNumBG->setBounds(marginLeft - 4, marginTop + sampleHeight + 24 + 72 + 24 + 32, sampleWidth, 24);
    lineNumbersBgColour->setBounds(marginLeft, marginTop + sampleHeight + 24 + 72 + 2 * 24 + 32, sampleWidth, 24);
	
	// Line numbers
    labelLineNumFontCol->setBounds(marginLeft - 4, marginTop + sampleHeight + 24 + 72 + 2 * 24 + 2 * 32, sampleWidth, 24);
    lineNumbersColour->setBounds(marginLeft, marginTop + sampleHeight + 24 + 72 + 3 * 24 + 2 * 32, sampleWidth, 24);

	// Highlights
    int syntaxY = marginTop + (sampleHeight + 24 + 72 + 3 * 24 + 2 * 32) + 40;
    syntaxLabel->setBounds(marginLeft - 4, syntaxY, sampleWidth, 24);
    syntaxTokenType->setBounds(marginLeft, syntaxY + 24, (sampleWidth - 8) / 2, 24);
    syntaxTokenColor->setBounds(marginLeft + (sampleWidth - 8) / 2 + 8, syntaxY + 24, (sampleWidth - 8) / 2, 24);
    
	// Open search tab  check box
	openSearchTabs->setBounds(marginLeft + 0, syntaxY + 64, sampleWidth, 24);
	
	// Autocomplete toggle
	autoCompleteButton->setBounds(marginLeft + 0, syntaxY + 88, sampleWidth, 24);

	// Autocomplete toggle
	autoCompleteOptionsButton->setBounds(marginLeft + 0, syntaxY + 112, sampleWidth, 24);

    // Add horizontal line above buttons
    int buttonY = syntaxY + 128+24;

    // Updated v8.0.100 Defaults on the left, OK and Apply on the right (John Goodland's layout)
    auto row = juce::Rectangle<int>(marginLeft, buttonY, sampleWidth, 42); // 42px high is the default JUCE buttons height
    const int buttonWidth = 80;
    resetButton->setBounds(row.removeFromLeft(buttonWidth));
    applyButton->setBounds(row.removeFromRight(buttonWidth));
    row.removeFromRight(8);
    okButton->setBounds(row.removeFromRight(buttonWidth));
}

void CtrlrLuaMethodCodeEditorSettings::comboBoxChanged(ComboBox* comboBoxThatHasChanged)
{
    if (comboBoxThatHasChanged == fontTypeface)
    {
        String newTypefaceName = fontTypeface->getText();
        String currentTypefaceName = previousFont.getTypefaceName();

        _DBG("Font combo changed from: " + currentTypefaceName + " to: " + newTypefaceName);

        // Only store previous font if this is a real user change (not initial setup)
        if (newTypefaceName != currentTypefaceName && resetToPreviousButton != nullptr)
        {
            // This is a real change - the previous font is what we had before
            resetToPreviousButton->setEnabled(true);
            _DBG("Real font change detected. Previous font stored: " + previousFont.getTypefaceName());
        }

        changeListenerCallback(nullptr);
    }
    else if (comboBoxThatHasChanged == bgColour ||
        comboBoxThatHasChanged == lineNumbersBgColour ||
        comboBoxThatHasChanged == lineNumbersColour)
    {
        changeListenerCallback(nullptr);
    }
	else if (comboBoxThatHasChanged == syntaxTokenType)
    {
        // When token type changes, update the color combo to show the current
        // color for that token.
        String selectedToken = getCurrentSelectedTokenType();
        updateTokenColorDisplay(selectedToken);
        repaint();
    }
    else if (comboBoxThatHasChanged == syntaxTokenColor)
    {
        // When color changes, save the new color to the map, save settings,
        // and update the editor preview.
        String selectedToken = getCurrentSelectedTokenType();
        Colour selectedColor = getColourFromCombo(syntaxTokenColor);

        customSyntaxColors.set(selectedToken, selectedColor);
        saveSyntaxColorsToSettings();
        updateSyntaxColors(); // This correctly updates the live editor and preview
        repaint();
    }
}

void CtrlrLuaMethodCodeEditorSettings::buttonClicked(Button* buttonThatWasClicked)
{
	if (buttonThatWasClicked == resetToPreviousButton)
	{
		_DBG("Resetting to previous font settings");
		_DBG(String("Current font: ") + fontTypeface->getText());
		_DBG(String("Previous font to restore: ") + previousFont.getTypefaceName());
		
		if (previousFont.getTypefaceName().isNotEmpty())
		{
			// Create font object from current UI state BEFORE changing it
			Font currentUIFont = Font(fontTypeface->getText(),
									  fontSize->getValue(),
									  (fontBold->getToggleState() ? Font::bold : 0) |
									  (fontItalic->getToggleState() ? Font::italic : 0));
			
			// Apply the previous font settings
			fontTypeface->setText(previousFont.getTypefaceName(), dontSendNotification);
			fontSize->setValue(previousFont.getHeight(), dontSendNotification);
			fontBold->setToggleState(previousFont.isBold(), dontSendNotification);
			fontItalic->setToggleState(previousFont.isItalic(), dontSendNotification);
			
			// Now swap: current becomes previous for next reset
			previousFont = currentUIFont;
			
			_DBG(String("Font restored. New previous font: ") + previousFont.getTypefaceName());
			
			changeListenerCallback(nullptr);
		}
	}
	else if (buttonThatWasClicked == applyButton)
	{
		applySettings(); // Updated v8.0.100 Apply keeps the window open, OK closes it
	}
	else if (buttonThatWasClicked == okButton)
	{
		applySettings();
		closeWindow(); // Added to apply and close settings window
	}
	else if (buttonThatWasClicked == resetButton)
	{
		// Updated v8.0.100 Defaults resets and applies, and keeps the window open. While its
		// question is open the button is off, so a second click can't ask again (John Goodland).
		// The question waits for the double-click time: the second click of a double-click
		// would raise this window over a question that is already shown.
		if (resetDialogOpen)
			return;
		resetDialogOpen = true;
		resetButton->setEnabled(false);

		Component::SafePointer<CtrlrLuaMethodCodeEditorSettings> safeThis (this);
		Timer::callAfterDelay (MouseEvent::getDoubleClickTimeout(), [safeThis]
		{
			if (safeThis == nullptr)
				return;

			AW::showOkCancelBox(AlertWindow::QuestionIcon,
								"Reset Editor",
								"Reset Editor to default?",
								String(), String(), nullptr,
								[safeThis] (bool ok)
			{
				if (safeThis == nullptr)
					return;

				safeThis->resetDialogOpen = false;
				safeThis->resetButton->setEnabled(true);

				if (ok)
					safeThis->resetEditorSettingsToDefaults();
			});
		});
		return;
	}
	
	changeListenerCallback(nullptr);
}

void CtrlrLuaMethodCodeEditorSettings::sliderValueChanged (Slider* sliderThatWasMoved)
{
    if (sliderThatWasMoved == fontSize)
    {
    }
    changeListenerCallback(nullptr);
}

void CtrlrLuaMethodCodeEditorSettings::changeListenerCallback (ChangeBroadcaster* source)
{
	if (fontTest)
    {
        // Only update the preview - don't save anything
        fontTest->setColour(CodeEditorComponent::backgroundColourId, getColourFromCombo(bgColour));
        fontTest->setColour(CodeEditorComponent::lineNumberBackgroundId, getColourFromCombo(lineNumbersBgColour));
        fontTest->setColour(CodeEditorComponent::lineNumberTextId, getColourFromCombo(lineNumbersColour));
        fontTest->setFont(getFont());
    }
    repaint();
}

const Font CtrlrLuaMethodCodeEditorSettings::getFont()
{
    Font font = owner.getOwner().getCtrlrManagerOwner().getFontManager().getFont (fontTypeface->getSelectedItemIndex());

    if (fontTypeface)
        font.setTypefaceName (fontTypeface->getText());
    else
        return (font);

    font.setHeight (fontSize->getValue());
    font.setBold (fontBold->getToggleState());
    font.setItalic (fontItalic->getToggleState());
    return (font);
}

const Colour CtrlrLuaMethodCodeEditorSettings::getBgColour()
{
    return getColourFromCombo(bgColour);
}

const Colour CtrlrLuaMethodCodeEditorSettings::getLineNumbersBgColour()
{
    return getColourFromCombo(lineNumbersBgColour);
}

const Colour CtrlrLuaMethodCodeEditorSettings::getLineNumbersColour()
{
    return getColourFromCombo(lineNumbersColour);
}

void CtrlrLuaMethodCodeEditorSettings::populateColourCombo(ColourComboBox* combo) {
    combo->clear();
    for (int i = 0; i < sizeof(availableColours) / sizeof(availableColours[0]); ++i) {
        combo->addColourItem(availableColours[i].name, availableColours[i].colour, i + 1);
    }
}

int CtrlrLuaMethodCodeEditorSettings::findColourIndex(const Colour& colour) {
    for (int i = 0; i < sizeof(availableColours) / sizeof(availableColours[0]); ++i) {
        if (availableColours[i].colour == colour) {
            return i + 1; // ComboBox IDs start from 1
        }
    }
    return -1; // Return an invalid index if not found
}

Colour CtrlrLuaMethodCodeEditorSettings::getColourFromCombo(ComboBox* combo) {
    int selectedId = combo->getSelectedId();
    if (selectedId > 0 && selectedId <= sizeof(availableColours) / sizeof(availableColours[0])) {
        return availableColours[selectedId - 1].colour;
    }
    return Colours::white; // Default fallback
}
void CtrlrLuaMethodCodeEditorSettings::populateSyntaxTokenCombo()
{
    syntaxTokenType->clear();
    StringArray tokenTypes = CtrlrLuaCodeTokeniser::getTokenTypeNames();

    for (int i = 0; i < tokenTypes.size(); ++i)
    {
        syntaxTokenType->addItem(tokenTypes[i], i + 1);
    }
    // Select first item by default
    syntaxTokenType->setSelectedId(1, dontSendNotification);
}

void CtrlrLuaMethodCodeEditorSettings::updateSyntaxColors()
{
    // Create the custom scheme by getting the default
    CodeEditorComponent::ColourScheme scheme = luaTokeniser.getDefaultColourScheme();

    // Iterate through your custom saved colors and override the defaults.
    // Use the `set()` method on the scheme to do this.
    HashMap<String, Colour>::Iterator it(customSyntaxColors);
    while (it.next())
    {
        scheme.set(it.getKey(), it.getValue());
    }

    // Now, apply the fully updated scheme to your editors.

    // Update the static shared scheme so new editors use it
    getSharedScheme() = scheme;

    // Update the preview editor
    if (fontTest)
    {
        fontTest->setColourScheme(scheme);
        fontTest->repaint(); // Ensure the preview updates
    }

    // Update the main editor if it exists
    CtrlrLuaMethodCodeEditor* currentEditor = owner.getCurrentEditor();
    if (currentEditor && currentEditor->getCodeComponent())
    {
        currentEditor->getCodeComponent()->setColourScheme(scheme);
        currentEditor->getCodeComponent()->repaint();
        _DBG("Updated current editor with new scheme.");
    }
}

CodeEditorComponent::ColourScheme& CtrlrLuaMethodCodeEditorSettings::getSharedScheme()
{
    static CodeEditorComponent::ColourScheme sharedScheme = CtrlrLuaCodeTokeniser().getDefaultColourScheme(); // FIXED
    return sharedScheme;
}

String CtrlrLuaMethodCodeEditorSettings::getCurrentSelectedTokenType()
{
    if (syntaxTokenType->getSelectedId() > 0)
    {
        return syntaxTokenType->getText();
    }
    return "Error"; // Default fallback
}

void CtrlrLuaMethodCodeEditorSettings::loadSyntaxColorsFromSettings()
{
    StringArray tokenTypes = CtrlrLuaCodeTokeniser::getTokenTypeNames();

    for (int i = 0; i < tokenTypes.size(); ++i)
    {
        const String& tokenType = tokenTypes[i];
        String settingKey = "syntaxColor_" + tokenType;
        var colorVar = owner.getComponentTree().getProperty(settingKey);
        DBG("Loading: " + settingKey + " = " + colorVar.toString());

        if (!colorVar.isVoid() && colorVar.toString().isNotEmpty())
        {
            Colour savedColor = VAR2COLOUR(colorVar);
            customSyntaxColors.set(tokenType, savedColor);
        }
    }
}

void CtrlrLuaMethodCodeEditorSettings::saveSyntaxColorsToSettings()
{
    HashMap<String, Colour>::Iterator it(customSyntaxColors);
    while (it.next())
    {
        String settingKey = "syntaxColor_" + it.getKey();
        String colorValue = it.getValue().toString();
        DBG("Saving: " + settingKey + " = " + colorValue);
        owner.getComponentTree().setProperty(settingKey, colorValue, nullptr);
    }
}
void CtrlrLuaMethodCodeEditorSettings::clearSyntaxColorSettings()
{
    // Remove all saved syntax color settings
    StringArray tokenTypes = CtrlrLuaCodeTokeniser::getTokenTypeNames();
	
    for (int i = 0; i < tokenTypes.size(); ++i)
    {
        const String& tokenType = tokenTypes[i];
        String settingKey = "syntaxColor_" + tokenType;
        owner.getComponentTree().removeProperty(settingKey, nullptr);
        DBG("Cleared setting: " + settingKey);
    }
}

// This function will now be more robust and will always set the
// color combo box to the correct color, whether it's a custom one or the default.
void CtrlrLuaMethodCodeEditorSettings::updateTokenColorDisplay(const String& tokenType)
{
    Colour colorToDisplay;
    bool foundDefaultColor = false;

    // First, check for a custom color in our saved settings.
    if (customSyntaxColors.contains(tokenType))
    {
        colorToDisplay = customSyntaxColors[tokenType];
    }
    else
    {
        // If no custom color is found, try to get the default color.
        // The safest way is to use a hardcoded list to avoid compiler errors.
        struct DefaultType { const char* name; uint32 colour; };
        const DefaultType defaultTypes[] = {
            { "Error",      0xffcc0000 },
            { "Comment",    0xff008000 },
            { "Keyword",    0xff0000cc },
            { "Operator",   0xff225500 },
            { "Identifier", 0xff000000 },
            { "Integer",    0xff880000 },
            { "Float",      0xff885500 },
            { "String",     0xff990099 },
            { "Bracket",    0xff000055 },
            { "Punctuation", 0xff004400 }
        };
        
        for (int i = 0; i < 10; ++i)
        {
            if (tokenType == defaultTypes[i].name)
            {
                colorToDisplay = Colour(defaultTypes[i].colour);
                foundDefaultColor = true;
                break;
            }
        }
        
        // As a last resort, if the token type is not in our default list,
        // use a fallback color.
        if (!foundDefaultColor)
        {
            colorToDisplay = Colours::black;
        }
    }

    // Find the ID of the color to display from our 'availableColours' array.
    int colorId = findColourIndex(colorToDisplay);
    
    // Set the combo box to the found color ID.
    // If the color isn't in our list (e.g., if you added a custom hex color),
    // it will default to the first item (ID 1).
    if (colorId > 0)
    {
        syntaxTokenColor->setSelectedId(colorId, dontSendNotification);
    }
    else
    {
        // Fallback to a default color if findColourIndex fails
        syntaxTokenColor->setSelectedId(findColourIndex(Colours::black), dontSendNotification);
    }
}

void CtrlrLuaMethodCodeEditorSettings::populateColourComboWithThumbnails(ColourComboBox* combo)
{
    combo->clear();
    for (int i = 0; i < sizeof(availableColours) / sizeof(availableColours[0]); ++i)
    {
        combo->addColourItem(availableColours[i].name, availableColours[i].colour, i + 1);
    }
}
bool CtrlrLuaMethodCodeEditorSettings::hasUnsavedChanges() const
{
    // Font comparison
    Font currentFont = const_cast<CtrlrLuaMethodCodeEditorSettings*>(this)->getFont();
    if (currentFont.getTypefaceName() != originalFont.getTypefaceName()) return true;
    if (currentFont.getHeight() != originalFont.getHeight()) return true;
    if (currentFont.isBold() != originalFont.isBold()) return true;
    if (currentFont.isItalic() != originalFont.isItalic()) return true;

    // Color comparisons
    Colour currentBg = const_cast<CtrlrLuaMethodCodeEditorSettings*>(this)->getBgColour();
    if (currentBg != originalBgColour) return true;

    Colour currentLineNumBg = const_cast<CtrlrLuaMethodCodeEditorSettings*>(this)->getLineNumbersBgColour();
    if (currentLineNumBg != originalLineNumbersBgColour) return true;

    Colour currentLineNum = const_cast<CtrlrLuaMethodCodeEditorSettings*>(this)->getLineNumbersColour();
    if (currentLineNum != originalLineNumbersColour) return true;

    // Toggle comparison
    if (openSearchTabs->getToggleState() != originalOpenSearchTabs) return true;
    if (autoCompleteButton->getToggleState() != originalAutoComplete) return true;

    return false;
}

void CtrlrLuaMethodCodeEditorSettings::markAsChanged()
{
    hasChanges = true;
}


void CtrlrLuaMethodCodeEditorSettings::markAsSaved()
{
    hasChanges = false;
    // Update original values
    originalFont = getFont();
    originalBgColour = getBgColour();
    originalLineNumbersBgColour = getLineNumbersBgColour();
    originalLineNumbersColour = getLineNumbersColour();
    originalOpenSearchTabs = openSearchTabs->getToggleState();
    originalAutoComplete = autoCompleteButton->getToggleState();
}

// Not called anywhere, so it keeps its blocking question; AW::showYesNoCancelBox() is the
// asynchronous form.
bool CtrlrLuaMethodCodeEditorSettings::promptToSaveChanges()
{
    if (!hasUnsavedChanges())
        return true; // No changes, safe to close

    int result = AlertWindow::showYesNoCancelBox(
        AlertWindow::QuestionIcon,
        "Unsaved Changes",
        "You have unsaved changes. Do you want to apply them before closing?",
        "Apply & Close",
        "Close Without Saving",
        "Cancel"
    );

    switch (result)
    {
    case 1: // Apply & Close
        applySettings();
        return true;
    case 2: // Close Without Saving
        return true;
    case 0: // Cancel
    default:
        return false;
    }
}

void CtrlrLuaMethodCodeEditorSettings::applySettings()
{
    // Save all settings (existing save logic from the close callback)
    owner.getComponentTree().setProperty(Ids::luaMethodEditorFont,
        owner.getOwner().getCtrlrManagerOwner().getFontManager().getStringFromFont(getFont()), nullptr);

    owner.getComponentTree().setProperty(Ids::luaMethodEditorBgColour,
        getBgColour().toString(), nullptr);

    owner.getComponentTree().setProperty(Ids::luaMethodEditorLineNumbersBgColour,
        getLineNumbersBgColour().toString(), nullptr);

    owner.getComponentTree().setProperty(Ids::luaMethodEditorLineNumbersColour,
        getLineNumbersColour().toString(), nullptr);

    owner.getComponentTree().setProperty(Ids::openSearchTabsState,
        openSearchTabs->getToggleState(), nullptr);

    owner.getComponentTree().setProperty(Ids::luaMethodEditorAutoComplete,
        autoCompleteButton->getToggleState(), nullptr);

    owner.getComponentTree().setProperty(Ids::luaMethodEditorAutoCompleteOpt,
        autoCompleteOptionsButton->getToggleState(), nullptr);

    // Save syntax colors
    saveSyntaxColorsToSettings();

    // Apply to current editor
    updateSyntaxColors();

    // Mark as saved
    markAsSaved();

    // Trigger a repaint/refresh of the editor
    if (CtrlrLuaMethodCodeEditor* currentEditor = owner.getCurrentEditor())
    {
        if (currentEditor->getCodeComponent())
        {
            currentEditor->getCodeComponent()->repaint();
        }
    }
}
void CtrlrLuaMethodCodeEditorSettings::closeWindow()
{
    // Find the parent window and close it
    if (DialogWindow* parentWindow = findParentComponentOfClass<DialogWindow>())
    {
        parentWindow->closeButtonPressed();
    }
    else if (DocumentWindow* parentWindow = findParentComponentOfClass<DocumentWindow>())
    {
        parentWindow->closeButtonPressed();
    }
}

// The reset of the Defaults button (it was in buttonClicked), then Apply. The autocomplete boxes
// get their first-start values: on, Light.
void CtrlrLuaMethodCodeEditorSettings::resetEditorSettingsToDefaults()
{
    fontTypeface->setText("<Monospaced>", dontSendNotification); // "Courrier New" ???
    fontBold->setToggleState(false, dontSendNotification);
    fontItalic->setToggleState(false, dontSendNotification);
    openSearchTabs->setToggleState(false, dontSendNotification);
    autoCompleteButton->setToggleState(true, dontSendNotification);
    autoCompleteOptionsButton->setToggleState(false, dontSendNotification);
    fontSize->setValue(14.0f, dontSendNotification);
    bgColour->setSelectedId(findColourIndex(Colours::white), dontSendNotification);
    lineNumbersBgColour->setSelectedId(findColourIndex(Colours::cornflowerblue), dontSendNotification);
    lineNumbersColour->setSelectedId(findColourIndex(Colours::black), dontSendNotification);

    customSyntaxColors.clear();
    clearSyntaxColorSettings();
    updateTokenColorDisplay(getCurrentSelectedTokenType());
    updateSyntaxColors();

    previousFont = getFont();
    resetToPreviousButton->setEnabled(true);
    changeListenerCallback(nullptr);
    applySettings();
}

