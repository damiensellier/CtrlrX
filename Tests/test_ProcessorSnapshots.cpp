#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel/CtrlrPanelMIDISnapshot.h"
#include "CtrlrPanel/CtrlrPanelModulatorMatrix.h"
#include "CtrlrPanel/CtrlrPanelPatchFile.h"
#include "CtrlrPanel/CtrlrPanelProperties.h"

/**
 * Snapshots, patch files, the Flag Matrix tab and the menus of a restricted instance.
 *
 * Fixture fixture_snapshots.panel, all on MIDI channel 1, output "Device 00, port 01", snapshot delay
 * 1 ms: sliders cc (CC 20), decimal (CC 21, step 0.1), nrpn (NRPN, four CCs), sysex (F0 41 10 xx F7),
 * excluded (CC 22, not in snapshots), static (CC 23), cc-last (CC 26); a radio group of two toggle
 * buttons (CC 24, 25); a label; a button without MIDI. The Lua methods onSnapshotPre, onSnapshotPost
 * and onMidiReceived count their calls in preCount, postCount and receivedCount.
 */

namespace
{
juce::StringArray itemTexts(const juce::PopupMenu &menu)
{
    juce::StringArray texts;
    for (juce::PopupMenu::MenuItemIterator i(menu); i.next();)
        if (!i.getItem().isSeparator && !i.getItem().isSectionHeader)
            texts.add(i.getItem().text);
    return texts;
}

// The ID of the item with this text, submenus included; 0 if there is none.
int itemId(const juce::PopupMenu &menu, const juce::String &text)
{
    for (juce::PopupMenu::MenuItemIterator i(menu, true); i.next();)
        if (i.getItem().text == text)
            return i.getItem().itemID;
    return 0;
}

juce::String hex(const juce::Array<juce::MidiMessage> &messages)
{
    juce::StringArray all;
    for (const auto &m : messages)
        all.add(juce::String::toHexString(m.getRawData(), m.getRawDataSize()));
    return all.joinIntoString(", ");
}

juce::String hex(const std::vector<juce::MidiMessage> &messages)
{
    return hex(juce::Array<juce::MidiMessage>(messages.data(), (int)messages.size()));
}
} // namespace

class SnapshotPanel : public LuaPanel
{
    protected:
        std::unique_ptr<CtrlrEditor> appEditor;
        juce::Array<juce::File> files;

        void TearDown() override
        {
            appEditor.reset();
            LuaPanel::TearDown();
            for (auto &f : files)
                f.deleteFile();
        }

        juce::File tempFile(const juce::String &extension)
        {
            auto f = juce::File::createTempFile(extension);
            files.add(f);
            return f;
        }

        // Opens the fixture, with `editorAttributes` set on its uiPanelEditor, and the plugin editor.
        void open(bool restricted = false, std::initializer_list<std::pair<const char *, juce::String>> editorAttributes = {})
        {
            auto xml = juce::XmlDocument::parse(
                juce::File::getCurrentWorkingDirectory().getChildFile("fixtures/fixture_snapshots.panel"));
            ASSERT_NE(xml, nullptr);
            for (const auto &[name, value] : editorAttributes)
                xml->getChildByName("uiPanelEditor")->setAttribute(name, value);
            auto file = tempFile(".panel");
            ASSERT_TRUE(xml->writeTo(file));

            if (restricted)
            {
                processor->getManager().setInstanceModeForTests(InstanceSingleRestricted);
                processor->getManager().getInstanceTree() = juce::ValueTree::fromXml(*xml);
            }
            allowAndRecordDeviceSends();
            processor->openFileFromCli(file);
            ASSERT_GT(processor->getManager().getNumPanels(), 0);
            panel = processor->getManager().getPanel(processor->getManager().getNumPanels() - 1);
            processor->prepareToPlay(44100, BLOCK_SIZE);
            pumpInputThreads(100);

            appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
            ASSERT_NE(appEditor, nullptr);
            pumpInputThreads(50);
            takeSendsAfterDelivery(100);
        }

        juce::PopupMenu menu(const juce::String &name)
        {
            return appEditor->getMenuForIndex(appEditor->getMenuBarNames().indexOf(name), name);
        }

        void choose(const juce::String &menuName, const juce::String &item)
        {
            const int id = itemId(menu(menuName), item);
            ASSERT_NE(id, 0) << menuName << " has no " << item;
            appEditor->menuItemSelected(id, appEditor->getMenuBarNames().indexOf(menuName));
        }

        double value(const juce::String &modulator)
        {
            return panel->getModulator(modulator)->getModulatorValue();
        }

        void setValue(const juce::String &modulator, double v)
        {
            panel->getModulator(modulator)->getProcessor().setValueGeneric(
                CtrlrModulatorValue(v, CtrlrModulatorValue::changedByGUI), true, false);
            pumpInputThreads(50);
        }
};

