#include "test_ProcessorLuaFixture.h"

#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPropertyEditors/CtrlrPropertyComponent.h"

/**
 * The Lua editor and the property editor's method combo.
 *
 * fixture_lua_editor.panel has one method of each kind the combo tags, a table, two methods whose
 * comments and names hold the words a substring match would take ("source", "event", "function"),
 * and a method in the group COMPONENT/TVF. Its modulator "cutoff" calls onCutoff on a value change,
 * "orphan" names a method the panel does not have.
 */

// ----------------------------------------------------------------------------------------------
// The method combo in the property editor
// ----------------------------------------------------------------------------------------------

class LuaMethodCombo : public LuaPanel
{
protected:
    juce::Value callbackOf (const juce::String& modulatorName)
    {
        CtrlrModulator* m = panel->getModulator (modulatorName);
        EXPECT_NE (m, nullptr) << modulatorName;
        return m != nullptr ? m->getModulatorTree().getPropertyAsValue (Ids::luaModulatorValueChange, nullptr)
                            : juce::Value();
    }

    static juce::ComboBox* comboOf (CtrlrLuaMethodProperty& property)
    {
        for (auto* child : property.getChildren())
            if (auto* combo = dynamic_cast<juce::ComboBox*> (child))
                return combo;
        return nullptr;
    }
};

/**
 * The list is sorted by kind, then by name: [C] callback of a modulator, [E] mouse event,
 * [S] system (the built-in utilities every panel gets), [U] user. The kind comes from the
 * parameter list of the method's first function, as whole words; a method without a function
 * (a table) is not listed.
 */
TEST_F (LuaMethodCombo, lists_methods_by_kind_without_tables)
{
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);

    const juce::StringArray list = panel->getCtrlrLuaManager().getMethodManager().getMethodList();

    EXPECT_EQ (list.joinIntoString (" | "),
               "[C] onCutoff | [C] onTabChanged | [E] onDrag | [E] onMouseDown"
               " | [S] debugger.lua | [S] how | [S] inspect | [S] json4lua | [S] table_dump | [S] what"
               " | [U] add | [U] loadResources");
}

/** The combo shows the tag, the panel file keeps the plain method name. */
TEST_F (LuaMethodCombo, a_tagged_entry_stores_the_plain_name)
{
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
    juce::Value callback = callbackOf ("cutoff");
    CtrlrLuaMethodProperty property (callback, Ids::luaModulatorValueChange, panel);
    property.refresh();
    juce::ComboBox* combo = comboOf (property);
    ASSERT_NE (combo, nullptr);

    int index = -1;
    for (int i = 0; i < combo->getNumItems(); ++i)
        if (combo->getItemText (i) == "[C] onTabChanged")
            index = i;
    ASSERT_GE (index, 0) << "no [C] onTabChanged in the combo";

    combo->setSelectedItemIndex (index, juce::sendNotificationSync);
    pumpInputThreads (100);

    EXPECT_EQ (callback.toString(), "onTabChanged");
    EXPECT_EQ (combo->getText(), "onTabChanged");
}

/** A saved method shows by its name, and loading the property does not change what is saved. */
TEST_F (LuaMethodCombo, the_saved_method_shows_by_its_name)
{
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
    juce::Value callback = callbackOf ("cutoff");
    CtrlrLuaMethodProperty property (callback, Ids::luaModulatorValueChange, panel);
    property.refresh();
    pumpInputThreads (100);

    ASSERT_NE (comboOf (property), nullptr);
    EXPECT_EQ (comboOf (property)->getText(), "onCutoff");
    EXPECT_EQ (callback.toString(), "onCutoff");
}

/** A property that names a method the panel does not have still shows and keeps that name. */
TEST_F (LuaMethodCombo, a_missing_method_still_shows_its_name)
{
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
    juce::Value callback = callbackOf ("orphan");
    CtrlrLuaMethodProperty property (callback, Ids::luaModulatorValueChange, panel);
    property.refresh();
    pumpInputThreads (100);

    ASSERT_NE (comboOf (property), nullptr);
    EXPECT_EQ (comboOf (property)->getText(), "missingMethod");
    EXPECT_EQ (callback.toString(), "missingMethod");
}

