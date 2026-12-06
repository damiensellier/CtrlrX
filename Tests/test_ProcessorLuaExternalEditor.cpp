#include "test_ProcessorLuaFixture.h"

#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "Methods/CtrlrLuaMethod.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodCodeEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaPanelScriptWatcher.h"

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