// --- the menus of a restricted instance ----------------------------------------------------------

class RestrictedMenu : public SnapshotPanel
{
};

TEST_F(RestrictedMenu, menu_bar_of_the_full_app)
{
    open();
    EXPECT_EQ(appEditor->getMenuBarNames().joinIntoString(","), "File,Edit,View,Panel,MIDI,Programs,Tools,Help");
}

TEST_F(RestrictedMenu, every_menu_has_its_items)
{
    for (const bool restricted : {false, true})
    {
        open(restricted);
        const std::pair<const char *, const char *> expected[] = {{"View", "Zoom in"},          {"MIDI", "MIDI Thru"},
                                                                  {"Programs", "Send Snapshot"}, {"Tools", "MIDI Monitor"},
                                                                  {"Help", "About"}};
        for (const auto &[name, item] : expected)
            EXPECT_TRUE(itemTexts(menu(name)).joinIntoString(",").containsIgnoreCase(item))
                << name << ": " << itemTexts(menu(name)).joinIntoString(",");
        appEditor.reset();
    }
}

TEST_F(RestrictedMenu, midi_device_is_chosen_by_its_item)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "needs the mock MIDI devices";
    for (const char *hidePrograms : {"0", "1"})
    {
        open(true, {{"uiPanelProgramsMenuHideOnExport", hidePrograms}});
        ASSERT_EQ(panel->getProperty(Ids::panelMidiOutputDevice).toString(), "Device 00, port 01");
        int id = 0;
        const auto outputDevices = appEditor->getMidiDeviceMenu(outputDevice);
        for (juce::PopupMenu::MenuItemIterator i(outputDevices); i.next();)
            if (i.getItem().text != COMBO_NONE_ITEM && i.getItem().text != "Device 00, port 01")
                id = i.getItem().itemID;
        ASSERT_NE(id, 0) << itemTexts(outputDevices).joinIntoString(",");
        appEditor->menuItemSelected(id, appEditor->getMenuBarNames().indexOf("MIDI"));
        EXPECT_NE(panel->getProperty(Ids::panelMidiOutputDevice).toString(), "Device 00, port 01");
        appEditor.reset();
    }
}

// --- Send Snapshot -------------------------------------------------------------------------------

class SendSnapshot : public SnapshotPanel
{
};

// In the order of the modulators, without the excluded slider, the static one (it has no MIDI message)
// and the radio button that is off.
TEST_F(SendSnapshot, sends_every_value_once)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "needs the mock MIDI devices";
    open();
    setValue("cc", 11);
    setValue("nrpn", 300);
    setValue("sysex", 5);
    setValue("radio-b", 1);
    setValue("cc-last", 99);
    takeSendsAfterDelivery(100);

    panel->sendSnapshot();
    pumpInputThreads(400);
    EXPECT_EQ(hex(takeSendsAfterDelivery()), "b0 14 0b, b0 15 00, b0 63 02, b0 62 2c, b0 06 02, b0 26 2c, "
                                             "f0 41 10 05 f7, b0 19 01, b0 1a 63");
    EXPECT_EQ(luaNumber("preCount"), 1);
    EXPECT_EQ(luaNumber("postCount"), 1);
}

// The Stop button of the progress window ends the snapshot; the "after" method still runs once.
TEST_F(SendSnapshot, stop_button_ends_it)
{
    open();
    panel->setProperty(Ids::panelMidiSnapshotDelay, 150);
    panel->setProperty(Ids::panelMidiSnapshotShowProgress, true);
    panel->sendSnapshot();
    pumpInputThreads(250);

    auto *progress = juce::ModalComponentManager::getInstance()->getModalComponent(0);
    ASSERT_NE(progress, nullptr);
    progress->exitModalState(1);
    pumpInputThreads(300);
    EXPECT_EQ(luaNumber("postCount"), 1);
    takeSendsAfterDelivery();
    pumpInputThreads(500);
    EXPECT_TRUE(takeSendsAfterDelivery().empty());
}

// A second snapshot while the first is still being sent starts again, with the values of now.
TEST_F(SendSnapshot, second_one_replaces_the_first)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "needs the mock MIDI devices";
    open();
    panel->setProperty(Ids::panelMidiSnapshotDelay, 100);
    panel->sendSnapshot();
    pumpInputThreads(250);
    setValue("cc-last", 77);
    takeSendsAfterDelivery(0);
    panel->setProperty(Ids::panelMidiSnapshotDelay, 1);
    panel->sendSnapshot();
    pumpInputThreads(600);
    const auto sent = takeSendsAfterDelivery();
    ASSERT_FALSE(sent.empty());
    EXPECT_EQ(count_equal(sent, juce::MidiMessage::controllerEvent(1, 20, 0)), 1);
    EXPECT_EQ(count_equal(sent, juce::MidiMessage::controllerEvent(1, 26, 77)), 1);
}

