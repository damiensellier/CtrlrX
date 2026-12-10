#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrFuzzyMatch.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel/CtrlrPanelCanvas.h"
#include "CtrlrPanel/CtrlrPanelComponentProperties.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel/CtrlrPanelFindProperty.h"
#include "CtrlrPanel/CtrlrPanelModulatorList.h"
#include "CtrlrPropertyEditors/CtrlrPropertyComponent.h"
#include "CtrlrWindowManagers/CtrlrPanelWindowManager.h"

/**
 * The modulator list window (Panel > Modulator list) and the property finder of the Properties
 * panel.
 *
 * fixture_modulator_list.panel has 12 modulators whose names test the search ranking: cutoff,
 * cutoffEnv, lfoCutoff, vcfResonance, envAttack (in the group "envelope"), envDecay, envSustain,
 * envRelease, lfoRate (on the tab "modulation"), lfoDepth, masterVolume, oscPitch; and an empty
 * Lua method group "envelopeScripts".
 */

namespace {
template <typename T> T *findChild(juce::Component &parent)
{
    for (auto *child : parent.getChildren()) {
        if (auto *found = dynamic_cast<T *>(child))
            return found;
        if (auto *found = findChild<T>(*child))
            return found;
    }
    return nullptr;
}

template <typename T> void findChildren(juce::Component &parent, juce::Array<T *> &found)
{
    for (auto *child : parent.getChildren()) {
        if (auto *c = dynamic_cast<T *>(child))
            found.add(c);
        findChildren<T>(*child, found);
    }
}

juce::TextButton *buttonWithText(juce::Component &parent, const juce::String &text)
{
    juce::Array<juce::TextButton *> buttons;
    findChildren(parent, buttons);
    for (auto *b : buttons)
        if (b->getButtonText() == text)
            return b;
    return nullptr;
}

juce::MouseEvent mouseDownAt(juce::Component &component, juce::Point<float> position)
{
    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), position, juce::ModifierKeys(),
                            juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &component, &component,
                            juce::Time::getCurrentTime(), position, juce::Time::getCurrentTime(), 1, false);
}

// The default columns, in order (5.6.37's "Reset columns to default").
const char *const defaultColumns = "name vstIndex modulatorValue uiType componentRectangle componentGroupName "
                                   "componentTabName midiMessageType midiMessageCtrlrNumber midiMessageSysExFormula";
} // namespace

class ModulatorList : public LuaPanel
{
    protected:
        std::unique_ptr<CtrlrEditor> appEditor;
        CtrlrPanelModulatorList *list = nullptr;

        void SetUp() override
        {
            LuaPanel::SetUp();
            appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
            ASSERT_NE(appEditor, nullptr);
        }

        void TearDown() override
        {
            list = nullptr;
            appEditor.reset();
            LuaPanel::TearDown();
        }

        CtrlrPanelModulatorList *openList()
        {
            list = dynamic_cast<CtrlrPanelModulatorList *>(
                panel->getWindowManager().getContent(CtrlrPanelWindowManager::ModulatorList));
            return list;
        }

        void closeList()
        {
            panel->getWindowManager().toggle(CtrlrPanelWindowManager::ModulatorList, false);
            list = nullptr;
        }

        // Type into the search box; the list hears about it through the message loop.
        void search(const juce::String &query)
        {
            list->getSearchField().setText(query, true);
            pumpInputThreads(50);
        }

        juce::String listedNames()
        {
            juce::StringArray names;
            for (int row = 0; row < list->getNumRows(); ++row)
                names.add(list->getModulatorForRow(row) != nullptr ? list->getModulatorForRow(row)->getName()
                                                                   : juce::String("<deleted>"));
            return names.joinIntoString(" ");
        }

        int rowOf(const juce::String &name)
        {
            for (int row = 0; row < list->getNumRows(); ++row)
                if (list->getModulatorForRow(row) != nullptr && list->getModulatorForRow(row)->getName() == name)
                    return row;
            return -1;
        }

        juce::String visibleColumns()
        {
            juce::StringArray names;
            juce::TableHeaderComponent &header = list->getTable()->getHeader();
            for (int i = 0; i < header.getNumColumns(true); ++i)
                names.add(header.getColumnName(header.getColumnIdOfIndex(i, true)));
            return names.joinIntoString(" ");
        }

        int columnIndexOf(const juce::String &identifier)
        {
            const juce::ValueTree ids = list->getIdTree();
            return ids.indexOf(ids.getChildWithProperty(Ids::name, identifier));
        }
};

