#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrManager.h"
#include "CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel/CtrlrPanelViewport.h"
#include "CtrlrPanel/CtrlrViewport.h"

#include <initializer_list>
#include <utility>

/**
 * The window of an exported (restricted) instance: is it resizable, does it keep an aspect ratio,
 * which size limits apply, does the panel get scroll bars.
 *
 * A test can't build an exported instance (its panel is read from the plugin binary). The fixture
 * puts the manager in the restricted mode (CtrlrManager::setInstanceModeForTests), copies the panel
 * into the instance tree as an export does, opens it, and then makes the plugin editor. The
 * standalone window needs a window manager for its frame; the GUI walk covers it.
 *
 * Fixture fixture_viewport.panel: canvas 600 x 400, menu bar visible, one slider, saved ratio 1.5;
 * luaViewPortResized = onViewPortResized, which counts its calls in the Lua global resizedCount.
 */

namespace {
constexpr int menuBarHeight = 24; // ctrlrMenuBarHeight's default
} // namespace

class ViewPortEditor : public LuaPanel
{
    protected:
        std::unique_ptr<CtrlrEditor> appEditor;
        juce::File panelFile;

        void TearDown() override
        {
            appEditor.reset();
            LuaPanel::TearDown();
            panelFile.deleteFile();
        }

        // Write fixture_viewport.panel with `editor` set on its uiPanelEditor, open it (as a
        // restricted instance unless `restricted` is false) and make the editor.
        void open(std::initializer_list<std::pair<const char *, juce::var>> editor, bool restricted = true)
        {
            auto xml = juce::XmlDocument::parse(
                juce::File::getCurrentWorkingDirectory().getChildFile("fixtures/fixture_viewport.panel"));
            ASSERT_NE(xml, nullptr);
            auto *ed = xml->getChildByName("uiPanelEditor");
            ASSERT_NE(ed, nullptr);
            for (const auto &[name, value] : editor)
                ed->setAttribute(name, value.toString());

            panelFile = juce::File::createTempFile(".panel");
            ASSERT_TRUE(xml->writeTo(panelFile));

            if (restricted) {
                processor->getManager().setInstanceModeForTests(InstanceSingleRestricted);
                processor->getManager().getInstanceTree() = juce::ValueTree::fromXml(*xml);
            }

            allowAndRecordDeviceSends();
            processor->openFileFromCli(panelFile);
            ASSERT_EQ(processor->getManager().getNumPanels(), 1);
            panel = processor->getManager().getPanel(0);
            processor->prepareToPlay(44100, BLOCK_SIZE);
            pumpInputThreads(100);

            appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
            ASSERT_NE(appEditor, nullptr);
            pumpInputThreads(50);
        }

        juce::ComponentBoundsConstrainer &constrainer()
        {
            auto *c = appEditor->getConstrainer();
            EXPECT_NE(c, nullptr);
            return c != nullptr ? *c : fallback;
        }

        CtrlrViewport *panelViewport()
        {
            for (auto *child : panel->getEditor()->getPanelViewport()->getChildren())
                if (auto *v = dynamic_cast<CtrlrViewportImpl *>(child))
                    return v;
            return nullptr;
        }

        void expectLimits(int minW, int minH, int maxW, int maxH)
        {
            EXPECT_EQ(constrainer().getMinimumWidth(), minW);
            EXPECT_EQ(constrainer().getMinimumHeight(), minH);
            EXPECT_EQ(constrainer().getMaximumWidth(), maxW);
            EXPECT_EQ(constrainer().getMaximumHeight(), maxH);
        }

        // JUCE's defaults: what an editor has when nobody set limits.
        void expectNoLimits()
        {
            const juce::ComponentBoundsConstrainer none;
            expectLimits(none.getMinimumWidth(), none.getMinimumHeight(), none.getMaximumWidth(),
                         none.getMaximumHeight());
        }

    private:
        juce::ComponentBoundsConstrainer fallback;
};

// The defaults: resizable, scroll bars, no ratio, no limits; the window opens at the canvas size
// plus the menu bar.
TEST_F(ViewPortEditor, defaults_resizable_with_scroll_bars)
{
    open({});
    EXPECT_TRUE(appEditor->isResizable());
    EXPECT_EQ(constrainer().getFixedAspectRatio(), 0.0);
    expectNoLimits();
    ASSERT_NE(panelViewport(), nullptr);
    EXPECT_TRUE(panelViewport()->isVerticalScrollBarShown());
    EXPECT_TRUE(panelViewport()->isHorizontalScrollBarShown());
    EXPECT_EQ(appEditor->getWidth(), 600);
    EXPECT_EQ(appEditor->getHeight(), 400 + menuBarHeight);
}

TEST_F(ViewPortEditor, not_resizable)
{
    open({{"uiViewPortResizable", false}});
    EXPECT_FALSE(appEditor->isResizable());
}

TEST_F(ViewPortEditor, no_scroll_bars)
{
    open({{"uiViewPortShowScrollBars", false}});
    ASSERT_NE(panelViewport(), nullptr);
    EXPECT_FALSE(panelViewport()->isVerticalScrollBarShown());
    EXPECT_FALSE(panelViewport()->isHorizontalScrollBarShown());
}