// Closing a panel ends its snapshot at once: the thread, which uses the modulators, isn't left running or killed.
TEST_F(SendSnapshot, closing_the_panel_ends_it)
{
    open();
    panel->setProperty(Ids::panelMidiSnapshotDelay, 5000);
    panel->sendSnapshot();
    pumpInputThreads(100);
    const auto start = juce::Time::getMillisecondCounter();
    appEditor.reset();
    panel = nullptr;
    processor.reset();
    EXPECT_LT(juce::Time::getMillisecondCounter() - start, 4000u);
}

// --- patch files (JSON) --------------------------------------------------------------------------

class PanelDialogs : public SnapshotPanel
{
    protected:
        juce::Array<AW::Request> alerts;
        juce::File answer; // what the file dialogs give
        int pressed = 1;   // what the alerts give: 1 = the first button of two

        void SetUp() override
        {
            SnapshotPanel::SetUp();
            AW::testAnswer() = [this](const AW::Request &request) {
                alerts.add(request);
                return pressed;
            };
            FC::testAnswer() = [this](const juce::String &, int, const juce::String &) {
                return answer == juce::File() ? juce::Array<juce::File>() : juce::Array<juce::File>(answer);
            };
        }

        void TearDown() override
        {
            AW::testAnswer() = nullptr;
            FC::testAnswer() = nullptr;
            SnapshotPanel::TearDown();
        }

};

class PatchFile : public PanelDialogs
{
    protected:
        juce::var save()
        {
            answer = tempFile(".json");
            panel->savePatchToJSON();
            pumpInputThreads(100);
            return juce::JSON::parse(answer);
        }

        void load(const juce::String &text)
        {
            answer = tempFile(".json");
            answer.replaceWithText(text);
            loadAnswer();
        }

        void loadAnswer()
        {
            alerts.clear();
            panel->loadPatchFromJSON();
            pumpInputThreads(200);
        }

        static juce::String patch(const juce::String &values, const juce::String &uid = "SnapTestUID1")
        {
            return R"({"header":{"panelName":"Snapshots","UID":")" + uid + R"("},"patch":{)" + values + "}}";
        }
};

TEST_F(PatchFile, round_trip)
{
    open();
    setValue("cc", 11);
    setValue("decimal", 0.5);
    setValue("nrpn", 300);
    setValue("excluded", 7); // not in a snapshot, but in a patch
    setValue("radio-b", 1);
    panel->getModulator("label")->getComponent()->setComponentText("Lead \"1\"");
    const auto json = save();

    EXPECT_EQ(json["header"]["panelName"].toString(), "Snapshots");
    EXPECT_EQ(json["header"]["UID"].toString(), "SnapTestUID1");
    EXPECT_FALSE(json["patch"].hasProperty("static"));
    EXPECT_FALSE(json["patch"].hasProperty("label"));
    EXPECT_EQ((double)json["patch"]["decimal"], 0.5);

    for (const char *name : {"cc", "decimal", "nrpn", "excluded"})
        setValue(name, 1);
    setValue("radio-a", 1);
    panel->getModulator("label")->getComponent()->setComponentText("Other");

    loadAnswer();
    EXPECT_EQ(alerts.size(), 1) << "only the question before loading";
    EXPECT_EQ(value("cc"), 11);
    EXPECT_EQ(value("decimal"), 0.5);
    EXPECT_EQ(value("nrpn"), 300);
    EXPECT_EQ(value("excluded"), 7);
    EXPECT_EQ(value("radio-a"), 0);
    EXPECT_EQ(value("radio-b"), 1);
    EXPECT_FALSE(panel->getModulator("radio-a")->getComponent()->getToggleState());
    EXPECT_TRUE(panel->getModulator("radio-b")->getComponent()->getToggleState());
    EXPECT_EQ(panel->getModulator("label")->getComponent()->getComponentText(), "Lead \"1\"");
    EXPECT_EQ((double)panel->getModulator("decimal")->getProperty(Ids::modulatorValue), 0.5);
}

TEST_F(PatchFile, value_not_to_be_saved_is_left_out)
{
    open();
    panel->getModulator("cc")->setProperty(Ids::modulatorValueSaveToFile, false);
    const auto json = save();
    EXPECT_FALSE(json["patch"].hasProperty("cc"));
    EXPECT_TRUE(json["patch"].hasProperty("cc-last"));
}

