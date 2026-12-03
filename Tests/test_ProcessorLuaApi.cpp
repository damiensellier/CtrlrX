#include "test_ProcessorLuaFixture.h"

#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrModulator/CtrlrModulator.h"

#include <cstdlib>

/**
 * Lua API that the 8.0 line added after JUCE 8, from John Goodland's (dnaldoog) JUCE 8 line:
 * GlyphArrangementOptions, panel:isWaylandSession(), PopupMenu:setLookAndFeel(), the Rectangle
 * forms of Path:addRectangle() and addRoundedRectangle() and PluginHostType:isArdour(). Each
 * test calls the binding from panel Lua, as a panel script does.
 */
class LuaApi : public LuaPanel
{
};

// ----------------------------------------------------------------------------------------------
// GlyphArrangementOptions
// ----------------------------------------------------------------------------------------------

TEST_F(LuaApi, glyph_arrangement_options_keep_what_was_set)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_values.panel"), nullptr);

    ASSERT_TRUE(runLua("local o = GlyphArrangementOptions()\n"
                       "_spacing, _multiple = o:getLineSpacing(), o:getLineHeightMultiple()\n"
                       "local s = o:withLineSpacing(20):withLineHeightMultiple(1.5)\n"
                       "_newSpacing, _newMultiple = s:getLineSpacing(), s:getLineHeightMultiple()\n"
                       "_oldSpacing = o:getLineSpacing()"));

    EXPECT_EQ(luaNumber("_spacing"), 0.0) << "JUCE's default";
    EXPECT_EQ(luaNumber("_multiple"), 1.0) << "JUCE's default";
    EXPECT_EQ(luaNumber("_newSpacing"), 20.0);
    EXPECT_EQ(luaNumber("_newMultiple"), 1.5);
    EXPECT_EQ(luaNumber("_oldSpacing"), 0.0) << "with...() returns a copy";
}

/**
 * The 9-argument drawFittedText() forms take the options: line spacing moves the second line
 * down. The lowest painted row is measured with and without 20 pixels of spacing.
 */
TEST_F(LuaApi, draw_fitted_text_uses_the_line_spacing_of_the_options)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_values.panel"), nullptr);

    // On Windows JUCE 8 backs the Image with Direct2D: the drawing reaches the pixels only when the
    // Graphics ends, so it is dropped and collected before getPixelAt.
    ASSERT_TRUE(runLua("local function lowestRow(options, rectangleForm)\n"
                       "  local img = Image(Image.ARGB, 100, 100, true)\n"
                       "  do\n"
                       "    local g = Graphics(img)\n"
                       "    g:setColour(Colour(0xffffffff))\n"
                       "    local j = Justification(Justification.topLeft)\n"
                       "    if rectangleForm then\n"
                       "      g:drawFittedText('AB\\nAB', Rectangle(0, 0, 100, 100), j, 2, 1.0, options)\n"
                       "    else\n"
                       "      g:drawFittedText('AB\\nAB', 0, 0, 100, 100, j, 2, 1.0, options)\n"
                       "    end\n"
                       "  end\n"
                       "  collectgarbage('collect')\n"
                       "  local lowest = -1\n"
                       "  for y = 0, 99 do for x = 0, 99 do\n"
                       "    if img:getPixelAt(x, y):getAlpha() > 0 then lowest = y end\n"
                       "  end end\n"
                       "  return lowest\n"
                       "end\n"
                       "local plain = GlyphArrangementOptions()\n"
                       "local spaced = plain:withLineSpacing(20)\n"
                       "_plain = lowestRow(plain, false)\n"
                       "_spaced = lowestRow(spaced, false)\n"
                       "_plainRect = lowestRow(plain, true)\n"
                       "_spacedRect = lowestRow(spaced, true)"));

    EXPECT_GT(luaNumber("_plain"), 0.0) << "nothing was drawn";
    EXPECT_NEAR(luaNumber("_spaced") - luaNumber("_plain"), 20.0, 2.0);
    EXPECT_GT(luaNumber("_plainRect"), 0.0) << "the Rectangle form drew nothing";
    EXPECT_NEAR(luaNumber("_spacedRect") - luaNumber("_plainRect"), 20.0, 2.0);
}