// ----------------------------------------------------------------------------------------------
// Search box over the list
// ----------------------------------------------------------------------------------------------

/** Without a search the list shows every modulator in panel order, as before. */
TEST_F(ModulatorList, an_empty_search_lists_all_modulators_in_panel_order)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);

    EXPECT_EQ(listedNames(), "cutoff cutoffEnv lfoCutoff vcfResonance envAttack envDecay envSustain envRelease "
                             "lfoRate lfoDepth masterVolume oscPitch");
}

/** Names that start with the search come first, then names that contain it; shorter names first. */
TEST_F(ModulatorList, a_prefix_ranks_before_a_substring)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);

    search("env");
    EXPECT_EQ(listedNames(), "envDecay envAttack envSustain envRelease cutoffEnv");
}

/** The letters of the search in order, with gaps, also match; after a prefix or a substring. */
TEST_F(ModulatorList, letters_in_order_match_with_gaps)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);

    search("ct");
    EXPECT_EQ(listedNames(), "cutoff oscPitch cutoffEnv lfoCutoff");
}

/**
 * A search of 4 letters or more with a typo still finds the name (rapidfuzz partial_ratio, at
 * least 85: "cutofg" is 90.9 for cutoff and cutoffEnv, 83.3 for lfoCutoff); a search that is not
 * close to any name lists nothing.
 */
TEST_F(ModulatorList, a_typo_still_finds_the_name)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);

    search("resonanse");
    EXPECT_EQ(listedNames(), "vcfResonance");

    search("cutofg");
    EXPECT_EQ(listedNames(), "cutoff cutoffEnv");

    search("qqqq");
    EXPECT_EQ(listedNames(), "");
}

/** Reset empties the search box and lists every modulator again. */
TEST_F(ModulatorList, reset_lists_all_modulators_again)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    search("lfo");
    ASSERT_EQ(list->getNumRows(), 3);

    list->getClearSearchButton().triggerClick();
    pumpInputThreads(50);

    EXPECT_EQ(list->getSearchField().getText(), "");
    EXPECT_EQ(list->getNumRows(), 12);
}

/** A component selected on the canvas selects its row, also in a list narrowed by a search. */
TEST_F(ModulatorList, the_canvas_selection_selects_the_row_in_a_filtered_list)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(panel->getEditor(), nullptr);
    ASSERT_NE(openList(), nullptr);
    search("cutoff");
    ASSERT_EQ(listedNames(), "cutoff cutoffEnv lfoCutoff");

    CtrlrModulator *m = panel->getModulator("lfoCutoff");
    ASSERT_NE(m, nullptr);
    ASSERT_NE(m->getComponent(), nullptr);
    panel->getEditor()->getCanvas()->getSelection().selectOnly(m->getComponent());
    list->timerCallback();

    const juce::SparseSet<int> rows = list->getTable()->getSelectedRows();
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0], 2);
}

/**
 * A click on a row that does not land on a cell's label (for example the row's own area) selects
 * the row, and the list takes the keyboard focus from the search box.
 */
TEST_F(ModulatorList, a_click_on_a_row_outside_its_label_selects_the_row)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    juce::TableListBox &table = *list->getTable();
    ASSERT_GT(table.getHeight(), table.getHeaderHeight() + 3 * table.getRowHeight());
    search("env");

    const float y = (float)(table.getHeaderHeight() + 2 * table.getRowHeight() + table.getRowHeight() / 2);
    list->mouseDown(mouseDownAt(table, {20.0f, y}));

    const juce::SparseSet<int> rows = table.getSelectedRows();
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0], 2);
    EXPECT_EQ(list->getModulatorForRow(rows[0])->getName(), "envSustain");
}

// ----------------------------------------------------------------------------------------------
// Tree view
// ----------------------------------------------------------------------------------------------

/**
 * TreeView makes a row's component only while the row is on screen, and deletes it when the row
 * scrolls away or its parent closes. Selecting an item without a component (from the keyboard,
 * or the selection of an item whose row is gone) called setSelected() on a null label.
 */
TEST_F(ModulatorList, selecting_a_tree_item_without_a_component_does_not_crash)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    auto *tree = findChild<juce::TreeView>(*list);
    ASSERT_NE(tree, nullptr);
    juce::TreeViewItem *root = tree->getRootItem();
    ASSERT_NE(root, nullptr);
    root->setOpen(true);
    ASSERT_GT(root->getNumSubItems(), 0);
    juce::TreeViewItem *item = root->getSubItem(root->getNumSubItems() - 1);
    ASSERT_EQ(item->getOwnerView(), tree);
    ASSERT_EQ(tree->getItemComponent(item), nullptr) << "the tree view is hidden: no row components";

    item->setSelected(true, true);
    EXPECT_TRUE(item->isSelected());
}