// Nothing reaches the device or the host, and the next snapshot has the loaded values.
TEST_F(PatchFile, load_sends_no_midi_but_the_next_snapshot_has_the_values)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "needs the mock MIDI devices";
    open();
    panel->setProperty(Ids::panelMidiOutputToHost, true);
    runHostBlocks({});
    takeSendsAfterDelivery();

    load(patch(R"("cc":33,"nrpn":300,"sysex":5,"radio-b":1)"));
    EXPECT_EQ(value("cc"), 33);
    EXPECT_TRUE(takeSendsAfterDelivery().empty());
    EXPECT_TRUE(runHostBlocks({}).empty());
    EXPECT_FALSE((bool)panel->getProperty(Ids::panelMidiPauseOut));

    panel->sendSnapshot();
    pumpInputThreads(400);
    EXPECT_EQ(count_equal(takeSendsAfterDelivery(), juce::MidiMessage::controllerEvent(1, 20, 33)), 1);
}

TEST_F(PatchFile, output_stays_paused_if_it_was)
{
    open();
    panel->setProperty(Ids::panelMidiPauseOut, true);
    load(patch(R"("cc":33)"));
    EXPECT_EQ(value("cc"), 33);
    EXPECT_TRUE((bool)panel->getProperty(Ids::panelMidiPauseOut));
}

TEST_F(PatchFile, wrong_panel_is_refused)
{
    open();
    load(patch(R"("cc":33)", "AnotherUID"));
    EXPECT_EQ(value("cc"), 0);
    ASSERT_EQ(alerts.size(), 2);
    EXPECT_TRUE(alerts[1].message.contains("AnotherUID")) << alerts[1].message;
    EXPECT_TRUE(alerts[1].message.contains("SnapTestUID1")) << alerts[1].message;
}

TEST_F(PatchFile, bad_files_are_refused)
{
    open();
    for (const char *text : {"", "not json", "[1,2]", "{}", R"({"patch":5})"})
    {
        load(text);
        EXPECT_EQ(alerts.size(), 2) << text;
    }
    EXPECT_EQ(value("cc"), 0);
    EXPECT_FALSE((bool)panel->getProperty(Ids::panelMidiPauseOut));
}

TEST_F(PatchFile, unknown_names_and_wrong_types_are_reported)
{
    open();
    load(patch(R"("gone":1,"cc-last":"high","cc":33)"));
    EXPECT_EQ(value("cc"), 33);
    EXPECT_EQ(value("cc-last"), 0);
    ASSERT_EQ(alerts.size(), 2);
    EXPECT_TRUE(alerts[1].message.contains("gone, cc-last")) << alerts[1].message;
}

TEST_F(PatchFile, cancel_changes_nothing)
{
    open();
    pressed = 0;
    load(patch(R"("cc":33)"));
    pressed = 1;
    answer = juce::File();
    loadAnswer();
    panel->savePatchToJSON();
    pumpInputThreads(100);
    EXPECT_EQ(value("cc"), 0);
}

// "my.sound" is not a .json file: it becomes my.sound.json, and an existing one is asked about.
TEST_F(PatchFile, extension_is_added_with_the_overwrite_question)
{
    open();
    const auto wanted = tempFile(".json");
    wanted.replaceWithText("old");
    answer = juce::File(wanted.getFullPathName().upToLastOccurrenceOf(".json", false, false));
    pressed = 0;
    panel->savePatchToJSON();
    pumpInputThreads(100);
    EXPECT_EQ(alerts.size(), 1);
    EXPECT_EQ(wanted.loadFileAsString(), "old");
    pressed = 1;
    panel->savePatchToJSON();
    pumpInputThreads(100);
    EXPECT_TRUE(juce::JSON::parse(wanted).isObject());
}

// Neither property is written into a panel that doesn't use it.
TEST_F(PatchFile, panel_file_does_not_grow)
{
    open();
    for (auto *m : panel->getModulators())
        EXPECT_FALSE(m->hasProperty(Ids::modulatorValueSaveToFile)) << m->getName();
}

TEST_F(PatchFile, lua_methods_open_the_dialogs)
{
    open();
    answer = tempFile(".json");
    ASSERT_TRUE(runLua("panel:savePatchToJSON()"));
    pumpInputThreads(100);
    EXPECT_TRUE(juce::JSON::parse(answer).isObject());
    setValue("cc", 50);
    ASSERT_TRUE(runLua("panel:loadPatchFromJSON()"));
    pumpInputThreads(200);
    EXPECT_EQ(value("cc"), 0);
}

// Not only a click: a value from MIDI, Lua or the host turns the other buttons of the group off too.
TEST_F(SnapshotPanel, radio_group_keeps_one_button_on)
{
    open();
    auto on = [this](const char *name) { return panel->getModulator(name)->getComponent()->getToggleState(); };
    setValue("radio-b", 1);
    EXPECT_TRUE(on("radio-b"));
    setValue("radio-a", 1);
    EXPECT_TRUE(on("radio-a"));
    EXPECT_FALSE(on("radio-b"));
    EXPECT_EQ(value("radio-b"), 0);
    setValue("radio-b", 1);
    EXPECT_TRUE(on("radio-b"));
    EXPECT_FALSE(on("radio-a"));
}

