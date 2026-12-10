#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrPanel/CtrlrPanelModulatorList.h"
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
};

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
