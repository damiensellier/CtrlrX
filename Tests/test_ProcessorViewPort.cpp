#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrManager.h"
#include "CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel/CtrlrPanelViewport.h"
#include "CtrlrPanel/CtrlrViewPortOptions.h"
#include "CtrlrPanel/CtrlrViewport.h"

#include <initializer_list>
#include <optional>
#include <tuple>
#include <utility>

/**
 * The window of an exported (restricted) instance, set by uiViewPortMode: Scrollable (resizable,
 * scroll bars), Fixed (the panel's size, not resizable), Scaled (the panel zoomed to the window,
 * which keeps the panel's aspect ratio).
 *
 * ViewPortOptions: the rules themselves (CtrlrViewPortOptions), for both the plugin editor and the
 * standalone window. ViewPortMigration, ViewPortPanel: panels saved before uiViewPortMode get their
 * mode from the four properties it replaces. ViewPortEditor: the rules on a real plugin editor.
 *
 * A test can't build an exported instance (its panel is read from the plugin binary). The fixture
 * puts the manager in the restricted mode (CtrlrManager::setInstanceModeForTests), copies the panel
 * into the instance tree as an export does, opens it, and then makes the plugin editor. The
 * standalone window needs a window manager for its frame; the GUI walk covers it.
 *
 * Fixture fixture_viewport.panel: canvas 600 x 400, zoom 1, menu bar visible, one slider, no
 * uiViewPortMode, Damien's four properties at their defaults, a saved viewport size 1048 x 512;
 * luaViewPortResized = onViewPortResized, which counts its calls in the Lua global resizedCount.
 */

using Mode = CtrlrViewPortOptions::Mode;
using Attributes = std::initializer_list<std::pair<const char *, juce::var>>;

namespace {
constexpr int menuBar = 24; // ctrlrMenuBarHeight's default

CtrlrViewPortOptions options(Mode mode, int canvasWidth = 800, int canvasHeight = 400, int menuBarHeight = menuBar)
{
    CtrlrViewPortOptions o;
    o.mode = mode;
    o.canvasWidth = canvasWidth;
    o.canvasHeight = canvasHeight;
    o.menuBarHeight = menuBarHeight;
    return o;
}

juce::ValueTree editorTree(Attributes attributes)
{
    juce::ValueTree ed(Ids::uiPanelEditor);
    for (const auto &[name, value] : attributes)
        ed.setProperty(name, value, nullptr);
    return ed;
}
} // namespace

// --- the rules ----------------------------------------------------------------------------------

TEST(ViewPortOptions, mode_names)
{
    EXPECT_EQ(CtrlrViewPortOptions::modeFromString("Scrollable"), Mode::Scrollable);
    EXPECT_EQ(CtrlrViewPortOptions::modeFromString("Fixed"), Mode::Fixed);
    EXPECT_EQ(CtrlrViewPortOptions::modeFromString("Scaled"), Mode::Scaled);
    EXPECT_EQ(CtrlrViewPortOptions::modeFromString(""), Mode::Scrollable);
    EXPECT_EQ(CtrlrViewPortOptions::modeFromString("Stretched"), Mode::Scrollable);
    for (auto m : {Mode::Scrollable, Mode::Fixed, Mode::Scaled})
        EXPECT_EQ(CtrlrViewPortOptions::modeFromString(CtrlrViewPortOptions::modeToString(m)), m);
}

TEST(ViewPortOptions, scrollable_rules)
{
    auto o = options(Mode::Scrollable);
    EXPECT_TRUE(o.resizable());
    EXPECT_TRUE(o.scrollBars());
    auto r = o.windowRules();
    EXPECT_TRUE(r.resizable);
    EXPECT_EQ(r.aspectRatio, 0.0);
    EXPECT_EQ(r.minWidth, -1);
    EXPECT_EQ(r.maxWidth, -1);

    o.resizeLimits = true;
    o.minWidth = 300, o.minHeight = 200, o.maxWidth = 1200;
    EXPECT_EQ(o.windowRules().minWidth, -1) << "the four limits need all four values";
    o.maxHeight = 900;
    r = o.windowRules();
    EXPECT_EQ(std::make_tuple(r.minWidth, r.minHeight, r.maxWidth, r.maxHeight), std::make_tuple(300, 200, 1200, 900));
    o.resizeLimits = false;
    EXPECT_EQ(o.windowRules().minWidth, -1) << "the limits need their switch";
}

