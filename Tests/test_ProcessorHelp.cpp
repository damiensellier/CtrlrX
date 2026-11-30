#include "test_ProcessorFixture.h"

#include <set>

#include "CtrlrMarkdownParser.h"
#include "CtrlrGenericHelp.h"
#include "CtrlrHelpWindow.h"
#include "CtrlrApplicationWindow/CtrlrEditor.h"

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

// The manual is wrapped at ~100 columns: the lines of a paragraph are one text (CommonMark)
TEST(MarkdownParser, lines_of_a_paragraph_are_joined_with_a_space)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("one **bold\nacross** lines\n  indented too\n\nnext");
    ASSERT_EQ(blocks.size(), 3u);
    EXPECT_EQ(blocks[0].content.getText(), "one bold across lines indented too\n");
    EXPECT_TRUE(attributeAt (blocks[0].content, "across")->font.isBold());
    EXPECT_EQ(blocks[2].content.getText(), "next\n");
}

TEST(MarkdownParser, two_spaces_a_backslash_or_br_end_a_line)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("two  \nslash\\\nbr<br>\nend \\\\\nsame");
    ASSERT_EQ(blocks.size(), 1u);
    EXPECT_EQ(blocks[0].content.getText(), "two\nslash\nbr\nend \\ same\n");
}

TEST(MarkdownParser, list_item_takes_the_lines_after_it)
{
    const juce::String bullet = juce::CharPointer_UTF8 ("\xe2\x80\xa2 ");
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("- first item\n  goes on\n- second\n\nafter");
    ASSERT_EQ(blocks.size(), 4u);
    EXPECT_EQ(blocks[0].content.getText(), bullet + "first item goes on\n");
    EXPECT_EQ(blocks[1].content.getText(), bullet + "second\n");
    EXPECT_EQ(blocks[3].content.getText(), "after\n");
}

TEST(MarkdownParser, numbered_list_items_keep_their_number)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks (
        "**Steps**\n1. Open it\n   via the menu.\n2. Run:\n   ```lua\n   x = 1\n   ```\n10. Done\n2024 is no item");
    const juce::StringArray texts = [&] {
        juce::StringArray t;
        for (const auto &b : blocks)
            t.add (b.content.getText());
        return t;
    }();
    EXPECT_EQ(texts, juce::StringArray ({ "Steps\n", "1. Open it via the menu.\n", "2. Run:\n", "   x = 1\n",
                                          "10. Done 2024 is no item\n" }));
    EXPECT_EQ(attributeAt (blocks[1].content, "1.")->colour, juce::Colours::darkred);
    EXPECT_FALSE(attributeAt (blocks[1].content, "Open")->font.isBold());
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
    // (On Windows JUCE 8 draws with Direct2D and writes the image when the Graphics goes away.)
    juce::Image image (juce::Image::ARGB, 400, help.getRequiredHeight(), true);
    {
        juce::Graphics g (image);
        help.paintEntireComponent (g, false);
    }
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

// ----------------------------------------------------------------------------------------------
// Links, images, #sections and block quotes (not in John's version)

TEST(MarkdownParser, links_keep_their_characters_and_target)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("see [the **docs**](other.md#part) and <https://x.org>.");
    ASSERT_EQ(blocks.size(), 1u);
    const auto &b = blocks[0];
    EXPECT_EQ(b.content.getText(), "see the docs and https://x.org.\n");
    ASSERT_EQ(b.links.size(), 2u);

    EXPECT_EQ(b.links[0].target, "other.md#part");
    EXPECT_EQ(b.content.getText().substring (b.links[0].range.getStart(), b.links[0].range.getEnd()), "the docs");
    EXPECT_EQ(b.links[1].target, "https://x.org");
    EXPECT_EQ(b.content.getText().substring (b.links[1].range.getStart(), b.links[1].range.getEnd()), "https://x.org");

    const auto *docs = attributeAt (b.content, "docs");
    EXPECT_TRUE(docs->font.isBold());
    EXPECT_TRUE(docs->font.isUnderlined());
    EXPECT_EQ(docs->colour, CtrlrMarkdownParser::linkColour());
    EXPECT_FALSE(attributeAt (b.content, "see")->font.isUnderlined());
}

