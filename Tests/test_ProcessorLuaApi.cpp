#include "test_ProcessorLuaFixture.h"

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