TEST(ViewPortOptions, fixed_rules)
{
    const auto o = options(Mode::Fixed);
    EXPECT_FALSE(o.resizable());
    EXPECT_FALSE(o.scrollBars());
    EXPECT_FALSE(o.windowRules().resizable);
}

// The ratio is the window's at 100 %, the menu bar included; without limits the window shrinks to
// half the canvas.
TEST(ViewPortOptions, scaled_ratio_and_half_size_minimum)
{
    const auto o = options(Mode::Scaled, 800, 400);
    EXPECT_TRUE(o.resizable());
    EXPECT_FALSE(o.scrollBars());
    const auto r = o.windowRules();
    EXPECT_DOUBLE_EQ(r.aspectRatio, 800.0 / (400 + menuBar));
    EXPECT_EQ(r.minWidth, 400);
    EXPECT_EQ(r.minHeight, 212);
    EXPECT_EQ(r.maxWidth, -1);
}

TEST(ViewPortOptions, scaled_limits_are_the_two_widths)
{
    auto o = options(Mode::Scaled, 800, 400, 0);
    o.resizeLimits = true;
    o.minWidth = 600, o.maxWidth = 1600, o.minHeight = 999, o.maxHeight = 999;
    const auto r = o.windowRules();
    EXPECT_EQ(std::make_tuple(r.minWidth, r.minHeight, r.maxWidth, r.maxHeight), std::make_tuple(600, 300, 1600, 800));
}

// Damien's four properties don't change the rules any more.
TEST(ViewPortOptions, old_properties_have_no_effect)
{
    const auto o = CtrlrViewPortOptions::fromEditorTree(editorTree({{"uiViewPortResizable", false},
                                                                    {"uiViewPortShowScrollBars", false},
                                                                    {"uiViewPortEnableFixedAspectRatio", true},
                                                                    {"uiViewPortFixedAspectRatio", 2.5}}),
                                                        menuBar);
    EXPECT_EQ(o.mode, Mode::Scrollable);
    EXPECT_TRUE(o.windowRules().resizable);
    EXPECT_EQ(o.windowRules().aspectRatio, 0.0);
    EXPECT_TRUE(o.scrollBars());
}

TEST(ViewPortOptions, from_editor_tree)
{
    const auto o = CtrlrViewPortOptions::fromEditorTree(editorTree({{"uiViewPortMode", "Fixed"},
                                                                    {"uiPanelCanvasRectangle", "0 0 640 480"},
                                                                    {"uiPanelZoom", 1.25},
                                                                    {"uiViewPortWidth", 500},
                                                                    {"uiViewPortHeight", 300}}),
                                                        menuBar);
    EXPECT_EQ(o.mode, Mode::Fixed);
    EXPECT_EQ(std::make_tuple(o.canvasWidth, o.canvasHeight), std::make_tuple(640, 480));
    EXPECT_DOUBLE_EQ(o.zoom, 1.25);
    EXPECT_EQ(std::make_tuple(o.startWidth, o.startHeight), std::make_tuple(500, 300));
    EXPECT_EQ(o.menuBarHeight, menuBar);
}

// "Panel size": the canvas at the saved zoom, plus the menu bar.
TEST(ViewPortOptions, start_size_scrollable_without_a_chosen_size)
{
    auto o = options(Mode::Scrollable, 600, 400);
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(600, 424)) << "first opening: the panel size";
    EXPECT_EQ(o.startSize(juce::Point<int>(700, 500)), juce::Point<int>(700, 500)) << "the size the user left";
    o.zoom = 0.8;
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(480, 344));
    o.zoom = 1.6;
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(960, 664));
    o.menuBarHeight = 0;
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(960, 640));
}

