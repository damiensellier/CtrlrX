#include "test_ProcessorLuaFixture.h"

#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "Methods/CtrlrLuaMethod.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodCodeEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaPanelScriptWatcher.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaWorkspaceSync.h"
#include "Methods/CtrlrLuaMethodManager.h"

/**
 * External editing (panel property ctrlrLuaExternalEditorEnabled): the panel's Lua methods are
 * written to <settings folder>/<panelUID>/scripts/<group>/<method>.lua and linked to the files.
 *
 * fixture_lua_external.panel has the (empty) Built-In group that every panel gets the utilities
 * in, a method two groups deep (COMPONENT/TVF/onCutoff), two methods at the top, two names that
 * differ only in case (helper, Helper) and a name that can't be a file name (bad:name).
 * Each test loads it under a panelUID of its own, so parallel tests don't share a folder.
 */
class LuaExternalEditor : public LuaPanel
{
protected:
    juce::String uid;
    std::vector<AW::Request> alerts;

    void SetUp() override
    {
        LuaPanel::SetUp();
        allowAndRecordDeviceSends();
        uid = "test-" + juce::Uuid().toString();
        AW::testAnswer() = [this] (const AW::Request& request) {
            alerts.push_back (request);
            return 0;
        };
    }

    void TearDown() override
    {
        const juce::File folder = processor->getManager().getCtrlrPropertiesDirectory().getChildFile (uid);
        AW::testAnswer() = nullptr;
        LuaPanel::TearDown();
        folder.deleteRecursively();
    }

    juce::ValueTree fixtureTree()
    {
        juce::ValueTree tree = CtrlrPanel::openXmlPanel (
            juce::File::getCurrentWorkingDirectory().getChildFile ("fixtures/fixture_lua_external.panel"));
        EXPECT_TRUE (tree.isValid());
        tree.setProperty (Ids::panelUID, uid, nullptr);
        return tree;
    }

    // Loads the fixture under this test's UID. Each call adds one more panel.
    CtrlrPanel* load (const juce::ValueTree& tree)
    {
        panel = processor->getManager().addPanel (tree, true);
        pumpInputThreads (100);
        return panel;
    }

    CtrlrPanel* load() { return load (fixtureTree()); }

    static void setExternal (CtrlrPanel* p, bool on)
    {
        p->setProperty (Ids::ctrlrLuaExternalEditorEnabled, on, false);
    }

    juce::File workspace() const
    {
        return processor->getManager().getCtrlrPropertiesDirectory().getChildFile (uid).getChildFile ("scripts");
    }

    static juce::ValueTree findMethod (const juce::ValueTree& parent, const juce::String& name)
    {
        for (int i = 0; i < parent.getNumChildren(); ++i)
        {
            const juce::ValueTree child = parent.getChild (i);
            if (child.hasType (Ids::luaMethod) && child.getProperty (Ids::luaMethodName).toString() == name)
                return child;
            const juce::ValueTree found = findMethod (child, name);
            if (found.isValid())
                return found;
        }
        return {};
    }

    static juce::ValueTree method (CtrlrPanel* p, const juce::String& name)
    {
        return findMethod (p->getPanelTree().getChildWithName (Ids::luaManager).getChildWithName (Ids::luaManagerMethods), name);
    }

    juce::ValueTree method (const juce::String& name) { return method (panel, name); }

    static bool inFile (const juce::ValueTree& m)
    {
        return (int) m.getProperty (Ids::luaMethodSource) == (int) CtrlrLuaMethod::codeInFile;
    }

    // The code the fixture holds for `name`.
    juce::String fixtureCode (const juce::String& name)
    {
        return findMethod (fixtureTree().getChildWithName (Ids::luaManager), name).getProperty (Ids::luaMethodCode).toString();
    }

    juce::String alertText() const
    {
        juce::StringArray text;
        for (const auto& a : alerts)
            text.add (a.title + ": " + a.message);
        return text.joinIntoString ("\n");
    }
};

/** Each method goes to the folder of its group, with the panel's code byte for byte (\n kept). */
TEST_F (LuaExternalEditor, writes_each_method_to_the_folder_of_its_group)
{
    ASSERT_NE (load(), nullptr);
    setExternal (panel, true);

    const juce::File cutoff = workspace().getChildFile ("COMPONENT/TVF/onCutoff.lua");
    const juce::File add = workspace().getChildFile ("add.lua");
    ASSERT_TRUE (cutoff.existsAsFile());
    ASSERT_TRUE (add.existsAsFile());
    EXPECT_TRUE (workspace().getChildFile ("onTabChanged.lua").existsAsFile());

    EXPECT_EQ (cutoff.loadFileAsString(), fixtureCode ("onCutoff"));
    EXPECT_EQ (add.loadFileAsString(), fixtureCode ("add"));
    EXPECT_FALSE (add.loadFileAsString().contains ("\r"));

    const juce::ValueTree m = method ("add");
    EXPECT_TRUE (inFile (m));
    EXPECT_FALSE (m.hasProperty (Ids::luaMethodCode));
    EXPECT_EQ (panel->getLuaMethodSourceFile (&m), add);

    // The method keeps working: its code is read from the file, its function is still defined.
    CtrlrLuaMethod* object = panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("add");
    ASSERT_NE (object, nullptr);
    EXPECT_EQ (object->getCode(), fixtureCode ("add"));
    ASSERT_TRUE (runLua ("_sum = add(2, 3)"));
    EXPECT_EQ (luaNumber ("_sum"), 5.0);
}

/** The Built-In utilities are written by CtrlrX on every load: they never go to the folder. */
TEST_F (LuaExternalEditor, never_writes_the_built_in_methods)
{
    ASSERT_NE (load(), nullptr);
    setExternal (panel, true);

    EXPECT_FALSE (workspace().getChildFile ("Built-In").exists());
    juce::StringArray files;
    for (const auto& f : workspace().findChildFiles (juce::File::findFiles, true, "*"))
        files.add (f.getRelativePathFrom (workspace()));
    files.sort (true);
    for (const auto& name : { "what", "how", "inspect", "json4lua", "table_dump" })
        EXPECT_FALSE (files.contains (juce::String (name) + ".lua")) << name;

    const juce::ValueTree what = method ("what");
    ASSERT_TRUE (what.isValid());
    EXPECT_FALSE (inFile (what));
    EXPECT_TRUE (what.hasProperty (Ids::luaMethodCode));
}

/**
 * The link is an absolute path. The scripts folder is not next to the panel file, so a path
 * relative to the panel's lua folder pointed somewhere else as soon as the panel was saved
 * elsewhere (or had never been saved).
 */
TEST_F (LuaExternalEditor, the_link_survives_a_moved_panel_file)
{
    ASSERT_NE (load(), nullptr);
    setExternal (panel, true);

    const juce::ValueTree m = method ("onCutoff");
    EXPECT_TRUE (juce::File::isAbsolutePath (m.getProperty (Ids::luaMethodSourcePath).toString()));

    const juce::File elsewhere = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                     .getChildFile ("moved_" + uid).getChildFile ("deeper/panel.panel");
    panel->setProperty (Ids::panelFilePath, elsewhere.getFullPathName(), false);

    EXPECT_EQ (panel->getLuaMethodSourceFile (&m), workspace().getChildFile ("COMPONENT/TVF/onCutoff.lua"));
}