// --- snapshot files ------------------------------------------------------------------------------

class SnapshotFile : public PanelDialogs
{
    protected:
        const juce::String values = "b0 14 0b, b0 15 04, b0 63 02, b0 62 2c, b0 06 02, b0 26 2c, "
                                    "f0 41 10 05 f7, b0 19 01, b0 1a 63";

        void setValues()
        {
            setValue("cc", 11);
            setValue("decimal", 4);
            setValue("nrpn", 300);
            setValue("sysex", 5);
            setValue("radio-b", 1);
            setValue("cc-last", 99);
            takeSendsAfterDelivery(100);
        }

        void saveTo(const juce::String &extension)
        {
            answer = tempFile(extension);
            panel->saveSnapshotToFile();
            pumpInputThreads(100);
        }

        void loadAnswer(int milliseconds = 500)
        {
            alerts.clear();
            panel->loadSnapshotFromFile();
            pumpInputThreads(milliseconds);
        }
};

TEST_F(SnapshotFile, has_the_messages_of_send_snapshot)
{
    open();
    setValues();
    for (const char *extension : {".syx", ".mid"})
    {
        saveTo(extension);
        EXPECT_EQ(hex(CtrlrPanelMIDISnapshot::readFile(answer)), values) << extension;
        saveTo(extension); // over a file: no rest of the old one
        const auto size = answer.getSize();
        panel->saveSnapshotToFile();
        pumpInputThreads(100);
        EXPECT_EQ(answer.getSize(), size) << extension;
    }
    EXPECT_TRUE(luaIsNil("preCount")) << "nothing is sent, so the method for sending isn't run";
}

// The whole panel comes back, SysEx, CC and NRPN, and the synth gets each message once.
TEST_F(SnapshotFile, load_sends_it_and_sets_the_controls)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "needs the mock MIDI devices";
    open();
    panel->setProperty(Ids::panelMidiThruD2D, true); // must not double what is sent
    for (const char *extension : {".syx", ".mid"})
    {
        setValues();
        saveTo(extension);
        for (const char *name : {"cc", "decimal", "nrpn", "sysex", "cc-last"})
            setValue(name, 1);
        setValue("radio-a", 1);
        ASSERT_FALSE(panel->getModulator("radio-b")->getComponent()->getToggleState());
        takeSendsAfterDelivery();
        ASSERT_TRUE(runLua("receivedCount = 0"));

        loadAnswer();
        EXPECT_EQ(hex(takeSendsAfterDelivery()), values) << extension;
        EXPECT_EQ(value("cc"), 11) << extension;
        EXPECT_EQ(value("decimal"), 4) << extension;
        EXPECT_EQ(value("nrpn"), 300) << extension;
        EXPECT_EQ(value("sysex"), 5) << extension;
        EXPECT_EQ(value("cc-last"), 99) << extension;
        EXPECT_TRUE(panel->getModulator("radio-b")->getComponent()->getToggleState()) << extension;
        EXPECT_FALSE(panel->getModulator("radio-a")->getComponent()->getToggleState()) << extension;
        EXPECT_EQ(luaNumber("receivedCount"), 9) << extension;
        EXPECT_TRUE(alerts.isEmpty());
    }
}

TEST_F(SnapshotFile, load_and_a_patch_load_reach_the_host)
{
    struct Host : public juce::AudioProcessorListener
    {
            std::atomic<int> changes { 0 };
            std::atomic<float> value { -1.0f };
            void audioProcessorParameterChanged(juce::AudioProcessor *, int index, float newValue) override
            {
                if (index == 0)
                {
                    ++changes;
                    value = newValue;
                }
            }
            void audioProcessorChanged(juce::AudioProcessor *, const ChangeDetails &) override {}
    } host;

    open();
    ASSERT_EQ(panel->getModulator("cc")->getVstIndex(), 0);
    panel->getModulator("cc")->setProperty(Ids::modulatorVstExported, true);
    setValues();
    saveTo(".syx");
    const auto patch = CtrlrPanelPatchFile::toJson(*panel);
    processor->addListener(&host);

    setValue("cc", 1);
    host.changes = 0;
    loadAnswer();
    // A busy machine can need longer than loadAnswer() waits
    for (int i = 0; i < 40 && host.changes == 0; ++i)
        pumpInputThreads(50);
    EXPECT_EQ(host.changes, 1);
    EXPECT_NEAR(host.value, 11 / 127.0f, 0.001f);

    setValue("cc", 1);
    host.changes = 0;
    CtrlrPanelPatchFile::apply(patch, *panel);
    pumpInputThreads(100);
    EXPECT_EQ(host.changes, 1);
    EXPECT_NEAR(host.value, 11 / 127.0f, 0.001f);
    processor->removeListener(&host);
}