// A start size the author chose wins at every start; larger than the panel is the panel's size.
TEST(ViewPortOptions, start_size_scrollable_with_a_chosen_size)
{
    auto o = options(Mode::Scrollable, 600, 400);
    o.startWidth = 500, o.startHeight = 300;
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(500, 324));
    EXPECT_EQ(o.startSize(juce::Point<int>(700, 500)), juce::Point<int>(500, 324));
    o.startWidth = 1000, o.startHeight = 1000;
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(600, 424));
    o.startWidth = 500, o.startHeight = 0;
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(500, 424));
}

TEST(ViewPortOptions, start_size_fixed_is_the_panel_size)
{
    auto o = options(Mode::Fixed, 600, 400);
    o.zoom = 1.6;
    o.startWidth = 500, o.startHeight = 300;
    EXPECT_EQ(o.startSize(juce::Point<int>(700, 500)), juce::Point<int>(960, 664));
}

TEST(ViewPortOptions, start_size_scaled_is_the_canvas_size)
{
    auto o = options(Mode::Scaled, 600, 400);
    o.zoom = 1.6; // set from the window, so not part of the start size
    o.startWidth = 500, o.startHeight = 300;
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(600, 424));
    EXPECT_EQ(o.startSize(juce::Point<int>(900, 624)), juce::Point<int>(900, 624));
}

// The smaller axis wins, so the whole canvas is shown.
TEST(ViewPortOptions, zoom_fits_the_canvas)
{
    const auto o = options(Mode::Scaled, 800, 400);
    EXPECT_DOUBLE_EQ(o.zoomFor(1600, 800), 2.0);
    EXPECT_DOUBLE_EQ(o.zoomFor(1600, 400), 1.0) << "wide window";
    EXPECT_DOUBLE_EQ(o.zoomFor(400, 800), 0.5) << "tall window";
    EXPECT_DOUBLE_EQ(o.zoomFor(1, 1), MINZOOM);
    EXPECT_DOUBLE_EQ(o.zoomFor(100000, 100000), MAXZOOM);
    EXPECT_DOUBLE_EQ(o.zoomFor(0, 400), o.zoom) << "no area yet: the saved zoom";
}

// A Scaled standalone opens at the canvas size, not the size it was left at: that can be older
// than the panel (francoisuk). The option off: the remembered size. Other modes ignore both options.
TEST(ViewPortOptions, standalone_scaled_fits_the_window_to_the_canvas)
{
    auto o = options(Mode::Scaled, 600, 400);
    const juce::Point<int> display(1920, 1080), remembered(900, 624);
    EXPECT_EQ(o.standaloneStartSize(remembered, display), juce::Point<int>(600, 424));
    o.fitWindowToCanvasOnOpen = false;
    EXPECT_EQ(o.standaloneStartSize(remembered, display), remembered);
    o.mode = Mode::Scrollable;
    o.fitWindowToCanvasOnOpen = true;
    EXPECT_EQ(o.standaloneStartSize(remembered, display), remembered);
}

