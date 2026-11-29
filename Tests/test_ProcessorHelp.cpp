#include <gtest/gtest.h>

#include <JuceHeader.h>

#include "CtrlrMarkdownParser.h"
#include "CtrlrGenericHelp.h"

/**
 * The help documents: CtrlrMarkdownParser (Markdown -> blocks of AttributedString, plain text)
 * and CtrlrGenericHelp (lays the blocks out and draws them). No processor is needed.
 */
namespace
{
using Block = CtrlrMarkdownParser::MarkdownBlock;

juce::String textOf (const std::vector<Block> &blocks)
{
    juce::String s;
    for (const auto &b : blocks)
        s << b.content.getText();
    return s;
}

// The attribute that covers the first character of `needle` in `as`.
const juce::AttributedString::Attribute *attributeAt (const juce::AttributedString &as, const juce::String &needle)
{
    const int index = as.getText().indexOf (needle);
    if (index < 0)
        return nullptr;
    for (int i = 0; i < as.getNumAttributes(); ++i)
        if (as.getAttribute (i).range.contains (index))
            return &as.getAttribute (i);
    return nullptr;
}

// The first text block whose text contains `needle`.
const Block *blockWith (const std::vector<Block> &blocks, const juce::String &needle)
{
    for (const auto &b : blocks)
        if (! b.isTable && ! b.isHorizontalRule && b.content.getText().contains (needle))
            return &b;
    return nullptr;
}

const juce::String monospaceName()
{
#if JUCE_WINDOWS
    return "Consolas";
#elif JUCE_MAC
    return "Menlo";
#else
    return juce::Font::getDefaultMonospacedFontName();
#endif
}
} // namespace

TEST(MarkdownParser, empty_input_gives_no_blocks)
{
    EXPECT_TRUE(CtrlrMarkdownParser::parseToBlocks ("").empty());
    EXPECT_TRUE(CtrlrMarkdownParser::parseToPlainText ("").isEmpty());
}

TEST(MarkdownParser, headings_are_bold_and_sized_by_level)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("# One\n## Two\n### Three\n#### Four");
    ASSERT_EQ(blocks.size(), 4u);
    const float sizes[] = { 32.0f, 24.0f, 18.0f, 16.0f };
    const char *names[] = { "One", "Two", "Three", "Four" };
    for (size_t i = 0; i < 4; ++i)
    {
        EXPECT_EQ(blocks[i].content.getText(), juce::String (names[i]) + "\n");
        const auto *a = attributeAt (blocks[i].content, names[i]);
        ASSERT_NE(a, nullptr);
        EXPECT_TRUE(a->font.isBold());
        EXPECT_FLOAT_EQ(a->font.getHeight(), sizes[i]);
    }
}

TEST(MarkdownParser, heading_drops_inline_code_backticks)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("## The `pause()` call");
    ASSERT_EQ(blocks.size(), 1u);
    EXPECT_EQ(blocks[0].content.getText(), "The pause() call\n");
}

TEST(MarkdownParser, list_items_get_a_bullet_and_indent_by_level)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("- one\n* two\n  + nested");
    ASSERT_EQ(blocks.size(), 3u);
    const juce::String bullet = juce::CharPointer_UTF8 ("\xe2\x80\xa2 ");
    EXPECT_EQ(blocks[0].content.getText(), bullet + "one\n");
    EXPECT_EQ(blocks[1].content.getText(), bullet + "two\n");
    EXPECT_EQ(blocks[2].content.getText(), "    " + bullet + "nested\n");
}

TEST(MarkdownParser, fenced_code_lines_are_monospace_and_literal)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("```lua\nlocal a = **b**\n  x = 1\n```\nafter\n");
    const Block *code = blockWith (blocks, "local a");
    ASSERT_NE(code, nullptr);
    EXPECT_EQ(code->content.getText(), "local a = **b**\n");
    const auto *a = attributeAt (code->content, "local");
    ASSERT_NE(a, nullptr);
    EXPECT_EQ(a->font.getTypefaceName(), monospaceName());

    const Block *indented = blockWith (blocks, "x = 1");
    ASSERT_NE(indented, nullptr);
    EXPECT_EQ(indented->content.getText(), "  x = 1\n");

    const Block *after = blockWith (blocks, "after");
    ASSERT_NE(after, nullptr);
    EXPECT_NE(attributeAt (after->content, "after")->font.getTypefaceName(), monospaceName());
}

TEST(MarkdownParser, inline_bold_italic_code_and_escapes)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks (
        "plain **bold** *it* _also_ ***both*** `co*de*` snake_case \\*star\\*");
    ASSERT_EQ(blocks.size(), 1u);
    const auto &as = blocks[0].content;
    EXPECT_EQ(as.getText(), "plain bold it also both co*de* snake_case *star*\n");

    EXPECT_FALSE(attributeAt (as, "plain")->font.isBold());
    EXPECT_TRUE(attributeAt (as, "bold")->font.isBold());
    EXPECT_TRUE(attributeAt (as, "it ")->font.isItalic());
    EXPECT_TRUE(attributeAt (as, "also")->font.isItalic());
    EXPECT_TRUE(attributeAt (as, "both")->font.isBold());
    EXPECT_TRUE(attributeAt (as, "both")->font.isItalic());
    EXPECT_EQ(attributeAt (as, "co*de*")->font.getTypefaceName(), monospaceName());
    EXPECT_FALSE(attributeAt (as, "snake_case")->font.isItalic());
}