// ----------------------------------------------------------------------------------------------
// Code editor preferences: Defaults, OK, Apply; the window's X is Cancel
// ----------------------------------------------------------------------------------------------

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodCodeEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodCodeEditorSettings.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditorCommandIDs.h"

class LuaEditorPreferences : public LuaPanel
{
protected:
    std::unique_ptr<CtrlrEditor> appEditor;
    juce::Value searchTabs;

    // The settings in a window, as CtrlrDialogWindow shows them: X hides the window.
    struct PreferencesWindow : public juce::DialogWindow
    {
        PreferencesWindow() : juce::DialogWindow ("Code editor preferences", juce::Colours::lightgrey, true, false) {}
        void closeButtonPressed() override { setVisible (false); }
    };

    void TearDown() override
    {
        AW::testAnswer() = nullptr;
        appEditor.reset();
        LuaPanel::TearDown();
    }

    static juce::Button* buttonIn (juce::Component& settings, const juce::String& text)
    {
        for (auto* child : settings.getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (child))
                if (b->getButtonText() == text)
                    return b;
        return nullptr;
    }

    static juce::Slider* fontSizeIn (juce::Component& settings)
    {
        for (auto* child : settings.getChildren())
            if (auto* s = dynamic_cast<juce::Slider*> (child))
                return s;
        return nullptr;
    }

    float storedFontHeight (CtrlrLuaMethodEditor& editor)
    {
        const juce::var font = editor.getComponentTree().getProperty (Ids::luaMethodEditorFont);
        return font.isVoid() ? 0.0f
                             : panel->getCtrlrManagerOwner().getFontManager().getFontFromString (font.toString()).getHeight();
    }
};

/** Apply stores the settings and keeps the window open; OK stores them and closes it. */
TEST_F (LuaEditorPreferences, apply_keeps_the_window_open_ok_closes_it)
{
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
    CtrlrLuaMethodEditor editor (*panel);
    PreferencesWindow window;
    auto* settings = new CtrlrLuaMethodCodeEditorSettings (editor, searchTabs);
    window.setContentOwned (settings, true);
    window.setVisible (true);
    ASSERT_NE (fontSizeIn (*settings), nullptr);

    fontSizeIn (*settings)->setValue (20.0, juce::sendNotificationSync);
    settings->buttonClicked (buttonIn (*settings, "Apply"));
    EXPECT_TRUE (window.isVisible()) << "Apply keeps the window open";
    EXPECT_EQ (storedFontHeight (editor), 20.0f);

    juce::Button* ok = buttonIn (*settings, "OK");
    ASSERT_NE (ok, nullptr);
    fontSizeIn (*settings)->setValue (22.0, juce::sendNotificationSync);
    settings->buttonClicked (ok);
    EXPECT_FALSE (window.isVisible()) << "OK closes the window";
    EXPECT_EQ (storedFontHeight (editor), 22.0f);
}

/**
 * Defaults asks first. A second click while the question is open asks nothing (on X11 the
 * question looped). Cancel changes nothing; OK resets, stores the reset and keeps the window open.
 */