TEST_F(SnapshotFile, load_keeps_to_the_snapshot_delay)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "needs the mock MIDI devices";
    open();
    setValues();
    saveTo(".syx");
    takeSendsAfterDelivery();
    panel->setProperty(Ids::panelMidiSnapshotDelay, 200);

    // The time of the whole load: a busy machine can make it longer, never shorter
    const auto start = juce::Time::getMillisecondCounter();
    loadAnswer(100);
    size_t sent = 0;
    while ((sent += takeSendsAfterDelivery(0).size()) < 9 && juce::Time::getMillisecondCounter() - start < 20000)
        pumpInputThreads(25);
    EXPECT_EQ(sent, 9u);
    EXPECT_GE(juce::Time::getMillisecondCounter() - start, 1500u) << "8 delays of 200 ms";
}

TEST_F(SnapshotFile, closing_the_panel_ends_a_load)
{
    open();
    setValues();
    saveTo(".syx");
    panel->setProperty(Ids::panelMidiSnapshotDelay, 5000);
    loadAnswer(150);
    const auto start = juce::Time::getMillisecondCounter();
    appEditor.reset();
    panel = nullptr;
    processor.reset();
    EXPECT_LT(juce::Time::getMillisecondCounter() - start, 4000u);
}

// Closing a panel deletes its modulators before the panel itself.
TEST_F(SnapshotFile, deleting_a_modulator_ends_a_load)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "needs the mock MIDI devices";
    open();
    setValues();
    saveTo(".syx");
    takeSendsAfterDelivery();
    panel->setProperty(Ids::panelMidiSnapshotDelay, 500); // long, so that a busy machine can't finish the load first
    loadAnswer(250);
    ASSERT_TRUE(panel->getSnapshot().isThreadRunning());
    panel->removeModulator(panel->getModulator("cc-last"));
    EXPECT_FALSE(panel->getSnapshot().isThreadRunning());
    EXPECT_LT(takeSendsAfterDelivery().size(), 9u);
    pumpInputThreads(1200);
    EXPECT_TRUE(takeSendsAfterDelivery().empty());
}

TEST_F(SnapshotFile, file_without_midi_is_reported)
{
    open();
    for (const char *extension : {".syx", ".mid"})
    {
        answer = tempFile(extension);
        answer.replaceWithText("not MIDI");
        loadAnswer();
        EXPECT_EQ(alerts.size(), 1) << extension;
    }
}

// Whole messages only: stray data, a SysEx without its end and a cut message are left out.
TEST_F(SnapshotFile, damaged_syx)
{
    const auto file = tempFile(".syx");
    const juce::uint8 bytes[] = {0x12, 0xf0, 0x41, 0x05, 0xf0, 0x41, 0xf7, 0x33, 0xc0, 0x05, 0xf8, 0xb0, 0x07, 0x40, 0xb0, 0x07};
    ASSERT_TRUE(file.replaceWithData(bytes, sizeof(bytes)));
    EXPECT_EQ(hex(CtrlrPanelMIDISnapshot::readFile(file)), "f0 41 f7, c0 05, b0 07 40");
}

// --- the Flag Matrix tab -------------------------------------------------------------------------

class FlagMatrix : public SnapshotPanel
{
    protected:
        std::unique_ptr<CtrlrPanelModulatorMatrix> matrix;
        using Matrix = CtrlrPanelModulatorMatrix;

        void openMatrix()
        {
            open();
            matrix = std::make_unique<CtrlrPanelModulatorMatrix>(*panel->getEditor());
            matrix->setSize(284, 400);
            matrix->setVisible(true);
        }

        void TearDown() override
        {
            matrix.reset();
            SnapshotPanel::TearDown();
        }

        CtrlrModulator &m(const char *name)
        {
            return *panel->getModulator(name);
        }

        // The box in the row of a modulator, as the table makes it.
        std::unique_ptr<juce::ToggleButton> box(const char *name, int column)
        {
            const int row = matrix->getListedNames().indexOf(name);
            return std::unique_ptr<juce::ToggleButton>(
                dynamic_cast<juce::ToggleButton *>(matrix->refreshComponentForCell(row, column, false, nullptr)));
        }
};

TEST_F(FlagMatrix, boxes_show_and_set_the_flags)
{
    openMatrix();
    EXPECT_EQ(matrix->getNumRows(), 11);
    EXPECT_TRUE(box("excluded", Matrix::excludeColumn)->getToggleState());
    EXPECT_FALSE(box("cc", Matrix::excludeColumn)->getToggleState());
    EXPECT_TRUE(box("cc", Matrix::saveColumn)->getToggleState()) << "on without the property";

    box("cc", Matrix::saveColumn)->setToggleState(false, juce::sendNotificationSync);
    EXPECT_TRUE(m("cc").hasProperty(Ids::modulatorValueSaveToFile));
    EXPECT_FALSE((bool)m("cc").getProperty(Ids::modulatorValueSaveToFile));
    box("cc", Matrix::saveColumn)->setToggleState(true, juce::sendNotificationSync);
    EXPECT_FALSE(m("cc").hasProperty(Ids::modulatorValueSaveToFile)) << "on is not written";
}