class ModulatorListTree : public ModulatorList
{
    protected:
        CtrlrModulatorTreeViewItem *root()
        {
            return dynamic_cast<CtrlrModulatorTreeViewItem *>(list->getTree().getTreeView().getRootItem());
        }

        static CtrlrModulatorTreeViewItem *sub(juce::TreeViewItem *item, int index)
        {
            return dynamic_cast<CtrlrModulatorTreeViewItem *>(item->getSubItem(index));
        }

        static juce::String subItemNames(juce::TreeViewItem *item)
        {
            juce::StringArray names;
            for (int i = 0; i < item->getNumSubItems(); ++i)
                names.add(sub(item, i)->getUniqueName());
            return names.joinIntoString(" | ");
        }

        void showTree()
        {
            list->switchView();
            ASSERT_TRUE(list->getTree().isVisible());
        }
};

/** With a search the tree shows the matching nodes and the nodes on the way to them, opened. */
TEST_F(ModulatorListTree, a_search_shows_matching_nodes_and_their_parents)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    showTree();

    search("lfoRate");
    ASSERT_NE(root(), nullptr);
    EXPECT_TRUE(root()->isOpen());
    EXPECT_EQ(subItemNames(root()), "modulator/lfoRate");
    EXPECT_FALSE(sub(root(), 0)->isOpen()) << "a match stays closed";

    search("envelopeScr");
    ASSERT_EQ(subItemNames(root()), "luaManager");
    CtrlrModulatorTreeViewItem *luaManager = sub(root(), 0);
    EXPECT_TRUE(luaManager->isOpen());
    ASSERT_EQ(subItemNames(luaManager), "luaManagerMethods");
    EXPECT_TRUE(sub(luaManager, 0)->isOpen());
    EXPECT_EQ(subItemNames(sub(luaManager, 0)), "luaMethodGroup/envelopeScripts");
}

/** A matching node shows all of its own children: the found modulator opens to its parts. */
TEST_F(ModulatorListTree, a_match_shows_all_of_its_children)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    showTree();
    search("lfoRate");
    ASSERT_EQ(subItemNames(root()), "modulator/lfoRate");

    sub(root(), 0)->setOpen(true);
    EXPECT_EQ(subItemNames(sub(root(), 0)), "midi | component");
}

/**
 * The items show the panel's own nodes, not a copy: a change in the panel shows in the tree, and
 * what the tree's editors change is the panel.
 */
TEST_F(ModulatorListTree, the_items_are_the_panels_own_nodes)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    showTree();
    search("vcfReso");
    ASSERT_EQ(subItemNames(root()), "modulator/vcfResonance");
    CtrlrModulator *m = panel->getModulator("vcfResonance");
    ASSERT_NE(m, nullptr);

    EXPECT_TRUE(root()->getItemTree() == panel->getPanelTree());
    EXPECT_TRUE(sub(root(), 0)->getItemTree() == m->getModulatorTree());

    m->getModulatorTree().setProperty(Ids::name, "vcfEmphasis", nullptr);
    EXPECT_EQ(sub(root(), 0)->getUniqueName(), "modulator/vcfEmphasis");
}

/** An empty search gives the whole tree again, as before the search. */
TEST_F(ModulatorListTree, an_empty_search_gives_the_whole_tree)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    showTree();
    search("lfoRate");
    ASSERT_EQ(root()->getNumSubItems(), 1);

    search("");
    root()->setOpen(true);
    EXPECT_EQ(root()->getNumSubItems(), panel->getPanelTree().getNumChildren());
}

/**
 * The tree is built only when it is shown: typing in the list view, or adding modulators, does
 * not rebuild a hidden tree (a large panel has thousands of nodes).
 */
