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
 * Defaults asks first, after the double-click time: the second click of a double-click raised the
 * preferences window over a question that was already shown. A second click while the question
 * is coming or open asks nothing (on X11 the question looped). Cancel changes nothing; OK resets,
 * stores the reset and keeps the window open.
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

    // Until the question count is reached, then a little longer for the answer's callback
    const auto waitForQuestion = [&] (int count) {
        for (int i = 0; i < 200 && questions < count; ++i)
            pumpInputThreads (25);
        pumpInputThreads (100);
    };

    settings->buttonClicked (defaults);
    settings->buttonClicked (defaults);
    EXPECT_EQ (questions, 0) << "the question waits for the double-click time";
    EXPECT_FALSE (defaults->isEnabled());
    waitForQuestion (1);
    EXPECT_EQ (questions, 1) << "no second question for the second click";
    EXPECT_EQ (storedFontHeight (editor), 20.0f) << "Cancel resets nothing";
    EXPECT_TRUE (defaults->isEnabled());

    answer = 1; // OK
    settings->buttonClicked (defaults);
    waitForQuestion (2);
    EXPECT_EQ (questions, 2) << "asks again once the first question is answered";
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

// ----------------------------------------------------------------------------------------------
// Lua editor tabs: folder tooltip, drag to move, "Reveal in Method Tree"
// ----------------------------------------------------------------------------------------------

#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditorTabs.h"
#include "CtrlrValueTreeEditor.h"

class LuaEditorTabs : public LuaPanel
{
protected:
    std::unique_ptr<CtrlrLuaMethodEditor> editor;
    CtrlrLuaMethodEditorTabs* tabs = nullptr;

    void TearDown() override
    {
        editor.reset();
        LuaPanel::TearDown();
    }

    // The Lua editor, laid out, with a tab for each method in `names`, in that order.
    void openTabs (const juce::StringArray& names)
    {
        ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
        editor = std::make_unique<CtrlrLuaMethodEditor> (*panel);
        editor->setSize (1200, 700);
        for (const auto& name : names)
        {
            CtrlrLuaMethod* m = panel->getCtrlrLuaManager().getMethodManager().getMethodByName (name);
            ASSERT_NE (m, nullptr) << name;
            editor->createNewTab (m);
        }
        tabs = dynamic_cast<CtrlrLuaMethodEditorTabs*> (editor->getTabs());
        ASSERT_NE (tabs, nullptr);
        ASSERT_EQ (tabs->getNumTabs(), names.size());
    }

    juce::StringArray tabMethods() const
    {
        juce::StringArray names;
        for (int i = 0; i < tabs->getNumTabs(); ++i)
            names.add (tabs->getMethodForTab (i) != nullptr ? tabs->getMethodForTab (i)->getName() : juce::String ("?"));
        return names;
    }

    // The open methods as the editor saved them, by name, in order.
    juce::StringArray savedOpenMethods()
    {
        juce::StringArray uuids;
        uuids.addTokens (editor->getComponentTree().getProperty (Ids::luaMethodEditor).toString().fromLastOccurrenceOf (";", false, false), ":", "");
        juce::StringArray names;
        for (const auto& uuid : uuids)
            if (auto* m = panel->getCtrlrLuaManager().getMethodManager().getMethodByUuid (juce::Uuid (uuid)))
                names.add (m->getName());
        return names;
    }

    static juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> pos, juce::Point<float> downPos, juce::ModifierKeys mods)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pos, mods,
                                 juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                 juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                                 juce::MouseInputSource::defaultTiltY, &c, &c, now, downPos, now, 1, pos != downPos);
    }
};

/** A tab's tooltip is the method's folder in the method tree; empty at the top level. */
TEST_F (LuaEditorTabs, tooltip_is_the_folder_of_the_method)
{
    openTabs ({ "onCutoff", "add" });

    EXPECT_EQ (tabs->getTabbedButtonBar().getTabButton (0)->getTooltip(), "COMPONENT/TVF");
    EXPECT_EQ (tabs->getTabbedButtonBar().getTabButton (1)->getTooltip(), "");
}

/**
 * Dragging a tab past a quarter of the next one moves it there. The saved list of open methods
 * follows, and the moved tab's close button closes that tab's method.
 */