TEST(MarkdownParser, link_title_and_angle_brackets_are_dropped)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("[a](<x.md> \"Title\") [b](y.md \"T\") [c](f(1).md)");
    ASSERT_EQ(blocks[0].links.size(), 3u);
    EXPECT_EQ(blocks[0].links[0].target, "x.md");
    EXPECT_EQ(blocks[0].links[1].target, "y.md");
    EXPECT_EQ(blocks[0].links[2].target, "f(1).md");
}

TEST(MarkdownParser, brackets_that_are_no_link_stay_text)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("[a] (b) and [c] and \\[d](e) and [f](unclosed");
    EXPECT_EQ(blocks[0].content.getText(), "[a] (b) and [c] and [d](e) and [f](unclosed\n");
    EXPECT_TRUE(blocks[0].links.empty());
}

TEST(MarkdownParser, links_in_list_items_and_table_cells)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("- go [there](a.md)\n\n| h |\n|---|\n| [cell](b.md) |");
    const Block *item = blockWith (blocks, "there");
    ASSERT_NE(item, nullptr);
    ASSERT_EQ(item->links.size(), 1u);
    EXPECT_EQ(item->links[0].target, "a.md");

    const Block *table = nullptr;
    for (const auto &b : blocks)
        if (b.isTable)
            table = &b;
    ASSERT_NE(table, nullptr);
    ASSERT_EQ(table->tableLinks.size(), 2u);
    ASSERT_EQ(table->tableLinks[1][0].size(), 1u);
    EXPECT_EQ(table->tableLinks[1][0][0].target, "b.md");
    EXPECT_EQ(table->tableLinks[1][0][0].range, juce::Range<int> (0, 4));
}

TEST(MarkdownParser, image_line_is_an_image_block_and_inline_image_its_alt_text)
{
    auto blocks = CtrlrMarkdownParser::parseToBlocks ("![The alt](images/a.png)");
    ASSERT_EQ(blocks.size(), 1u);
    EXPECT_TRUE(blocks[0].isImage);
    EXPECT_EQ(blocks[0].imagePath, "images/a.png");
    EXPECT_EQ(blocks[0].content.getText(), "The alt\n");

    blocks = CtrlrMarkdownParser::parseToBlocks ("text ![pic](a.png) more");
    ASSERT_EQ(blocks.size(), 1u);
    EXPECT_FALSE(blocks[0].isImage);
    EXPECT_EQ(blocks[0].content.getText(), "text pic more\n");
    EXPECT_TRUE(attributeAt (blocks[0].content, "pic")->font.isItalic());
}

TEST(MarkdownParser, headings_get_the_anchors_github_makes)
{
    EXPECT_EQ(CtrlrMarkdownParser::anchorFor (juce::CharPointer_UTF8 ("Bulk dumps \xe2\x80\x94 many modulators in one message")),
              "bulk-dumps--many-modulators-in-one-message");
    EXPECT_EQ(CtrlrMarkdownParser::anchorFor ("A 60-second MIDI primer"), "a-60-second-midi-primer");
    EXPECT_EQ(CtrlrMarkdownParser::anchorFor ("snake_case & (more)!"), "snake_case--more");

    const auto blocks = CtrlrMarkdownParser::parseToBlocks ("## Notes\n## Notes\n### Notes\n## The `pause()` call\nplain");
    ASSERT_GE(blocks.size(), 5u);
    EXPECT_EQ(blocks[0].anchor, "notes");
    EXPECT_EQ(blocks[1].anchor, "notes-1");
    EXPECT_EQ(blocks[2].anchor, "notes-2");
    EXPECT_EQ(blocks[3].anchor, "the-pause-call");
    EXPECT_TRUE(blocks[4].anchor.isEmpty());
}

TEST(MarkdownParser, block_quotes_hold_paragraphs_lists_tables_code_and_quotes)
{
    const auto blocks = CtrlrMarkdownParser::parseToBlocks (
        "> **Tip**: text\n> - item\n>\n> | a | b |\n> |---|---|\n> | c | d |\n> > nested\n> ```\n> code > x\n> ```\nafter");

    auto depthOf = [&] (const juce::String &needle) {
        const Block *b = blockWith (blocks, needle);
        return b != nullptr ? b->quoteDepth : -1;
    };
    EXPECT_EQ(depthOf ("Tip"), 1);
    EXPECT_EQ(blockWith (blocks, "Tip")->content.getText(), "Tip: text\n");
    EXPECT_EQ(depthOf ("item"), 1);
    EXPECT_EQ(depthOf ("nested"), 2);
    EXPECT_EQ(depthOf ("code > x"), 1);
    EXPECT_EQ(attributeAt (blockWith (blocks, "code")->content, "code")->font.getTypefaceName(), monospaceName());
    EXPECT_EQ(depthOf ("after"), 0);

    bool tableInQuote = false;
    for (const auto &b : blocks)
        if (b.isTable)
            tableInQuote = b.quoteDepth == 1 && b.tableRows.size() == 2;
    EXPECT_TRUE(tableInQuote);

    // '>' inside a code block is code
    const auto code = CtrlrMarkdownParser::parseToBlocks ("```\n> not a quote\n```");
    ASSERT_NE(blockWith (code, "> not a quote"), nullptr);
    EXPECT_EQ(blockWith (code, "> not a quote")->quoteDepth, 0);
}

