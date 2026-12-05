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
