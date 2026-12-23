#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrApplicationWindow/CtrlrSettings.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrIDManager.h"
#include "CtrlrIDsKnown.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel/CtrlrPanelComponentProperties.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPropertyEditors/CtrlrPropertyComponent.h"

/**
 * The editor's own UI: the rows of the property panel (the highlight of the key rows, the
 * selection in a text field, the SysEx formula field), Tools > Remove property, the Preferences
 * window and File > Open.
 */

namespace {
template <typename T> void findChildren(juce::Component &parent, juce::Array<T *> &found)
{
    for (auto *child : parent.getChildren()) {
        if (auto *c = dynamic_cast<T *>(child))
            found.add(c);
        findChildren<T>(*child, found);
    }
}

template <typename T> T *findChild(juce::Component &parent)
{
    juce::Array<T *> found;
    findChildren(parent, found);
    return found.isEmpty() ? nullptr : found.getFirst();
}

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

const char *const themes[] = {"V4 Light",    "V4 Grey",      "V4 Dark",     "V4 Midnight", "V4 JetBlack",    "V4 YamDX",
                              "V4 AkAPC",    "V4 AkMPC",     "V4 LexiBlue", "V4 KurzGreen", "V4 KorGrey",    "V4 KorGold",
                              "V4 ArturOrange", "V4 AiraGreen", "V3",       "V2",           "V1"};
} // namespace

class PropertyRows : public LuaPanel
{
    protected:
        std::unique_ptr<CtrlrEditor> appEditor;
        CtrlrPanelComponentProperties *properties = nullptr;

        void SetUp() override
        {
            LuaPanel::SetUp();
            appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
            ASSERT_NE(appEditor, nullptr);
        }

        void TearDown() override
        {
            properties = nullptr;
            appEditor.reset();
            LuaPanel::TearDown();
        }

        // Load the panel in `theme` and show the properties of the modulator "cutoff".
        void showProperties(const juce::String &theme = "V4 Light")
        {
            if (panel == nullptr)
                ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
            panel->getEditor()->setProperty(Ids::uiPanelLookAndFeel, theme);
            panel->getEditor()->getSelection()->deselectAll();
            pumpInputThreads(50);
            panel->getEditor()->getSelection()->selectOnly(panel->getModulator("cutoff")->getComponent());
            pumpInputThreads(50);
            properties = findChild<CtrlrPanelComponentProperties>(*panel->getEditor());
            ASSERT_NE(properties, nullptr);
            properties->refreshAll();
        }

        // The modulator's row (not a row of the same name in another section).
        CtrlrPropertyComponent *row(const juce::Identifier &property)
        {
            juce::Array<CtrlrPropertyComponent *> rows;
            findChildren(*properties, rows);
            for (auto *r : rows)
                if (r->getPropertyName() == property.toString())
                    return r;
            return nullptr;
        }

        // The colour drawn at the label's bottom right, where no text is. The property panel is
        // made high enough to show all rows: a row scrolled away is not drawn.
        juce::Colour drawnRowColour(CtrlrPropertyComponent &r)
        {
            properties->setSize(400, 8000);
            const auto area = properties->getLocalArea(&r, r.getLocalBounds());
            const int x = area.getX() + r.getLookAndFeel().getPropertyComponentContentPosition(r).getX() - 4;
            const auto image = properties->createComponentSnapshot(area, true, 1.0f);
            return image.getPixelAt(x - area.getX(), area.getHeight() - 4);
        }
};

/**
 * Text selected in a text, number or SysEx field can be read, in every theme: 5.6.37 gave the
 * selected text of a text field the colour of the selection itself, and number fields had JUCE's
 * colours (white on light grey in V4 Light).
 */
TEST_F(PropertyRows, selected_text_in_a_field_has_contrast_in_every_theme)
{
    for (const bool improvedLegibility : {false, true}) {
        SCOPED_TRACE(improvedLegibility ? "improved legibility" : "theme colours");
        processor->getManager().setProperty(Ids::ctrlrPropertyLineImprovedLegibility, improvedLegibility);
        for (const char *theme : themes) {
            SCOPED_TRACE(theme);
            showProperties(theme);
            for (const auto &id : {Ids::name, Ids::uiSliderMin, Ids::midiMessageSysExFormula}) {
                SCOPED_TRACE(id.toString());
                auto *property = row(id);
                ASSERT_NE(property, nullptr);
                auto *label = findChild<juce::Label>(*property);
                ASSERT_NE(label, nullptr);
                label->showEditor();
                auto *editor = label->getCurrentTextEditor();
                ASSERT_NE(editor, nullptr);
                // The selection can be translucent, over a field that can be too
                const auto field = label->findColour(juce::Label::backgroundColourId)
                                       .overlaidWith(editor->findColour(juce::TextEditor::backgroundColourId));
                const auto selection = field.overlaidWith(editor->findColour(juce::TextEditor::highlightColourId));
                EXPECT_GE(contrast(editor->findColour(juce::TextEditor::highlightedTextColourId), selection), 4.5);
                EXPECT_GE(contrast(selection, field), 1.1) << "the selection shows on the field";
                label->hideEditor(true);
            }
        }
    }
}