// ----------------------------------------------------------------------------------------------
// panel:isWaylandSession()
// ----------------------------------------------------------------------------------------------

/**
 * Each ctest case is its own process, so the test may change the environment. On Linux the
 * session is Wayland when XDG_SESSION_TYPE says so (any case) or, without it, when
 * WAYLAND_DISPLAY is set. Elsewhere it is never Wayland.
 */
TEST_F(LuaApi, is_wayland_session_reads_the_session_environment)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_values.panel"), nullptr);

    const auto ask = [this] {
        if (! runLua("_wayland = panel:isWaylandSession() and 1 or 0"))
            return -1.0;
        return luaNumber("_wayland");
    };

#if JUCE_WINDOWS
    _putenv_s ("XDG_SESSION_TYPE", "Wayland");
    EXPECT_EQ(ask(), 0.0);
#else
    unsetenv ("XDG_SESSION_TYPE");
    unsetenv ("WAYLAND_DISPLAY");
    EXPECT_EQ(ask(), 0.0) << "neither variable set";

    setenv ("XDG_SESSION_TYPE", "x11", 1);
    EXPECT_EQ(ask(), 0.0);

   #if JUCE_LINUX
    setenv ("XDG_SESSION_TYPE", "Wayland", 1);
    EXPECT_EQ(ask(), 1.0) << "the case of XDG_SESSION_TYPE doesn't matter";

    unsetenv ("XDG_SESSION_TYPE");
    setenv ("WAYLAND_DISPLAY", "wayland-0", 1);
    EXPECT_EQ(ask(), 1.0) << "WAYLAND_DISPLAY without XDG_SESSION_TYPE";

    setenv ("WAYLAND_DISPLAY", "", 1);
    EXPECT_EQ(ask(), 0.0) << "an empty WAYLAND_DISPLAY";
   #else
    setenv ("XDG_SESSION_TYPE", "wayland", 1);
    EXPECT_EQ(ask(), 0.0) << "never Wayland outside Linux";
   #endif
#endif
}

// ----------------------------------------------------------------------------------------------
// Small additions
// ----------------------------------------------------------------------------------------------

TEST_F(LuaApi, path_takes_the_rectangle_forms)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_values.panel"), nullptr);

    ASSERT_TRUE(runLua("local p = Path()\n"
                       "p:addRectangle(RectangleFloat(10, 20, 30, 40))\n"
                       "local b = p:getBounds()\n"
                       "_x, _y, _w, _h = b:getX(), b:getY(), b:getWidth(), b:getHeight()\n"
                       "local r = Path()\n"
                       "r:addRoundedRectangle(RectangleFloat(5, 6, 50, 60), 4, 4)\n"
                       "local rb = r:getBounds()\n"
                       "_rx, _ry, _rw, _rh = rb:getX(), rb:getY(), rb:getWidth(), rb:getHeight()"));

    EXPECT_EQ(luaNumber("_x"), 10.0);
    EXPECT_EQ(luaNumber("_y"), 20.0);
    EXPECT_EQ(luaNumber("_w"), 30.0);
    EXPECT_EQ(luaNumber("_h"), 40.0);
    EXPECT_EQ(luaNumber("_rx"), 5.0);
    EXPECT_EQ(luaNumber("_ry"), 6.0);
    EXPECT_EQ(luaNumber("_rw"), 50.0);
    EXPECT_EQ(luaNumber("_rh"), 60.0);
}

TEST_F(LuaApi, plugin_host_type_knows_ardour)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_values.panel"), nullptr);

    ASSERT_TRUE(runLua("_ardour = PluginHostType():isArdour() and 1 or 0"));
    EXPECT_EQ(luaNumber("_ardour"), 0.0) << "the test binary is not Ardour";
}