TEST_F (LuaEditorTabs, drag_moves_the_tab_and_its_close_button_follows)
{
    openTabs ({ "add", "loadResources", "onDrag" });
    auto& bar = tabs->getTabbedButtonBar();
    juce::TabBarButton* dragged = bar.getTabButton (0);
    ASSERT_GT (bar.getTabButton (1)->getWidth(), 0) << "the tab bar is laid out";

    // Down in the middle of the first tab, then to the middle of the second one
    const juce::Point<float> down = dragged->getLocalBounds().getCentre().toFloat();
    const juce::Point<float> target = dragged->getLocalPoint (bar.getTabButton (1), bar.getTabButton (1)->getLocalBounds().getCentre()).toFloat();
    const auto left = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    juce::MouseListener& mouse = *dragged; // Button's handlers are protected, MouseListener's public
    mouse.mouseDown (mouseAt (*dragged, down, down, left));
    mouse.mouseDrag (mouseAt (*dragged, target, down, left));
    mouse.mouseUp (mouseAt (*dragged, target, down, juce::ModifierKeys()));

    EXPECT_EQ (tabMethods().joinIntoString (","), "loadResources,add,onDrag");
    EXPECT_EQ (savedOpenMethods().joinIntoString (","), "loadResources,add,onDrag") << "saved in tab order";

    // The close button of the moved tab ("add", now the second) closes "add"
    juce::Component* close = bar.getTabButton (1)->getExtraComponent();
    ASSERT_NE (close, nullptr);
    static_cast<juce::MouseListener*> (close)->mouseDown (mouseAt (*close, {}, {}, left));
    pumpInputThreads (100);
    EXPECT_EQ (tabMethods().joinIntoString (","), "loadResources,onDrag");
}

/** "Reveal in Method Tree" opens the groups above the method and selects it. */
TEST_F (LuaEditorTabs, reveal_opens_the_groups_and_selects_the_method)
{
    openTabs ({ "onCutoff" });
    CtrlrLuaMethod* method = tabs->getMethodForTab (0);
    ASSERT_NE (method, nullptr);

    editor->revealMethodInTree (method);

    juce::TreeView* tree = nullptr;
    std::function<void (juce::Component&)> find = [&] (juce::Component& c) {
        for (auto* child : c.getChildren())
        {
            if (auto* t = dynamic_cast<juce::TreeView*> (child))
                tree = t;
            else
                find (*child);
        }
    };
    find (*editor);
    ASSERT_NE (tree, nullptr);
    ASSERT_EQ (tree->getNumSelectedItems(), 1);
    auto* selected = dynamic_cast<CtrlrValueTreeEditorItem*> (tree->getSelectedItem (0));
    ASSERT_NE (selected, nullptr);
    EXPECT_EQ (selected->getTree(), method->getMethodTree());
    for (auto* item = selected->getParentItem(); item != nullptr; item = item->getParentItem())
        EXPECT_TRUE (item->isOpen());
}

// ----------------------------------------------------------------------------------------------
// Lua console: Enter runs, Shift+Enter and Ctrl+Enter insert a new line
// ----------------------------------------------------------------------------------------------

#include "CtrlrLua/CtrlrLuaConsole.h"

class LuaConsoleKeys : public LuaPanel
{
protected:
    std::unique_ptr<CtrlrLuaConsole> console;
    juce::CodeEditorComponent* input = nullptr;

    void TearDown() override
    {
        console.reset();
        LuaPanel::TearDown();
    }

    void openConsole()
    {
        ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
        console = std::make_unique<CtrlrLuaConsole> (*panel);
        for (auto* child : console->getChildren())
            if (child->getName() == "luaConsoleInput")
                input = dynamic_cast<juce::CodeEditorComponent*> (child);
        ASSERT_NE (input, nullptr);
    }

    void type (const juce::String& text)
    {
        input->getDocument().replaceAllContent (text);
        input->moveCaretToEnd (false);
    }

    bool press (int key, juce::ModifierKeys mods = {})
    {
        return console->keyPressed (juce::KeyPress (key, mods, 0), input);
    }
};

TEST_F (LuaConsoleKeys, shift_or_ctrl_enter_inserts_a_new_line_and_runs_nothing)
{
    openConsole();

    for (const auto mods : { juce::ModifierKeys::shiftModifier, juce::ModifierKeys::ctrlModifier })
    {
        type ("_ran = 1");
        EXPECT_TRUE (press (juce::KeyPress::returnKey, mods));
        EXPECT_EQ (input->getDocument().getAllContent(), "_ran = 1\n") << "modifier " << mods;
    }
    EXPECT_TRUE (luaIsNil ("_ran")) << "nothing ran";
}