TEST(MarkdownParser, plain_text_drops_quote_markers_and_link_syntax)
{
    const auto text = CtrlrMarkdownParser::parseToPlainText (
        "> see [docs](x.md) and ![pic](p.png)\n> ```\n> > in code\n> ```\n<https://a.org>");
    EXPECT_EQ(text, "see docs and pic\n> in code\nhttps://a.org\n");
}

// ----------------------------------------------------------------------------------------------

/**
 * CtrlrGenericHelp with its own documents and images, in a 600 x 300 viewport like the window's.
 */
class HelpDocuments : public ::testing::Test
{
protected:
    std::map<juce::String, juce::String> docs;
    std::map<juce::String, juce::Image> images;
    juce::StringArray opened;
    int changes = 0;
    juce::Viewport viewport;
    CtrlrGenericHelp *help = nullptr; // owned by the viewport

    void SetUp() override
    {
        CtrlrGenericHelp::Sources sources;
        sources.document = [this] (const juce::String &path) { return docs.count (path) ? docs[path] : juce::String(); };
        sources.image = [this] (const juce::String &path) { return images.count (path) ? images[path] : juce::Image(); };
        sources.openUrl = [this] (const juce::String &url) { opened.add (url); };
        makeHelp (sources);
    }

    void makeHelp (const CtrlrGenericHelp::Sources &sources)
    {
        help = new CtrlrGenericHelp (sources);
        help->onDocumentChanged = [this] { ++changes; };
        viewport.setViewedComponent (help, true);
        viewport.setSize (600, 300);
    }

    static juce::Image filled (int w, int h)
    {
        juce::Image image (juce::Image::ARGB, w, h, true);
        image.clear (image.getBounds(), juce::Colours::red);
        return image;
    }

    static juce::String longText (int lines)
    {
        juce::String s;
        for (int i = 0; i < lines; ++i)
            s << "Line " << i << "\n\n";
        return s;
    }

    bool click (const juce::String &target)
    {
        const auto area = help->getLinkArea (target);
        EXPECT_FALSE(area.isEmpty()) << target;
        EXPECT_EQ(help->getLinkTargetAt (area.getCentre()), target);
        return help->followLinkAt (area.getCentre());
    }
};

TEST_F(HelpDocuments, show_document_takes_the_first_heading_as_title)
{
    docs["a.md"] = "Intro text\n# The Title\nmore";
    EXPECT_FALSE(help->showDocument ("missing.md"));
    EXPECT_EQ(changes, 0);
    ASSERT_TRUE(help->showDocument ("a.md"));
    EXPECT_EQ(help->getDocumentName(), "a.md");
    EXPECT_EQ(help->getTitle(), "The Title");
    EXPECT_FALSE(help->canGoBack());
    EXPECT_EQ(changes, 1);

    ASSERT_TRUE(help->showDocument ("a.md", "Given"));
    EXPECT_EQ(help->getTitle(), "Given");
    EXPECT_TRUE(help->canGoBack());
}

TEST_F(HelpDocuments, image_is_drawn_at_its_size_and_scaled_down_to_the_width)
{
    images["images/small.png"] = filled (200, 100);
    images["images/big.png"] = filled (2000, 1000);
    docs["small.md"] = "![s](images/small.png)";
    docs["big.md"] = "![b](images/big.png)";

    ASSERT_TRUE(help->showDocument ("small.md"));
    const int small = help->getRequiredHeight();
    ASSERT_TRUE(help->showDocument ("big.md"));
    const int big = help->getRequiredHeight();

    const float width = (float) help->getWidth() - 24.0f; // the margins
    EXPECT_NEAR(big - small, width / 2.0f - 100.0f, 1.0f);

    // it is drawn: a red pixel at the image's top left
    juce::Image shot (juce::Image::ARGB, help->getWidth(), help->getHeight(), true);
    {
        juce::Graphics g (shot); // the image is written when it goes away (Direct2D on Windows)
        help->paintEntireComponent (g, false);
    }
    EXPECT_EQ(shot.getPixelAt (20, 10), juce::Colours::red);
}