TEST_F(ModulatorListTree, a_hidden_tree_is_not_rebuilt)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    ASSERT_FALSE(list->getTree().isVisible());
    // The whole tree, opened one level: a rebuild would give a closed or a filtered root
    root()->setOpen(true);
    const int children = root()->getNumSubItems();
    ASSERT_EQ(children, panel->getPanelTree().getNumChildren());

    search("lfo");
    ASSERT_NE(panel->getEditor(), nullptr);
    ASSERT_NE(panel->getEditor()->getCanvas()->addModulator(Ids::uiSlider), nullptr);
    pumpInputThreads(50);
    EXPECT_TRUE(root()->isOpen());
    EXPECT_EQ(root()->getNumSubItems(), children);

    showTree();
    ASSERT_NE(root(), nullptr);
    EXPECT_EQ(subItemNames(root()), "modulator/lfoCutoff | modulator/lfoRate | modulator/lfoDepth");
}

// ----------------------------------------------------------------------------------------------
// Columns: defaults, saved state, the searchable column picker and its menu toggle
// ----------------------------------------------------------------------------------------------

/** Reset columns to default gives the default columns, in order. */
TEST_F(ModulatorList, reset_columns_gives_the_default_columns_in_order)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    list->menuItemSelected(8192 + columnIndexOf("modulatorCustomIndex"), 2);
    ASSERT_TRUE(visibleColumns().contains("modulatorCustomIndex"));

    list->menuItemSelected(13, 2);

    EXPECT_EQ(visibleColumns(), defaultColumns);
}

/** A saved column state that doesn't parse, or names no column we know, gives the defaults. */
TEST_F(ModulatorList, a_broken_column_state_gives_the_default_columns)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);

    for (const juce::String state :
         {"not a layout", "<TABLELAYOUT sortedCol=\"0\"><COLUMN id=\"99999\" width=\"60\"/></TABLELAYOUT>"}) {
        panel->setProperty(Ids::panelModulatorListColumns, state);
        ASSERT_NE(openList(), nullptr);
        EXPECT_EQ(visibleColumns(), defaultColumns) << state;
        closeList();
    }
}

/** A saved column state comes back as it was saved. */
TEST_F(ModulatorList, the_saved_columns_come_back)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    list->menuItemSelected(8192 + columnIndexOf("modulatorCustomIndex"), 2);
    list->menuItemSelected(8192 + columnIndexOf("uiType"), 2);
    const juce::String columns = visibleColumns();
    ASSERT_TRUE(columns.contains("modulatorCustomIndex"));
    ASSERT_FALSE(columns.contains("uiType"));
    closeList();

    ASSERT_NE(openList(), nullptr);
    EXPECT_EQ(visibleColumns(), columns);
}

/**
 * The picker's content, owned by the test: shown in a window or a call-out box it depends on the
 * window manager (a modal call-out box goes away when the window it blocks is activated, which on a
 * test machine can happen at any time). View > Visible columns... shows the same content.
 */
class ModulatorListColumnPicker : public ModulatorList
{
    protected:
        std::unique_ptr<juce::Component> picker;
        juce::TextEditor *searchBox = nullptr;
        juce::ListBox *rows = nullptr;

        void TearDown() override
        {
            picker.reset();
            ModulatorList::TearDown();
        }

        void openPicker()
        {
            ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
            ASSERT_NE(openList(), nullptr);
            picker = list->createColumnPicker();
            ASSERT_NE(picker, nullptr);
            searchBox = findChild<juce::TextEditor>(*picker);
            rows = findChild<juce::ListBox>(*picker);
            ASSERT_NE(searchBox, nullptr);
            ASSERT_NE(rows, nullptr);
            ASSERT_NE(rows->getListBoxModel(), nullptr);
        }

        void type(const juce::String &text)
        {
            searchBox->setText(text, true);
            pumpInputThreads(50);
        }

        juce::StringArray rowNames(int count = -1)
        {
            juce::StringArray names;
            const int n = rows->getListBoxModel()->getNumRows();
            for (int i = 0; i < (count < 0 ? n : juce::jmin(count, n)); ++i)
                names.add(rows->getListBoxModel()->getNameForRow(i));
            return names;
        }
};

/**
 * View > Visible columns... shows the picker. On Linux in a window of its own (a call-out box
 * closed there when Sort visible was clicked); a second choice brings the same window forward.
 * macOS and Windows use a modal call-out box, not tested here (see above).
 */
TEST_F(ModulatorList, visible_columns_opens_the_picker_window_on_linux)
{
#if JUCE_LINUX
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);
    auto pickerWindows = [] {
        int n = 0;
        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
            if (auto *w = dynamic_cast<juce::DocumentWindow *>(juce::Desktop::getInstance().getComponent(i)))
                if (w->getName() == "Visible columns" && w->isVisible() && findChild<juce::ListBox>(*w) != nullptr)
                    ++n;
        return n;
    };
    ASSERT_EQ(pickerWindows(), 0);

    list->menuItemSelected(14, 2);
    pumpInputThreads(50);
    EXPECT_EQ(pickerWindows(), 1);

    list->menuItemSelected(14, 2);
    pumpInputThreads(50);
    EXPECT_EQ(pickerWindows(), 1);