TEST(MarkdownParser, html_entities_line_breaks_and_colour_spans)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks (
        "a &gt; b &amp; c<br>next <span style=\"color:#ff0000\">red</span> back");
    ASSERT_EQ(blocks.size(), 1u);
    const auto &as = blocks[0].content;
    EXPECT_EQ(as.getText(), "a > b & c\nnext red back\n");
    EXPECT_EQ(attributeAt (as, "red")->colour, juce::Colour (0xffff0000));
    EXPECT_EQ(attributeAt (as, "back")->colour, juce::Colours::black);
}

TEST(MarkdownParser, malformed_input_is_shown_as_text)
{
    // An unclosed fence makes the rest code, an unclosed ** the rest bold, a broken span is text.
    auto blocks = CtrlrMarkdownParser::parseToBlocks ("```\nnever closed\n");
    ASSERT_NE(blockWith (blocks, "never closed"), nullptr);
    EXPECT_EQ(attributeAt (blockWith (blocks, "never closed")->content, "never")->font.getTypefaceName(),
              monospaceName());

    blocks = CtrlrMarkdownParser::parseToBlocks ("**open bold");
    EXPECT_TRUE(attributeAt (blocks[0].content, "open")->font.isBold());

    blocks = CtrlrMarkdownParser::parseToBlocks ("<span style=\"color:red no end");
    EXPECT_EQ(blocks[0].content.getText(), "<span style=\"color:red no end\n");

    // A row with pipes but no separator row under it is not a table.
    blocks = CtrlrMarkdownParser::parseToBlocks ("| a | b |\nplain\n");
    for (const auto &b : blocks)
        EXPECT_FALSE(b.isTable);
}

TEST(MarkdownParser, horizontal_rules)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("---\n***\n<hr>\n_ _ _");
    ASSERT_EQ(blocks.size(), 4u);
    for (const auto &b : blocks)
        EXPECT_TRUE(b.isHorizontalRule);
}

TEST(MarkdownParser, final_newline_adds_one_gap_at_the_end)
{
    // JUCE's addLines() gives an empty last line for a text that ends in a newline.
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("text\n");
    ASSERT_EQ(blocks.size(), 2u);
    EXPECT_EQ(blocks[1].content.getText(), "\n");
}

TEST(MarkdownParser, blank_lines_become_one_paragraph_gap)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("\n\nfirst\n\n\n\nsecond");
    // no gap at the start; several blank lines make one gap
    ASSERT_EQ(blocks.size(), 3u);
    EXPECT_EQ(blocks[0].content.getText(), "first\n");
    EXPECT_EQ(blocks[1].content.getText(), "\n");
    EXPECT_EQ(blocks[2].content.getText(), "second\n");
}

// L8.70.4: tables
TEST(MarkdownParser, table_has_a_bold_header_and_aligned_cells)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks (
        "before\n| Left | Centre | Right |\n|:-----|:------:|------:|\n| a | **b** | `c|d` |\n| e \\| f | g | h |\nafter\n");
    const Block *table = nullptr;
    for (const auto &b : blocks)
        if (b.isTable)
            table = &b;
    ASSERT_NE(table, nullptr);
    ASSERT_EQ(table->tableRows.size(), 3u);
    for (const auto &row : table->tableRows)
        ASSERT_EQ(row.size(), 3u);

    const auto &header = table->tableRows[0];
    EXPECT_EQ(header[0].getText(), "Left");
    EXPECT_TRUE(attributeAt (header[0], "Left")->font.isBold());
    EXPECT_EQ(header[0].getJustification(), juce::Justification::centredLeft);
    EXPECT_EQ(header[1].getJustification(), juce::Justification::centred);
    EXPECT_EQ(header[2].getJustification(), juce::Justification::centredRight);

    EXPECT_FALSE(attributeAt (table->tableRows[1][0], "a")->font.isBold());
    EXPECT_TRUE(attributeAt (table->tableRows[1][1], "b")->font.isBold());
    EXPECT_EQ(table->tableRows[1][2].getText(), "c|d");   // a pipe inside code is not a column
    EXPECT_EQ(table->tableRows[2][0].getText(), "e | f"); // nor is an escaped one

    ASSERT_NE(blockWith (blocks, "before"), nullptr);
    ASSERT_NE(blockWith (blocks, "after"), nullptr);
}

TEST(MarkdownParser, parse_flattens_tables_into_lines)
{
    const auto as = CtrlrMarkdownParser::parse ("| a | b |\n|---|---|\n| c | d |");
    EXPECT_EQ(as.getText(), "a  |  b\nc  |  d\n");
}