TEST_F(LuaApi, popup_menu_set_look_and_feel_takes_a_lua_look_and_feel_and_nil)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_values.panel"), nullptr);

    ASSERT_TRUE(runLua("local lf = LookAndFeel()\n"
                       "local m = PopupMenu()\n"
                       "m:addItem(1, 'One', true, false)\n"
                       "m:setLookAndFeel(lf)\n"
                       "m:setLookAndFeel(nil)\n"
                       "_items = m:getNumItems()"));
    EXPECT_EQ(luaNumber("_items"), 1.0);
}

// ----------------------------------------------------------------------------------------------
// The asynchronous forms and their callback guard (CtrlrLuaCallback)
// ----------------------------------------------------------------------------------------------

/**
 * utils.questionWindowAsync, askForTextInputWindowAsync, PopupMenu:showAsync / showAtAsync,
 * AlertWindow:runModalLoopAsync and utils.colourPicker return at once; their Lua callback runs
 * later from the message loop, once the dialog has closed. The AW and PU test hooks answer the
 * alerts and menus. The callback must never run once its panel's Lua state is closed (the panel
 * closed while the dialog was open), and a Lua error in it gives the "Callback error" alert.
 */
class LuaAsync : public LuaPanel
{
protected:
    juce::Array<AW::Request> alerts;
    std::function<int (const AW::Request &)> answerAlert = [] (const AW::Request &) { return 1; };
    int menuAnswer = 0;
    int menus = 0;
    juce::PopupMenu::Options menuOptions;
    juce::StringArray menuItems;

    void SetUp() override
    {
        LuaPanel::SetUp();
        AW::testAnswer() = [this] (const AW::Request &request) {
            alerts.add (request);
            return answerAlert (request);
        };
        PU::testAnswer() = [this] (const juce::PopupMenu &menu, const juce::PopupMenu::Options &options) {
            ++menus;
            menuOptions = options;
            menuItems.clear();
            for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
                menuItems.add (it.getItem().text);
            return menuAnswer;
        };
    }

    void TearDown() override
    {
        AW::testAnswer() = nullptr;
        PU::testAnswer() = nullptr;
        LuaPanel::TearDown();
    }

    static void pump (int ms = 200) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    int pending() { return panel->getCtrlrLuaManager().getNumPendingCallbacks(); }

    int alertsTitled (const juce::String &title) const
    {
        int n = 0;
        for (const auto &a : alerts)
            n += a.title == title ? 1 : 0;
        return n;
    }

    void closePanel()
    {
        processor->getManager().removePanel (panel->getEditor (false));
        ASSERT_EQ(processor->getManager().getNumPanels(), 0);
        panel = nullptr;
    }
};

TEST_F(LuaAsync, question_window_async_calls_back_with_the_answer_after_it_closed)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    for (const bool first : { true, false })
    {
        answerAlert = [first] (const AW::Request &) { return AW::resultForButton (first ? 0 : 1, 2); };
        ASSERT_TRUE(runLua("_calls, _answer = 0, nil\n"
                           "utils.questionWindowAsync('Sure?', 'Really?', 'Yes', 'No', function(ok)\n"
                           "  _calls = _calls + 1\n"
                           "  _answer = ok and 1 or 0\n"
                           "end)\n"
                           "_callsInChunk = _calls"));
        EXPECT_EQ(luaNumber("_callsInChunk"), 0.0) << "the callback must not run inside the call";
        ASSERT_EQ(alerts.size(), first ? 1 : 2);
        EXPECT_EQ(alerts.getLast().title, "Sure?");
        EXPECT_EQ(alerts.getLast().message, "Really?");
        EXPECT_EQ(alerts.getLast().buttons, juce::StringArray ("Yes", "No"));

        pump();
        EXPECT_EQ(luaNumber("_calls"), 1.0);
        EXPECT_EQ(luaNumber("_answer"), first ? 1.0 : 0.0);
        EXPECT_EQ(pending(), 0) << "the callback is released after it ran";
    }
}