// A Scaled standalone larger than the display shrinks to it, keeping the ratio; never above 100 %.
TEST(ViewPortOptions, standalone_scaled_fits_the_display)
{
    auto o = options(Mode::Scaled, 2000, 1000);
    EXPECT_EQ(o.standaloneStartSize(std::nullopt, juce::Point<int>(1000, 1000)), juce::Point<int>(1000, 524));
    EXPECT_EQ(o.standaloneStartSize(std::nullopt, juce::Point<int>(4000, 524)), juce::Point<int>(1000, 524))
        << "height";
    EXPECT_EQ(o.standaloneStartSize(std::nullopt, juce::Point<int>(2000, 1024)), juce::Point<int>(2000, 1024))
        << "equal";
    EXPECT_EQ(o.standaloneStartSize(std::nullopt, juce::Point<int>(5000, 5000)), juce::Point<int>(2000, 1024))
        << "larger";
    EXPECT_EQ(o.standaloneStartSize(std::nullopt, juce::Point<int>()), juce::Point<int>(2000, 1024)) << "no display";
    o.autoFitToDisplay = false;
    EXPECT_EQ(o.standaloneStartSize(std::nullopt, juce::Point<int>(1000, 1000)), juce::Point<int>(2000, 1024));
}

// A window fitted to a small display stays there: the minimum is never above the start size.
TEST(ViewPortOptions, scaled_minimum_not_above_the_start_size)
{
    const auto o = options(Mode::Scaled, 2000, 1000);
    EXPECT_EQ(o.windowRules().minWidth, 1000);
    EXPECT_EQ(o.windowRules(juce::Point<int>(800, 424)).minWidth, 800);
}

// --- the migration ------------------------------------------------------------------------------

class ViewPortPanel : public LuaPanel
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

        // fixture_viewport.panel with `attributes` set on its uiPanelEditor (a void var removes one).
        std::unique_ptr<juce::XmlElement> fixture(Attributes attributes)
        {
            auto xml = juce::XmlDocument::parse(
                juce::File::getCurrentWorkingDirectory().getChildFile("fixtures/fixture_viewport.panel"));
            EXPECT_NE(xml, nullptr);
            auto *ed = xml->getChildByName("uiPanelEditor");
            for (const auto &[name, value] : attributes)
                if (value.isVoid())
                    ed->removeAttribute(name);
                else
                    ed->setAttribute(name, value.toString());
            return xml;
        }

        CtrlrPanel *openXml(const juce::XmlElement &xml)
        {
            auto file = juce::File::createTempFile(".panel");
            files.add(file);
            EXPECT_TRUE(xml.writeTo(file));
            const int before = processor->getManager().getNumPanels();
            processor->openFileFromCli(file);
            EXPECT_EQ(processor->getManager().getNumPanels(), before + 1);
            panel = processor->getManager().getPanel(processor->getManager().getNumPanels() - 1);
            pumpInputThreads(100);
            return panel;
        }

        // Open the fixture (as a restricted instance unless `restricted` is false) and make the
        // plugin editor.
        void open(Attributes attributes, bool restricted = true)
        {
            auto xml = fixture(attributes);
            if (restricted) {
                processor->getManager().setInstanceModeForTests(InstanceSingleRestricted);
                processor->getManager().getInstanceTree() = juce::ValueTree::fromXml(*xml);
            }
            allowAndRecordDeviceSends();
            ASSERT_NE(openXml(*xml), nullptr);
            processor->prepareToPlay(44100, BLOCK_SIZE);

            appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
            ASSERT_NE(appEditor, nullptr);
            pumpInputThreads(50);
        }

        juce::var editorProperty(const juce::Identifier &id)
        {
            return panel->getEditor()->getProperty(id);
        }
        Mode mode()
        {
            return CtrlrViewPortOptions::modeFromString(editorProperty(Ids::uiViewPortMode));
        }
};

class ViewPortMigration : public ViewPortPanel, public testing::WithParamInterface<std::tuple<bool, bool, bool>>
{
};

// The 8 combinations of resizable, scroll bars and ratio. First match wins: not resizable -> Fixed,
// ratio -> Scaled, else Scrollable.
TEST_P(ViewPortMigration, old_properties_give_the_mode)
{
    const auto [resizable, scrollBars, ratio] = GetParam();
    allowAndRecordDeviceSends();
    openXml(*fixture({{"uiViewPortResizable", resizable},
                      {"uiViewPortShowScrollBars", scrollBars},
                      {"uiViewPortEnableFixedAspectRatio", ratio}}));
    ASSERT_NE(panel, nullptr);
    EXPECT_EQ(mode(), !resizable ? Mode::Fixed : ratio ? Mode::Scaled : Mode::Scrollable);
}