#else
    GTEST_SKIP() << "a call-out box on this platform";
#endif
}

/** The picker lists every column; a click on one adds it to the list and saves the state. */
TEST_F(ModulatorListColumnPicker, a_click_toggles_a_column_and_saves_the_state)
{
    openPicker();
    ASSERT_EQ(rows->getListBoxModel()->getNumRows(), list->getIdTree().getNumChildren());
    const int index = columnIndexOf("modulatorCustomIndex");
    ASSERT_FALSE(list->getTable()->getHeader().isColumnVisible(index + 1));

    rows->getListBoxModel()->listBoxItemClicked(index, mouseDownAt(*rows, {5.0f, 5.0f}));

    EXPECT_TRUE(list->getTable()->getHeader().isColumnVisible(index + 1));
    EXPECT_TRUE(panel->getProperty(Ids::panelModulatorListColumns)
                    .toString()
                    .contains("id=\"" + juce::String(index + 1) + "\""));

    rows->getListBoxModel()->listBoxItemClicked(index, mouseDownAt(*rows, {5.0f, 5.0f}));
    EXPECT_FALSE(list->getTable()->getHeader().isColumnVisible(index + 1));
}

/** The picker's search ranks the column names as the list's search ranks modulator names. */
TEST_F(ModulatorListColumnPicker, the_search_ranks_like_the_list)
{
    openPicker();
    type("midiMessageCtrl");

    std::vector<std::pair<double, juce::String>> expected;
    for (int i = 0; i < list->getIdTree().getNumChildren(); ++i) {
        const juce::String name = list->getIdTree().getChild(i).getProperty(Ids::name).toString();
        const double score = CtrlrFuzz::scoreMatch("midiMessageCtrl", name);
        if (score > 0.0)
            expected.push_back({score, name});
    }
    std::stable_sort(expected.begin(), expected.end(), [](auto &a, auto &b) { return a.first > b.first; });
    juce::StringArray expectedNames;
    for (auto &e : expected)
        expectedNames.add(e.second);

    ASSERT_GT(expectedNames.size(), 1);
    EXPECT_TRUE(expectedNames[0].startsWith("midiMessageCtrl"));
    EXPECT_EQ(rowNames().joinIntoString(" "), expectedNames.joinIntoString(" "));
}

/** Enter in the picker's search box ticks the top match. */
TEST_F(ModulatorListColumnPicker, enter_ticks_the_top_match)
{
    openPicker();
    type("componentRadioGroupId");
    ASSERT_EQ(rowNames(1).joinIntoString(""), "componentRadioGroupId");

    searchBox->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
    pumpInputThreads(50);

    EXPECT_TRUE(list->getTable()->getHeader().isColumnVisible(columnIndexOf("componentRadioGroupId") + 1));
}

/** Sort visible puts the ticked columns first. */
TEST_F(ModulatorListColumnPicker, sort_visible_puts_ticked_columns_first)
{
    openPicker();
    juce::TextButton *sortVisible = buttonWithText(*picker, "Sort visible");
    ASSERT_NE(sortVisible, nullptr);

    sortVisible->triggerClick();
    pumpInputThreads(50);

    ASSERT_TRUE(sortVisible->getToggleState());
    juce::StringArray first = rowNames(10);
    first.sort(false);
    juce::StringArray expected = juce::StringArray::fromTokens(defaultColumns, " ", "");
    expected.sort(false);
    EXPECT_EQ(first.joinIntoString(" "), expected.joinIntoString(" "));
}

/**
 * The View menu offers the searchable picker by default; its toggle brings back the classic
 * "Visible columns" submenu. The choice is a CtrlrX preference: it is not written into the panel
 * and it holds when the list is opened again.
 */