/**
 * A label whose "when editing" colours nobody set gives its text field JUCE's text field colours,
 * as on 5.6.37. The LookAndFeel must not get those colours from us: JUCE copies them to the field
 * when the LookAndFeel has them.
 */
TEST_F(PropertyRows, number_field_can_be_read_while_edited)
{
    for (const char *theme : themes) {
        SCOPED_TRACE(theme);
        showProperties(theme);
        auto *number = row(Ids::uiSliderMin);
        ASSERT_NE(number, nullptr);
        auto *box = findChild<juce::Label>(*number);
        ASSERT_NE(box, nullptr);
        box->showEditor();
        auto *editor = box->getCurrentTextEditor();
        ASSERT_NE(editor, nullptr);
        EXPECT_EQ(editor->findColour(juce::TextEditor::backgroundColourId).toString(),
                  box->findColour(juce::TextEditor::backgroundColourId).toString());
        EXPECT_EQ(editor->findColour(juce::TextEditor::textColourId).toString(),
                  box->findColour(box->getLookAndFeel().isColourSpecified(juce::Label::textWhenEditingColourId)
                                      ? (int)juce::Label::textWhenEditingColourId
                                      : (int)juce::TextEditor::textColourId).toString());
        box->hideEditor(true);

        // The same for the scrollbar's track: the V2 theme shades the thumb's colour without it
        std::unique_ptr<juce::LookAndFeel> plain(gui::createLookAndFeelFromDescription(theme));
        EXPECT_EQ(box->getLookAndFeel().isColourSpecified(juce::ScrollBar::trackColourId),
                  plain->isColourSpecified(juce::ScrollBar::trackColourId));
    }
}

/**
 * The SysEx formula field can be read in every theme, shown and while it is edited.
 */
TEST_F(PropertyRows, sysex_formula_field_has_contrast_in_every_theme)
{
    for (const char *theme : themes) {
        SCOPED_TRACE(theme);
        showProperties(theme);
        auto *formula = row(Ids::midiMessageSysExFormula);
        ASSERT_NE(formula, nullptr);
        auto *label = findChild<juce::Label>(*formula);
        ASSERT_NE(label, nullptr);
        EXPECT_GE(contrast(label->findColour(juce::Label::textColourId), label->findColour(juce::Label::backgroundColourId)), 4.5)
            << "shown: " << label->findColour(juce::Label::textColourId).toString() << " on "
            << label->findColour(juce::Label::backgroundColourId).toString();
        label->showEditor();
        auto *editor = label->getCurrentTextEditor();
        ASSERT_NE(editor, nullptr);
        // The text field may be transparent: then the label's background shows
        const auto background = label->findColour(juce::Label::backgroundColourId)
                                    .overlaidWith(editor->findColour(juce::TextEditor::backgroundColourId));
        EXPECT_GE(contrast(editor->findColour(juce::TextEditor::textColourId), background), 4.5)
            << "edited: " << editor->findColour(juce::TextEditor::textColourId).toString() << " on " << background.toString();
        label->hideEditor(true);
    }
}

/**
 * The key rows have their tint, and their text can be read on what is drawn, in every theme. The
 * text colour must come from the drawn colour: the translucent amber is bright by itself, but on
 * a dark theme's row it gives a dark row (John's form chose black text there).
 */