TEST_F (LuaConsoleKeys, enter_runs_the_input)
{
    openConsole();

    type ("_ran = 1\n_ran = _ran + 1");
    EXPECT_TRUE (press (juce::KeyPress::returnKey));
    EXPECT_EQ (luaNumber ("_ran"), 2.0);
}

/** Ctrl+Up and Ctrl+Down walk the commands that ran, as before. */
TEST_F (LuaConsoleKeys, ctrl_up_and_down_walk_the_history)
{
    openConsole();
    for (const juce::String code : { "_a = 1", "_b = 2" })
    {
        type (code);
        press (juce::KeyPress::returnKey);
    }

    type ("typing");
    EXPECT_TRUE (press (juce::KeyPress::upKey, juce::ModifierKeys::ctrlModifier));
    EXPECT_EQ (input->getDocument().getAllContent(), "_b = 2");
    EXPECT_TRUE (press (juce::KeyPress::upKey, juce::ModifierKeys::ctrlModifier));
    EXPECT_EQ (input->getDocument().getAllContent(), "_a = 1");
    EXPECT_TRUE (press (juce::KeyPress::downKey, juce::ModifierKeys::ctrlModifier));
    EXPECT_EQ (input->getDocument().getAllContent(), "_b = 2");
    EXPECT_TRUE (press (juce::KeyPress::downKey, juce::ModifierKeys::ctrlModifier));
    EXPECT_EQ (input->getDocument().getAllContent(), "typing") << "back to what was typed";
}

// ----------------------------------------------------------------------------------------------
// Ctrl+Shift+/ (multi-line comment) on every platform
// ----------------------------------------------------------------------------------------------

class LuaEditorCommentKeys : public LuaPanel
{
protected:
    std::unique_ptr<CtrlrEditor> appEditor;

    void TearDown() override
    {
        appEditor.reset();
        LuaPanel::TearDown();
    }
};

/**
 * Ctrl+Shift+/ puts the line in --[[ ... --]]. Windows and macOS report the key as '/'; X11 as
 * '?' (the shifted character), with '?' as its text. A key goes to the focused code editor
 * first and, if it doesn't use it, to its parent, where the Lua editor's shortcut handler
 * listens. On Linux the code editor typed the '?', so the handler never saw the key.
 */
TEST_F (LuaEditorCommentKeys, ctrl_shift_slash_comments_the_line_with_either_key_code)
{
    appEditor.reset (dynamic_cast<CtrlrEditor*> (processor->createEditor()));
    ASSERT_NE (appEditor, nullptr);
    ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
    auto* lua = dynamic_cast<CtrlrLuaMethodEditor*> (panel->getWindowManager().getContent (CtrlrPanelWindowManager::LuaMethodEditor));
    ASSERT_NE (lua, nullptr);
    lua->createNewTab (panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("add"));
    CtrlrLuaMethodCodeEditor* code = lua->getCurrentEditor();
    ASSERT_NE (code, nullptr);
    juce::Component& codeComponent = *code->getCodeComponent();
    const juce::String original = code->getCodeDocument().getAllContent();

    const auto ctrlShift = juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier;
    for (const auto& key : { juce::KeyPress ('/', ctrlShift, 0), juce::KeyPress ('?', ctrlShift, '?') })
    {
        const juce::String name = juce::String::charToString ((juce::juce_wchar) key.getKeyCode());
        code->getCodeDocument().replaceAllContent (original);
        code->getCodeComponent()->moveCaretToTop (false);
        juce::Thread::sleep (25); // CtrlrEditor::perform() drops a command within 20 ms of the one before

        EXPECT_FALSE (codeComponent.keyPressed (key)) << "key code '" << name << "': the code editor passes it on";
        EXPECT_EQ (code->getCodeDocument().getAllContent(), original) << "key code '" << name << "': nothing typed";

        EXPECT_TRUE (lua->keyPressed (key, &codeComponent)) << "key code '" << name << "'";
        const juce::String text = code->getCodeDocument().getAllContent();
        EXPECT_TRUE (text.startsWith ("--[[\n")) << "key code '" << name << "': " << text;
        EXPECT_EQ (text.indexOf ("--[["), text.lastIndexOf ("--[[")) << "commented once";
    }
}