TEST_F(HelpDocuments, missing_image_shows_its_alt_text)
{
    docs["a.md"] = "![The alt text](images/none.png)";
    images["images/other.png"] = filled (200, 400);
    ASSERT_TRUE(help->showDocument ("a.md"));
    EXPECT_LT(help->getRequiredHeight(), 60);
    EXPECT_TRUE(help->getPlainText().contains ("The alt text"));
}

TEST_F(HelpDocuments, web_link_asks_to_open_the_url)
{
    docs["a.md"] = "Go to [the site](https://example.org) or <mailto:a@b.c> now.";
    ASSERT_TRUE(help->showDocument ("a.md"));
    EXPECT_TRUE(click ("https://example.org"));
    EXPECT_TRUE(click ("mailto:a@b.c"));
    EXPECT_EQ(opened, juce::StringArray ({ "https://example.org", "mailto:a@b.c" }));
    EXPECT_EQ(help->getDocumentName(), "a.md");
    EXPECT_FALSE(help->canGoBack());

    // not on a link
    EXPECT_FALSE(help->followLinkAt ({ 14.0f, 10.0f }));
    EXPECT_TRUE(help->getLinkTargetAt ({ 14.0f, 10.0f }).isEmpty());
}

TEST_F(HelpDocuments, document_link_shows_it_and_back_returns)
{
    docs["lua/a.md"] = "# A\n[to b](../b.md)";
    docs["b.md"] = "# Bee\ntext";
    ASSERT_TRUE(help->showDocument ("lua/a.md"));
    EXPECT_TRUE(click ("../b.md"));
    EXPECT_EQ(help->getDocumentName(), "b.md");
    EXPECT_EQ(help->getTitle(), "Bee");
    EXPECT_TRUE(help->canGoBack());

    EXPECT_TRUE(help->goBack());
    EXPECT_EQ(help->getDocumentName(), "lua/a.md");
    EXPECT_EQ(help->getTitle(), "A");
    EXPECT_FALSE(help->canGoBack());
    EXPECT_FALSE(help->goBack());
    EXPECT_EQ(changes, 3);
}

TEST_F(HelpDocuments, section_link_scrolls_there_and_back_returns_to_the_place)
{
    docs["a.md"] = "[jump](#far-away)\n\n" + longText (40) + "## Far away\n\n" + longText (40);
    ASSERT_TRUE(help->showDocument ("a.md"));
    const float y = help->getSectionY ("far-away");
    ASSERT_GT(y, 300.0f);
    EXPECT_LT(help->getSectionY ("nothing"), 0.0f);

    EXPECT_TRUE(click ("#far-away"));
    EXPECT_EQ(viewport.getViewPositionY(), juce::roundToInt (y));
    EXPECT_TRUE(help->canGoBack());

    EXPECT_TRUE(help->goBack());
    EXPECT_EQ(viewport.getViewPositionY(), 0);
}

TEST_F(HelpDocuments, document_link_with_a_section_scrolls_to_it)
{
    docs["a.md"] = "[deep](lua/c.md#deep-part)";
    docs["lua/c.md"] = longText (40) + "### Deep part\n" + longText (40);
    ASSERT_TRUE(help->showDocument ("a.md"));
    EXPECT_TRUE(click ("lua/c.md#deep-part"));
    EXPECT_EQ(help->getDocumentName(), "lua/c.md");
    EXPECT_GT(viewport.getViewPositionY(), 300);
    EXPECT_EQ(viewport.getViewPositionY(), juce::roundToInt (help->getSectionY ("deep-part")));

    // Back to a.md, at its top
    viewport.setViewPosition (0, 500);
    EXPECT_TRUE(help->goBack());
    EXPECT_EQ(viewport.getViewPositionY(), 0);
}