/** A file that holds other code is kept as <name>.lua.bak and replaced; the user is told. */
TEST_F (LuaExternalEditor, a_file_with_other_code_is_kept_as_bak)
{
    ASSERT_TRUE (workspace().createDirectory().wasOk());
    ASSERT_TRUE (workspace().getChildFile ("add.lua").replaceWithText ("-- old\n", false, false, nullptr));
    ASSERT_TRUE (workspace().getChildFile ("onTabChanged.lua").replaceWithText (fixtureCode ("onTabChanged"), false, false, nullptr));

    ASSERT_NE (load(), nullptr);
    setExternal (panel, true);
    pumpInputThreads (100);

    EXPECT_EQ (workspace().getChildFile ("add.lua.bak").loadFileAsString(), "-- old\n");
    EXPECT_EQ (workspace().getChildFile ("add.lua").loadFileAsString(), fixtureCode ("add"));
    EXPECT_FALSE (workspace().getChildFile ("onTabChanged.lua.bak").exists()) << "same code: linked as it is";
    EXPECT_TRUE (alertText().contains ("add.lua.bak")) << alertText();
    EXPECT_FALSE (alertText().contains ("onTabChanged")) << alertText();
}

/**
 * A name that can't be a file name stays in the panel. So does the second of two names that
 * differ only in case where the file system ignores case (macOS, Windows): both would be one file.
 */
TEST_F (LuaExternalEditor, a_method_that_cannot_be_a_file_stays_in_the_panel)
{
    ASSERT_NE (load(), nullptr);
    setExternal (panel, true);
    pumpInputThreads (100);

    EXPECT_FALSE (inFile (method ("bad:name")));
    EXPECT_EQ (method ("bad:name").getProperty (Ids::luaMethodCode).toString(), "_bad = 1");
    EXPECT_TRUE (alertText().contains ("bad:name")) << alertText();

    EXPECT_TRUE (inFile (method ("helper")));
    if (juce::File::areFileNamesCaseSensitive())
    {
        EXPECT_TRUE (inFile (method ("Helper")));
        EXPECT_EQ (workspace().getChildFile ("Helper.lua").loadFileAsString(), fixtureCode ("Helper"));
    }
    else
    {
        EXPECT_FALSE (inFile (method ("Helper")));
        EXPECT_TRUE (alertText().contains ("Helper")) << alertText();
        EXPECT_EQ (workspace().getChildFile ("helper.lua").loadFileAsString(), fixtureCode ("helper"));
    }
}

/**
 * Copies of one panel have one panelUID, so they would write one folder. External editing is
 * refused in the second, with a message, and its methods stay in the panel.
 */