TEST_F(LuaAsync, ask_for_text_input_window_async_gives_the_text_or_minus_1)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    for (const bool ok : { true, false })
    {
        answerAlert = [ok] (const AW::Request &request) {
            auto *window = dynamic_cast<juce::AlertWindow *> (request.window);
            if (window == nullptr || window->getTextEditor ("userInput") == nullptr)
                return -99;
            window->getTextEditor ("userInput")->setText ("typed");
            return ok ? 1 : 0;
        };
        ASSERT_TRUE(runLua("_text = nil\n"
                           "utils.askForTextInputWindowAsync('Name', 'Enter a name', 'initial', 'Label', false, 'OK', 'Cancel',\n"
                           "  function(text) _text = text end)\n"
                           "_textInChunk = _text or 'none'"));
        EXPECT_EQ(luaString("_textInChunk"), "none");
        ASSERT_FALSE(alerts.isEmpty());
        EXPECT_EQ(alerts.getLast().title, "Name");

        pump();
        EXPECT_EQ(luaString("_text"), ok ? "typed" : "-1");
        EXPECT_EQ(pending(), 0);
    }
}

TEST_F(LuaAsync, popup_menu_show_async_calls_back_only_for_a_chosen_item)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    ASSERT_TRUE(runLua("m = PopupMenu()\n"
                       "m:addItem(1, 'One', true, false)\n"
                       "m:addItem(2, 'Two', true, false)\n"
                       "_calls, _result = 0, nil\n"
                       "cb = function(r) _calls = _calls + 1 _result = r end"));

    menuAnswer = 2;
    ASSERT_TRUE(runLua("m:showAsync(cb)\n_callsInChunk = _calls"));
    EXPECT_EQ(luaNumber("_callsInChunk"), 0.0);
    EXPECT_EQ(menuItems, juce::StringArray ("One", "Two"));
    pump();
    EXPECT_EQ(luaNumber("_calls"), 1.0);
    EXPECT_EQ(luaNumber("_result"), 2.0);

    menuAnswer = 0;
    ASSERT_TRUE(runLua("m:showAsync(0, 100, 2, 30, cb)"));
    EXPECT_EQ(menuOptions.getMinimumWidth(), 100);
    EXPECT_EQ(menuOptions.getMaximumNumColumns(), 2);
    EXPECT_EQ(menuOptions.getStandardItemHeight(), 30);
    pump();
    EXPECT_EQ(luaNumber("_calls"), 1.0) << "dismissed: no callback, as on John Goodland's line";
    EXPECT_EQ(menus, 2);
    EXPECT_EQ(pending(), 0) << "released also when it was not called";
}

TEST_F(LuaAsync, popup_menu_show_at_async_targets_the_component_and_calls_back_also_for_0)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    ASSERT_TRUE(runLua("m = PopupMenu()\n"
                       "m:addItem(1, 'One', true, false)\n"
                       "comp = panel:getModulatorByName('target'):getComponent()\n"
                       "_results = {}\n"
                       "cb = function(r) _results[#_results + 1] = r end"));
    CtrlrComponent *comp = panel->getModulator ("target")->getComponent();

    menuAnswer = 1;
    ASSERT_TRUE(runLua("m:showAtAsync(comp, cb)"));
    EXPECT_EQ(menuOptions.getTargetComponent(), comp);
    menuAnswer = 0;
    ASSERT_TRUE(runLua("m:showAtAsync(comp, 24, cb)"));
    EXPECT_EQ(menuOptions.getTargetComponent(), comp);
    EXPECT_EQ(menuOptions.getStandardItemHeight(), 24);
    pump();

    ASSERT_TRUE(runLua("_n, _first, _second = #_results, _results[1], _results[2]"));
    EXPECT_EQ(luaNumber("_n"), 2.0);
    EXPECT_EQ(luaNumber("_first"), 1.0);
    EXPECT_EQ(luaNumber("_second"), 0.0) << "dismissed: called with 0, as on John Goodland's line";
    EXPECT_EQ(pending(), 0);
}