TEST_F(HelpDocuments, link_to_a_missing_document_changes_nothing)
{
    docs["a.md"] = "[x](missing.md) [y](../../Source/File.h) [z](b.md)";
    docs["lua/b.md"] = "# B"; // by its path, not its file name
    ASSERT_TRUE(help->showDocument ("a.md"));
    EXPECT_TRUE(click ("missing.md"));
    EXPECT_TRUE(click ("../../Source/File.h")); // no repositoryUrl
    EXPECT_TRUE(click ("b.md"));
    EXPECT_EQ(help->getDocumentName(), "a.md");
    EXPECT_FALSE(help->canGoBack());
    EXPECT_TRUE(opened.isEmpty());
}

TEST(GenericHelpPaths, links_resolve_against_the_document)
{
    EXPECT_EQ(CtrlrGenericHelp::resolvePath ("README.md", "01-a.md"), "01-a.md");
    EXPECT_EQ(CtrlrGenericHelp::resolvePath ("README.md", "lua/01-b.md"), "lua/01-b.md");
    EXPECT_EQ(CtrlrGenericHelp::resolvePath ("lua/01-b.md", "../05-c.md"), "05-c.md");
    EXPECT_EQ(CtrlrGenericHelp::resolvePath ("lua/01-b.md", "./02-d.md"), "lua/02-d.md");
    EXPECT_EQ(CtrlrGenericHelp::resolvePath ("09-e.md", "../PanelProbe.md"), "../PanelProbe.md");
    EXPECT_EQ(CtrlrGenericHelp::resolvePath ("lua/02-f.md", "../../../Source/x.h"), "../../Source/x.h");
    EXPECT_EQ(CtrlrGenericHelp::resolvePath ("a/b.md", "../../c/../d.md"), "../d.md");
}

// A link that leaves the documents, or names no document, opens the repository's page
TEST_F(HelpDocuments, link_out_of_the_documents_opens_the_repository)
{
    CtrlrGenericHelp::Sources sources;
    sources.document = [this] (const juce::String &path) { return docs.count (path) ? docs[path] : juce::String(); };
    sources.openUrl = [this] (const juce::String &url) { opened.add (url); };
    sources.rootPath = "Doc/manual";
    sources.repositoryUrl = "https://example.org/blob/main/";
    makeHelp (sources); // the viewport deletes the first one

    docs["lua/a.md"] = "[r](../../../README.md#build) [p](../../PanelProbe.md) [s](../../../Source/x.h) "
                       "[e](../example/first.panel) [out](../../../../x.md) [m](../missing.md)";
    ASSERT_TRUE(help->showDocument ("lua/a.md"));
    for (const juce::String target : { "../../../README.md#build", "../../PanelProbe.md", "../../../Source/x.h",
                                       "../example/first.panel", "../../../../x.md", "../missing.md" })
        EXPECT_TRUE(click (target));

    EXPECT_EQ(opened, juce::StringArray ({ "https://example.org/blob/main/README.md#build",
                                           "https://example.org/blob/main/Doc/PanelProbe.md",
                                           "https://example.org/blob/main/Source/x.h",
                                           "https://example.org/blob/main/Doc/manual/example/first.panel" }));
    EXPECT_EQ(help->getDocumentName(), "lua/a.md");
}

TEST_F(HelpDocuments, images_are_found_by_their_path_from_the_document)
{
    images["images/pic.png"] = filled (200, 100);
    docs["lua/a.md"] = "![pic](../images/pic.png)";
    docs["lua/b.md"] = "![pic](images/pic.png)"; // lua/images/pic.png: not there
    ASSERT_TRUE(help->showDocument ("lua/a.md"));
    EXPECT_GT(help->getRequiredHeight(), 100);
    ASSERT_TRUE(help->showDocument ("lua/b.md"));
    EXPECT_LT(help->getRequiredHeight(), 60);
}

TEST_F(HelpDocuments, links_in_quotes_and_table_cells_work)
{
    docs["a.md"] = "> see [q](https://q.org)\n> > see [d](https://d.org)\n\n| a | b |\n|---|---|\n| x | [cell](https://c.org) |";
    ASSERT_TRUE(help->showDocument ("a.md"));
    EXPECT_TRUE(click ("https://q.org"));
    EXPECT_TRUE(click ("https://d.org"));
    EXPECT_TRUE(click ("https://c.org"));
    EXPECT_EQ(opened, juce::StringArray ({ "https://q.org", "https://d.org", "https://c.org" }));

    // the quotes are indented by their depth: 16 pixels a level
    EXPECT_NEAR(help->getLinkArea ("https://d.org").getX() - help->getLinkArea ("https://q.org").getX(), 16.0f, 0.5f);
}