TEST(MarkdownParser, plain_text_fallback)
{
    const juce::String bullet = juce::CharPointer_UTF8 ("\xe2\x80\xa2 ");
    const auto text = CtrlrMarkdownParser::parseToPlainText (
        "# Title\nSome **bold** and `code`.\n- item\n| h1 | h2 |\n|---|---|\n| x | y |\n```\nraw **x**\n```");
    EXPECT_EQ(text, "Title\nSome bold and code.\n" + bullet + "item\nh1\th2\nx\ty\nraw **x**\n");
}

// ----------------------------------------------------------------------------------------------

TEST(GenericHelp, starts_800_wide_and_at_least_600_high)
{
    const juce::String md = "# Hello\nworld\n";
    CtrlrGenericHelp help (md.toRawUTF8(), (int) md.getNumBytesAsUTF8());
    EXPECT_EQ(help.getWidth(), 800);
    EXPECT_EQ(help.getHeight(), 600);
    EXPECT_GT(help.getRequiredHeight(), 0);
    EXPECT_LT(help.getRequiredHeight(), 600);
}

TEST(GenericHelp, missing_document_says_so)
{
    CtrlrGenericHelp help (nullptr, 0);
    EXPECT_GT(help.getRequiredHeight(), 0);
}

TEST(GenericHelp, required_height_grows_with_the_text_and_as_the_width_shrinks)
{
    juce::String md;
    for (int i = 0; i < 40; ++i)
        md << "A paragraph line with enough words to wrap when the window is narrow, number " << i << ".\n\n";
    CtrlrGenericHelp help (md.toRawUTF8(), (int) md.getNumBytesAsUTF8());
    const int wide = help.getRequiredHeight();
    EXPECT_GT(wide, 600);
    EXPECT_NEAR(help.getHeight(), wide, 1);

    help.setSize (300, help.getHeight());
    EXPECT_GT(help.getRequiredHeight(), wide);

    help.setMarkdownContent ("short\n");
    EXPECT_LT(help.getRequiredHeight(), 100);
}

TEST(GenericHelp, wide_table_fits_the_width)
{
    juce::String md = "| narrow | wide |\n|---|---|\n";
    for (int i = 0; i < 5; ++i)
        md << "| " << i << " | " << juce::String::repeatedString ("long words ", 40) << "|\n";
    CtrlrGenericHelp help (md.toRawUTF8(), (int) md.getNumBytesAsUTF8());
    const int at800 = help.getRequiredHeight();
    help.setSize (400, help.getHeight());
    EXPECT_GT(help.getRequiredHeight(), at800); // the wide column wraps more

    // it paints without trouble
    juce::Image image (juce::Image::ARGB, 400, help.getRequiredHeight(), true);
    juce::Graphics g (image);
    help.paintEntireComponent (g, false);
    EXPECT_EQ(image.getPixelAt (1, 1), juce::Colours::white);
}

// ----------------------------------------------------------------------------------------------
// Fixes to John's version

TEST(MarkdownParser, one_line_fence_is_a_code_line_and_opens_no_block)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("```panel:send(1)```\nafter **bold**");
    const Block *code = blockWith (blocks, "panel:send");
    ASSERT_NE(code, nullptr);
    EXPECT_EQ(code->content.getText(), "panel:send(1)\n");
    EXPECT_EQ(attributeAt (code->content, "panel")->font.getTypefaceName(), monospaceName());

    const Block *after = blockWith (blocks, "after");
    ASSERT_NE(after, nullptr);
    EXPECT_EQ(after->content.getText(), "after bold\n"); // parsed as text, not code
    EXPECT_TRUE(attributeAt (after->content, "bold")->font.isBold());

    EXPECT_EQ(CtrlrMarkdownParser::parseToPlainText ("```x = 1```\n*y*"), "x = 1\ny\n");
}

TEST(MarkdownParser, code_font_is_monospaced)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("```\niiii\n```");
    const Block *code = blockWith (blocks, "iiii");
    ASSERT_NE(code, nullptr);
    const juce::Font font = attributeAt (code->content, "iiii")->font;
    EXPECT_FLOAT_EQ(juce::GlyphArrangement::getStringWidth (font, "iiii"),
                    juce::GlyphArrangement::getStringWidth (font, "MMMM"));
}

TEST(GenericHelp, narrower_window_makes_the_component_taller)
{
    juce::String md;
    for (int i = 0; i < 40; ++i)
        md << "A paragraph line with enough words to wrap when the window is narrow, number " << i << ".\n\n";
    CtrlrGenericHelp *help = new CtrlrGenericHelp (md.toRawUTF8(), (int) md.getNumBytesAsUTF8());
    juce::Viewport viewport;
    viewport.setViewedComponent (help, true);
    viewport.setSize (800, 600);
    const int wide = help->getHeight();
    EXPECT_NEAR(wide, help->getRequiredHeight(), 1);

    viewport.setSize (300, 600);
    EXPECT_EQ(help->getWidth(), viewport.getMaximumVisibleWidth());
    EXPECT_GT(help->getHeight(), wide);
    EXPECT_NEAR(help->getHeight(), help->getRequiredHeight(), 1); // the end is not cut off

    viewport.setViewPosition (0, help->getHeight());
    EXPECT_EQ(viewport.getViewPositionY(), help->getHeight() - viewport.getMaximumVisibleHeight());
}