TEST_F(LuaAsync, alert_window_run_modal_loop_async_calls_the_modal_handler_after_it_closed)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    answerAlert = [] (const AW::Request &request) { return request.window != nullptr ? 7 : -1; };
    ASSERT_TRUE(runLua("_result, _sameWindow = nil, nil\n"
                       "do\n"
                       "  local w = AlertWindow('Lua window', 'Message', AlertWindow.QuestionIcon)\n"
                       "  w:addButton('OK', 7, KeyPress(), KeyPress())\n"
                       "  w:setModalHandler(function(result, window)\n"
                       "    _result = result\n"
                       "    _sameWindow = window:getNumButtons()\n"
                       "  end)\n"
                       "  w:runModalLoopAsync()\n"
                       "end\n"
                       "collectgarbage('collect')\n"
                       "_resultInChunk = _result or -1"));
    EXPECT_EQ(luaNumber("_resultInChunk"), -1.0);
    ASSERT_EQ(alerts.size(), 1);
    EXPECT_EQ(alerts[0].title, "Lua window");
    EXPECT_EQ(pending(), 1) << "the open window holds its callback";

    pump();
    EXPECT_EQ(luaNumber("_result"), 7.0);
    EXPECT_EQ(luaNumber("_sameWindow"), 1.0) << "the handler gets the window, kept alive while it was open";
    EXPECT_EQ(pending(), 0);
}

TEST_F(LuaAsync, a_lua_error_in_the_callback_gives_the_callback_error_alert)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    ASSERT_TRUE(runLua("utils.questionWindowAsync('Q', 'M', 'OK', 'Cancel', function(ok) error('boom') end)"));
    pump();
    pump();

    ASSERT_EQ(alerts.size(), 2);
    EXPECT_EQ(alerts[1].title, "Callback error: utils.questionWindowAsync");
    EXPECT_TRUE(alerts[1].message.contains ("boom")) << alerts[1].message;
    EXPECT_EQ(pending(), 0);
}

TEST_F(LuaAsync, a_callback_that_is_not_a_function_is_ignored)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    ASSERT_TRUE(runLua("utils.questionWindowAsync('Q', 'M', 'OK', 'Cancel', nil)"));
    pump();
    EXPECT_EQ(alerts.size(), 1) << "no error alert";
    EXPECT_EQ(pending(), 0);
}

/**
 * The panel closes while its dialogs are open (their answers already queued): no callback runs,
 * and no Lua value is released on the closed state (the memcheck gate runs these). A callback
 * that ran would ask a question, which the hook would count.
 */
TEST_F(LuaAsync, callbacks_do_not_run_after_the_panel_closed)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    menuAnswer = 1;
    ASSERT_TRUE(runLua("local ran = function() utils.questionWindowAsync('ran', '', 'OK', 'Cancel', nil) end\n"
                       "utils.questionWindowAsync('Q', 'M', 'OK', 'Cancel', ran)\n"
                       "utils.askForTextInputWindowAsync('T', 'M', '', '', false, 'OK', 'Cancel', ran)\n"
                       "local m = PopupMenu()\n"
                       "m:addItem(1, 'One', true, false)\n"
                       "m:showAsync(ran)\n"
                       "m:showAtAsync(panel:getModulatorByName('target'):getComponent(), ran)\n"
                       "local w = AlertWindow('W', 'M', AlertWindow.QuestionIcon)\n"
                       "w:addButton('OK', 1, KeyPress(), KeyPress())\n"
                       "w:setModalHandler(ran)\n"
                       "w:runModalLoopAsync()"));
    EXPECT_GE(pending(), 4);

    closePanel();
    pump();
    pump();
    EXPECT_EQ(alertsTitled ("ran"), 0);
}