// A word wider than the window (a long code line, a long name) is broken where it reaches the
// edge. Text wraps between words as before.
TEST_F(HelpDocuments, word_wider_than_the_window_is_broken_at_the_edge)
{
    const auto word = juce::String::repeatedString ("Abc", 80);
    docs["a.md"] = "see [" + word + "](https://t.org) after\n\n| a | b |\n|---|---|\n| x | [" + word + "](https://c.org) |";
    ASSERT_TRUE(help->showDocument ("a.md"));

    for (const juce::String target : { "https://t.org", "https://c.org" }) {
        const auto area = help->getLinkArea (target);
        ASSERT_FALSE(area.isEmpty()) << target;
        EXPECT_LE(area.getRight(), (float) help->getWidth()) << target;
    }

    // the word starts on a new line, after "see": a word is broken only when it is wider than a line
    EXPECT_LT(help->getLinkArea ("https://t.org").getX(), 30.0f);
}

// ----------------------------------------------------------------------------------------------

TEST(HelpWindow, shows_the_document_reuses_the_window_and_back_follows_the_history)
{
    std::map<juce::String, juce::String> docs { { "a.md", "# A\n[b](b.md)" }, { "b.md", "# B" } };
    CtrlrGenericHelp::Sources sources;
    sources.document = [&] (const juce::String &name) { return docs.count (name) ? docs[name] : juce::String(); };

    CtrlrHelpWindow window (sources);
    EXPECT_FALSE(window.show ("missing.md", "Missing"));
    EXPECT_EQ(window.getWindow(), nullptr);

    ASSERT_TRUE(window.show ("a.md", "Help A"));
    juce::DialogWindow *dw = window.getWindow();
    ASSERT_NE(dw, nullptr);
    EXPECT_TRUE(window.isWindowVisible());
    EXPECT_EQ(dw->getName(), "Help A");
    EXPECT_FALSE(window.getBackButton().isEnabled());

    // a link: the same window, the linked document's title, Back enabled
    const auto area = window.getHelp().getLinkArea ("b.md");
    ASSERT_TRUE(window.getHelp().followLinkAt (area.getCentre()));
    EXPECT_EQ(dw->getName(), "B");
    EXPECT_TRUE(window.getBackButton().isEnabled());

    window.getBackButton().onClick(); // triggerClick() is asynchronous: too slow on a CI runner
    EXPECT_EQ(window.getHelp().getDocumentName(), "a.md");
    EXPECT_EQ(dw->getName(), "Help A");
    EXPECT_FALSE(window.getBackButton().isEnabled());

    // the close button hides it; the next help brings it back, still the same window
    dw->closeButtonPressed();
    EXPECT_FALSE(window.isWindowVisible());
    ASSERT_TRUE(window.show ("b.md", "Help B"));
    EXPECT_EQ(window.getWindow(), dw);
    EXPECT_TRUE(window.isWindowVisible());
    EXPECT_EQ(window.getHelp().getDocumentName(), "b.md");
}

namespace
{
const juce::String manualRepository = "https://github.com/damiensellier/CtrlrX/blob/master/";

juce::File repositoryDir() { return juce::File (CTRLRX_REPO_DIR); }
juce::File manualDir() { return repositoryDir().getChildFile ("Doc/manual"); }

juce::String manualPath (const juce::File &f) { return f.getRelativePathFrom (manualDir()).replaceCharacter ('\\', '/'); }

juce::Array<juce::File> manualDocuments()
{
    auto files = manualDir().findChildFiles (juce::File::findFiles, true, "*.md");
    files.sort();
    return files;
}

std::set<juce::String> anchorsOf (const juce::String &markdown)
{
    std::set<juce::String> anchors;
    for (const auto &b : CtrlrMarkdownParser::parseToBlocks (markdown))
        if (b.anchor.isNotEmpty())
            anchors.insert (b.anchor);
    return anchors;
}

// The targets of the links and images of a document, as written
juce::StringArray linksOf (const juce::String &markdown, juce::StringArray &images)
{
    juce::StringArray targets;
    for (const auto &b : CtrlrMarkdownParser::parseToBlocks (markdown))
    {
        for (const auto &link : b.links)
            targets.add (link.target);
        for (const auto &row : b.tableLinks)
            for (const auto &cell : row)
                for (const auto &link : cell)
                    targets.add (link.target);
        if (b.isImage)
            images.add (b.imagePath);
    }
    return targets;
}
} // namespace

