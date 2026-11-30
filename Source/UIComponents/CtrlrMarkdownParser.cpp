#include "CtrlrMarkdownParser.h"
namespace {
constexpr float LINE_SPACING = 4.0f;  // Increase from 4.0f to 8.0f for more space
constexpr float PARAGRAPH_GAP = 8.0f; // Height of the gap a blank line adds between blocks (like <p>)

// juce::Colour::fromString() expects 8 hex digits (ARGB), so a CSS-style "#rrggbb" would come out
// fully transparent. Accepts #rgb, #rrggbb, #aarrggbb (JUCE order) or a colour name.
juce::Colour parseCssColour(const juce::String &value)
{
    const juce::String v = value.trim();

    if (v.startsWith("#")) {
        juce::String hex = v.substring(1);

        if (hex.length() == 3) {
            juce::String expanded;
            for (int k = 0; k < 3; ++k)
                expanded << juce::String::charToString(hex[k]) << juce::String::charToString(hex[k]);
            hex = expanded;
        }

        if (hex.containsOnly("0123456789abcdefABCDEF")) {
            if (hex.length() == 6)
                return juce::Colour(0xff000000u | (juce::uint32)hex.getHexValue32());
            if (hex.length() == 8)
                return juce::Colour((juce::uint32)hex.getHexValue32());
        }

        return juce::Colours::black;
    }

    return juce::Colours::findColourForName(v, juce::Colours::black);
}

// Splits "| a | b |" into { "a", "b" }. Honours \| and ignores | inside `code`.
juce::StringArray splitTableRow(const juce::String &row)
{
    juce::String s = row.trim();

    if (s.startsWithChar('|'))
        s = s.substring(1);
    if (s.endsWithChar('|') && !s.endsWith("\\|"))
        s = s.dropLastCharacters(1);

    juce::StringArray cells;
    juce::String cell;
    bool inCode = false;

    for (int k = 0; k < s.length(); ++k) {
        const juce_wchar ch = s[k];

        if (ch == '\\' && k + 1 < s.length() && s[k + 1] == '|') {
            cell += "|";
            ++k;
            continue;
        }

        if (ch == '`')
            inCode = !inCode;

        if (ch == '|' && !inCode) {
            cells.add(cell.trim());
            cell.clear();
            continue;
        }

        cell += ch;
    }

    cells.add(cell.trim());
    return cells;
}

// True for the row under a table header: |---|:---:|---:|
bool isTableSeparatorLine(const juce::String &raw)
{
    const juce::String s = raw.trim();

    if (!s.containsChar('|') || !s.containsOnly("|-: \t"))
        return false;

    const juce::StringArray cells = splitTableRow(s);

    if (cells.isEmpty())
        return false;

    for (const auto &c : cells) {
        juce::String t = c.trim();

        if (t.startsWithChar(':'))
            t = t.substring(1);
        if (t.endsWithChar(':'))
            t = t.dropLastCharacters(1);

        if (t.isEmpty() || !t.containsOnly("-"))
            return false;
    }

    return true;
}

// "[text](target)" starting at s[open] == '['. Brackets and parentheses may nest; a title after
// the target ("x.md \"Title\"") and <...> around it are dropped.
bool parseLinkAt(const juce::String &s, int open, juce::String &label, juce::String &target, int &end)
{
    const int L = s.length();
    int depth = 0, close = -1;

    for (int k = open; k < L && close < 0; ++k) {
        if (s[k] == '\\') {
            ++k;
            continue;
        }
        if (s[k] == '[')
            ++depth;
        else if (s[k] == ']' && --depth == 0)
            close = k;
    }

    if (close < 0 || close + 1 >= L || s[close + 1] != '(')
        return false;

    depth = 0;
    int closeParen = -1;
    for (int k = close + 1; k < L && closeParen < 0; ++k) {
        if (s[k] == '(')
            ++depth;
        else if (s[k] == ')' && --depth == 0)
            closeParen = k;
    }

    if (closeParen < 0)
        return false;

    label = s.substring(open + 1, close);
    target = s.substring(close + 2, closeParen).trim().upToFirstOccurrenceOf(" ", false, false);
    if (target.startsWithChar('<') && target.endsWithChar('>'))
        target = target.substring(1, target.length() - 1);
    end = closeParen + 1;
    return true;
}

bool isAutoLinkAt(const juce::String &s, int i)
{
    if (s[i] != '<')
        return false;
    const juce::String rest = s.substring(i + 1, i + 9);
    return rest.startsWithIgnoreCase("http://") || rest.startsWithIgnoreCase("https://") ||
           rest.startsWithIgnoreCase("mailto:");
}

// A line that is only an image: ![alt](path)
bool isImageLine(const juce::String &line, juce::String &alt, juce::String &path)
{
    const juce::String t = line.trim();
    int end = 0;
    return t.startsWith("![") && parseLinkAt(t, 1, alt, path, end) && end == t.length();
}

// The text of links and images without their syntax, for the plain-text copy
juce::String stripLinkSyntax(const juce::String &s)
{
    juce::String out;
    const int L = s.length();

    for (int i = 0; i < L;) {
        juce::String label, target;
        int end = 0;

        if (s[i] == '!' && i + 1 < L && s[i + 1] == '[' && parseLinkAt(s, i + 1, label, target, end)) {
            out << label;
            i = end;
        }
        else if (s[i] == '[' && parseLinkAt(s, i, label, target, end)) {
            out << label;
            i = end;
        }
        else if (isAutoLinkAt(s, i) && s.indexOfChar(i, '>') > i) {
            const int close = s.indexOfChar(i, '>');
            out << s.substring(i + 1, close);
            i = close + 1;
        }
        else {
            out << juce::String::charToString(s[i]);
            ++i;
        }
    }

    return out;
}

// Removes up to maxDepth '>' markers of a block quote line and says how many it removed
juce::String stripQuoteMarkers(const juce::String &line, int maxDepth, int &depth)
{
    juce::String s = line;
    depth = 0;

    while (depth < maxDepth && s.trimStart().startsWithChar('>')) {
        s = s.trimStart().substring(1);
        if (s.startsWithChar(' '))
            s = s.substring(1);
        ++depth;
    }

    return s;
}

// Updated v8.0.100. "```code```" on one line is a code line. It used to open a code block that
// swallowed the rest of the document.
bool isOneLineCode(const juce::String &line, juce::String &code)
{
    const juce::String s = line.trim();
    if (s.length() <= 6 || !s.startsWith("```") || !s.endsWith("```"))
        return false;

    code = s.substring(3, s.length() - 3);
    return true;
}

} // namespace