/**
 * A real menu (no hook) with a Lua LookAndFeel: the menu paints with it (the Lua
 * drawPopupMenuBackground runs). John Goodland's demo "Look And Feel on Popup" also overrides
 * drawPopupMenuItem, which LookAndFeelBase doesn't forward to Lua on either line.
 */
TEST_F(LuaAsync, popup_menu_paints_with_its_lua_look_and_feel)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);
    PU::testAnswer() = nullptr;

    ASSERT_TRUE(runLua("lf = LookAndFeel()\n"
                       "lf:setImplementation({ drawPopupMenuBackground = function(g, w, h)\n"
                       "  _painted = (_painted or 0) + 1\n"
                       "  g:fillAll(Colour(0xff202020))\n"
                       "end })\n"
                       "local m = PopupMenu()\n"
                       "m:addItem(1, 'One', true, false)\n"
                       "m:setLookAndFeel(lf)\n"
                       "m:showAsync(function(r) _chosen = r end)"));

    // The menu window exists now, on the desktop. It is painted here, not by the window system:
    // a menu also closes itself when its process loses the focus (ctest -j, CI runners).
    auto &desktop = juce::Desktop::getInstance();
    ASSERT_GT(desktop.getNumComponents(), 0);
    juce::Component *menuWindow = desktop.getComponent (desktop.getNumComponents() - 1);
    ASSERT_NE(menuWindow, nullptr);
    menuWindow->createComponentSnapshot (menuWindow->getLocalBounds());
    EXPECT_FALSE(luaIsNil ("_painted")) << "the Lua drawPopupMenuBackground did not run";

    juce::PopupMenu::dismissAllActiveMenus();
    pump();
    EXPECT_TRUE(luaIsNil ("_chosen")) << "dismissed: no callback";
    EXPECT_EQ(pending(), 0);
}

// ----------------------------------------------------------------------------------------------
// utils.colourPicker (a real call-out box: it has no test hook)
// ----------------------------------------------------------------------------------------------

/**
 * A call-out box closes itself when its process is not the foreground app (JUCE checks it every
 * 200 ms). Tests share one X display under ctest -j, so the box may lose the focus to another
 * test's window: the tests don't run the message loop while the box is open, and deliver the
 * selector's change message themselves.
 */
class LuaColourPicker : public LuaAsync
{
protected:
    static juce::CallOutBox *openCallOutBox()
    {
        auto *mcm = juce::ModalComponentManager::getInstance();
        for (int i = 0; i < mcm->getNumModalComponents(); ++i)
            if (auto *box = dynamic_cast<juce::CallOutBox *> (mcm->getModalComponent (i)))
                return box;
        return nullptr;
    }

    static juce::ColourSelector *selectorIn (juce::Component *c)
    {
        if (auto *s = dynamic_cast<juce::ColourSelector *> (c))
            return s;
        for (auto *child : c->getChildren())
            if (auto *s = selectorIn (child))
                return s;
        return nullptr;
    }
};

TEST_F(LuaColourPicker, colour_picker_calls_back_on_changes_and_when_it_closes)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    // No anchor: the box goes on the desktop. With an anchor it goes into the anchor's window,
    // which a test doesn't show, and a box in a hidden window closes at once.
    ASSERT_TRUE(runLua("_colours = {}\n"
                       "local target = panel:getModulatorByName('other'):getComponent()\n"
                       "utils.colourPicker(nil, target, target, Colour(0xff112233), true, function(c)\n"
                       "  _colours[#_colours + 1] = c\n"
                       "end)"));
    juce::CallOutBox *box = openCallOutBox();
    ASSERT_NE(box, nullptr);
    juce::ColourSelector *selector = selectorIn (box);
    ASSERT_NE(selector, nullptr);
    EXPECT_EQ(selector->getCurrentColour(), juce::Colour (0xff112233));

    selector->setCurrentColour (juce::Colour (0xff445566));
    selector->dispatchPendingMessages();
    ASSERT_TRUE(runLua("_n, _last = #_colours, _colours[#_colours]"));
    EXPECT_EQ(luaNumber("_n"), 1.0) << "live update";
    EXPECT_EQ(luaString("_last"), "ff445566");
    EXPECT_EQ(panel->getModulator ("other")->getComponent()->getName(), "ff445566")
        << "a target that is not a Label gets the colour as its name";

    ASSERT_EQ(openCallOutBox(), box);
    box->dismiss();
    pump();
    ASSERT_TRUE(runLua("_n, _last = #_colours, _colours[#_colours]"));
    EXPECT_EQ(luaNumber("_n"), 2.0) << "once more when the box closed";
    EXPECT_EQ(luaString("_last"), "ff445566");
    EXPECT_EQ(pending(), 0);
}