TEST_F(FlagMatrix, static_excludes_from_snapshots_in_a_row_and_in_a_batch)
{
    openMatrix();
    Matrix::setFlag(m("cc"), Matrix::staticColumn, true);
    EXPECT_TRUE((bool)m("cc").getProperty(Ids::modulatorIsStatic));
    EXPECT_TRUE((bool)m("cc").getProperty(Ids::modulatorExcludeFromSnapshot));
    EXPECT_FALSE(box("cc", Matrix::excludeColumn)->isEnabled());

    matrix->setFilter("nrpn");
    ASSERT_EQ(matrix->getListedNames().joinIntoString(","), "nrpn");
    matrix->toggleAll(Matrix::staticColumn);
    EXPECT_TRUE((bool)m("nrpn").getProperty(Ids::modulatorExcludeFromSnapshot));
    EXPECT_FALSE((bool)m("sysex").getProperty(Ids::modulatorIsStatic)) << "not in the list";
}

// All on first, then all off; a label or another static modulator doesn't lose its static flag.
TEST_F(FlagMatrix, all_button_of_exclude)
{
    openMatrix();
    matrix->toggleAll(Matrix::excludeColumn);
    EXPECT_TRUE((bool)m("cc").getProperty(Ids::modulatorExcludeFromSnapshot));
    matrix->toggleAll(Matrix::excludeColumn);
    EXPECT_FALSE((bool)m("cc").getProperty(Ids::modulatorExcludeFromSnapshot));
    EXPECT_FALSE((bool)m("excluded").getProperty(Ids::modulatorExcludeFromSnapshot));
    EXPECT_TRUE((bool)m("label").getProperty(Ids::modulatorIsStatic));
    EXPECT_TRUE((bool)m("static").getProperty(Ids::modulatorIsStatic));
}

// One Undo takes back one click, also of an All button.
TEST_F(FlagMatrix, undo)
{
    openMatrix();
    box("cc", Matrix::staticColumn)->setToggleState(true, juce::sendNotificationSync);
    matrix->toggleAll(Matrix::saveColumn);
    EXPECT_FALSE(Matrix::getFlag(m("nrpn"), Matrix::saveColumn));

    panel->undo();
    EXPECT_TRUE(Matrix::getFlag(m("nrpn"), Matrix::saveColumn));
    EXPECT_TRUE(Matrix::getFlag(m("cc"), Matrix::staticColumn));
    panel->undo();
    EXPECT_FALSE(Matrix::getFlag(m("cc"), Matrix::staticColumn));
    EXPECT_FALSE(Matrix::getFlag(m("cc"), Matrix::excludeColumn));
    panel->redo();
    EXPECT_TRUE(Matrix::getFlag(m("cc"), Matrix::staticColumn));
}

TEST_F(FlagMatrix, deleted_modulator_leaves_the_list)
{
    openMatrix();
    auto cc = box("cc", Matrix::staticColumn);
    panel->removeModulator(panel->getModulator("cc"));
    cc->setToggleState(true, juce::sendNotificationSync); // before the table knows: must not crash
    EXPECT_FALSE(matrix->getListedNames().contains("cc"));
    pumpInputThreads(100);
    EXPECT_EQ(matrix->getNumRows(), 10);
}

TEST_F(FlagMatrix, tab_is_in_the_panel_properties)
{
    openMatrix();
    juce::Image image(juce::Image::ARGB, 284, 400, true);
    juce::Graphics g(image);
    matrix->paintEntireComponent(g, false); // draws every visible cell

    CtrlrPanelProperties properties(*panel->getEditor());
    juce::TabbedComponent *tabs = nullptr;
    for (auto *c : properties.getChildren())
        if (auto *t = dynamic_cast<juce::TabbedComponent *>(c))
            tabs = t;
    ASSERT_NE(tabs, nullptr);
    EXPECT_TRUE(tabs->getTabNames().contains("Flag Matrix"));
}

// --- internal functions of a button --------------------------------------------------------------

class InternalFunctions : public SnapshotPanel
{
};