// ----------------------------- Fonts ---------------------------------
juce::Font CtrlrMarkdownParser::normalFont(float h)
{
    // default system font (safe)
    return juce::Font(h);
}

juce::Font CtrlrMarkdownParser::boldFont(float h)
{
    return juce::Font(h, juce::Font::bold);
}

juce::Font CtrlrMarkdownParser::italicFont(float h)
{
    return juce::Font(h, juce::Font::italic);
}

juce::Font CtrlrMarkdownParser::getMonospaceFont(float h)
{
#if JUCE_WINDOWS
    return juce::Font("Consolas", h, juce::Font::plain);
#elif JUCE_MAC
    return juce::Font("Menlo", h, juce::Font::plain);
#else
    // Updated v8.0.100. JUCE finds fonts by family name on Linux and knows no "Monospace" (a
    // fontconfig alias), so code came out in a proportional font.
    return juce::Font(juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain);
#endif
}

// Added v8.0.100. The #section name of a heading, as GitHub makes it: lower case, spaces become
// '-', other characters than letters, digits, '-' and '_' are dropped.
juce::String CtrlrMarkdownParser::anchorFor(const juce::String &headingText)
{
    juce::String out;
    const juce::String lower = headingText.toLowerCase();

    for (auto p = lower.getCharPointer(); !p.isEmpty();) {
        const juce_wchar c = p.getAndAdvance();
        if (c == ' ')
            out << '-';
        else if (c == '-' || c == '_' || juce::CharacterFunctions::isLetterOrDigit(c))
            out << juce::String::charToString(c);
    }

    return out;
}