INSTANTIATE_TEST_SUITE_P(Combinations, ViewPortMigration,
                         testing::Combine(testing::Bool(), testing::Bool(), testing::Bool()));

// The saved size of a panel without a mode was the last window size, not a start size.
TEST_F(ViewPortPanel, migration_clears_the_size)
{
    allowAndRecordDeviceSends();
    openXml(*fixture({}));
    EXPECT_EQ(mode(), Mode::Scrollable);
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortWidth), 0);
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortHeight), 0);
}

// A panel without any of the old properties (older than 5.6.28) is Scrollable.
TEST_F(ViewPortPanel, migration_without_the_old_properties)
{
    allowAndRecordDeviceSends();
    openXml(*fixture({{"uiViewPortResizable", juce::var()},
                      {"uiViewPortShowScrollBars", juce::var()},
                      {"uiViewPortEnableFixedAspectRatio", juce::var()},
                      {"uiViewPortFixedAspectRatio", juce::var()}}));
    EXPECT_EQ(mode(), Mode::Scrollable);
}

TEST_F(ViewPortPanel, a_panel_with_a_mode_is_left_alone)
{
    allowAndRecordDeviceSends();
    openXml(*fixture({{"uiViewPortMode", "Scrollable"},
                      {"uiViewPortResizable", false},
                      {"uiViewPortEnableFixedAspectRatio", true},
                      {"uiViewPortWidth", 500},
                      {"uiViewPortHeight", 300}}));
    EXPECT_EQ(mode(), Mode::Scrollable);
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortWidth), 500);
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortHeight), 300);
}

// The old four stay in the file for older versions; loading the saved panel again changes nothing.
TEST_F(ViewPortPanel, the_old_properties_stay_and_a_second_load_changes_nothing)
{
    allowAndRecordDeviceSends();
    openXml(*fixture({{"uiViewPortShowScrollBars", false}}));
    auto saved = panel->getPanelTree().createXml();
    ASSERT_NE(saved, nullptr);
    auto *ed = saved->getChildByName("uiPanelEditor");
    ASSERT_NE(ed, nullptr);
    for (auto *id : {"uiViewPortResizable", "uiViewPortShowScrollBars", "uiViewPortEnableFixedAspectRatio",
                     "uiViewPortFixedAspectRatio"})
        EXPECT_TRUE(ed->hasAttribute(id)) << id;
    EXPECT_EQ(ed->getStringAttribute("uiViewPortMode"), "Scrollable");

    ed->setAttribute("uiViewPortWidth", 500); // a start size chosen later: the second load keeps it
    saved->setAttribute("panelUID", "8.ViewPort0002");
    openXml(*saved);
    EXPECT_EQ(mode(), Mode::Scrollable);
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortWidth), 500);
}

TEST_F(ViewPortPanel, a_new_panel_gets_the_mode_and_not_the_old_properties)
{
    processor->getManager().addPanel(juce::ValueTree());
    pumpInputThreads(50);
    ASSERT_EQ(processor->getManager().getNumPanels(), 1);
    auto ed = processor->getManager().getPanel(0)->getEditor()->getPanelEditorTree();
    EXPECT_EQ(ed.getProperty(Ids::uiViewPortMode).toString(), "Scrollable");
    EXPECT_EQ((int)ed.getProperty(Ids::uiViewPortWidth), 0);
    for (auto id : {Ids::uiViewPortResizable, Ids::uiViewPortShowScrollBars, Ids::uiViewPortEnableFixedAspectRatio,
                    Ids::uiViewPortFixedAspectRatio})
        EXPECT_FALSE(ed.hasProperty(id)) << id.toString();
}