// The manual is in the binary, every file at its path in Doc/manual
TEST(HelpManual, every_file_of_the_manual_is_in_the_binary_by_its_path)
{
    const auto sources = CtrlrGenericHelp::manualSources();
    auto files = manualDocuments();
    files.addArray (manualDir().getChildFile ("images").findChildFiles (juce::File::findFiles, false, "*.png"));
    ASSERT_GE(files.size(), 25);

    std::set<juce::String> names;
    for (const auto &f : files)
    {
        const auto path = manualPath (f);
        if (f.hasFileExtension ("md"))
            EXPECT_EQ(sources.document (path), f.loadFileAsString()) << path;
        else
            EXPECT_TRUE(sources.image (path).isValid()) << path;

        // the manual's BinaryData knows only the file names
        EXPECT_TRUE(names.insert (f.getFileName()).second) << "two files of the manual are named " << f.getFileName();
    }

    EXPECT_TRUE(sources.document ("lua/01-lua-guide.md").isNotEmpty());
    EXPECT_TRUE(sources.document ("01-lua-guide.md").isEmpty()); // by its path, not its name
    EXPECT_TRUE(sources.document ("README.md").startsWith ("# CtrlrX User Manual")); // not clidebugger's README
    EXPECT_TRUE(sources.document ("Expressions.md").isEmpty()); // John's pages are in the manual now
    EXPECT_EQ(sources.rootPath, "Doc/manual");
    EXPECT_EQ(sources.repositoryUrl, manualRepository);
}

// Every link of every page goes somewhere: a page of the manual (and its #section), an image,
// or a file of the repository on GitHub (and its #section, for a Markdown file). Checked here
// against the source tree.
TEST(HelpManual, every_link_and_image_of_the_manual_works)
{
    const auto sources = CtrlrGenericHelp::manualSources();
    CtrlrGenericHelp help (sources);
    int checked = 0;

    for (const auto &f : manualDocuments())
    {
        const auto path = manualPath (f);
        const auto markdown = sources.document (path);
        juce::StringArray images;
        const auto targets = linksOf (markdown, images);

        for (const auto &image : images)
            EXPECT_TRUE(sources.image (CtrlrGenericHelp::resolvePath (path, image)).isValid()) << path << ": " << image;

        for (const auto &target : targets)
        {
            ++checked;
            if (target.startsWith ("https://") || target.startsWith ("http://") || target.startsWith ("mailto:"))
                continue;

            const auto section = target.fromFirstOccurrenceOf ("#", false, false);
            const auto linked = target.upToFirstOccurrenceOf ("#", false, false);
            if (linked.isEmpty())
            {
                EXPECT_EQ(anchorsOf (markdown).count (section), 1u) << path << ": " << target;
                continue;
            }

            const auto resolved = CtrlrGenericHelp::resolvePath (path, linked);
            juce::String linkedMarkdown;
            if (! resolved.startsWith ("..") && resolved.endsWith (".md"))
            {
                linkedMarkdown = sources.document (resolved);
                EXPECT_TRUE(linkedMarkdown.isNotEmpty()) << path << ": " << target << " (no page " << resolved << ")";
            }
            else
            {
                const auto url = help.repositoryUrlFor (resolved, section);
                ASSERT_TRUE(url.startsWith (manualRepository)) << path << ": " << target;
                const auto file = repositoryDir().getChildFile (url.substring (manualRepository.length())
                                                                    .upToFirstOccurrenceOf ("#", false, false));
                EXPECT_TRUE(file.existsAsFile()) << path << ": " << target << " (no file " << file.getFullPathName() << ")";
                if (file.hasFileExtension ("md"))
                    linkedMarkdown = file.loadFileAsString();
            }

            if (section.isNotEmpty() && linkedMarkdown.isNotEmpty())
                EXPECT_EQ(anchorsOf (linkedMarkdown).count (section), 1u) << path << ": " << target << " (no section)";
        }
    }

    EXPECT_GT(checked, 250);
}

/**
 * The Help menu of a real editor: each command shows its document in the editor's one help
 * window, and the window goes with the editor.
 */
class HelpMenu : public ProcessorInstance
{
protected:
    std::unique_ptr<CtrlrEditor> editor;