juce::Colour CtrlrMarkdownParser::linkColour()
{
    return juce::Colour(0xff0645ad);
}

// Appends the link text, underlined in the link colour, and records where it is
void CtrlrMarkdownParser::appendLink(juce::AttributedString &as, const juce::AttributedString &label,
                                     const juce::String &target, std::vector<Link> *links)
{
    const int start = as.getText().length();
    const juce::String text = label.getText();

    for (int k = 0; k < label.getNumAttributes(); ++k) {
        const auto &a = label.getAttribute(k);
        as.append(text.substring(a.range.getStart(), a.range.getEnd()),
                  a.font.withStyle(a.font.getStyleFlags() | juce::Font::underlined), linkColour());
    }

    if (links != nullptr)
        links->push_back({juce::Range<int>(start, as.getText().length()), target});
}

// ----------------------------- Helpers ---------------------------------
void CtrlrMarkdownParser::addHeading(juce::AttributedString &as, const juce::String &text, float size,
                                     juce::Colour colour)
{
    as.append(text + "\n", juce::Font(size, juce::Font::bold), colour);
}

void CtrlrMarkdownParser::addHorizontalRule(juce::AttributedString &as)
{
    // Use plain ASCII dashes to avoid Unicode glyph problems.
    as.append("--------------------------------------------------\n", juce::Font(14.0f), juce::Colours::lightgrey);
}

void CtrlrMarkdownParser::addCodeLine(juce::AttributedString &as, const juce::String &line)
{
    as.append(line + "\n", getMonospaceFont(14.0f), juce::Colours::darkgrey);
}

void CtrlrMarkdownParser::addListItem(juce::AttributedString &as, const juce::String &marker, const juce::String &text,
                                      std::vector<Link> *links)
{
    as.append(marker + " ", normalFont(), juce::Colours::darkred);
    appendInlineStyled(as, text, false, links);
}

// Added v8.0.100. "-", "*" or "+" for a bullet item, "12." for a numbered one, empty for no item
juce::String CtrlrMarkdownParser::listMarker(const juce::String &trimmedLine)
{
    if (trimmedLine.startsWith("- ") || trimmedLine.startsWith("* ") || trimmedLine.startsWith("+ "))
        return trimmedLine.substring(0, 1);

    int digits = 0;
    while (digits < trimmedLine.length() && digits < 9 && juce::CharacterFunctions::isDigit(trimmedLine[digits]))
        ++digits;
    if (digits > 0 && trimmedLine.substring(digits).startsWith(". "))
        return trimmedLine.substring(0, digits + 1);

    return {};
}

bool CtrlrMarkdownParser::isHorizontalRuleLine(const juce::String &rawLine)
{
    // legacy support: accept lines that are only '-' '*' or '_' (3+)
    juce::String s = rawLine.removeCharacters(" ").trim();

    if (s.length() < 3)
        return false;

    juce_wchar first = s[0];
    if (first != '-' && first != '*' && first != '_')
        return false;

    for (int i = 1; i < s.length(); ++i)
        if (s[i] != first)
            return false;

    return true;
}

juce::String CtrlrMarkdownParser::stripInlineCode(const juce::String &s)
{
    juce::String out = s;
    bool inCode = false;
    for (int i = 0; i < out.length(); ++i) {
        if (out[i] == '`') {
            out = out.replaceSection(i, 1, "");
            --i;
            inCode = !inCode;
        }
    }
    return out;
}