TEST_F(PropertyRows, key_rows_are_tinted_and_their_text_has_contrast_in_every_theme)
{
    for (const char *theme : themes) {
        SCOPED_TRACE(theme);
        showProperties(theme);
        for (const auto &id : {Ids::name, Ids::midiMessageType, Ids::midiMessageSysExFormula, Ids::luaModulatorValueChange,
                               Ids::modulatorMute, Ids::componentVisibleName}) {
            SCOPED_TRACE(id.toString());
            auto *r = row(id);
            ASSERT_NE(r, nullptr);
            EXPECT_FALSE(r->getRowTint().isTransparent());
            const auto drawn = drawnRowColour(*r);
            EXPECT_GE(contrast(r->getLabelColour(), drawn), 4.0)
                << r->getLabelColour().toString() << " on " << drawn.toString();
            EXPECT_NE(drawn.toString(), drawnRowColour(*row(Ids::modulatorVstExported)).toString());
        }
        EXPECT_TRUE(row(Ids::modulatorVstExported)->getRowTint().isTransparent());
    }
}

/** The preference switches the highlight off: the rows are drawn as the theme draws them. */
TEST_F(PropertyRows, highlight_preference_off_gives_the_themes_rows)
{
    showProperties();
    auto *name = row(Ids::name);
    ASSERT_NE(name, nullptr);
    EXPECT_TRUE((bool)processor->getManager().getProperty(Ids::ctrlrPropertyLineHighlight)) << "on by default";
    EXPECT_NE(drawnRowColour(*name), drawnRowColour(*row(Ids::modulatorVstExported)));

    processor->getManager().setProperty(Ids::ctrlrPropertyLineHighlight, false);
    EXPECT_EQ(drawnRowColour(*name), drawnRowColour(*row(Ids::modulatorVstExported)));
    EXPECT_EQ(name->getLabelColour(), name->findColour(juce::PropertyComponent::labelTextColourId));
}

/** The panel has a name too; only the name of a modulator is a key row. */
TEST_F(PropertyRows, the_panels_name_is_not_a_key_row)
{
    showProperties();
    panel->getEditor()->getSelection()->deselectAll();
    pumpInputThreads(50);
    ASSERT_NE(row(Ids::name), nullptr);
    EXPECT_TRUE(row(Ids::name)->getRowTint().isTransparent());
}

/** The panel's viewport rows (uiViewPortMode and the size, limits, zoom) are tinted too. */
TEST_F(PropertyRows, viewport_rows_are_tinted_and_their_text_has_contrast_in_every_theme)
{
    for (const char *theme : themes) {
        SCOPED_TRACE(theme);
        showProperties(theme);
        panel->getEditor()->getSelection()->deselectAll();
        pumpInputThreads(50);
        properties->refreshAll();
        for (const auto &id : {Ids::uiViewPortMode, Ids::uiViewPortWidth, Ids::uiViewPortMinWidth, Ids::uiPanelZoom,
                               Ids::uiViewPortAutoFitToDisplay}) {
            SCOPED_TRACE(id.toString());
            auto *r = row(id);
            ASSERT_NE(r, nullptr);
            EXPECT_FALSE(r->getRowTint().isTransparent());
            const auto drawn = drawnRowColour(*r);
            EXPECT_GE(contrast(r->getLabelColour(), drawn), 4.0)
                << r->getLabelColour().toString() << " on " << drawn.toString();
        }
    }
}

//==============================================================================
// Tools > Remove property...

/**
 * Every DECLARE_ID of CtrlrIDs.h is known, so a name that CtrlrIDs.xml doesn't list (a live MIDI
 * thru setting, the modulator list's layout) is never offered for removal.
 */
TEST(KnownIds, every_declared_id_is_known)
{
    const auto header = juce::File(CTRLRX_REPO_DIR).getChildFile("Source/Core/CtrlrIDs.h").loadFileAsString();
    ASSERT_TRUE(header.isNotEmpty());
    juce::StringArray missing;
    int lines = 0;
    for (const auto &line : juce::StringArray::fromLines(header)) {
        const auto text = line.trimStart();
        if (!text.startsWith("DECLARE_ID"))
            continue;
        ++lines;
        const auto name = text.fromFirstOccurrenceOf("(", false, false).upToFirstOccurrenceOf(")", false, false).trim();
        if (!Ids::isDeclaredId(name))
            missing.add(name);
    }
    EXPECT_GT(lines, 800);
    EXPECT_EQ(Ids::getNumDeclaredIds(), lines);
    EXPECT_EQ(missing.joinIntoString(" "), "");
    EXPECT_FALSE(Ids::isDeclaredId("madeUpProperty"));
    EXPECT_TRUE(Ids::isDeclaredId("panelMidiThruC2D"));

    CtrlrIDManager ids;
    EXPECT_TRUE(ids.isKnownProperty("panelMidiThruC2D")) << "only in CtrlrIDs.h";
    EXPECT_TRUE(ids.isKnownProperty("ctrlrPropertyLineHighlight"));
    EXPECT_FALSE(ids.isKnownProperty("madeUpProperty"));
}

