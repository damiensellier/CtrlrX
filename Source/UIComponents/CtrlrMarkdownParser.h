#pragma once
#include <JuceHeader.h>
#include <map>
#include <vector>

class CtrlrMarkdownParser
{
    public:
        // Added v8.0.100. A link: the characters of its text in a block's content (or a cell), and
        // its target as written ("https://...", "other.md#section", "#section").
        struct Link
        {
                juce::Range<int> range;
                juce::String target;
        };

        struct MarkdownBlock
        {
                bool isHorizontalRule = false;
                bool isTable = false;
                bool isImage = false;                                       // imagePath; content = the alt text
                int quoteDepth = 0;                                         // the number of '>' in front
                juce::AttributedString content;                             // used for ordinary text blocks
                std::vector<Link> links;                                    // the links in content
                juce::String anchor;                                        // a heading's #section name
                juce::String imagePath;                                     // as written in ![alt](path)
                std::vector<std::vector<juce::AttributedString>> tableRows; // used when isTable (row 0 = header)
                std::vector<std::vector<std::vector<Link>>> tableLinks;     // the links of each cell
        };

        // high-level APIs
        static juce::AttributedString parse(const juce::String &md);             // convenient single AttributedString
        static std::vector<MarkdownBlock> parseToBlocks(const juce::String &md); // block-level parsing
        static juce::String parseToPlainText(const juce::String &md);            // fallback plain text

        static juce::String anchorFor(const juce::String &headingText); // GitHub's #section name
        static juce::Colour linkColour();

    private:
        // fonts (platform-safe monospace)
        static juce::Font getMonospaceFont(float h = 14.0f);
        static juce::Font normalFont(float h = 16.0f);
        static juce::Font boldFont(float h = 16.0f);
        static juce::Font italicFont(float h = 16.0f);

        // helpers used by both parse and parseToBlocks
        static void addHeading(juce::AttributedString &as, const juce::String &text, float size, juce::Colour colour);
        static void addHorizontalRule(juce::AttributedString &as); // appends an ASCII HR line
        static void addCodeLine(juce::AttributedString &as, const juce::String &line);
        static void addListItem(juce::AttributedString &as, const juce::String &marker, const juce::String &text,
                                std::vector<Link> *links);
        static juce::String listMarker(const juce::String &trimmedLine);
        static void appendInlineStyled(juce::AttributedString &as, const juce::String &line, bool forceBold = false,
                                       std::vector<Link> *links = nullptr);
        static void appendLink(juce::AttributedString &as, const juce::AttributedString &label,
                               const juce::String &target, std::vector<Link> *links);
        static void parseLines(const juce::StringArray &lines, std::vector<MarkdownBlock> &blocks,
                               std::map<juce::String, int> &anchorCounts);

        static bool isHorizontalRuleLine(const juce::String &rawLine); // kept but <hr> preferred
        static juce::String stripInlineCode(const juce::String &s);
};

/* How to layout tables in markdown


| Mode       | Scrollbars | Resizable |
|:-----------|:----------:|----------:|
| Scrollable | Yes        | Yes       |
| Fixed      | No         | No        |



*/