// ----------------------------- Inline formatting ------------------------------
void CtrlrMarkdownParser::appendInlineStyled(juce::AttributedString &as, const juce::String &raw, bool forceBold,
                                             std::vector<Link> *links)
{
    // Convert <br> tags (any case) directly into real line breaks
    juce::String s = raw.replace("<br>", "\n", true)
                         .replace("<br/>", "\n", true)
                         .replace("<br />", "\n", true)
                         .replace("&gt;", ">")
                         .replace("&lt;", "<")
                         .replace("&amp;", "&")
                         .replace("&quot;", "\"")
                         .replace("&#39;", "'")
                         .replace("&#215;", "\\*")
                         .replace("&times;", "\\*");

    // Independent flags instead of a single mode, so ***bold italic*** works
    bool bold = forceBold;
    bool italic = false;
    bool code = false;
    juce::Colour currentColour = juce::Colours::black;

    juce::String buffer;

    auto flush = [&]() {
        if (buffer.isEmpty())
            return;

        if (code)
            as.append(buffer, getMonospaceFont(16.0f), juce::Colours::purple);
        else if (bold && italic)
            as.append(buffer, boldFont().withStyle(juce::Font::bold | juce::Font::italic), currentColour);
        else if (bold)
            as.append(buffer, boldFont(), currentColour);
        else if (italic)
            as.append(buffer, italicFont(), currentColour);
        else
            as.append(buffer, normalFont(), currentColour);

        buffer.clear();
    };

    int i = 0;
    const int L = s.length();

    while (i < L) {
        // Inside `code`, everything is literal until the closing backtick
        if (code && s[i] != '`') {
            buffer += s[i];
            ++i;
            continue;
        }

        // Check for <span style="color:...">
        if (s[i] == '<' && s.substring(i).startsWith("<span style=\"color:")) {
            const int colorStart = i + 19;
            const int colorEnd = s.indexOfChar(colorStart, '"');
            const int tagEnd = colorEnd > colorStart ? s.indexOfChar(colorEnd, '>') : -1;

            if (tagEnd > colorEnd) {
                flush();
                const juce::String colorStr =
                    s.substring(colorStart, colorEnd).upToFirstOccurrenceOf(";", false, false).trim();
                currentColour = parseCssColour(colorStr);
                i = tagEnd + 1;
                continue;
            }
            // Malformed tag: fall through and treat '<' as ordinary text
        }

        // Check for </span>
        if (s[i] == '<' && s.substring(i).startsWith("</span>")) {
            flush();
            currentColour = juce::Colours::black;
            i += 7;
            continue;
        }

        // Escape backslash
        if (s[i] == '\\' && i + 1 < L) {
            buffer += s.substring(i + 1, i + 2);
            i += 2;
            continue;
        }

        // Added v8.0.100. Links: [text](target) and <https://...>. An image inside text shows its alt text.
        if (s[i] == '!' || s[i] == '[') {
            const int open = s[i] == '!' ? i + 1 : i;
            juce::String label, target;
            int end = 0;

            if (open < L && s[open] == '[' && parseLinkAt(s, open, label, target, end)) {
                flush();
                if (s[i] == '!') {
                    as.append(label, italicFont(), juce::Colours::grey);
                }
                else {
                    juce::AttributedString styled;
                    appendInlineStyled(styled, label, bold);
                    appendLink(as, styled, target, links);
                }
                i = end;
                continue;
            }
        }

        if (isAutoLinkAt(s, i) && s.indexOfChar(i, '>') > i) {
            flush();
            const int close = s.indexOfChar(i, '>');
            const juce::String url = s.substring(i + 1, close);
            juce::AttributedString plain;
            plain.append(url, bold ? boldFont() : normalFont());
            appendLink(as, plain, url, links);
            i = close + 1;
            continue;
        }

        // Code `...`
        if (s[i] == '`') {
            flush();
            code = !code;
            ++i;
            continue;
        }

        // Bold **...**
        if (s[i] == '*' && i + 1 < L && s[i + 1] == '*') {
            flush();
            bold = !bold;
            i += 2;
            continue;
        }

        // An underscore between two word characters (snake_case, FILE_NAMES) is literal
        if (s[i] == '_') {
            const bool prevIsWord = i > 0 && juce::CharacterFunctions::isLetterOrDigit(s[i - 1]);
            const bool nextIsWord = i + 1 < L && juce::CharacterFunctions::isLetterOrDigit(s[i + 1]);

            if (prevIsWord && nextIsWord) {
                buffer += s[i];
                ++i;
                continue;
            }
        }

        // Italic * or _
        if (s[i] == '*' || s[i] == '_') {
            flush();
            italic = !italic;
            ++i;
            continue;
        }

        // Process actual newline characters (including converted <br>)
        if (s[i] == '\n') {
            flush();
            as.append("\n", normalFont());
            ++i;
            continue;
        }

        buffer += s[i];
        ++i;
    }

    flush();
    // REMOVED automatic trailing newline here
}