TEST_F(ModulatorList, the_column_picker_toggle_is_a_ctrlrx_preference)
{
    ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
    ASSERT_NE(openList(), nullptr);

    auto viewMenu = [this] {
        juce::StringArray items;
        juce::PopupMenu menu = list->getMenuForIndex(2, "View");
        for (juce::PopupMenu::MenuItemIterator it(menu); it.next();) {
            const auto &item = it.getItem();
            if (item.subMenu != nullptr)
                items.add("submenu:" + item.text);
            else if (item.itemID == 14 || item.itemID == 15)
                items.add(juce::String(item.itemID) + ":" + item.text + (item.isTicked ? " (ticked)" : ""));
        }
        return items.joinIntoString(" | ");
    };

    EXPECT_EQ(viewMenu(), "15:Searchable column picker (ticked) | 14:Visible columns...");

    list->menuItemSelected(15, 2);
    EXPECT_EQ(viewMenu(), "15:Searchable column picker | submenu:Visible columns");
    EXPECT_FALSE((bool)panel->getCtrlrManagerOwner().getProperty(Ids::ctrlrModulatorListColumnPicker));
    EXPECT_FALSE(panel->getPanelTree().hasProperty(Ids::ctrlrModulatorListColumnPicker));

    closeList();
    ASSERT_NE(openList(), nullptr);
    EXPECT_EQ(viewMenu(), "15:Searchable column picker | submenu:Visible columns");
}

// ----------------------------------------------------------------------------------------------
// Property finder (the search box above the Properties panel)
// ----------------------------------------------------------------------------------------------

class PropertyFinder : public ModulatorList
{
    protected:
        CtrlrPanelFindProperty *finder = nullptr;
        juce::TextEditor *box = nullptr;
        CtrlrPanelComponentProperties *properties = nullptr;

        void selectCutoff()
        {
            ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
            ASSERT_NE(panel->getEditor(), nullptr);
            finder = findChild<CtrlrPanelFindProperty>(*panel->getEditor());
            properties = findChild<CtrlrPanelComponentProperties>(*panel->getEditor());
            ASSERT_NE(finder, nullptr);
            ASSERT_NE(properties, nullptr);
            box = findChild<juce::TextEditor>(*finder);
            ASSERT_NE(box, nullptr);

            CtrlrModulator *m = panel->getModulator("cutoff");
            ASSERT_NE(m, nullptr);
            panel->getEditor()->getSelection()->selectOnly(m->getComponent());
            pumpInputThreads(50);
            ASSERT_TRUE(shownProperties().contains("uiSliderMin"));
        }

        void type(const juce::String &text)
        {
            box->setText(text, true);
            pumpInputThreads(50);
        }

        juce::StringArray shownProperties()
        {
            juce::Array<CtrlrPropertyComponent *> rows;
            findChildren(*properties, rows);
            juce::StringArray names;
            for (auto *row : rows)
                names.add(row->getPropertyName());
            return names;
        }
};

/**
 * The properties are filtered while typing, on the property's name or its description, with the
 * fuzzy match of the modulator list: "sldrmin" has the letters of uiSliderMin in order.
 */
TEST_F(PropertyFinder, typing_filters_the_properties)
{
    selectCutoff();

    type("sldrmin");

    const juce::StringArray shown = shownProperties();
    EXPECT_TRUE(shown.contains("uiSliderMin")) << shown.joinIntoString(" ");
    EXPECT_FALSE(shown.contains("componentRectangle")) << shown.joinIntoString(" ");
    EXPECT_FALSE(shown.contains("name")) << shown.joinIntoString(" ");
}

/** A * or ? typed on purpose is a wildcard, as before. */
TEST_F(PropertyFinder, a_wildcard_still_works)
{
    selectCutoff();

    type("*Rect*");

    const juce::StringArray shown = shownProperties();
    EXPECT_TRUE(shown.contains("componentRectangle")) << shown.joinIntoString(" ");
    EXPECT_FALSE(shown.contains("name")) << shown.joinIntoString(" ");
}

/** The box keeps what was typed (it was rewritten to *text* on Enter). */
TEST_F(PropertyFinder, the_box_keeps_the_typed_text)
{
    selectCutoff();

    type("sldrmin");
    box->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
    pumpInputThreads(50);

    EXPECT_EQ(box->getText(), "sldrmin");
}

/** The x button empties the box and shows every property again. */
TEST_F(PropertyFinder, the_clear_button_shows_all_properties)
{
    selectCutoff();
    const int all = shownProperties().size();
    type("sldrmin");
    ASSERT_LT(shownProperties().size(), all);

    juce::TextButton *clear = buttonWithText(*finder, juce::String::fromUTF8("\xc3\x97"));
    ASSERT_NE(clear, nullptr);
    clear->triggerClick();
    pumpInputThreads(50);

    EXPECT_EQ(box->getText(), "");
    EXPECT_EQ(shownProperties().size(), all);
}