    void SetUp() override
    {
        ProcessorInstance::SetUp();
        editor.reset (dynamic_cast<CtrlrEditor *> (processor->createEditor()));
        ASSERT_NE(editor, nullptr);
    }

    void TearDown() override
    {
        editor.reset();
        ProcessorInstance::TearDown();
    }

    // CtrlrEditor::perform() ignores a command that comes less than 20 ms after the one before
    void perform (int commandID)
    {
        juce::Thread::sleep (25);
        editor->perform (juce::ApplicationCommandTarget::InvocationInfo (commandID));
    }
};

TEST_F(HelpMenu, help_menu_lists_the_manual_and_three_places_in_it_after_about)
{
    juce::Array<int> ids;
    const juce::PopupMenu menu = editor->getMenuForIndex (CtrlrEditor::MenuHelp, "Help");
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        if (it.getItem().itemID != 0)
            ids.add (it.getItem().itemID);

    ASSERT_GE(ids.size(), 5);
    EXPECT_EQ(ids[0], (int) CtrlrEditor::showAboutDialog);
    EXPECT_EQ(ids[1], (int) CtrlrEditor::showUserManual);
    EXPECT_EQ(ids[2], (int) CtrlrEditor::showExpressionHelp);
    EXPECT_EQ(ids[3], (int) CtrlrEditor::showDumpByLuaHelp);
    EXPECT_EQ(ids[4], (int) CtrlrEditor::showDebuggerHelp);
}

TEST_F(HelpMenu, each_command_shows_its_page_of_the_manual_in_one_window)
{
    EXPECT_EQ(editor->getHelpWindow(), nullptr);

    struct Command
    {
        int id;
        const char *page, *section, *title;
    };
    const Command commands[] = {
        { CtrlrEditor::showUserManual, "README.md", "", "CtrlrX User Manual \xe2\x80\x94 Create Your First Panel" },
        { CtrlrEditor::showExpressionHelp, "05-value-mapping.md", "expression-properties-math-without-lua", "05 \xe2\x80\x94 Value Mapping" },
        { CtrlrEditor::showDumpByLuaHelp, "08-sending-receiving.md", "bulk-dumps--many-modulators-in-one-message",
          "08 \xe2\x80\x94 Sending & Receiving MIDI" },
        { CtrlrEditor::showDebuggerHelp, "lua/03-lua-debugger.md", "", "Lua Debugger" },
    };
    juce::DialogWindow *first = nullptr;
    for (const auto &c : commands)
    {
        perform (c.id);
        CtrlrHelpWindow *help = editor->getHelpWindow();
        ASSERT_NE(help, nullptr);
        EXPECT_TRUE(help->isWindowVisible());
        auto &page = help->getHelp();
        EXPECT_EQ(page.getDocumentName(), c.page);
        EXPECT_EQ(help->getWindow()->getName(), juce::String (juce::CharPointer_UTF8 (c.title)));
        EXPECT_GT(page.getRequiredHeight(), 300) << c.page;

        auto *viewport = page.findParentComponentOfClass<juce::Viewport>();
        ASSERT_NE(viewport, nullptr);
        if (*c.section != 0)
        {
            const float y = page.getSectionY (c.section);
            ASSERT_GT(y, 0.0f) << c.section;
            EXPECT_EQ(viewport->getViewPositionY(), juce::jmin (juce::roundToInt (y), page.getHeight() - viewport->getViewHeight()));
        }
        else
        {
            EXPECT_EQ(viewport->getViewPositionY(), 0);
        }

        if (first == nullptr)
            first = help->getWindow();
        EXPECT_EQ(help->getWindow(), first);
    }
}

TEST_F(HelpMenu, closing_the_editor_closes_the_help_window)
{
    const int windowsBefore = juce::TopLevelWindow::getNumTopLevelWindows();
    perform (CtrlrEditor::showExpressionHelp);
    juce::Component::SafePointer<juce::DialogWindow> window (editor->getHelpWindow()->getWindow());
    ASSERT_NE(window.getComponent(), nullptr);
    EXPECT_EQ(juce::TopLevelWindow::getNumTopLevelWindows(), windowsBefore + 1);

    editor.reset();
    EXPECT_EQ(window.getComponent(), nullptr);
    EXPECT_EQ(juce::TopLevelWindow::getNumTopLevelWindows(), windowsBefore);
}