// ----------------------------- Block parser ----------------------------------
std::vector<CtrlrMarkdownParser::MarkdownBlock> CtrlrMarkdownParser::parseToBlocks(const juce::String &md)
{
    std::vector<MarkdownBlock> blocks;

    // Split strictly by raw markdown lines without preemptively replacing <br>
    juce::StringArray lines;
    lines.addLines(md);

    std::map<juce::String, int> anchorCounts;
    parseLines(lines, blocks, anchorCounts);
    return blocks;
}

// Updated v8.0.100. The block parser takes the lines, so a block quote can parse its own lines
// again (without the '>'). anchorCounts makes repeated headings unique: name, name-1, name-2.
void CtrlrMarkdownParser::parseLines(const juce::StringArray &lines, std::vector<MarkdownBlock> &blocks,
                                     std::map<juce::String, int> &anchorCounts)
{
    bool inCodeBlock = false;

    // Updated v8.0.100. CommonMark line breaks: the lines of a paragraph or a list item are
    // collected and joined with a space, then styled as one text (so **bold** may span lines).
    // A line ends with a break only at two trailing spaces, a trailing '\' or <br>. John's
    // parser kept every source line as a line; the manual is wrapped at ~100 columns.
    juce::String pendingText;   // the open paragraph or list item, as Markdown
    juce::String pendingMarker; // empty for a paragraph; the list item's bullet or "1."
    int pendingLevel = 0;       // the list item's nesting
    bool pendingBreak = false;  // the last line ended with a hard break

    auto flushParagraph = [&]() {
        if (pendingText.isEmpty() && pendingMarker.isEmpty())
            return;

        MarkdownBlock b;
        if (pendingMarker.isNotEmpty()) {
            if (pendingLevel > 0)
                b.content.append(juce::String::repeatedString("    ", pendingLevel), normalFont(),
                                 juce::Colours::black);
            addListItem(b.content, pendingMarker, pendingText, &b.links);
        }
        else {
            appendInlineStyled(b.content, pendingText, false, &b.links);
        }

        // End the last line so the next block starts on a new line (headings and code lines
        // already end with one). Skip if a trailing <br> already supplied it.
        if (!b.content.getText().endsWithChar('\n'))
            b.content.append("\n", normalFont());

        blocks.push_back(std::move(b));
        pendingText.clear();
        pendingMarker.clear();
        pendingLevel = 0;
        pendingBreak = false;
    };

    // Adds a source line to the open paragraph or list item. A hard break at its end: two
    // trailing spaces or a '\' (removed here); a <br> is turned into one later.
    auto addTextLine = [&](const juce::String &rawLine) {
        juce::String text = rawLine.trim();
        const bool twoSpaces = rawLine.endsWith("  ");
        const bool backslash = text.endsWithChar('\\') && !text.endsWith("\\\\");
        if (backslash)
            text = text.dropLastCharacters(1).trimEnd();

        if (pendingText.isNotEmpty() && text.isNotEmpty()) {
            if (pendingBreak)
                pendingText << "<br>";
            else if (!pendingText.endsWithIgnoreCase("<br>") && !pendingText.endsWithIgnoreCase("<br/>") &&
                     !pendingText.endsWithIgnoreCase("<br />"))
                pendingText << " ";
        }
        pendingText << text;
        pendingBreak = twoSpaces || backslash;
    };

    // Headings drop inline-code backticks so `name` in a heading doesn't show the backticks literally
    auto addHeadingBlock = [&](const juce::String &text, float size) {
        flushParagraph();
        MarkdownBlock hb;
        hb.isHorizontalRule = false;
        juce::AttributedString as;
        const juce::String headingText = stripInlineCode(text.trim());
        addHeading(as, headingText, size, juce::Colours::black);
        hb.content = as;

        const juce::String name = anchorFor(headingText);
        int &count = anchorCounts[name];
        hb.anchor = count == 0 ? name : name + "-" + juce::String(count);
        ++count;

        blocks.push_back(std::move(hb));
    };

    // A blank line in the source acts like <p>: one small gap between blocks.
    // Consecutive blank lines collapse into a single gap, and no gap is added at the very start.
    int spacerIndex = -1;
    auto addParagraphGap = [&]() {
        if (blocks.empty() || (int)blocks.size() - 1 == spacerIndex)
            return;

        MarkdownBlock sb;
        sb.isHorizontalRule = false;
        juce::AttributedString as;
        as.append("\n", juce::Font(PARAGRAPH_GAP));
        sb.content = as;
        blocks.push_back(std::move(sb));
        spacerIndex = (int)blocks.size() - 1;
    };

    for (int i = 0; i < lines.size(); ++i) {
        juce::String line = lines[i].trimEnd();

        juce::String oneLine;
        if (!inCodeBlock && isOneLineCode(line, oneLine)) {
            flushParagraph();
            MarkdownBlock cb;
            juce::AttributedString as;
            addCodeLine(as, oneLine);
            cb.content = as;
            blocks.push_back(std::move(cb));
            continue;
        }

        // Fences may be indented (e.g. inside a list)
        if (line.trimStart().startsWith("```")) {
            flushParagraph();
            inCodeBlock = !inCodeBlock;
            continue;
        }

        if (inCodeBlock) {
            MarkdownBlock cb;
            cb.isHorizontalRule = false;
            juce::AttributedString as;
            addCodeLine(as, line);
            cb.content = as;
            blocks.push_back(std::move(cb));
            continue;
        }

        // Added v8.0.100. Block quotes: the lines that start with '>' are parsed again without it,
        // so lists, tables and code work inside a quote, and quotes nest.
        if (line.trimStart().startsWithChar('>')) {
            flushParagraph();

            juce::StringArray quoted;
            int j = i;
            for (; j < lines.size() && lines[j].trimStart().startsWithChar('>'); ++j) {
                juce::String q = lines[j].trimStart().substring(1);
                if (q.startsWithChar(' '))
                    q = q.substring(1);
                quoted.add(q);
            }

            std::vector<MarkdownBlock> inner;
            parseLines(quoted, inner, anchorCounts);
            for (auto &b : inner) {
                ++b.quoteDepth;
                blocks.push_back(std::move(b));
            }

            i = j - 1;
            continue;
        }

        // Table: a header row followed by a separator row such as |---|:---:|---:|
        if (line.containsChar('|') && i + 1 < lines.size() && isTableSeparatorLine(lines[i + 1])) {
            flushParagraph();

            const juce::StringArray headerCells = splitTableRow(line);
            const juce::StringArray alignCells = splitTableRow(lines[i + 1]);
            const int numCols = headerCells.size();

            MarkdownBlock tb;
            tb.isHorizontalRule = false;
            tb.isTable = true;

            auto addRow = [&](const juce::StringArray &cells, bool isHeader) {
                std::vector<juce::AttributedString> row;
                std::vector<std::vector<Link>> rowLinks;

                for (int c = 0; c < numCols; ++c) {
                    const juce::String a = alignCells[c].trim();
                    juce::AttributedString cell;

                    if (a.startsWithChar(':') && a.endsWithChar(':'))
                        cell.setJustification(juce::Justification::centred);
                    else if (a.endsWithChar(':'))
                        cell.setJustification(juce::Justification::centredRight);
                    else
                        cell.setJustification(juce::Justification::centredLeft);

                    std::vector<Link> cellLinks;
                    appendInlineStyled(cell, cells[c], isHeader, &cellLinks);
                    row.push_back(std::move(cell));
                    rowLinks.push_back(std::move(cellLinks));
                }

                tb.tableRows.push_back(std::move(row));
                tb.tableLinks.push_back(std::move(rowLinks));
            };

            addRow(headerCells, true);

            int j = i + 2;
            for (; j < lines.size(); ++j) {
                const juce::String rowLine = lines[j].trimEnd();
                if (rowLine.isEmpty() || !rowLine.containsChar('|'))
                    break;
                addRow(splitTableRow(rowLine), false);
            }

            blocks.push_back(std::move(tb));
            i = j - 1; // the loop's ++i moves to the first line after the table
            continue;
        }
        if (line.equalsIgnoreCase("<hr>") || line.equalsIgnoreCase("<hr/>") || line.equalsIgnoreCase("<hr />") ||
            isHorizontalRuleLine(line)) {
            flushParagraph();
            MarkdownBlock hr;
            hr.isHorizontalRule = true;
            blocks.push_back(std::move(hr));
            continue;
        }

        // Headings
        if (line.startsWith("#### ")) {
            addHeadingBlock(line.substring(5), 16.0f);
            continue;
        }
        if (line.startsWith("### ")) {
            addHeadingBlock(line.substring(4), 18.0f);
            continue;
        }
        if (line.startsWith("## ")) {
            addHeadingBlock(line.substring(3), 24.0f);
            continue;
        }
        if (line.startsWith("# ")) {
            addHeadingBlock(line.substring(2), 32.0f);
            continue;
        }

        // Added v8.0.100. A line that is only an image. The alt text is shown when the image is missing.
        juce::String alt, path;
        if (isImageLine(line, alt, path)) {
            flushParagraph();
            MarkdownBlock ib;
            ib.isImage = true;
            ib.imagePath = path;
            ib.content.append(alt + "\n", italicFont(), juce::Colours::grey);
            blocks.push_back(std::move(ib));
            continue;
        }

        // List item: "- ", "* " or "+ ", or a number and ". " (added v8.0.100), optionally
        // indented for nesting. The lines after it that start no other block continue it.
        const juce::String trimmedLine = line.trimStart();
        const juce::String marker = listMarker(trimmedLine);
        if (marker.isNotEmpty()) {
            flushParagraph();
            const juce::String bullet = juce::CharPointer_UTF8("\xe2\x80\xa2"); // • in UTF-8
            const bool numbered = marker.endsWithChar('.');
            pendingMarker = numbered ? marker : bullet;
            pendingLevel = (line.length() - trimmedLine.length()) / 2;
            addTextLine(lines[i].trimStart().substring(marker.length() + 1));
            continue;
        }

        // Empty line => flush paragraph
        if (line.isEmpty()) {
            flushParagraph();
            addParagraphGap();
            continue;
        }

        // Append the line to the open paragraph or list item
        addTextLine(lines[i]);
    }

    flushParagraph();
}