TEST_F(LuaColourPicker, colour_picker_without_live_update_calls_back_once)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    ASSERT_TRUE(runLua("_n = 0\n"
                       "utils.colorPicker(nil, nil, nil, Colour(0xff000000), false, function(c) _n = _n + 1 _c = c end)"));
    juce::CallOutBox *box = openCallOutBox();
    ASSERT_NE(box, nullptr);
    selectorIn (box)->setCurrentColour (juce::Colour (0xff00ff00));
    selectorIn (box)->dispatchPendingMessages();
    EXPECT_EQ(luaNumber("_n"), 0.0);

    ASSERT_EQ(openCallOutBox(), box);
    box->dismiss();
    pump();
    EXPECT_EQ(luaNumber("_n"), 1.0);
    EXPECT_EQ(luaString("_c"), "ff00ff00");
}

/**
 * With an anchor, the box goes into the anchor's window and points at the anchor. The window is
 * put on the desktop away from the screen's origin, so a screen position used as a window
 * position would put the box far from the anchor.
 */
TEST_F(LuaColourPicker, colour_picker_points_at_its_anchor)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);
    CtrlrComponent *anchor = panel->getModulator ("target")->getComponent();
    ASSERT_NE(anchor, nullptr);
    juce::Component *oldParent = anchor->getParentComponent();
    const juce::Rectangle<int> oldBounds = anchor->getBounds();

    juce::Component window;
    window.setBounds (400, 300, 1000, 800);
    window.addToDesktop (0);
    window.setVisible (true);
    window.addAndMakeVisible (anchor);
    anchor->setBounds (50, 50, 72, 96);
    ASSERT_TRUE(anchor->isShowing());

    ASSERT_TRUE(runLua("utils.colourPicker(panel:getModulatorByName('target'):getComponent(), nil, nil,\n"
                       "  Colour(0xff000000), false, nil)"));
    juce::CallOutBox *box = openCallOutBox();
    ASSERT_NE(box, nullptr);
    EXPECT_EQ(box->getParentComponent(), &window);
    EXPECT_TRUE(box->getBounds().expanded (30).intersects (anchor->getBounds()))
        << "box " << box->getBounds().toString() << ", anchor " << anchor->getBounds().toString();

    box->dismiss();
    pump();
    window.removeChildComponent (anchor);
    if (oldParent != nullptr)
        oldParent->addChildComponent (anchor);
    anchor->setBounds (oldBounds);
}

TEST_F(LuaColourPicker, colour_picker_closed_after_its_panel_calls_nothing)
{
    ASSERT_NE(loadLuaPanel("fixture_lua_state.panel"), nullptr);

    ASSERT_TRUE(runLua("utils.colourPicker(nil, nil, nil, Colour(0xff000000), true, function(c)\n"
                       "  utils.questionWindowAsync('ran', '', 'OK', 'Cancel', nil)\n"
                       "end)"));
    juce::CallOutBox *box = openCallOutBox();
    ASSERT_NE(box, nullptr);

    closePanel();
    ASSERT_EQ(openCallOutBox(), box);
    selectorIn (box)->setCurrentColour (juce::Colour (0xff00ff00));
    selectorIn (box)->dispatchPendingMessages();
    box->dismiss();
    pump();
    EXPECT_EQ(alertsTitled ("ran"), 0);
}