// The corpus panels that set one of the old four to a value that is not the default (their
// uiPanelEditor attributes, not the panels).
TEST_F(ViewPortPanel, corpus_AJED)
{
    allowAndRecordDeviceSends();
    openXml(*fixture({{"uiPanelCanvasRectangle", "0 0 860 721"},
                      {"uiPanelZoom", 2.23},
                      {"uiViewPortWidth", 1918},
                      {"uiViewPortHeight", 960},
                      {"uiViewPortResizable", 1},
                      {"uiViewPortShowScrollBars", 0},
                      {"uiViewPortEnableFixedAspectRatio", 1},
                      {"uiViewPortFixedAspectRatio", 1.1928},
                      {"uiViewPortEnableResizeLimits", 1},
                      {"uiViewPortMinWidth", 860},
                      {"uiViewPortMinHeight", 721},
                      {"uiViewPortMaxWidth", 1720},
                      {"uiViewPortMaxHeight", 1442}}));
    EXPECT_EQ(mode(), Mode::Scaled);
    const auto o = CtrlrViewPortOptions::fromEditorTree(panel->getEditor()->getPanelEditorTree(), menuBar);
    const auto r = o.windowRules();
    EXPECT_EQ(std::make_tuple(r.minWidth, r.maxWidth), std::make_tuple(860, 1720)) << "its limits stay";
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(860, 721 + menuBar));
}

TEST_F(ViewPortPanel, corpus_C_PLG150_AN)
{
    allowAndRecordDeviceSends();
    openXml(*fixture({{"uiPanelCanvasRectangle", "0 0 754 495"},
                      {"uiViewPortWidth", 1918},
                      {"uiViewPortHeight", 960},
                      {"uiViewPortResizable", 0},
                      {"uiViewPortShowScrollBars", 0},
                      {"uiViewPortFixedAspectRatio", 1.5232}}));
    EXPECT_EQ(mode(), Mode::Fixed);
}

TEST_F(ViewPortPanel, corpus_MU_R201)
{
    allowAndRecordDeviceSends();
    openXml(*fixture({{"uiPanelCanvasRectangle", "0 0 600 262"},
                      {"uiViewPortWidth", 798},
                      {"uiViewPortHeight", 551},
                      {"uiViewPortShowScrollBars", 0},
                      {"uiViewPortEnableFixedAspectRatio", 1},
                      {"uiViewPortFixedAspectRatio", 2.2901}}));
    EXPECT_EQ(mode(), Mode::Scaled);
}

// A saved size a little smaller than the canvas (as in Jomox Airbase99): as a start size the panel
// would open cut off, with scroll bars.
TEST_F(ViewPortPanel, corpus_saved_size_smaller_than_the_canvas)
{
    allowAndRecordDeviceSends();
    openXml(*fixture({{"uiPanelCanvasRectangle", "0 0 921 632"}, {"uiViewPortWidth", 900}, {"uiViewPortHeight", 600}}));
    EXPECT_EQ(mode(), Mode::Scrollable);
    const auto o = CtrlrViewPortOptions::fromEditorTree(panel->getEditor()->getPanelEditorTree(), menuBar);
    EXPECT_EQ(o.startSize(std::nullopt), juce::Point<int>(921, 632 + menuBar));
}

// --- the plugin editor of an exported instance --------------------------------------------------

class ViewPortEditor : public ViewPortPanel
{
    protected:
        CtrlrViewport *panelViewport()
        {
            for (auto *child : panel->getEditor()->getPanelViewport()->getChildren())
                if (auto *v = dynamic_cast<CtrlrViewportImpl *>(child))
                    return v;
            return nullptr;
        }

        bool scrollBarsShown()
        {
            auto *v = panelViewport();
            EXPECT_NE(v, nullptr);
            return v != nullptr && v->isVerticalScrollBarShown() && v->isHorizontalScrollBarShown();
        }