TEST_F(InternalFunctions, send_snapshot_sends_the_panel_of_the_button)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "needs the mock MIDI devices";
    open();
    auto *first = panel;
    setValue("cc", 11);
    appEditor.reset();
    open(); // a second panel, now the active one
    ASSERT_NE(panel, first);
    setValue("cc", 22);
    ASSERT_EQ(processor->getManager().getActivePanel(), panel);
    takeSendsAfterDelivery();

    auto *button = first->getModulator("button")->getComponent();
    button->setProperty(Ids::componentInternalFunction, SendSnapshot);
    EXPECT_TRUE(button->isInternal());
    first->performInternalComponentFunction(button);
    pumpInputThreads(400);
    const auto sent = takeSendsAfterDelivery();
    EXPECT_EQ(count_equal(sent, juce::MidiMessage::controllerEvent(1, 20, 11)), 1);
    EXPECT_EQ(count_equal(sent, juce::MidiMessage::controllerEvent(1, 20, 22)), 0);
}

// The property editor offers what the enum has.
TEST_F(InternalFunctions, are_in_the_list_of_the_property)
{
    int size = 0;
    const char *data = BinaryData::getNamedResource("CtrlrIDs_xml", size);
    const auto xml = juce::String::fromUTF8(data, size);
    EXPECT_TRUE(xml.contains("About CtrlrX=" + juce::String((int)AboutBox)));
    EXPECT_TRUE(xml.contains("Send Snapshot=" + juce::String((int)SendSnapshot)));
}

// --- the items in the menus ----------------------------------------------------------------------

TEST_F(RestrictedMenu, menu_bar_has_no_edit_menu)
{
    open(true);
    EXPECT_EQ(appEditor->getMenuBarNames().joinIntoString(","), "File,View,MIDI,Programs,Tools,Help");
    appEditor.reset();
    open(true, {{"uiPanelProgramsMenuHideOnExport", "1"}});
    EXPECT_EQ(appEditor->getMenuBarNames().joinIntoString(","), "File,View,MIDI,Tools,Help");
}

// A panel made before the property keeps its File menu; the property switches the items on.
TEST_F(RestrictedMenu, patch_items_follow_the_property)
{
    for (const bool restricted : {false, true})
    {
        open(restricted);
        EXPECT_FALSE(itemTexts(menu("File")).joinIntoString(",").contains("Patch")) << "a panel without the property";
        panel->getEditor()->setProperty(Ids::uiPanelPatchSaveMenu, true);
        EXPECT_TRUE(itemTexts(menu("File")).joinIntoString(",").contains("Save Current Patch to File...,Load Patch from File..."));
        appEditor.reset();
    }
}

TEST_F(RestrictedMenu, new_panel_shows_the_patch_items)
{
    open();
    auto *created = processor->getManager().addPanel(juce::ValueTree());
    ASSERT_NE(created, nullptr);
    EXPECT_TRUE((bool)created->getEditor()->getProperty(Ids::uiPanelPatchSaveMenu));
}

// The tests run as a plugin does: there the item did nothing.
TEST_F(RestrictedMenu, plugin_has_no_save_state_item)
{
    open();
    ASSERT_FALSE(juce::JUCEApplication::isStandaloneApp());
    EXPECT_FALSE(itemTexts(menu("File")).contains("Save CTRLR State"));
}

TEST_F(RestrictedMenu, programs_menu)
{
    open(true);
    EXPECT_TRUE(itemTexts(menu("Programs")).joinIntoString(",").startsWith("Send Snapshot,Save Snapshot...,Load Snapshot...,Snapshot Delay..."))
        << itemTexts(menu("Programs")).joinIntoString(",");
}

class DelayDialog : public PanelDialogs
{
    protected:
        juce::String typed;

        void enter(CtrlrEditor::CommandIDs command, const juce::String &text)
        {
            typed = text;
            AW::testAnswer() = [this](const AW::Request &request) {
                dynamic_cast<juce::AlertWindow *>(request.window)->getTextEditor("delay")->setText(typed);
                return pressed;
            };
            appEditor->perform(juce::ApplicationCommandTarget::InvocationInfo(command));
            pumpInputThreads(100);
        }
};

TEST_F(DelayDialog, sets_the_property_within_its_range)
{
    open();
    enter(CtrlrEditor::doSetSnapshotDelay, "120");
    EXPECT_EQ((int)panel->getProperty(Ids::panelMidiSnapshotDelay), 120);
    enter(CtrlrEditor::doSetSnapshotDelay, "99999");
    EXPECT_EQ((int)panel->getProperty(Ids::panelMidiSnapshotDelay), 20000);
    enter(CtrlrEditor::doSetGlobalMidiDelay, "9000");
    EXPECT_EQ((int)panel->getProperty(Ids::panelMidiGlobalDelay), 5000);
    enter(CtrlrEditor::doSetGlobalMidiDelay, "");
    EXPECT_EQ((int)panel->getProperty(Ids::panelMidiGlobalDelay), 5000);
    pressed = 0;
    enter(CtrlrEditor::doSetGlobalMidiDelay, "10");
    EXPECT_EQ((int)panel->getProperty(Ids::panelMidiGlobalDelay), 5000);
}
