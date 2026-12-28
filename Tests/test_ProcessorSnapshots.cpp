#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"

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
    juce::StringArray sent;
    for (const auto &m : takeSendsAfterDelivery())
        sent.add(juce::String::toHexString(m.getRawData(), m.getRawDataSize()));
    EXPECT_EQ(sent.joinIntoString(", "), "b0 14 0b, b0 15 00, b0 63 02, b0 62 2c, b0 06 02, b0 26 2c, "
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