        bool hasCornerGrip()
        {
            for (auto *child : appEditor->getChildren())
                if (dynamic_cast<juce::ResizableCornerComponent *>(child) != nullptr)
                    return true;
            return false;
        }

        juce::ComponentBoundsConstrainer &constrainer()
        {
            auto *c = appEditor->getConstrainer();
            EXPECT_NE(c, nullptr);
            return c != nullptr ? *c : fallback;
        }

        double zoom()
        {
            return editorProperty(Ids::uiPanelZoom);
        }

    private:
        juce::ComponentBoundsConstrainer fallback;
};

// The panel fills the window below the menu bar: the panel tabs are hidden in an exported instance,
// and so is their 1 px border, or a panel at its own size would need scroll bars.
TEST_F(ViewPortEditor, the_panel_fills_the_window)
{
    open({});
    auto *pe = panel->getEditor();
    EXPECT_EQ(appEditor->getLocalArea(pe, pe->getLocalBounds()),
              juce::Rectangle<int>(0, menuBar, appEditor->getWidth(), appEditor->getHeight() - menuBar));
}

// A panel saved before the modes opens Scrollable, at the panel size (its saved size is cleared).
TEST_F(ViewPortEditor, old_panel_opens_scrollable_at_the_panel_size)
{
    open({});
    EXPECT_TRUE(appEditor->isResizable());
    EXPECT_TRUE(scrollBarsShown());
    EXPECT_EQ(constrainer().getFixedAspectRatio(), 0.0);
    EXPECT_EQ(appEditor->getWidth(), 600);
    EXPECT_EQ(appEditor->getHeight(), 400 + menuBar);
}

TEST_F(ViewPortEditor, scrollable_opens_at_the_chosen_size)
{
    open({{"uiViewPortMode", "Scrollable"}, {"uiViewPortWidth", 500}, {"uiViewPortHeight", 300}});
    EXPECT_EQ(appEditor->getWidth(), 500);
    EXPECT_EQ(appEditor->getHeight(), 300 + menuBar);
    EXPECT_TRUE(hasCornerGrip());
}

TEST_F(ViewPortEditor, scrollable_limits)
{
    open({{"uiViewPortMode", "Scrollable"},
          {"uiViewPortEnableResizeLimits", true},
          {"uiViewPortMinWidth", 300},
          {"uiViewPortMinHeight", 200},
          {"uiViewPortMaxWidth", 1200},
          {"uiViewPortMaxHeight", 900}});
    EXPECT_EQ(constrainer().getMinimumWidth(), 300);
    EXPECT_EQ(constrainer().getMaximumHeight(), 900);
}

// In Scrollable, uiViewPortWidth/Height are the author's start size: a resize doesn't change them.
TEST_F(ViewPortEditor, scrollable_keeps_the_start_size)
{
    open({{"uiViewPortMode", "Scrollable"}, {"uiViewPortWidth", 500}, {"uiViewPortHeight", 300}});
    appEditor->setSize(560, 380);
    pumpInputThreads(50);
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortWidth), 500);
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortHeight), 300);
}

// Fixed: the panel's size at its saved zoom, not resizable, no corner grip, no scroll bars.
TEST_F(ViewPortEditor, fixed)
{
    open({{"uiViewPortMode", "Fixed"}, {"uiPanelZoom", 1.5}});
    EXPECT_FALSE(appEditor->isResizable());
    EXPECT_FALSE(hasCornerGrip());
    EXPECT_FALSE(scrollBarsShown());
    EXPECT_EQ(appEditor->getWidth(), 900);
    EXPECT_EQ(appEditor->getHeight(), 600 + menuBar);
    EXPECT_DOUBLE_EQ(zoom(), 1.5);
}

// A panel saved as not resizable becomes Fixed: no grip any more (JUCE kept one before).
TEST_F(ViewPortEditor, old_not_resizable_panel_has_no_corner_grip)
{
    open({{"uiViewPortResizable", false}});
    EXPECT_FALSE(appEditor->isResizable());
    EXPECT_FALSE(hasCornerGrip());
}