/**
 * Ctrl+Shift+/ toggles both ways. On a line it puts "--[[" and "--]]" on lines of their own
 * around it, with the line's indent and line break; again, with the caret still there or on a
 * marker line, it takes them away. The caret stays on its text, and one undo takes the change
 * back. Before, the second press wrapped the line once more, the next line's code ended up
 * behind "--]]", the caret moved one character too far, and one undo took back only half.
 */
class LuaEditorLongComment : public LuaEditorCommentKeys
{
protected:
    CtrlrLuaMethodCodeEditor* code = nullptr;

    void SetUp() override
    {
        LuaEditorCommentKeys::SetUp();
        appEditor.reset (dynamic_cast<CtrlrEditor*> (processor->createEditor()));
        ASSERT_NE (appEditor, nullptr);
        ASSERT_NE (loadLuaPanel ("fixture_lua_editor.panel"), nullptr);
        auto* lua = dynamic_cast<CtrlrLuaMethodEditor*> (panel->getWindowManager().getContent (CtrlrPanelWindowManager::LuaMethodEditor));
        ASSERT_NE (lua, nullptr);
        lua->createNewTab (panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("add"));
        code = lua->getCurrentEditor();
        ASSERT_NE (code, nullptr);
    }

    juce::CodeDocument& document() { return code->getCodeDocument(); }
    juce::CodeEditorComponent& component() { return *code->getCodeComponent(); }

    void setText (const juce::String& text, int line, int index)
    {
        document().replaceAllContent (text);
        component().moveCaretTo (juce::CodeDocument::Position (document(), line, index), false);
    }

    juce::String caret()
    {
        const auto pos = component().getCaretPos();
        return juce::String (pos.getLineNumber()) + ":" + juce::String (pos.getIndexInLine());
    }
};

TEST_F (LuaEditorLongComment, toggles_the_caret_line_on_and_off)
{
    const juce::String original = "a = 1\n  b = 2\nc = 3\n";
    setText (original, 1, 3);

    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), "a = 1\n  --[[\n  b = 2\n  --]]\nc = 3\n");
    EXPECT_EQ (caret(), "2:3") << "the caret stays on its text";

    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), original);
    EXPECT_EQ (caret(), "1:3");
}

TEST_F (LuaEditorLongComment, a_marker_line_takes_the_block_away)
{
    const juce::String commented = "x()\n--[[\ny()\nz()\n--]]\nw()\n";

    setText (commented, 4, 2); // on "--]]"
    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), "x()\ny()\nz()\nw()\n");

    setText (commented, 1, 0); // on "--[["
    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), "x()\ny()\nz()\nw()\n");

    setText (commented, 3, 1); // inside
    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), "x()\ny()\nz()\nw()\n");
}

TEST_F (LuaEditorLongComment, selected_lines_are_wrapped_and_unwrapped)
{
    const juce::String original = "a()\nb()\nc()\n";
    setText (original, 0, 0);
    component().setHighlightedRegion ({ 0, juce::CodeDocument::Position (document(), 2, 0).getPosition() });

    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), "--[[\na()\nb()\n--]]\nc()\n") << "the line the selection ends at the start of is not taken";

    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), original);
}

TEST_F (LuaEditorLongComment, one_line_blocks_and_other_long_brackets)
{
    setText ("--[[ y() --]]\n", 0, 6);
    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), "y()\n");

    // A type comment in the function line above is not a block around the caret
    setText ("function f(--[[ CtrlrModulator --]] mod)\n  x = 1\nend\n", 1, 2);
    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), "function f(--[[ CtrlrModulator --]] mod)\n  --[[\n  x = 1\n  --]]\nend\n");

    // The line's own line break
    setText ("a\r\nb\r\n", 0, 0);
    code->toggleLongLineComment();
    EXPECT_EQ (document().getAllContent(), "--[[\r\na\r\n--]]\r\nb\r\n");
}

TEST_F (LuaEditorLongComment, one_undo_takes_the_change_back)
{
    const juce::String original = "a = 1\nb = 2\n";
    setText (original, 0, 0);

    code->toggleLongLineComment();
    ASSERT_NE (document().getAllContent(), original);
    component().undo();
    EXPECT_EQ (document().getAllContent(), original);

    setText ("--[[\na = 1\n--]]\n", 1, 0);
    code->toggleLongLineComment();
    ASSERT_EQ (document().getAllContent(), "a = 1\n");
    component().undo();
    EXPECT_EQ (document().getAllContent(), "--[[\na = 1\n--]]\n");
}