/**
 * The columns of the modulator list are positions in CtrlrIDs.xml, and panels save them: a new ID
 * goes to the end of the list. These are the positions of 5.6.37.
 */
TEST(KnownIds, new_ids_dont_move_the_saved_columns)
{
    CtrlrIDManager ids;
    const auto position = [&](const char *name) {
        return ids.getObjectTree().indexOf(ids.getObjectTree().getChildWithProperty(Ids::name, name));
    };
    // The IDs added after the last one of 5.6.37, in their order. A new ID goes at the end of this list.
    const char *appended[] = {"transReqNameOffset", "ctrlrPropertyLineHighlight", "uiButtonIsRadioButton",
                              "uiComboMenuMaxColumns", "uiComboMenuBoundToPanel", "uiComboMenuDirection",
                              "uiComboMenuMaxWidth", "uiViewPortMode",
                              "uiViewPortFitWindowToCanvasOnOpen", "uiViewPortAutoFitToDisplay"};
    for (size_t i = 1; i < std::size(appended); ++i)
        EXPECT_EQ(position(appended[i - 1]) + 1, position(appended[i])) << appended[i];
    EXPECT_EQ(position(appended[std::size(appended) - 1]) + 1, ids.getObjectTree().getNumChildren() - 1)
        << "a new ID is not at the end (the constants come last)";
}

class RemoveProperty : public PropertyRows
{
    protected:
        juce::StringArray asked;   // the titles of the alerts and dialogs
        juce::StringArray offered; // the names in the dialog's list
        juce::String choose;       // the name to select; the Remove button is pressed then

        void SetUp() override
        {
            PropertyRows::SetUp();
            AW::testAnswer() = [this](const AW::Request &request) {
                asked.add(request.title);
                auto *window = dynamic_cast<juce::AlertWindow *>(request.window);
                if (window == nullptr)
                    return 0;
                auto *list = window->getComboBoxComponent("property");
                offered.clear();
                for (int i = 0; i < list->getNumItems(); ++i)
                    offered.add(list->getItemText(i));
                if (!offered.contains(choose))
                    return 0;
                list->setSelectedItemIndex(offered.indexOf(choose));
                return 1;
            };
            ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
        }

        void TearDown() override
        {
            AW::testAnswer() = nullptr;
            PropertyRows::TearDown();
        }

        void removeProperty()
        {
            appEditor->performRemoveProperty();
            pumpInputThreads(100);
        }
};

TEST_F(RemoveProperty, a_panel_with_only_known_properties_gets_a_message)
{
    // Settings that only CtrlrIDs.h declares
    panel->setProperty(Ids::panelMidiThruC2D, true);
    panel->setProperty(Ids::uiPanelModulatorListViewTree, true);
    removeProperty();
    EXPECT_EQ(asked.joinIntoString("|"), "Remove property");
    EXPECT_EQ(offered.joinIntoString(" "), "") << "no list is shown";
}

TEST_F(RemoveProperty, removes_the_chosen_property_from_the_panel_and_the_editor_tree)
{
    panel->getPanelTree().setProperty("panelMidiThru", 1, nullptr);
    panel->getPanelTree().setProperty("oldAndShared", "a", nullptr);
    panel->getEditor()->getPanelEditorTree().setProperty("oldAndShared", "b", nullptr);
    panel->setProperty(Ids::panelMidiThruC2D, true);
    panel->getUndoManager()->clearUndoHistory();
    pumpInputThreads(50);
    ASSERT_FALSE(panel->hasChangedSinceSavePoint());

    choose = "oldAndShared";
    removeProperty();
    EXPECT_EQ(offered.joinIntoString(" "), "panelMidiThru oldAndShared") << "each name once, no known name";
    EXPECT_FALSE(panel->getPanelTree().hasProperty("oldAndShared"));
    EXPECT_FALSE(panel->getEditor()->getPanelEditorTree().hasProperty("oldAndShared"));
    EXPECT_TRUE(panel->getPanelTree().hasProperty("panelMidiThru"));
    EXPECT_TRUE(panel->hasChangedSinceSavePoint()) << "the panel asks to be saved";

    // One undo step for both trees
    panel->undo();
    EXPECT_EQ(panel->getPanelTree().getProperty("oldAndShared").toString(), "a");
    EXPECT_EQ(panel->getEditor()->getPanelEditorTree().getProperty("oldAndShared").toString(), "b");
    EXPECT_FALSE(panel->hasChangedSinceSavePoint());
}