// Scaled: the canvas fits the panel's area; the window keeps the ratio and shrinks to half size.
TEST_F(ViewPortEditor, scaled)
{
    open({{"uiViewPortMode", "Scaled"}, {"uiPanelZoom", 1.5}});
    EXPECT_TRUE(appEditor->isResizable());
    EXPECT_TRUE(hasCornerGrip());
    EXPECT_FALSE(scrollBarsShown());
    EXPECT_EQ(appEditor->getWidth(), 600);
    EXPECT_EQ(appEditor->getHeight(), 400 + menuBar);
    EXPECT_DOUBLE_EQ(constrainer().getFixedAspectRatio(), 600.0 / (400 + menuBar));
    EXPECT_EQ(constrainer().getMinimumWidth(), 300);
    EXPECT_DOUBLE_EQ(zoom(), 1.0) << "the saved zoom gives way to the window's";

    appEditor->setSize(1200, 2 * 400 + menuBar);
    pumpInputThreads(50);
    EXPECT_DOUBLE_EQ(zoom(), 2.0);
    appEditor->setSize(300, 200 + menuBar);
    pumpInputThreads(50);
    EXPECT_DOUBLE_EQ(zoom(), 0.5);
}

// The zoom must not cause another resize: one window resize, one luaViewPortResized call.
TEST_F(ViewPortEditor, scaled_resize_calls_the_lua_method_once)
{
    open({{"uiViewPortMode", "Scaled"}});
    const double before = luaNumber("resizedCount");
    appEditor->setSize(900, 600 + menuBar);
    pumpInputThreads(50);
    EXPECT_DOUBLE_EQ(luaNumber("resizedCount") - (std::isnan(before) ? 0 : before), 1.0);
}

// In the other modes uiViewPortWidth/Height follow the panel, as before.
TEST_F(ViewPortEditor, scaled_writes_the_current_size)
{
    open({{"uiViewPortMode", "Scaled"}});
    appEditor->setSize(900, 600 + menuBar);
    pumpInputThreads(50);
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortWidth), panel->getEditor()->getWidth());
    EXPECT_EQ((int)editorProperty(Ids::uiViewPortHeight), panel->getEditor()->getHeight());
}

// A panel opened in CtrlrX itself (not an export) ignores the mode.
TEST_F(ViewPortEditor, not_restricted_ignores_the_mode)
{
    open({{"uiViewPortMode", "Scaled"}, {"uiPanelZoom", 1.5}}, false);
    EXPECT_TRUE(scrollBarsShown());
    appEditor->setSize(1000, 700);
    pumpInputThreads(50);
    EXPECT_DOUBLE_EQ(zoom(), 1.5);
}

// John's line set the zoom to 1 when the editor enters edit mode; the saved zoom stays here.
TEST_F(ViewPortEditor, edit_mode_keeps_the_zoom)
{
    open({{"uiViewPortMode", "Scaled"}, {"uiPanelZoom", 1.6}}, false);
    panel->getEditor()->setProperty(Ids::uiPanelEditMode, true);
    pumpInputThreads(50);
    EXPECT_DOUBLE_EQ(zoom(), 1.6);
    panel->getEditor()->setProperty(Ids::uiPanelEditMode, false);
    pumpInputThreads(50);
    EXPECT_DOUBLE_EQ(zoom(), 1.6);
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

// The user's size is kept when the editor opens again, in every mode that is resizable.
TEST_F(ViewPortEditor, reopen_keeps_the_users_size)
{
    open({{"uiViewPortMode", "Scaled"}});
    appEditor->setSize(900, 636); // the ratio's height for 900: 900 * 424 / 600
    appEditor.reset();
    appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
    ASSERT_NE(appEditor, nullptr);
    EXPECT_EQ(appEditor->getWidth(), 900);
    EXPECT_EQ(appEditor->getHeight(), 636);
}