// ----------------------------- Convenience parse -> single AttributedString ----------------
juce::AttributedString CtrlrMarkdownParser::parse(const juce::String &md)
{
    auto blocks = parseToBlocks(md);
    juce::AttributedString out;
    out.setLineSpacing(LINE_SPACING);

    for (auto &b : blocks) {
        if (b.isHorizontalRule) {
            addHorizontalRule(out);
        }
        else if (b.isTable) {
            // parse() cannot draw a grid, so tables degrade to "a  |  b  |  c" lines
            for (auto &row : b.tableRows)
                for (size_t c = 0; c < row.size(); ++c) {
                    out.append(row[c]);
                    out.append(c + 1 < row.size() ? "  |  " : "\n", normalFont(), juce::Colours::grey);
                }
        }
        else {
            // append block content directly
            // preserve attribute runs by appending text and attributes: easiest is to append its plain representation
            // using default font but we want to keep inline style: append the content's plain string with attributes is
            // non-trivial, so we append the whole content by converting to plain string but also re-styling simple
            // runs: Simpler: append the content as-is by constructing a new AttributedString copy
            out.append(b.content);
        }
    }

    return out;
}

// ----------------------------- Plain text fallback --------------------------
juce::String CtrlrMarkdownParser::parseToPlainText(const juce::String &md)
{
    auto decode = [](const juce::String &t, const juce::String &br) {
        return t.replace("<br>", br, true)
            .replace("<br/>", br, true)
            .replace("<br />", br, true)
            .replace("&gt;", ">")
            .replace("&lt;", "<")
            .replace("&amp;", "&")
            .replace("&quot;", "\"")
            .replace("&#39;", "'")
            .replace("&#215;", juce::String::charToString(0x00d7))
            .replace("&times;", juce::String::charToString(0x00d7));
    };

    juce::StringArray lines;
    lines.addLines(md);

    juce::String out;
    bool inCodeBlock = false;
    bool inTable = false;
    int codeQuoteDepth = 0; // a code block inside a quote keeps the quote's '>' on its lines
    const juce::String bullet = juce::CharPointer_UTF8("\xe2\x80\xa2 "); // • in UTF-8

    for (int i = 0; i < lines.size(); ++i) {
        juce::String line = lines[i].trimEnd();

        // Added v8.0.100. Block quotes lose their '>'; in a code block only those of the quote it is in.
        int depth = 0;
        line = stripQuoteMarkers(line, inCodeBlock ? codeQuoteDepth : std::numeric_limits<int>::max(), depth);

        juce::String oneLine;
        if (!inCodeBlock && isOneLineCode(line, oneLine)) {
            out << oneLine << "\n";
            continue;
        }
        if (line.trimStart().startsWith("```")) {
            inCodeBlock = !inCodeBlock;
            codeQuoteDepth = depth;
            continue;
        }
        if (inCodeBlock) {
            out << line << "\n";
            continue;
        }

        // Tables: tab-separated
        if (!inTable && line.containsChar('|') && i + 1 < lines.size() && isTableSeparatorLine(lines[i + 1]))
            inTable = true;

        if (inTable) {
            if (isTableSeparatorLine(line))
                continue;

            if (line.containsChar('|')) {
                juce::StringArray cells = splitTableRow(line);
                for (auto &cell : cells)
                    cell = stripInlineCode(stripLinkSyntax(decode(cell, " ")).replace("**", "").replace("*", ""));

                out << cells.joinIntoString("\t") << "\n";
                continue;
            }

            inTable = false; // a blank or other line ends the table; handle it normally below
        }

        line = stripLinkSyntax(decode(line, "\n"));
        const juce::String trimmedLine = line.trimStart();

        if (line.startsWith("# "))
            out << line.substring(2).trim() << "\n";
        else if (line.startsWith("## "))
            out << line.substring(3).trim() << "\n";
        else if (line.startsWith("### "))
            out << line.substring(4).trim() << "\n";
        else if (line.startsWith("#### "))
            out << line.substring(5).trim() << "\n";
        else if (trimmedLine.startsWith("- ") || trimmedLine.startsWith("* ") || trimmedLine.startsWith("+ "))
            out << bullet << trimmedLine.substring(2).trim() << "\n";
        else {
            juce::String t = line.replace("**", "").replace("*", "").replace("_", "");
            t = stripInlineCode(t);
            out << t << "\n";
        }
    }

    return out;
}
