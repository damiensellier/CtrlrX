#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrDocumentPanel.h"
#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrLog.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrWindowManagers/CtrlrChildWindowContent.h"
#include "CtrlrWindowManagers/CtrlrManagerWindowManager.h"

/**
 * Tools > MIDI Monitor: the two panes, their right-click menu, the filter menu, the device names
 * in the titles and the colours. The tests find the parts by component name and menu text.
 */

namespace {
double luminance(juce::Colour c)
{
    const auto linear = [](float v) { return v <= 0.03928f ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * linear(c.getFloatRed()) + 0.7152 * linear(c.getFloatGreen()) + 0.0722 * linear(c.getFloatBlue());
}

// The contrast ratio of WCAG 2: 1 = the same brightness, 21 = black on white.
double contrast(juce::Colour a, juce::Colour b)
{
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// The ID of the menu item with this text, 0 if there is none.
int itemId(const juce::PopupMenu &menu, const juce::String &text)
{
    for (juce::PopupMenu::MenuItemIterator i(menu); i.next();)
        if (i.getItem().text == text)
            return i.getItem().itemID;
    return 0;
}

const juce::MidiMessage noteOn = juce::MidiMessage::noteOn(1, 60, (juce::uint8)100);
const juce::MidiMessage controller = juce::MidiMessage::controllerEvent(1, 7, 64);
} // namespace

class MidiMonitor : public LuaPanel
{
    protected:
        static constexpr int filterMenu = 2;
        std::unique_ptr<CtrlrEditor> appEditor;
        CtrlrChildWindowContent *monitor = nullptr;

        CtrlrManager &manager()
        {
            return processor->getManager();
        }

        void SetUp() override
        {
            LuaPanel::SetUp();
            allowAndRecordDeviceSends();
            appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
            ASSERT_NE(appEditor, nullptr);
        }

        void TearDown() override
        {
            if (processor != nullptr && monitor != nullptr)
                manager().getWindowManager().hide(CtrlrManagerWindowManager::MidiMonWindow);
            monitor = nullptr;
            appEditor.reset();
            LuaPanel::TearDown();
        }

        void openMonitor()
        {
            manager().getWindowManager().show(CtrlrManagerWindowManager::MidiMonWindow);
            pumpInputThreads(50);
            monitor = dynamic_cast<CtrlrChildWindowContent *>(
                manager().getWindowManager().getContent(CtrlrManagerWindowManager::MidiMonWindow));
            ASSERT_NE(monitor, nullptr);
            ASSERT_NE(pane("inMon"), nullptr);
            ASSERT_NE(pane("outMon"), nullptr);
        }

        template <typename T> T *child(const juce::String &name)
        {
            for (auto *c : monitor->getChildren())
                if (c->getName() == name)
                    return dynamic_cast<T *>(c);
            return nullptr;
        }

        juce::CodeEditorComponent *pane(const juce::String &name)
        {
            return child<juce::CodeEditorComponent>(name);
        }
        juce::String text(const juce::String &name)
        {
            return pane(name)->getDocument().getAllContent();
        }
        juce::String title(const juce::String &name)
        {
            return child<juce::Label>(name)->getText();
        }

        void log(const juce::MidiMessage &message, CtrlrLog::LogLevel level)
        {
            manager().getCtrlrLog().logMessage("device", message, 0.0, level);
            pumpInputThreads(50);
        }

        void chooseFilter(const juce::String &itemText)
        {
            const int id = itemId(monitor->getMenuForIndex(filterMenu, "Filter"), itemText);
            ASSERT_NE(id, 0) << "no menu item " << itemText;
            monitor->menuItemSelected(id, filterMenu);
        }

        CtrlrPanel *loadPanelWithDevices(const juce::String &input, const juce::String &output)
        {
            auto *p = loadPanel("fixture_modulator_list.panel");
            if (p != nullptr)
                setDevices(*p, input, output);
            return p;
        }

        // Names of devices that don't exist: the panel only shows that it can't open them.
        void setDevices(CtrlrPanel &p, const juce::String &input, const juce::String &output)
        {
            p.setProperty(Ids::panelMidiInputDevice, input);
            p.setProperty(Ids::panelMidiOutputDevice, output);
            pumpInputThreads(50);
        }
};

// With the options of a new installation: nothing in the View menu was changed.
TEST_F(MidiMonitor, messages_show_in_their_pane)
{
    ASSERT_NO_FATAL_FAILURE(openMonitor());
    log(noteOn, CtrlrLog::MidiIn);
    EXPECT_TRUE(text("inMon").isNotEmpty());
    EXPECT_TRUE(text("outMon").isEmpty());
    log(controller, CtrlrLog::MidiOut);
    EXPECT_TRUE(text("outMon").isNotEmpty());
    EXPECT_EQ(pane("inMon")->getDocument().getNumLines(), 2); // one message and the empty last line
}

TEST_F(MidiMonitor, clear_empties_only_its_pane)
{
    ASSERT_NO_FATAL_FAILURE(openMonitor());
    log(noteOn, CtrlrLog::MidiIn);
    log(noteOn, CtrlrLog::MidiOut);

    juce::PopupMenu menu;
    pane("inMon")->addPopupMenuItems(menu, nullptr);
    EXPECT_NE(itemId(menu, "Copy"), 0) << "the standard items stay";
    const int clear = itemId(menu, "Clear");
    ASSERT_NE(clear, 0);
    pane("inMon")->performPopupMenuAction(clear);
    EXPECT_TRUE(text("inMon").isEmpty());
    EXPECT_TRUE(text("outMon").isNotEmpty());

    log(controller, CtrlrLog::MidiIn);
    EXPECT_TRUE(text("inMon").isNotEmpty()) << "the pane still works after Clear";
}

TEST_F(MidiMonitor, deselect_all_filters)
{
    ASSERT_NO_FATAL_FAILURE(openMonitor());
    ASSERT_NO_FATAL_FAILURE(chooseFilter("Deselect All"));

    int types = 0;
    const auto menu = monitor->getMenuForIndex(filterMenu, "Filter");
    for (juce::PopupMenu::MenuItemIterator i(menu); i.next();) {
        types += i.getItem().itemID != 0 ? 1 : 0;
        EXPECT_FALSE(i.getItem().isTicked) << i.getItem().text;
    }
    EXPECT_EQ(types, 12); // ten types, Select All, Deselect All

    const juce::uint8 sysex[] = {0x41, 0x10};
    for (const auto &m :
         {noteOn, juce::MidiMessage::noteOff(1, 60), juce::MidiMessage::aftertouchChange(1, 60, 5), controller,
          juce::MidiMessage::programChange(1, 3), juce::MidiMessage::createSysExMessage(sysex, 2),
          juce::MidiMessage::channelPressureChange(1, 9), juce::MidiMessage::pitchWheel(1, 100),
          juce::MidiMessage(0xfe), juce::MidiMessage::midiClock()})
        log(m, CtrlrLog::MidiIn);
    EXPECT_EQ(text("inMon"), juce::String());

    // One type on again: only that one shows
    ASSERT_NO_FATAL_FAILURE(chooseFilter("Control"));
    log(noteOn, CtrlrLog::MidiIn);
    EXPECT_TRUE(text("inMon").isEmpty());
    log(controller, CtrlrLog::MidiIn);
    EXPECT_TRUE(text("inMon").isNotEmpty());

    ASSERT_NO_FATAL_FAILURE(chooseFilter("Select All"));
    log(noteOn, CtrlrLog::MidiIn);
    EXPECT_EQ(pane("inMon")->getDocument().getNumLines(), 3);
}

TEST_F(MidiMonitor, titles_name_the_devices_and_follow_a_change)
{
    panel = loadPanelWithDevices("Keys", "Synth");
    ASSERT_NE(panel, nullptr);
    ASSERT_NO_FATAL_FAILURE(openMonitor());
    EXPECT_EQ(title("inLabel"), "MIDI IN (Keys)");
    EXPECT_EQ(title("outLabel"), "MIDI OUT (Synth)");

    setDevices(*panel, "Pads", "");
    EXPECT_EQ(title("inLabel"), "MIDI IN (Pads)");
    EXPECT_EQ(title("outLabel"), "MIDI OUT (-- None)");
}

TEST_F(MidiMonitor, titles_follow_the_active_panel)
{
    ASSERT_NO_FATAL_FAILURE(openMonitor());
    EXPECT_EQ(title("inLabel"), "MIDI IN (-- None)") << "no panel";

    auto *first = loadPanelWithDevices("Keys", "Synth");
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(title("inLabel"), "MIDI IN (Keys)");

    auto *second = loadPanelWithDevices("Pads", "Drums");
    ASSERT_NE(second, nullptr);
    ASSERT_EQ(manager().getActivePanel(), second);
    EXPECT_EQ(title("inLabel"), "MIDI IN (Pads)");
    EXPECT_EQ(title("outLabel"), "MIDI OUT (Drums)");

    // Another panel tab
    manager().getCtrlrDocumentPanel().setActiveDocument(first->getEditor());
    pumpInputThreads(50);
    EXPECT_EQ(title("inLabel"), "MIDI IN (Keys)");
    EXPECT_EQ(title("outLabel"), "MIDI OUT (Synth)");

    // The device of a panel that is not the active one
    setDevices(*second, "Other", "Other");
    EXPECT_EQ(title("inLabel"), "MIDI IN (Keys)");

    // The active panel closes
    manager().removePanel(first->getEditor());
    pumpInputThreads(50);
    EXPECT_EQ(title("inLabel"), "MIDI IN (Other)");
    manager().removePanel(second->getEditor());
    pumpInputThreads(50);
    EXPECT_EQ(title("inLabel"), "MIDI IN (-- None)");
}

TEST_F(MidiMonitor, new_messages_keep_the_selection)
{
    ASSERT_NO_FATAL_FAILURE(openMonitor());
    log(noteOn, CtrlrLog::MidiIn);
    log(noteOn, CtrlrLog::MidiIn);
    auto *in = pane("inMon");
    const auto before = text("inMon");

    // Text selected to copy it
    const auto &document = in->getDocument();
    in->selectRegion(juce::CodeDocument::Position(document, 0, 0), juce::CodeDocument::Position(document, 0, 4));
    const auto selected = in->getTextInRange(in->getHighlightedRegion());
    ASSERT_EQ(selected.length(), 4);
    log(controller, CtrlrLog::MidiIn);
    EXPECT_TRUE(text("inMon").startsWith(before)) << text("inMon");
    EXPECT_EQ(in->getTextInRange(in->getHighlightedRegion()), selected);

    // A click into the text: the next message is still the last line, and the view follows it
    in->moveCaretToTop(false);
    const auto three = text("inMon");
    log(noteOn, CtrlrLog::MidiIn);
    EXPECT_TRUE(text("inMon").startsWith(three)) << text("inMon");
    EXPECT_EQ(in->getCaretPos().getPosition(), document.getNumCharacters());
}

// The window goes with the manager, after the panels and the manager's own tree.
TEST_F(MidiMonitor, closes_with_the_app)
{
    panel = loadPanelWithDevices("Keys", "Synth");
    ASSERT_NE(panel, nullptr);
    ASSERT_NO_FATAL_FAILURE(openMonitor());
    log(noteOn, CtrlrLog::MidiIn);
    panel->setProperty(Ids::panelMidiInputDevice, "Pads"); // its message is still waiting
    monitor = nullptr;                                     // TearDown() leaves the window open
}

class MidiMonitorTheme : public MidiMonitor, public testing::WithParamInterface<const char *>
{
};

TEST_P(MidiMonitorTheme, text_can_be_read)
{
    panel = loadPanel("fixture_modulator_list.panel");
    ASSERT_NE(panel, nullptr);
    panel->getEditor()->setProperty(Ids::uiPanelLookAndFeel, juce::String(GetParam()));
    pumpInputThreads(50);
    ASSERT_NO_FATAL_FAILURE(openMonitor());

    using Editor = juce::CodeEditorComponent;
    for (const auto *name : {"inMon", "outMon"}) {
        auto &p = *pane(name);
        const auto background = p.findColour(Editor::backgroundColourId);
        const auto margin = background.overlaidWith(p.findColour(Editor::lineNumberBackgroundId));
        const auto selection = background.overlaidWith(p.findColour(Editor::highlightColourId));
        const auto textColour = p.findColour(Editor::defaultTextColourId);
        EXPECT_GE(contrast(background.overlaidWith(textColour), background), 4.5) << name;
        EXPECT_GE(contrast(selection.overlaidWith(textColour), selection), 4.5) << name << " selected";
        EXPECT_GE(contrast(margin.overlaidWith(p.findColour(Editor::lineNumberTextId)), margin), 4.5)
            << name << " margin";
        EXPECT_GE(contrast(p.findColour(juce::CaretComponent::caretColourId), background), 4.5) << name << " caret";
    }
    for (const auto *name : {"inLabel", "outLabel"}) {
        auto &l = *child<juce::Label>(name);
        EXPECT_GE(contrast(l.findColour(juce::Label::textColourId), l.findColour(juce::Label::backgroundColourId)), 4.5)
            << name;
    }
}

INSTANTIATE_TEST_SUITE_P(Themes, MidiMonitorTheme,
                         testing::Values("V4 Light", "V4 Grey", "V4 Dark", "V4 Midnight", "V4 JetBlack", "V3"));