TEST_F (LuaEditorPreferences, defaults_asks_once_then_resets_and_stays_open)
{
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
    CtrlrLuaMethodEditor editor (*panel);
    PreferencesWindow window;
    auto* settings = new CtrlrLuaMethodCodeEditorSettings (editor, searchTabs);
    window.setContentOwned (settings, true);
    window.setVisible (true);
    juce::Button* defaults = buttonIn (*settings, "Defaults");
    ASSERT_NE (defaults, nullptr);
    fontSizeIn (*settings)->setValue (20.0, juce::sendNotificationSync);
    settings->buttonClicked (buttonIn (*settings, "Apply"));

    int questions = 0;
    int answer = 0; // Cancel
    AW::testAnswer() = [&] (const AW::Request& request) {
        if (request.title == "Reset Editor")
            ++questions;
        return answer;
    };

    settings->buttonClicked (defaults);
    settings->buttonClicked (defaults);
    EXPECT_EQ (questions, 1) << "no second question while the first is open";
    pumpInputThreads (100);
    EXPECT_EQ (storedFontHeight (editor), 20.0f) << "Cancel resets nothing";

    answer = 1; // OK
    settings->buttonClicked (defaults);
    EXPECT_EQ (questions, 2) << "asks again once the first question is answered";
    pumpInputThreads (100);
    EXPECT_EQ (storedFontHeight (editor), 14.0f) << "the reset is stored";
    EXPECT_TRUE (window.isVisible()) << "Defaults keeps the window open";
    EXPECT_TRUE (defaults->isEnabled());
}

/** Closing the window with X (or Escape) is Cancel: what was not applied is not stored. */
TEST_F (LuaEditorPreferences, closing_the_window_drops_what_was_not_applied)
{
    appEditor.reset (dynamic_cast<CtrlrEditor*> (processor->createEditor()));
    ASSERT_NE (appEditor, nullptr);
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
    auto* lua = dynamic_cast<CtrlrLuaMethodEditor*> (panel->getWindowManager().getContent (CtrlrPanelWindowManager::LuaMethodEditor));
    ASSERT_NE (lua, nullptr);
    const juce::var fontBefore = lua->getComponentTree().getProperty (Ids::luaMethodEditorFont);

    int windows = 0;
    juce::StringArray asked;
    AW::testAnswer() = [&] (const AW::Request& request) {
        asked.add (request.title + (request.window != nullptr ? " [" + request.window->getName() + "]" : juce::String()));
        if (auto* w = dynamic_cast<juce::DialogWindow*> (request.window))
            if (auto* s = dynamic_cast<CtrlrLuaMethodCodeEditorSettings*> (w->getContentComponent()))
            {
                ++windows;
                fontSizeIn (*s)->setValue (20.0, juce::sendNotificationSync);
            }
        return 0; // the window's X
    };
    appEditor->performLuaEditorCommand (LuaMethodEditorCommandIDs::editPreferences);
    pumpInputThreads (100);

    EXPECT_EQ (windows, 1) << asked.joinIntoString (", ");
    EXPECT_EQ (lua->getComponentTree().getProperty (Ids::luaMethodEditorFont), fontBefore);
}

/** Apply with only the line numbers' background changed updates the open code editors. */
TEST_F (LuaEditorPreferences, apply_updates_the_line_numbers_background_of_open_tabs)
{
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
    CtrlrLuaMethodEditor editor (*panel);
    editor.createNewTab (panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("add"));
    CtrlrLuaMethodCodeEditor* code = editor.getCurrentEditor();
    ASSERT_NE (code, nullptr);

    CtrlrLuaMethodCodeEditorSettings settings (editor, searchTabs);
    settings.buttonClicked (buttonIn (settings, "Apply")); // stores font and colours: only the change below is new
    juce::ComboBox* lineNumbersBg = nullptr;
    for (auto* child : settings.getChildren())
        if (child->getName() == "lineNumbersBgColour")
            lineNumbersBg = dynamic_cast<juce::ComboBox*> (child);
    ASSERT_NE (lineNumbersBg, nullptr);
    const juce::Colour before = settings.getLineNumbersBgColour();
    for (int i = 0; i < lineNumbersBg->getNumItems() && settings.getLineNumbersBgColour() == before; ++i)
        lineNumbersBg->setSelectedItemIndex (i, juce::sendNotificationSync);
    const juce::Colour picked = settings.getLineNumbersBgColour();
    ASSERT_NE (picked, before);

    settings.buttonClicked (buttonIn (settings, "Apply"));

    EXPECT_EQ (code->getCodeComponent()->findColour (juce::CodeEditorComponent::lineNumberBackgroundId), picked);
}