/** The property panel shows a row per property; the row of the removed one goes too. */
TEST_F(RemoveProperty, the_property_panel_loses_the_row)
{
    panel->getPanelTree().setProperty("madeUpProperty", 1, nullptr);
    properties = findChild<CtrlrPanelComponentProperties>(*panel->getEditor());
    ASSERT_NE(properties, nullptr);
    properties->setTree(panel->getPanelTree(), true);
    ASSERT_NE(row("madeUpProperty"), nullptr);

    choose = "madeUpProperty";
    removeProperty();
    EXPECT_EQ(row("madeUpProperty"), nullptr);
}

TEST_F(RemoveProperty, cancel_changes_nothing)
{
    panel->getPanelTree().setProperty("madeUpProperty", 1, nullptr);
    removeProperty();
    EXPECT_EQ(offered.joinIntoString(" "), "madeUpProperty");
    EXPECT_TRUE(panel->getPanelTree().hasProperty("madeUpProperty"));
}

TEST_F(RemoveProperty, does_nothing_when_the_panel_closed_before_the_answer)
{
    panel->getPanelTree().setProperty("madeUpProperty", 1, nullptr);
    choose = "madeUpProperty";
    appEditor->performRemoveProperty();
    processor->getManager().removePanel(panel->getEditor());
    panel = nullptr;
    pumpInputThreads(100);
    EXPECT_EQ(processor->getManager().getNumPanels(), 0);
}

TEST_F(RemoveProperty, the_tools_menu_has_it)
{
    const auto menu = appEditor->getMenuForIndex(CtrlrEditor::MenuTools, "Tools");
    bool found = false;
    for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
        found = found || it.getItem().itemID == CtrlrEditor::doRemoveProperty;
    EXPECT_TRUE(found);
}

//==============================================================================
// Edit > Preferences

class Preferences : public PropertyRows
{
    protected:
        juce::StringArray asked;
        juce::JUCEApplicationBase::CreateInstanceFunction createInstance = nullptr;

        void SetUp() override
        {
            PropertyRows::SetUp();
            // The question is the Standalone's
            createInstance = juce::JUCEApplicationBase::createInstance;
            juce::JUCEApplicationBase::createInstance = []() -> juce::JUCEApplicationBase * { return nullptr; };
            AW::testAnswer() = [this](const AW::Request &request) {
                asked.add(request.message);
                return 0; // Cancel
            };
        }

        void TearDown() override
        {
            juce::JUCEApplicationBase::createInstance = createInstance;
            AW::testAnswer() = nullptr;
            PropertyRows::TearDown();
        }
};

TEST_F(Preferences, closing_without_a_change_asks_nothing)
{
    auto &manager = processor->getManager();
    auto settings = std::make_unique<CtrlrSettings>(manager);
    manager.setProperty(Ids::ctrlrMenuBarHeight, 30);
    EXPECT_TRUE(settings->settingsChanged());
    manager.setProperty(Ids::ctrlrMenuBarHeight, 24);
    EXPECT_FALSE(settings->settingsChanged()) << "back to the value it had";
    // CtrlrX's own state, not a setting of the user
    manager.setProperty(Ids::ctrlrLastBrowsedFileDirectory, "/somewhere/else");
    manager.setProperty(Ids::panelLastSaveDir, "/somewhere/else");

    settings.reset();
    pumpInputThreads(50);
    EXPECT_EQ(asked.size(), 0);
}

TEST_F(Preferences, closing_after_a_change_asks_to_restart)
{
    auto settings = std::make_unique<CtrlrSettings>(processor->getManager());
    processor->getManager().setProperty(Ids::ctrlrPropertyLineHighlight, false);
    settings.reset();
    pumpInputThreads(50);
    EXPECT_EQ(asked.joinIntoString("|"), "The new settings are saved. Some of them apply only after a restart.\n\nRestart CtrlrX now?");
}