TEST_F (LuaExternalEditor, a_second_panel_with_the_same_uid_is_refused)
{
    CtrlrPanel* first = load();
    CtrlrPanel* second = load();
    ASSERT_NE (first, nullptr);
    ASSERT_NE (second, nullptr);
    ASSERT_NE (first, second);

    setExternal (first, true);
    ASSERT_TRUE (inFile (method (first, "add")));

    setExternal (second, true);
    pumpInputThreads (100);
    EXPECT_FALSE ((bool) second->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_FALSE (inFile (method (second, "add")));
    EXPECT_TRUE (alertText().contains ("same panel UID")) << alertText();
    EXPECT_TRUE ((bool) first->getProperty (Ids::ctrlrLuaExternalEditorEnabled));

    // Once the first one has switched it off, the second may.
    setExternal (first, false);
    alerts.clear();
    setExternal (second, true);
    pumpInputThreads (100);
    EXPECT_TRUE ((bool) second->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_TRUE (inFile (method (second, "add")));
    EXPECT_FALSE (alertText().contains ("same panel UID")) << alertText();
}

/** A closed panel gives its folder free. */
TEST_F (LuaExternalEditor, a_closed_panel_frees_its_folder)
{
    CtrlrPanel* first = load();
    ASSERT_NE (first, nullptr);
    setExternal (first, true);

    CtrlrPanelEditor* editor = first->getEditor (false);
    ASSERT_NE (editor, nullptr);
    processor->getManager().removePanel (editor);
    pumpInputThreads (100);

    CtrlrPanel* second = load();
    ASSERT_NE (second, nullptr);
    setExternal (second, true);
    pumpInputThreads (100);
    EXPECT_TRUE ((bool) second->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_FALSE (alertText().contains ("same panel UID")) << alertText();
}

/**
 * A panel saved with external editing on starts it after the load, in the folder of its own
 * panelUID: the properties of a saved panel are restored in file order, so the flag may come
 * before the UID.
 */
TEST_F (LuaExternalEditor, a_loaded_panel_with_the_flag_starts_in_its_own_folder)
{
    juce::ValueTree tree = fixtureTree();
    // The flag first, the UID after it, as a file may have them.
    tree.removeProperty (Ids::panelUID, nullptr);
    tree.setProperty (Ids::ctrlrLuaExternalEditorEnabled, true, nullptr);
    tree.setProperty (Ids::panelUID, uid, nullptr);

    ASSERT_NE (load (tree), nullptr);

    EXPECT_TRUE (workspace().getChildFile ("add.lua").existsAsFile());
    EXPECT_TRUE (inFile (method ("add")));
}

// ----------------------------------------------------------------------------------------------
// A file changed outside CtrlrX
// ----------------------------------------------------------------------------------------------

/**
 * The watcher looks at the folder once a second. The tests call its checkNow() for each look;
 * one test waits for the timer.
 */
class LuaExternalEdits : public LuaExternalEditor
{
protected:
    std::unique_ptr<CtrlrLuaMethodEditor> editor;

    void SetUp() override
    {
        LuaExternalEditor::SetUp();
        ASSERT_NE (load(), nullptr);
        setExternal (panel, true);
        ASSERT_NE (watcher(), nullptr);
    }

    void TearDown() override
    {
        editor.reset();
        LuaExternalEditor::TearDown();
    }

    CtrlrLuaPanelScriptWatcher* watcher() { return panel->getCtrlrLuaManager().getScriptWatcher(); }

    // The file of `add`, written as an external editor would: a new size, so a look sees it even
    // within one tick of the file system's clock.
    juce::File writeAdd (const juce::String& code)
    {
        const juce::File file = workspace().getChildFile ("add.lua");
        EXPECT_TRUE (file.replaceWithText (code, false, false, nullptr));
        return file;
    }

    double addResult()
    {
        EXPECT_TRUE (runLua ("_sum = add(2, 3)"));
        return luaNumber ("_sum");
    }

    CtrlrLuaMethodCodeEditor* openTab (const juce::String& name)
    {
        editor = std::make_unique<CtrlrLuaMethodEditor> (*panel);
        editor->setSize (1200, 700);
        editor->createNewTab (panel->getCtrlrLuaManager().getMethodManager().getMethodByName (name));
        return editor->getCurrentEditor();
    }

    juce::String tabName (int index) { return editor->getTabs()->getTabNames()[index]; }
};

/** The method takes the file's code and is compiled. */
TEST_F (LuaExternalEdits, a_changed_file_is_compiled)
{
    ASSERT_EQ (addResult(), 5.0);

    const juce::String multiply = "function add(a, b)\n\treturn a * b\nend\n";
    writeAdd (multiply);
    watcher()->checkNow();

    EXPECT_EQ (addResult(), 6.0);
    EXPECT_EQ (panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("add")->getCode(), multiply);
}

/** Without a call: the timer looks once a second. */
TEST_F (LuaExternalEdits, the_timer_looks_once_a_second)
{
    writeAdd ("function add(a, b)\n\treturn a - b\nend\n");
    pumpInputThreads (1600);
    EXPECT_EQ (addResult(), -1.0);
}

/** An open tab of the method shows the new code, without the unsaved mark. */
TEST_F (LuaExternalEdits, an_open_tab_shows_the_new_code)
{
    CtrlrLuaMethodCodeEditor* tab = openTab ("add");
    ASSERT_NE (tab, nullptr);

    const juce::String multiply = "function add(a, b)\n\treturn a * b\nend\n";
    writeAdd (multiply);
    watcher()->checkNow();

    EXPECT_EQ (tab->getCodeDocument().getAllContent(), multiply);
    EXPECT_FALSE (tab->getCodeDocument().hasChangedSinceSavePoint());
    EXPECT_EQ (tabName (0), "add");
}

/**
 * A tab with unsaved changes keeps them (the method is compiled from the file all the same):
 * the user chooses by saving the tab or closing it without saving.
 */
TEST_F (LuaExternalEdits, a_tab_with_unsaved_changes_keeps_them)
{
    CtrlrLuaMethodCodeEditor* tab = openTab ("add");
    ASSERT_NE (tab, nullptr);
    tab->getCodeDocument().insertText (0, "-- mine\n");
    const juce::String edited = tab->getCodeDocument().getAllContent();

    writeAdd ("function add(a, b)\n\treturn a * b\nend\n");
    watcher()->checkNow();

    EXPECT_EQ (tab->getCodeDocument().getAllContent(), edited);
    EXPECT_TRUE (tab->getCodeDocument().hasChangedSinceSavePoint());
    EXPECT_EQ (addResult(), 6.0);
}

/**
 * Save in the Lua editor writes the file. That is not a change from outside: the method is not
 * compiled a second time (Save without compile stays that).
 */
TEST_F (LuaExternalEdits, a_save_in_the_editor_is_not_taken_as_an_outside_change)
{
    writeAdd ("_loads = (_loads or 0) + 1\nfunction add(a, b)\n\treturn a + b\nend\n");
    watcher()->checkNow();
    ASSERT_EQ (luaNumber ("_loads"), 1.0);

    CtrlrLuaMethodCodeEditor* tab = openTab ("add");
    ASSERT_NE (tab, nullptr);
    tab->getCodeDocument().insertText (0, "-- saved in CtrlrX\n");
    tab->saveDocument();
    ASSERT_TRUE (workspace().getChildFile ("add.lua").loadFileAsString().startsWith ("-- saved in CtrlrX"));

    watcher()->checkNow();
    EXPECT_EQ (luaNumber ("_loads"), 1.0);
}

/**
 * A file deleted outside takes its method away, and the method's tab. Only after two looks: an
 * editor that saves by delete and rename leaves a gap.
 */
TEST_F (LuaExternalEdits, a_deleted_file_takes_its_method_away)
{
    CtrlrLuaMethodCodeEditor* tab = openTab ("add");
    ASSERT_NE (tab, nullptr);
    ASSERT_EQ (editor->getTabs()->getNumTabs(), 1);

    ASSERT_TRUE (workspace().getChildFile ("add.lua").deleteFile());
    watcher()->checkNow();
    EXPECT_NE (panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("add"), nullptr) << "one look";

    watcher()->checkNow();
    EXPECT_EQ (panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("add"), nullptr);
    EXPECT_FALSE (method ("add").isValid());
    EXPECT_EQ (editor->getTabs()->getNumTabs(), 0);
    EXPECT_NE (panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("onTabChanged"), nullptr);
}

/**
 * Remove group closes the tabs of the methods it removes. A tab left open had no method, and the
 * next search through the tabs (here the watcher's, when a file is deleted) read it.
 */
TEST_F (LuaExternalEdits, remove_group_closes_the_tabs_of_its_methods)
{
    CtrlrLuaMethodManager& methods = panel->getCtrlrLuaManager().getMethodManager();
    ASSERT_NE (openTab ("onCutoff"), nullptr);
    editor->createNewTab (methods.getMethodByName ("add"));
    ASSERT_EQ (editor->getTabs()->getNumTabs(), 2);

    methods.removeGroup (methods.getGroupByName ("COMPONENT"));
    ASSERT_EQ (methods.getMethodByName ("onCutoff"), nullptr);
    ASSERT_EQ (editor->getTabs()->getNumTabs(), 1);
    EXPECT_EQ (tabName (0), "add");

    ASSERT_TRUE (workspace().getChildFile ("add.lua").deleteFile());
    watcher()->checkNow();
    watcher()->checkNow();
    EXPECT_EQ (methods.getMethodByName ("add"), nullptr);
    EXPECT_EQ (editor->getTabs()->getNumTabs(), 0);
}

/**
 * A drag makes a new method object, so the dragged method's open tab has no method any more (as on
 * 5.6.37). The next search through the tabs passes over it.
 */
TEST_F (LuaExternalEdits, a_tab_without_its_method_is_passed_over)
{
    CtrlrLuaMethodManager& methods = panel->getCtrlrLuaManager().getMethodManager();
    CtrlrLuaMethodCodeEditor* tab = openTab ("onCutoff");
    ASSERT_NE (tab, nullptr);
    editor->createNewTab (methods.getMethodByName ("add"));

    juce::ValueTree dragged = methods.getMethodByName ("onCutoff")->getMethodTree();
    dragged.getParent().removeChild (dragged, nullptr);
    methods.getManagerTree().addChild (dragged, -1, nullptr);
    ASSERT_EQ (tab->getMethod(), nullptr);

    ASSERT_TRUE (workspace().getChildFile ("add.lua").deleteFile());
    watcher()->checkNow();
    watcher()->checkNow();
    EXPECT_EQ (methods.getMethodByName ("add"), nullptr);
    EXPECT_EQ (editor->getTabs()->getNumTabs(), 1);
}

/** Switched off: no watcher. */
TEST_F (LuaExternalEdits, switching_off_stops_the_watcher)
{
    setExternal (panel, false);
    EXPECT_EQ (watcher(), nullptr);
}

// ----------------------------------------------------------------------------------------------
// Switching off, and what is saved
// ----------------------------------------------------------------------------------------------

/** Switching off puts the files' code back into the panel. The files stay. */
TEST_F (LuaExternalEdits, switching_off_brings_the_code_back)
{
    const juce::String multiply = "function add(a, b)\n\treturn a * b\nend\n";
    writeAdd (multiply); // not compiled yet: the file wins all the same
    alerts.clear();      // the notes of switching on

    setExternal (panel, false);
    pumpInputThreads (100);

    const juce::ValueTree m = method ("add");
    EXPECT_FALSE (inFile (m));
    EXPECT_FALSE (m.hasProperty (Ids::luaMethodSourcePath));
    EXPECT_EQ (m.getProperty (Ids::luaMethodCode).toString(), multiply);
    EXPECT_EQ (method ("onCutoff").getProperty (Ids::luaMethodCode).toString(), fixtureCode ("onCutoff"));
    EXPECT_TRUE (workspace().getChildFile ("add.lua").existsAsFile());
    EXPECT_TRUE (alerts.empty()) << alertText();
}

/** A method whose file is gone and that has no copy is empty after switching off; a warning says which. */
TEST_F (LuaExternalEdits, switching_off_names_methods_without_a_file)
{
    ASSERT_TRUE (workspace().getChildFile ("add.lua").deleteFile());
    setExternal (panel, false);
    pumpInputThreads (100);

    EXPECT_EQ (method ("add").getProperty (Ids::luaMethodCode).toString(), "");
    EXPECT_TRUE (alertText().contains ("switched off")) << alertText();
    EXPECT_TRUE (alertText().contains ("add")) << alertText();
}

/** Save, Save As and the binary formats write the code inline and no flag; the panel stays linked. */
class LuaExternalSaves : public LuaExternalEdits
{
protected:
    juce::File folder;

    void SetUp() override
    {
        LuaExternalEdits::SetUp();
        folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ext_save_" + uid);
        ASSERT_TRUE (folder.createDirectory().wasOk());
    }

    void TearDown() override
    {
        folder.deleteRecursively();
        LuaExternalEdits::TearDown();
    }

    // The saved tree has every workspace method inline (with the files' code) and no flag.
    void expectSelfContained (const juce::ValueTree& saved, const juce::String& addCode)
    {
        ASSERT_TRUE (saved.isValid());
        EXPECT_FALSE (saved.hasProperty (Ids::ctrlrLuaExternalEditorEnabled));
        const juce::ValueTree methods = saved.getChildWithName (Ids::luaManager);
        for (const auto& name : { "add", "onCutoff", "onTabChanged", "helper" })
        {
            const juce::ValueTree m = findMethod (methods, name);
            ASSERT_TRUE (m.isValid()) << name;
            EXPECT_FALSE (inFile (m)) << name;
            EXPECT_FALSE (m.hasProperty (Ids::luaMethodSourcePath)) << name;
        }
        EXPECT_EQ (findMethod (methods, "add").getProperty (Ids::luaMethodCode).toString(), addCode);
    }

    void expectStillLinked()
    {
        EXPECT_TRUE ((bool) panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
        EXPECT_TRUE (inFile (method ("add")));
        EXPECT_NE (watcher(), nullptr);
    }
};

TEST_F (LuaExternalSaves, a_saved_panel_file_holds_the_code)
{
    const juce::String multiply = "function add(a, b)\n\treturn a * b\nend\n";
    writeAdd (multiply);

    const juce::File xml = folder.getChildFile ("saved.panel");
    ASSERT_TRUE (panel->savePanelXml (xml, panel, false).wasOk());
    expectSelfContained (CtrlrPanel::openXmlPanel (xml), multiply);

    const juce::File bin = folder.getChildFile ("saved.bpanelz");
    ASSERT_TRUE (panel->savePanelBin (bin, panel, true).wasOk());
    expectSelfContained (CtrlrPanel::openBinPanel (bin), multiply);

    expectStillLinked();
}

/** The instance export inlined every file already; now it drops the flag too. */
TEST_F (LuaExternalSaves, an_export_has_no_flag)
{
    expectSelfContained (panel->getCleanPanelTree(), fixtureCode ("add"));
    expectStillLinked();
}

/**
 * The host state (a DAW project, the standalone's state file) is self-contained as well. Reopened
 * without the scripts folder, the panel has its code.
 */
TEST_F (LuaExternalSaves, the_host_state_holds_the_code)
{
    const juce::String multiply = "function add(a, b)\n\treturn a * b\nend\n";
    writeAdd (multiply);

    std::unique_ptr<juce::XmlElement> state (processor->getManager().saveState());
    ASSERT_NE (state, nullptr);
    const juce::ValueTree manager = juce::ValueTree::fromXml (*state);
    const juce::ValueTree saved = manager.getChildWithName (Ids::panel);
    expectSelfContained (saved, multiply);
    expectStillLinked();

    // Reopen from the state in a new instance, with the folder gone.
    juce::MemoryBlock data;
    processor->getStateInformation (data);
    const juce::File scripts = workspace();
    editor.reset();
    panel = nullptr;
    processor.reset();
    ASSERT_TRUE (scripts.deleteRecursively());
    processor = std::make_shared<CtrlrProcessor>();
    processor->setStateInformation (data.getData(), (int) data.getSize());
    ASSERT_EQ (processor->getManager().getNumPanels(), 1);
    panel = processor->getManager().getPanel (0);
    pumpInputThreads (100);

    EXPECT_FALSE ((bool) panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_EQ (addResult(), 6.0);
}

/** A method that 5.6.37's Convert to files linked to a file outside the scripts folder stays linked. */
TEST_F (LuaExternalEditor, a_file_outside_the_folder_stays_linked)
{
    const juce::File elsewhere = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                     .getChildFile ("ext_outside_" + uid).getChildFile ("onTabChanged.lua");
    ASSERT_TRUE (elsewhere.getParentDirectory().createDirectory().wasOk());
    ASSERT_TRUE (elsewhere.replaceWithText (fixtureCode ("onTabChanged"), false, false, nullptr));

    juce::ValueTree tree = fixtureTree();
    juce::ValueTree linked = findMethod (tree.getChildWithName (Ids::luaManager), "onTabChanged");
    linked.removeProperty (Ids::luaMethodCode, nullptr);
    linked.setProperty (Ids::luaMethodSource, (int) CtrlrLuaMethod::codeInFile, nullptr);
    linked.setProperty (Ids::luaMethodSourcePath, elsewhere.getFullPathName(), nullptr);
    ASSERT_NE (load (tree), nullptr);

    setExternal (panel, true);
    EXPECT_FALSE (workspace().getChildFile ("onTabChanged.lua").exists());

    const juce::ValueTree saved = panel->getPortablePanelTree();
    const juce::ValueTree m = findMethod (saved.getChildWithName (Ids::luaManager), "onTabChanged");
    EXPECT_TRUE (inFile (m));
    EXPECT_EQ (m.getProperty (Ids::luaMethodSourcePath).toString(), elsewhere.getFullPathName());

    setExternal (panel, false);
    EXPECT_TRUE (inFile (method ("onTabChanged")));
    elsewhere.getParentDirectory().deleteRecursively();
}

/** A panel that never used external editing is saved as before: no flag in the file. */
TEST_F (LuaExternalEditor, a_panel_without_the_flag_is_saved_as_before)
{
    ASSERT_NE (load(), nullptr);
    EXPECT_EQ (panel->getPortablePanelTree(), panel->getPanelTree()) << "no copy";
    std::unique_ptr<juce::XmlElement> xml (panel->getPortablePanelTree().createXml());
    ASSERT_NE (xml, nullptr);
    EXPECT_FALSE (xml->hasAttribute (Ids::ctrlrLuaExternalEditorEnabled.toString()));
}

// ----------------------------------------------------------------------------------------------
// A new panel UID while external editing is on
// ----------------------------------------------------------------------------------------------

/**
 * The panelUID names the scripts folder. A new UID while external editing is on waits for the
 * user: OK switches external editing off, then sets the new UID; Cancel keeps the old one.
 */
class LuaExternalUid : public LuaExternalEdits
{
protected:
    juce::String newUid;

    void SetUp() override
    {
        LuaExternalEdits::SetUp();
        newUid = "test-" + juce::Uuid().toString();
        alerts.clear();
    }

    void TearDown() override
    {
        const juce::File newFolder = processor->getManager().getCtrlrPropertiesDirectory().getChildFile (newUid);
        LuaExternalEdits::TearDown();
        newFolder.deleteRecursively();
    }

    void answer (bool ok)
    {
        AW::testAnswer() = [this, ok] (const AW::Request& request) {
            alerts.push_back (request);
            return AW::resultForButton (ok ? 0 : 1, request.buttons.size());
        };
    }

    juce::String panelUid() const { return panel->getProperty (Ids::panelUID).toString(); }
};

TEST_F (LuaExternalUid, cancel_keeps_the_old_uid)
{
    answer (false);
    panel->setProperty (Ids::panelUID, newUid, false);
    EXPECT_EQ (panelUid(), uid) << "held back until the answer";

    pumpInputThreads (100);
    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_EQ (alerts[0].title, "Change the panel UID");
    EXPECT_EQ (panelUid(), uid);
    EXPECT_TRUE ((bool) panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_TRUE (inFile (method ("add")));
    EXPECT_NE (watcher(), nullptr);
}

/** OK: external editing goes off (code back in the panel), then the UID changes. The old scripts folder stays. */
TEST_F (LuaExternalUid, ok_switches_off_then_changes_the_uid)
{
    answer (true);
    panel->setProperty (Ids::panelUID, newUid, false);
    pumpInputThreads (100);

    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_EQ (panelUid(), newUid);
    EXPECT_FALSE ((bool) panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_FALSE (inFile (method ("add")));
    EXPECT_EQ (method ("add").getProperty (Ids::luaMethodCode).toString(), fixtureCode ("add"));
    EXPECT_EQ (watcher(), nullptr);

    // The resource manager tidies the old panel folder after a UID change: it must not take the scripts with it.
    EXPECT_TRUE (workspace().getChildFile ("add.lua").existsAsFile());

    // Switched on again: the new UID's folder.
    setExternal (panel, true);
    EXPECT_TRUE (processor->getManager().getCtrlrPropertiesDirectory().getChildFile (newUid)
                     .getChildFile ("scripts/add.lua").existsAsFile());
}

/** Without external editing the UID changes at once, without a question. */
TEST_F (LuaExternalUid, without_external_editing_the_uid_changes_at_once)
{
    setExternal (panel, false);
    alerts.clear();
    panel->setProperty (Ids::panelUID, newUid, false);
    pumpInputThreads (100);

    EXPECT_EQ (panelUid(), newUid);
    EXPECT_TRUE (alerts.empty()) << alertText();
}

// ----------------------------------------------------------------------------------------------
// The method tree and the scripts folder: moves, renames, new and deleted methods
// ----------------------------------------------------------------------------------------------

/**
 * While external editing is on, a change in the method tree is followed in the scripts folder.
 * The sync runs from the message loop; the tests call syncNow() after a change.
 */
class LuaExternalSync : public LuaExternalEditor
{
protected:
    void SetUp() override
    {
        LuaExternalEditor::SetUp();
        ASSERT_NE (load(), nullptr);
        setExternal (panel, true);
        ASSERT_NE (sync(), nullptr);
        alerts.clear(); // the notes of switching on
    }

    CtrlrLuaWorkspaceSync* sync() { return panel->getCtrlrLuaManager().getWorkspaceSync(); }
    CtrlrLuaMethodManager& methods() { return panel->getCtrlrLuaManager().getMethodManager(); }
    juce::ValueTree root() { return methods().getManagerTree(); }

    // The group at `path` ("COMPONENT/TVF"), from the root.
    juce::ValueTree group (const juce::String& path)
    {
        juce::ValueTree node = root();
        for (const auto& name : juce::StringArray::fromTokens (path, "/", ""))
            node = node.getChildWithProperty (Ids::name, name);
        return node;
    }

    // As a drag and drop in the Lua editor does it.
    static void moveTo (juce::ValueTree node, juce::ValueTree newParent)
    {
        node.getParent().removeChild (node, nullptr);
        newParent.addChild (node, -1, nullptr);
    }

    juce::File linkOf (const juce::String& name)
    {
        const juce::ValueTree m = method (name);
        return panel->getLuaMethodSourceFile (&m);
    }
};

/** A method dropped into another group: its file moves to that group's folder; the emptied folders go. */
TEST_F (LuaExternalSync, a_moved_method_moves_its_file)
{
    const juce::File before = workspace().getChildFile ("COMPONENT/TVF/onCutoff.lua");
    ASSERT_TRUE (before.existsAsFile());

    moveTo (method ("onCutoff"), root());
    sync()->syncNow();

    const juce::File after = workspace().getChildFile ("onCutoff.lua");
    EXPECT_TRUE (after.existsAsFile());
    EXPECT_FALSE (before.exists());
    EXPECT_FALSE (workspace().getChildFile ("COMPONENT").exists()) << "COMPONENT/TVF held only this file";
    EXPECT_EQ (method ("onCutoff").getProperty (Ids::luaMethodSourcePath).toString(), after.getFullPathName());
    EXPECT_EQ (after.loadFileAsString(), fixtureCode ("onCutoff"));

    ASSERT_TRUE (runLua ("onCutoff(nil, 42, 0)"));
    EXPECT_EQ (luaNumber ("_cutoff"), 42.0);
}

/** A renamed group: the files of its methods move to the folder of the new name. */
TEST_F (LuaExternalSync, a_renamed_group_moves_the_files_of_its_methods)
{
    group ("COMPONENT/TVF").setProperty (Ids::name, "VCF", nullptr);
    sync()->syncNow();

    EXPECT_TRUE (workspace().getChildFile ("COMPONENT/VCF/onCutoff.lua").existsAsFile());
    EXPECT_FALSE (workspace().getChildFile ("COMPONENT/TVF").exists());
    EXPECT_EQ (linkOf ("onCutoff"), workspace().getChildFile ("COMPONENT/VCF/onCutoff.lua"));
}

/** A method added in the Lua editor while external editing is on gets its file in its group's folder. */
TEST_F (LuaExternalSync, a_new_method_gets_its_file)
{
    const juce::String code = "function newOne()\n\treturn 7\nend";
    methods().addMethod (group ("COMPONENT"), "newOne", code, "");
    sync()->syncNow();

    const juce::File file = workspace().getChildFile ("COMPONENT/newOne.lua");
    ASSERT_TRUE (file.existsAsFile());
    EXPECT_EQ (file.loadFileAsString(), code);
    EXPECT_TRUE (inFile (method ("newOne")));
    EXPECT_EQ (linkOf ("newOne"), file);

    ASSERT_TRUE (runLua ("_n = newOne()"));
    EXPECT_EQ (luaNumber ("_n"), 7.0);
}

/**
 * The sync handles only links into the scripts folder and methods that can have a file. The
 * Built-In methods and the methods kept in the panel stay as they are: no source path. (John's
 * sync gave every method a path to a file that doesn't exist, and the scan then removed them.)
 */
TEST_F (LuaExternalSync, built_in_and_kept_methods_stay_as_they_are)
{
    methods().addMethod (group ("COMPONENT"), "newOne", "", ""); // any change runs the sync
    sync()->syncNow();

    for (const juce::String name : { "what", "bad:name" })
    {
        const juce::ValueTree m = method (name);
        ASSERT_TRUE (m.isValid()) << name;
        EXPECT_FALSE (inFile (m)) << name;
        EXPECT_FALSE (m.hasProperty (Ids::luaMethodSourcePath)) << name;
    }
    EXPECT_FALSE (workspace().getChildFile ("Built-In").exists());

    // The scan doesn't take them away either.
    panel->getCtrlrLuaManager().scanAndImportNewFilesFromWorkspace();
    EXPECT_TRUE (method ("what").isValid());
    EXPECT_TRUE (method ("bad:name").isValid());
    EXPECT_NE (methods().getMethodByName ("what"), nullptr);
}

/** A file where the moved method's file should go is not replaced: the method stays linked where it was. */
TEST_F (LuaExternalSync, a_move_onto_an_existing_file_leaves_both)
{
    const juce::File other = workspace().getChildFile ("onCutoff.lua");
    ASSERT_TRUE (other.replaceWithText ("-- someone else's file\n", false, false, nullptr));

    moveTo (method ("onCutoff"), root());
    sync()->syncNow();

    EXPECT_EQ (other.loadFileAsString(), "-- someone else's file\n");
    EXPECT_EQ (linkOf ("onCutoff"), workspace().getChildFile ("COMPONENT/TVF/onCutoff.lua"));
    EXPECT_TRUE (linkOf ("onCutoff").existsAsFile());
}

/** A group named ".." has no folder: nothing is written outside the scripts folder, the file stays. */
TEST_F (LuaExternalSync, a_group_name_that_is_no_folder_name_moves_nothing)
{
    group ("COMPONENT/TVF").setProperty (Ids::name, "..", nullptr);
    methods().addMethod (group ("COMPONENT/.."), "newOne", "", "");
    sync()->syncNow();

    EXPECT_EQ (linkOf ("onCutoff"), workspace().getChildFile ("COMPONENT/TVF/onCutoff.lua"));
    EXPECT_FALSE (workspace().getChildFile ("COMPONENT/onCutoff.lua").exists());
    EXPECT_FALSE (workspace().getChildFile ("COMPONENT/newOne.lua").exists());
    EXPECT_FALSE (inFile (method ("newOne")));
}

/** A deleted method's file is deleted, and the folders left empty. */
TEST_F (LuaExternalSync, a_deleted_method_deletes_its_file)
{
    const juce::File file = workspace().getChildFile ("COMPONENT/TVF/onCutoff.lua");
    methods().removeMethod (juce::Uuid (method ("onCutoff").getProperty (Ids::uuid).toString()));

    EXPECT_FALSE (file.exists());
    EXPECT_FALSE (workspace().getChildFile ("COMPONENT").exists());
    EXPECT_TRUE (workspace().isDirectory()) << "the scripts folder itself stays";
    EXPECT_TRUE (workspace().getChildFile ("add.lua").existsAsFile());
}

/** A method in a file elsewhere (Convert to files) keeps its file when it is deleted. */
TEST_F (LuaExternalSync, a_file_outside_the_folder_is_not_deleted)
{
    const juce::File outside = workspace().getParentDirectory().getChildFile ("elsewhere/far.lua");
    ASSERT_TRUE (outside.create().wasOk());
    ASSERT_TRUE (outside.replaceWithText ("function far() end\n"));
    methods().addMethodFromFile (root(), outside);
    ASSERT_TRUE (method ("far").isValid());

    methods().removeMethod (juce::Uuid (method ("far").getProperty (Ids::uuid).toString()));
    EXPECT_TRUE (outside.existsAsFile());
}

/** Removing a group removes the files of all its methods, also in its groups, and their folders. */
TEST_F (LuaExternalSync, a_removed_group_deletes_its_files)
{
    methods().addMethod (group ("COMPONENT"), "first", "function first() end", "");
    methods().addMethod (group ("COMPONENT"), "second", "function second() end", "");
    sync()->syncNow();
    ASSERT_TRUE (workspace().getChildFile ("COMPONENT/second.lua").existsAsFile());

    methods().removeGroup (group ("COMPONENT"));

    EXPECT_FALSE (workspace().getChildFile ("COMPONENT").exists());
    for (const juce::String name : { "first", "second", "onCutoff" })
        EXPECT_EQ (methods().getMethodByName (name), nullptr) << name;
    EXPECT_TRUE (workspace().getChildFile ("add.lua").existsAsFile());
}

/** Remove group asks first, and the question names the folder whose files go. Answered No here. */
TEST_F (LuaExternalSync, the_remove_group_question_names_the_folder)
{
    CtrlrLuaMethodEditor editor (*panel);
    editor.removeGroup (group ("COMPONENT"));
    pumpInputThreads (100);

    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_TRUE (alerts[0].message.contains (workspace().getChildFile ("COMPONENT").getFullPathName())) << alerts[0].message;
    EXPECT_TRUE (group ("COMPONENT").isValid());
    EXPECT_TRUE (workspace().getChildFile ("COMPONENT/TVF/onCutoff.lua").existsAsFile());
}

// ----------------------------------------------------------------------------------------------
// Remove group (the 8.0 line and 5.6.37 had it wrong without external editing too)
// ----------------------------------------------------------------------------------------------

/**
 * Remove group takes every method out of the group and its groups: out of the method list and out
 * of Lua (no function of its name). The old loop skipped every second method (removeMethod() takes the child out), and the
 * methods of the group's groups: they stayed callable.
 */
TEST_F (LuaExternalEditor, remove_group_removes_every_method_in_it)
{
    ASSERT_NE (load(), nullptr);
    CtrlrLuaMethodManager& methods = panel->getCtrlrLuaManager().getMethodManager();

    methods.addGroup ("G");
    juce::ValueTree g = methods.getGroupByName ("G");
    ASSERT_TRUE (g.isValid());
    methods.addGroup ("S", juce::Uuid (g.getProperty (Ids::uuid).toString()));
    juce::ValueTree s = g.getChildWithProperty (Ids::name, "S");
    ASSERT_TRUE (s.isValid());

    for (const juce::String name : { "m1", "m2", "m3" })
        methods.addMethod (g, name, "function " + name + "() return 1 end", "");
    methods.addMethod (s, "m4", "function m4() return 1 end", "");
    ASSERT_TRUE (runLua ("_ok = m1() + m2() + m3() + m4()"));

    methods.removeGroup (g);

    EXPECT_FALSE (methods.getGroupByName ("G").isValid());
    for (const juce::String name : { "m1", "m2", "m3", "m4" })
    {
        EXPECT_EQ (methods.getMethodByName (name), nullptr) << name;
        ASSERT_TRUE (runLua ("_t = type(" + name + ")")); // remove() sets the name to 0
        EXPECT_NE (luaString ("_t"), "function") << name;
    }
    EXPECT_NE (methods.getMethodByName ("add"), nullptr);
}

// ----------------------------------------------------------------------------------------------
// Scan workspace for new files
// ----------------------------------------------------------------------------------------------

class LuaExternalScan : public LuaExternalSync
{
protected:
    void scan()
    {
        alerts.clear();
        panel->getCtrlrLuaManager().scanAndImportNewFilesFromWorkspace();
        pumpInputThreads (50);
    }

    juce::File write (const juce::String& relativePath, const juce::String& code)
    {
        const juce::File file = workspace().getChildFile (relativePath);
        EXPECT_TRUE (file.create().wasOk());
        EXPECT_TRUE (file.replaceWithText (code, false, false, nullptr));
        return file;
    }
};

/** A new file becomes a method of the group of its folder, linked by its full path and compiled. */
TEST_F (LuaExternalScan, a_new_file_becomes_a_method_of_its_folder_group)
{
    const juce::File file = write ("COMPONENT/TVF/onReso.lua", "function onReso()\n\treturn 3\nend\n");
    scan();

    const juce::ValueTree m = method ("onReso");
    ASSERT_TRUE (m.isValid());
    EXPECT_EQ (m.getParent(), group ("COMPONENT/TVF"));
    EXPECT_TRUE (inFile (m));
    EXPECT_EQ (m.getProperty (Ids::luaMethodSourcePath).toString(), file.getFullPathName());

    ASSERT_TRUE (runLua ("_r = onReso()"));
    EXPECT_EQ (luaNumber ("_r"), 3.0);

    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_TRUE (alerts[0].message.contains ("Added: 1")) << alerts[0].message;
}

/** A new folder becomes a group. */
TEST_F (LuaExternalScan, a_new_folder_becomes_a_group)
{
    write ("LFO/Shapes/onRate.lua", "function onRate() end\n");
    scan();

    ASSERT_TRUE (group ("LFO/Shapes").isValid());
    EXPECT_EQ (method ("onRate").getParent(), group ("LFO/Shapes"));
}

/** A folder named after a group with characters a folder can't have finds that group. */
TEST_F (LuaExternalScan, a_folder_finds_its_group_by_the_folder_name)
{
    group ("COMPONENT").setProperty (Ids::name, "VCF: Filter", nullptr);
    sync()->syncNow();
    ASSERT_TRUE (workspace().getChildFile ("VCF Filter/TVF/onCutoff.lua").existsAsFile());

    write ("VCF Filter/onEnv.lua", "function onEnv() end\n");
    scan();

    EXPECT_EQ (method ("onEnv").getParent(), group ("VCF: Filter"));
}

/** A method whose file is gone is removed (the watcher does it too, after two looks). */
TEST_F (LuaExternalScan, a_method_whose_file_is_gone_is_removed)
{
    ASSERT_TRUE (workspace().getChildFile ("add.lua").deleteFile());
    scan();

    EXPECT_FALSE (method ("add").isValid());
    EXPECT_EQ (methods().getMethodByName ("add"), nullptr);
    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_TRUE (alerts[0].message.contains ("Removed: 1")) << alerts[0].message;
}

/** Files that can't be methods are listed, not added. */
TEST_F (LuaExternalScan, files_that_cannot_be_methods_are_skipped)
{
    write ("2fast.lua", "-- starts with a digit\n");
    write ("end.lua", "-- a Lua keyword\n");
    write ("my-script.lua", "-- not a Lua name\n");
    write ("what.lua", "-- a Built-In method has this name\n");
    write ("Built-In/mine.lua", "function mine() end\n");
    scan();

    EXPECT_FALSE (method ("2fast").isValid());
    EXPECT_FALSE (method ("end").isValid());
    EXPECT_FALSE (method ("my-script").isValid());
    EXPECT_FALSE (method ("mine").isValid());
    EXPECT_FALSE (inFile (method ("what")));

    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_TRUE (alerts[0].message.contains ("skipped: 5")) << alerts[0].message;
    EXPECT_TRUE (alerts[0].message.contains ("what.lua (a method of that name exists)")) << alerts[0].message;
    EXPECT_TRUE (alerts[0].message.contains ("(the Built-In group takes no files)")) << alerts[0].message;
}

/** Nothing new: the scan says so and changes nothing. */
TEST_F (LuaExternalScan, nothing_new)
{
    const juce::String before = root().toXmlString();
    scan();

    EXPECT_EQ (root().toXmlString(), before);
    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_TRUE (alerts[0].message.startsWith ("No new script files.")) << alerts[0].message;
}

/** A scanned file is watched like the others: a change is compiled. */
TEST_F (LuaExternalScan, a_scanned_file_is_watched)
{
    const juce::File file = write ("onReso.lua", "function onReso() return 1 end\n");
    scan();
    ASSERT_TRUE (method ("onReso").isValid());

    ASSERT_TRUE (file.replaceWithText ("function onReso() return 22 end\n", false, false, nullptr));
    panel->getCtrlrLuaManager().getScriptWatcher()->checkNow();

    ASSERT_TRUE (runLua ("_r = onReso()"));
    EXPECT_EQ (luaNumber ("_r"), 22.0);
}

/** Switched off: no scan. */
TEST_F (LuaExternalScan, while_off_the_scan_says_so)
{
    setExternal (panel, false);
    write ("onReso.lua", "function onReso() end\n");
    scan();

    EXPECT_FALSE (method ("onReso").isValid());
    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_TRUE (alerts[0].message.contains ("off")) << alerts[0].message;
}

// ----------------------------------------------------------------------------------------------
// Menus and the method tree
// ----------------------------------------------------------------------------------------------

class LuaExternalMenus : public LuaExternalEditor
{
protected:
    std::unique_ptr<CtrlrEditor> appEditor;

    void SetUp() override
    {
        LuaExternalEditor::SetUp();
        appEditor.reset (dynamic_cast<CtrlrEditor*> (processor->createEditor()));
        ASSERT_NE (appEditor, nullptr);
        ASSERT_NE (load(), nullptr);
        ASSERT_EQ (appEditor->getActivePanel(), panel);
    }

    void TearDown() override
    {
        appEditor.reset();
        LuaExternalEditor::TearDown();
    }

    // CtrlrEditor::perform() drops a command within 20 ms of the one before
    void perform (int commandID)
    {
        juce::Thread::sleep (25);
        appEditor->perform (juce::ApplicationCommandTarget::InvocationInfo (commandID));
        pumpInputThreads (50);
    }

    bool isActive (int commandID)
    {
        juce::ApplicationCommandInfo info (commandID);
        appEditor->getCommandInfo (commandID, info);
        return (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
    }
};

TEST_F (LuaExternalMenus, the_panel_menu_has_both_commands)
{
    juce::Array<int> ids;
    const juce::PopupMenu menu = appEditor->getMenuForIndex (CtrlrEditor::MenuPanel, "Panel");
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        ids.add (it.getItem().itemID);

    EXPECT_TRUE (ids.contains ((int) CtrlrEditor::doPanelToggleExternalLuaEdit));
    EXPECT_TRUE (ids.contains ((int) CtrlrEditor::doPanelScanExternalFolder));
}

/** The menu command switches external editing on and says where the files are; again, off. */
TEST_F (LuaExternalMenus, the_command_switches_on_and_names_the_folder)
{
    EXPECT_FALSE (isActive (CtrlrEditor::doPanelScanExternalFolder)) << "no scan while off";

    perform (CtrlrEditor::doPanelToggleExternalLuaEdit);
    EXPECT_TRUE ((bool) panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_TRUE (workspace().getChildFile ("add.lua").existsAsFile());
    EXPECT_TRUE (isActive (CtrlrEditor::doPanelScanExternalFolder));

    bool named = false;
    for (const auto& a : alerts)
        named = named || (a.title == "External Lua editing" && a.message.contains (workspace().getFullPathName()));
    EXPECT_TRUE (named) << alertText();

    alerts.clear();
    perform (CtrlrEditor::doPanelToggleExternalLuaEdit);
    EXPECT_FALSE ((bool) panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_FALSE (inFile (method ("add")));
    EXPECT_TRUE (alerts.empty()) << alertText();
}

/** The Built-In group and its methods can't be renamed, and the group takes no drops. */
TEST_F (LuaExternalMenus, built_in_is_read_only_in_the_method_tree)
{
    CtrlrLuaMethodEditor editor (*panel);
    CtrlrLuaMethodManager& methods = panel->getCtrlrLuaManager().getMethodManager();
    const juce::ValueTree builtIn = methods.getGroupByName ("Built-In");
    const juce::ValueTree user = methods.getGroupByName ("COMPONENT");
    ASSERT_TRUE (builtIn.isValid());
    ASSERT_TRUE (method ("what").isValid());

    const juce::DragAndDropTarget::SourceDetails drag (juce::var(), nullptr, {});

    EXPECT_FALSE (editor.canBeRenamed (builtIn));
    EXPECT_FALSE (editor.canBeRenamed (method ("what")));
    EXPECT_FALSE (editor.isInterestedInDragSource (builtIn, drag));

    EXPECT_TRUE (editor.canBeRenamed (user));
    EXPECT_TRUE (editor.canBeRenamed (method ("add")));
    EXPECT_TRUE (editor.isInterestedInDragSource (user, drag));
}

/** The link icon of a file in the scripts folder is in the binary data (read by name). */
TEST_F (LuaExternalMenus, the_link_icon_is_in_the_binary_data)
{
    int size = 0;
    EXPECT_NE (BinaryData::getNamedResource ("link_svg", size), nullptr);
    EXPECT_GT (size, 0);
}

// ----------------------------------------------------------------------------------------------
// Found in the Bitwig smoke test
// ----------------------------------------------------------------------------------------------

/** The Lua editor refuses a drop that would put a method's file where a file is already. */
TEST_F (LuaExternalSync, the_editor_refuses_a_move_onto_an_existing_file)
{
    const juce::File other = workspace().getChildFile ("onCutoff.lua");
    ASSERT_TRUE (other.replaceWithText ("-- in the way\n", false, false, nullptr));

    CtrlrLuaMethodEditor editor (*panel);
    editor.moveToGroup ({ method ("onCutoff") }, root());
    pumpInputThreads (50);

    EXPECT_EQ (method ("onCutoff").getParent(), group ("COMPONENT/TVF")) << "not moved in the tree";
    EXPECT_EQ (linkOf ("onCutoff"), workspace().getChildFile ("COMPONENT/TVF/onCutoff.lua"));
    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_EQ (alerts[0].title, "Scripts folder");
    EXPECT_TRUE (alerts[0].message.contains (other.getFullPathName())) << alerts[0].message;
}

/** Without a file in the way the drop moves the method, and the sync its file. */
TEST_F (LuaExternalSync, the_editor_moves_a_method_without_a_clash)
{
    CtrlrLuaMethodEditor editor (*panel);
    editor.moveToGroup ({ method ("onCutoff") }, root());
    sync()->syncNow();

    EXPECT_EQ (method ("onCutoff").getParent(), root());
    EXPECT_EQ (linkOf ("onCutoff"), workspace().getChildFile ("onCutoff.lua"));
    EXPECT_TRUE (alerts.empty()) << alertText();
}

/** A group rename that would move a file onto an existing one is refused (F2 and the menu share the check). */
TEST_F (LuaExternalSync, the_editor_refuses_a_group_rename_onto_existing_files)
{
    ASSERT_TRUE (workspace().getChildFile ("COMPONENT/VCF/onCutoff.lua").create().wasOk());

    CtrlrLuaMethodEditor editor (*panel);
    EXPECT_FALSE (editor.renameItem (group ("COMPONENT/TVF"), "VCF"));
    pumpInputThreads (50);
    ASSERT_EQ (alerts.size(), 1u) << alertText();
    EXPECT_TRUE (alerts[0].message.contains ("VCF")) << alerts[0].message;

    alerts.clear();
    EXPECT_TRUE (editor.renameItem (group ("COMPONENT/TVF"), "LPF"));
    EXPECT_TRUE (alerts.empty()) << alertText();
}

/** Alt+N scans in the Lua editor too, also from the code editor (not on macOS: Option+N types). */
TEST_F (LuaExternalSync, alt_n_scans_in_the_lua_editor)
{
    const juce::KeyPress altN ('n', juce::ModifierKeys::altModifier, 'n');
    CtrlrLuaMethodEditor editor (*panel);
    editor.setSize (1200, 700);

    ASSERT_TRUE (workspace().getChildFile ("onRate.lua").replaceWithText ("function onRate() end\n", false, false, nullptr));
    EXPECT_TRUE (editor.keyPressed (altN, &editor));
    pumpInputThreads (50);
    EXPECT_TRUE (method ("onRate").isValid());
    EXPECT_EQ (alerts.size(), 1u) << alertText();

#if ! JUCE_MAC
    editor.createNewTab (methods().getMethodByName ("add"));
    CtrlrLuaMethodCodeEditor* code = editor.getCurrentEditor();
    ASSERT_NE (code, nullptr);
    const juce::String before = code->getCodeDocument().getAllContent();
    ASSERT_TRUE (workspace().getChildFile ("onDepth.lua").replaceWithText ("function onDepth() end\n", false, false, nullptr));
    alerts.clear();
    EXPECT_TRUE (code->getCodeComponent()->keyPressed (altN));
    pumpInputThreads (50);
    EXPECT_TRUE (method ("onDepth").isValid());
    EXPECT_EQ (code->getCodeDocument().getAllContent(), before) << "no 'n' typed";
#endif

    // Off: the key is not taken.
    setExternal (panel, false);
    EXPECT_FALSE (editor.keyPressed (altN, &editor));
}

/**
 * A plugin host may run each instance in a process of its own (Bitwig's per-plugin hosting): the
 * second instance must be refused there too. The test runs its own binary as the other process,
 * holding the folder's lock (LuaExternalLockHolder.DISABLED_hold).
 */
TEST_F (LuaExternalEditor, a_panel_in_another_process_is_refused)
{
    ASSERT_NE (load(), nullptr);
    const juce::File stop = juce::File::createTempFile (".stop");
    const juce::File ready = stop.withFileExtension (".ready");
    ASSERT_TRUE (stop.create().wasOk());
    const juce::String lockName = CtrlrLuaManager::getWorkspaceLockName (workspace());
#if JUCE_WINDOWS
    _putenv_s ("CTRLRX_TEST_LOCK", lockName.toRawUTF8());
    _putenv_s ("CTRLRX_TEST_LOCK_STOP", stop.getFullPathName().toRawUTF8());
    _putenv_s ("CTRLRX_TEST_LOCK_READY", ready.getFullPathName().toRawUTF8());
#else
    setenv ("CTRLRX_TEST_LOCK", lockName.toRawUTF8(), 1);
    setenv ("CTRLRX_TEST_LOCK_STOP", stop.getFullPathName().toRawUTF8(), 1);
    setenv ("CTRLRX_TEST_LOCK_READY", ready.getFullPathName().toRawUTF8(), 1);
#endif

    juce::ChildProcess other;
    const juce::ScopeGuard cleanup { [&] { stop.deleteFile(); other.waitForProcessToFinish (5000) || other.kill(); ready.deleteFile(); } };
    ASSERT_TRUE (other.start (juce::StringArray { juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName(),
                                                  "--gtest_also_run_disabled_tests", "--gtest_filter=LuaExternalLockHolder.DISABLED_hold" }, 0));

    // The other process says it holds the lock with a file (its output would come only at its end).
    const auto until = juce::Time::getMillisecondCounter() + 60000;
    while (!ready.existsAsFile() && other.isRunning() && juce::Time::getMillisecondCounter() < until)
        juce::Thread::sleep (50);
    ASSERT_TRUE (ready.existsAsFile()) << "the other process didn't take the lock";

    setExternal (panel, true);
    pumpInputThreads (100);
    EXPECT_FALSE ((bool) panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_FALSE (inFile (method ("add")));
    EXPECT_TRUE (alertText().contains ("another CtrlrX")) << alertText();

    // The other process lets go: now it works.
    stop.deleteFile();
    EXPECT_TRUE (other.waitForProcessToFinish (30000));
    alerts.clear();
    setExternal (panel, true);
    pumpInputThreads (100);
    EXPECT_TRUE ((bool) panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));
    EXPECT_TRUE (inFile (method ("add")));
}

/** Helper process of a_panel_in_another_process_is_refused: holds a lock until a file is gone. */
TEST (LuaExternalLockHolder, DISABLED_hold)
{
    const juce::String name = juce::SystemStats::getEnvironmentVariable ("CTRLRX_TEST_LOCK", {});
    const juce::File stop (juce::SystemStats::getEnvironmentVariable ("CTRLRX_TEST_LOCK_STOP", {}));
    const juce::File ready (juce::SystemStats::getEnvironmentVariable ("CTRLRX_TEST_LOCK_READY", {}));
    ASSERT_TRUE (name.isNotEmpty());

    juce::InterProcessLock lock (name);
    ASSERT_TRUE (lock.enter (0));
    ASSERT_TRUE (ready.create().wasOk());

    for (int i = 0; i < 600 && stop.existsAsFile(); ++i)
        juce::Thread::sleep (100);
}