// The ratio is the canvas' (2), not the saved 1.5: CtrlrPanelEditor writes the canvas ratio into
// uiViewPortFixedAspectRatio when the canvas rectangle is restored. Without limits the start size is
// the minimum.
TEST_F(ViewPortEditor, ratio_without_limits_keeps_the_start_size_as_minimum)
{
    open({{"uiPanelCanvasRectangle", "0 0 800 400"}, {"uiViewPortEnableFixedAspectRatio", true}});
    EXPECT_TRUE(appEditor->isResizable());
    EXPECT_DOUBLE_EQ(constrainer().getFixedAspectRatio(), 2.0);
    EXPECT_EQ(constrainer().getMinimumWidth(), 800);
    EXPECT_EQ(constrainer().getMinimumHeight(), 400 + menuBarHeight);
}

// With the ratio, the limits are the two widths; the heights follow from the ratio.
TEST_F(ViewPortEditor, ratio_with_min_and_max_width)
{
    open({{"uiPanelCanvasRectangle", "0 0 800 400"},
          {"uiViewPortEnableFixedAspectRatio", true},
          {"uiViewPortEnableResizeLimits", true},
          {"uiViewPortMinWidth", 400},
          {"uiViewPortMaxWidth", 1600}});
    EXPECT_DOUBLE_EQ(constrainer().getFixedAspectRatio(), 2.0);
    expectLimits(400, 200, 1600, 800);
}

// With the ratio and all four limits, the heights are still taken from the ratio (the branch for
// all four is never reached).
TEST_F(ViewPortEditor, ratio_with_all_four_limits_uses_the_widths)
{
    open({{"uiPanelCanvasRectangle", "0 0 800 400"},
          {"uiViewPortEnableFixedAspectRatio", true},
          {"uiViewPortEnableResizeLimits", true},
          {"uiViewPortMinWidth", 400},
          {"uiViewPortMinHeight", 300},
          {"uiViewPortMaxWidth", 1600},
          {"uiViewPortMaxHeight", 900}});
    expectLimits(400, 200, 1600, 800);
}

// With the ratio and only one width, nothing is limited, not even the start size.
TEST_F(ViewPortEditor, ratio_with_incomplete_limits)
{
    open({{"uiPanelCanvasRectangle", "0 0 800 400"},
          {"uiViewPortEnableFixedAspectRatio", true},
          {"uiViewPortEnableResizeLimits", true},
          {"uiViewPortMinWidth", 400}});
    EXPECT_DOUBLE_EQ(constrainer().getFixedAspectRatio(), 2.0);
    expectNoLimits();
}

TEST_F(ViewPortEditor, limits_without_ratio)
{
    open({{"uiViewPortEnableResizeLimits", true},
          {"uiViewPortMinWidth", 300},
          {"uiViewPortMinHeight", 200},
          {"uiViewPortMaxWidth", 1200},
          {"uiViewPortMaxHeight", 900}});
    EXPECT_EQ(constrainer().getFixedAspectRatio(), 0.0);
    expectLimits(300, 200, 1200, 900);
}

// Without the ratio, the limits need all four values.
TEST_F(ViewPortEditor, incomplete_limits_without_ratio_are_ignored)
{
    open({{"uiViewPortEnableResizeLimits", true}, {"uiViewPortMinWidth", 300}, {"uiViewPortMinHeight", 200}});
    expectNoLimits();
}

// The limits are switched off by their own property.
TEST_F(ViewPortEditor, limits_need_their_switch)
{
    open({{"uiViewPortMinWidth", 300},
          {"uiViewPortMinHeight", 200},
          {"uiViewPortMaxWidth", 1200},
          {"uiViewPortMaxHeight", 900}});
    expectNoLimits();
}

// A panel opened in CtrlrX itself (not an export) ignores all of it.
TEST_F(ViewPortEditor, not_restricted_ignores_the_viewport_properties)
{
    open({{"uiViewPortResizable", false},
          {"uiViewPortShowScrollBars", false},
          {"uiViewPortEnableFixedAspectRatio", true}},
         false);
    ASSERT_NE(panelViewport(), nullptr);
    EXPECT_TRUE(panelViewport()->isVerticalScrollBarShown());
    if (auto *c = appEditor->getConstrainer())
        EXPECT_EQ(c->getFixedAspectRatio(), 0.0);
}

// Closing and opening the editor again (a host does it all the time) keeps its size: the saved
// bounds include the menu bar.
TEST_F(ViewPortEditor, reopen_keeps_the_size)
{
    open({});
    const auto first = appEditor->getBounds();
    appEditor.reset();
    appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
    ASSERT_NE(appEditor, nullptr);
    EXPECT_EQ(appEditor->getBounds(), first);
}

// The panel fills the window below the menu bar: the panel tabs are hidden in an exported instance,
// and so is their 1 px border, or a panel at its own size would need scroll bars.
TEST_F(ViewPortEditor, the_panel_fills_the_window)
{
    open({});
    auto *pe = panel->getEditor();
    EXPECT_EQ(appEditor->getLocalArea(pe, pe->getLocalBounds()),
              juce::Rectangle<int>(0, menuBarHeight, appEditor->getWidth(), appEditor->getHeight() - menuBarHeight));
}