TEST_F(Preferences, the_window_fits_a_small_screen)
{
    CtrlrSettings settings(processor->getManager());
    auto *rows = findChild<juce::PropertyPanel>(settings);
    ASSERT_NE(rows, nullptr);
    const int content = rows->getTotalContentHeight();
    EXPECT_GT(content, 768) << "the reason for the limit";

    const juce::Rectangle<int> laptop(0, 24, 1366, 744);
    EXPECT_EQ(CtrlrSettings::getHeightFor(content, laptop), 558);
    EXPECT_EQ(CtrlrSettings::getHeightFor(300, laptop), 300);
    EXPECT_EQ(CtrlrSettings::getHeightFor(content, {}), content) << "no display known";

    const auto *display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (display != nullptr)
        EXPECT_LE(settings.getHeight(), display->userArea.getHeight());
}

//==============================================================================
// File > Open

class OpenPanel : public PropertyRows
{
    protected:
        juce::StringArray asked; // the messages shown
        juce::Array<juce::File> answer;
        juce::String patterns;
        std::unique_ptr<juce::TemporaryFile> file;

        void SetUp() override
        {
            PropertyRows::SetUp();
            allowAndRecordDeviceSends();
            AW::testAnswer() = [this](const AW::Request &request) {
                asked.add(request.message);
                return 0;
            };
            FC::testAnswer() = [this](const juce::String &, int, const juce::String &p) {
                patterns = p;
                return answer;
            };
        }

        void TearDown() override
        {
            AW::testAnswer() = nullptr;
            FC::testAnswer() = nullptr;
            PropertyRows::TearDown();
        }

        juce::File fileWith(const juce::String &extension, const juce::String &text)
        {
            file = std::make_unique<juce::TemporaryFile>(extension);
            file->getFile().replaceWithText(text);
            return file->getFile();
        }

        juce::String recentFiles() { return processor->getManager().getProperty(Ids::ctrlrRecenetOpenedPanelFiles).toString(); }
};

TEST_F(OpenPanel, the_chooser_lists_only_panel_files)
{
    processor->getManager().openPanelFromFile(nullptr);
    EXPECT_EQ(patterns, "*.panel;*.panelz;*.bpanel;*.bpanelz");
    pumpInputThreads(50);
    EXPECT_EQ(asked.size(), 0) << "Cancel";
}

/** A file that is not a panel: the user is told, and it does not enter File > Open Recent. */
TEST_F(OpenPanel, a_file_that_is_not_a_panel_gives_a_message)
{
    const juce::String before = recentFiles();
    for (const auto &f : {std::make_pair(".txt", "text"), std::make_pair(".panel", "no xml"),
                          std::make_pair(".panel", "<?xml version=\"1.0\"?>\n<html/>"), std::make_pair(".bpanel", "")}) {
        SCOPED_TRACE(juce::String(f.first) + ": " + f.second);
        asked.clear();
        answer = {fileWith(f.first, f.second)};
        processor->getManager().openPanelFromFile(nullptr);
        pumpInputThreads(100);
        ASSERT_EQ(asked.size(), 1);
        EXPECT_TRUE(asked[0].contains(answer[0].getFullPathName())) << asked[0];
        EXPECT_EQ(recentFiles(), before);
        EXPECT_EQ(processor->getManager().getNumPanels(), 0);
    }
}

/** The same for a file given on the command line (or double-clicked). */
TEST_F(OpenPanel, a_file_from_the_command_line_that_is_not_a_panel_gives_a_message)
{
    processor->openFileFromCli(fileWith(".panel", "no xml"));
    pumpInputThreads(100);
    EXPECT_EQ(asked.size(), 1);
    EXPECT_EQ(processor->getManager().getNumPanels(), 0);
}

TEST_F(OpenPanel, a_panel_opens_and_enters_the_recent_files)
{
    answer = {juce::File::getCurrentWorkingDirectory().getChildFile("fixtures/fixture_lua_values.panel")};
    processor->getManager().openPanelFromFile(nullptr);
    pumpInputThreads(200);
    EXPECT_EQ(asked.size(), 0);
    EXPECT_EQ(processor->getManager().getNumPanels(), 1);
    EXPECT_TRUE(recentFiles().startsWith(answer[0].getFullPathName()));
}

/** A recent file that was damaged since: a message (it opened a new, empty panel). */
TEST_F(OpenPanel, a_damaged_recent_file_gives_a_message)
{
    processor->getManager().setProperty(Ids::ctrlrRecenetOpenedPanelFiles, fileWith(".panel", "no xml").getFullPathName());
    appEditor->performRecentFileOpen(0x9000);
    pumpInputThreads(100);
    EXPECT_EQ(asked.size(), 1);
    EXPECT_EQ(processor->getManager().getNumPanels(), 0);
}
