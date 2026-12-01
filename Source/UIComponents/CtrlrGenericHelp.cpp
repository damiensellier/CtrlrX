#include "CtrlrGenericHelp.h"
#include "CtrlrManualData.h"
#include "CtrlrManualIndex.h"
#include "CtrlrMarkdownParser.h"

namespace {
const float LINEHEIGHT = 4.0f; // padding above the first block
const float LEFTMARGIN = 12.0f;
const float RIGHTMARGIN = 12.0f;
const float LINESPACING = 4.0f;  // extra space between lines inside a text run
const float RULE_HEIGHT = 20.0f; // vertical space taken by a horizontal rule
const float TABLE_GAP = 4.0f;    // space below a table
const float CELL_PAD_X = 8.0f;
const float CELL_PAD_Y = 4.0f;
const float MIN_COL_WIDTH = 40.0f;
const float MIN_ROW_HEIGHT = 18.0f;
const float QUOTE_INDENT = 16.0f; // per level of block quote
const float QUOTE_BAR = 3.0f;
const float IMAGE_GAP = 6.0f; // space below an image

using Link = CtrlrMarkdownParser::Link;

// The character under a point of a layout (the point relative to the layout's origin), or -1.
// A run whose glyphs match its characters one to one gives the exact character; otherwise (a
// ligature, a cluster) the run's first, which is enough for links: they are runs of their own.
int characterAt(const juce::TextLayout &layout, juce::Point<float> p)
{
    for (const auto &line : layout) {
        if (!line.getLineBoundsY().contains(p.y))
            continue;

        for (const auto *run : line.runs) {
            const bool oneToOne = run->glyphs.size() == run->stringRange.getLength();

            for (int g = 0; g < run->glyphs.size(); ++g) {
                const auto &glyph = run->glyphs.getReference(g);
                const float x = line.lineOrigin.x + glyph.anchor.x;
                if (p.x >= x && p.x < x + glyph.width)
                    return run->stringRange.getStart() + (oneToOne ? g : 0);
            }
        }
    }

    return -1;
}

// The box of the characters of a range on the first line that has any of them
juce::Rectangle<float> rangeArea(const juce::TextLayout &layout, juce::Range<int> range)
{
    for (const auto &line : layout) {
        juce::Rectangle<float> area;

        for (const auto *run : line.runs) {
            const bool oneToOne = run->glyphs.size() == run->stringRange.getLength();

            for (int g = 0; g < run->glyphs.size(); ++g) {
                const int index = run->stringRange.getStart() + (oneToOne ? g : 0);
                if (!range.contains(index))
                    continue;

                const auto &glyph = run->glyphs.getReference(g);
                const juce::Rectangle<float> box(line.lineOrigin.x + glyph.anchor.x, line.getLineBoundsY().getStart(),
                                                 glyph.width, line.getLineBoundsY().getLength());
                area = area.isEmpty() ? box : area.getUnion(box);
            }
        }

        if (!area.isEmpty())
            return area;
    }

    return {};
}

const Link *linkAtCharacter(const std::vector<Link> &links, int index)
{
    for (const auto &link : links)
        if (link.range.contains(index))
            return &link;
    return nullptr;
}

// The file of the manual at this path in it. Its BinaryData knows only the file names, which are
// unique in the manual (a test checks it), so the index says which paths are there.
const char *findManualFile(const juce::String &path, int &size)
{
    size = 0;
    if (std::find_if(std::begin(CtrlrManualIndex::paths), std::end(CtrlrManualIndex::paths),
                     [&](const char *p) { return path == p; }) == std::end(CtrlrManualIndex::paths))
        return nullptr;

    const juce::String fileName = path.fromLastOccurrenceOf("/", false, false);
    for (int i = 0; i < CtrlrManualData::namedResourceListSize; ++i)
        if (fileName == CtrlrManualData::originalFilenames[i])
            return CtrlrManualData::getNamedResource(CtrlrManualData::namedResourceList[i], size);

    return nullptr;
}

// "a/./b/../c" -> "a/c"; the ".." that go above the start stay in front: "../../x"
juce::String normalisePath(const juce::String &path)
{
    juce::StringArray parts;
    for (const auto &part : juce::StringArray::fromTokens(path, "/", ""))
        if (part.isEmpty() || part == ".")
            continue;
        else if (part == ".." && !parts.isEmpty() && parts[parts.size() - 1] != "..")
            parts.remove(parts.size() - 1);
        else
            parts.add(part);
    return parts.joinIntoString("/");
}

bool isWebLink(const juce::String &target)
{
    return target.startsWithIgnoreCase("http://") || target.startsWithIgnoreCase("https://") ||
           target.startsWithIgnoreCase("mailto:");
}

// Width of the widest line if the text were never wrapped
float measureNaturalWidth(const juce::AttributedString &as)
{
    juce::TextLayout layout;
    layout.createLayout(as, 100000.0f);

    float w = 0.0f;
    for (int i = 0; i < layout.getNumLines(); ++i)
        w = juce::jmax(w, layout.getLine(i).getLineBoundsX().getLength());

    return w + 2.0f; // small slack so rounding never causes an extra wrap
}

float measureHeight(const juce::AttributedString &as, float width)
{
    juce::TextLayout layout;
    layout.createLayout(as, juce::jmax(1.0f, width));
    return layout.getHeight();
}
} // namespace

// TextLayout::getHeight() can come back too small (trailing newlines, mixed font sizes,
// line spacing), so work out the real vertical extent from the lines themselves.
void measureLayoutExtent(const juce::TextLayout &layout, float &top, float &height)
{
    top = 0.0f;
    height = layout.getHeight();

    if (layout.getNumLines() == 0)
        return;

    float minY = 1.0e9f, maxY = -1.0e9f;

    for (int i = 0; i < layout.getNumLines(); ++i) {
        const auto bounds = layout.getLine(i).getLineBoundsY();
        minY = juce::jmin(minY, bounds.getStart());
        maxY = juce::jmax(maxY, bounds.getEnd());
    }

    top = minY;
    height = juce::jmax(height, maxY - minY);
}

CtrlrGenericHelp::Sources CtrlrGenericHelp::manualSources()
{
    Sources s;
    s.document = [](const juce::String &path) {
        int size = 0;
        const char *data = findManualFile(path, size);
        return data != nullptr ? juce::String::fromUTF8(data, size) : juce::String();
    };
    s.image = [](const juce::String &path) {
        int size = 0;
        const char *data = findManualFile(path, size);
        return data != nullptr ? juce::ImageCache::getFromMemory(data, size) : juce::Image();
    };
    s.openUrl = [](const juce::String &url) { juce::URL(url).launchInDefaultBrowser(); };
    s.rootPath = "Doc/manual";
    s.repositoryUrl = "https://github.com/damiensellier/CtrlrX/blob/master/";
    return s;
}

juce::String CtrlrGenericHelp::resolvePath(const juce::String &fromDocument, const juce::String &linkPath)
{
    const juce::String directory =
        fromDocument.containsChar('/') ? fromDocument.upToLastOccurrenceOf("/", true, false) : juce::String();
    return normalisePath(directory + linkPath);
}

juce::String CtrlrGenericHelp::repositoryUrlFor(const juce::String &path, const juce::String &section) const
{
    const juce::String inRepository = normalisePath(sources.rootPath + "/" + path);
    if (sources.repositoryUrl.isEmpty() || inRepository.isEmpty() || inRepository.startsWith(".."))
        return {};
    return sources.repositoryUrl + inRepository + (section.isNotEmpty() ? "#" + section : juce::String());
}

CtrlrGenericHelp::CtrlrGenericHelp(const char *mdData, int mdSize) : CtrlrGenericHelp(manualSources())
{
    juce::String content = (mdData != nullptr) ? juce::String::fromUTF8(mdData, mdSize) : "Help file not found.";

    current.markdown = content;
    buildSegments(content);
    layoutSegments(800.0f - (LEFTMARGIN + RIGHTMARGIN));
    laidOutWidth = 800;

    setSize(800, juce::jmax(600, (int)contentHeight));
}

CtrlrGenericHelp::CtrlrGenericHelp(Sources helpSources) : sources(std::move(helpSources))
{
    layoutSegments(800.0f - (LEFTMARGIN + RIGHTMARGIN));
    laidOutWidth = 800;
    setSize(800, 600);
}

void CtrlrGenericHelp::buildSegments(const juce::String &markdown)
{
    segments.clear();
    plainText = CtrlrMarkdownParser::parseToPlainText(markdown);

    const auto blocks = CtrlrMarkdownParser::parseToBlocks(markdown);

    // Consecutive text blocks are merged into one run so line layout is unchanged
    // Updated v8.0.100. Only blocks of the same quote depth; a run keeps its blocks' links and
    // headings, moved to where the block starts in the run.
    // Updated v8.0.100. A word wider than the window (a long code line) is broken at the edge,
    // instead of running out of sight. Other text still wraps between words.
    Segment run;
    run.text.setLineSpacing(LINESPACING);
    run.text.setWordWrap(juce::AttributedString::byChar);
    bool runHasContent = false;

    auto flushRun = [&]() {
        if (runHasContent)
            segments.push_back(std::move(run));

        run = Segment();
        run.text.setLineSpacing(LINESPACING);
        run.text.setWordWrap(juce::AttributedString::byChar);
        runHasContent = false;
    };

    for (const auto &b : blocks) {
        if (b.isHorizontalRule) {
            flushRun();
            Segment s;
            s.type = Segment::Type::Rule;
            s.quoteDepth = b.quoteDepth;
            segments.push_back(std::move(s));
        }
        else if (b.isTable) {
            flushRun();
            Segment s;
            s.type = Segment::Type::Table;
            s.cells = b.tableRows;
            for (auto &row : s.cells)
                for (auto &cell : row)
                    cell.setWordWrap(juce::AttributedString::byChar);
            s.cellLinks = b.tableLinks;
            s.quoteDepth = b.quoteDepth;
            segments.push_back(std::move(s));
        }
        else if (const juce::Image image = b.isImage && sources.image != nullptr
                                               ? sources.image(resolvePath(current.name, b.imagePath))
                                               : juce::Image();
                 image.isValid()) {
            flushRun();
            Segment s;
            s.type = Segment::Type::Image;
            s.image = image;
            s.quoteDepth = b.quoteDepth;
            segments.push_back(std::move(s));
        }
        else { // text, and an image that is missing: its alt text
            if (runHasContent && run.quoteDepth != b.quoteDepth)
                flushRun();

            const int offset = run.text.getText().length();
            run.text.append(b.content);
            run.quoteDepth = b.quoteDepth;
            for (const auto &link : b.links)
                run.links.push_back({link.range + offset, link.target});
            if (b.anchor.isNotEmpty())
                run.anchors.emplace_back(b.anchor, offset);
            runHasContent = true;
        }
    }

    flushRun();
}

void CtrlrGenericHelp::layoutTable(Segment &seg, float availableWidth)
{
    const int numRows = (int)seg.cells.size();
    const int numCols = numRows > 0 ? (int)seg.cells[0].size() : 0;

    seg.colWidths.clear();
    seg.rowHeights.clear();

    if (numCols == 0) {
        seg.height = 0.0f;
        return;
    }

    // 1. Natural (unwrapped) width of each column
    juce::Array<float> natural;
    natural.insertMultiple(0, 0.0f, numCols);

    for (const auto &row : seg.cells)
        for (int c = 0; c < numCols; ++c)
            natural.set(c, juce::jmax(natural[c], measureNaturalWidth(row[(size_t)c]) + 2.0f * CELL_PAD_X));

    float totalNatural = 0.0f;
    for (float w : natural)
        totalNatural += w;

    // 2. Column widths: natural if it fits, otherwise narrow columns keep their natural width
    //    and the wide ones share what is left in proportion to their natural width
    seg.colWidths = natural;

    if (totalNatural > availableWidth) {
        juce::Array<bool> fixedCol;
        fixedCol.insertMultiple(0, false, numCols);

        float remaining = availableWidth;
        int unfixed = numCols;
        bool changed = true;

        while (changed && unfixed > 0) {
            changed = false;
            const float share = remaining / (float)unfixed;

            for (int c = 0; c < numCols; ++c) {
                if (!fixedCol[c] && natural[c] <= share) {
                    fixedCol.set(c, true);
                    seg.colWidths.set(c, natural[c]);
                    remaining -= natural[c];
                    --unfixed;
                    changed = true;
                }
            }
        }

        float unfixedNatural = 0.0f;
        for (int c = 0; c < numCols; ++c)
            if (!fixedCol[c])
                unfixedNatural += natural[c];

        if (unfixedNatural > 0.0f)
            for (int c = 0; c < numCols; ++c)
                if (!fixedCol[c])
                    seg.colWidths.set(c, juce::jmax(MIN_COL_WIDTH, remaining * natural[c] / unfixedNatural));
    }

    // 3. Row heights from the wrapped cell text
    float total = 0.0f;

    for (int r = 0; r < numRows; ++r) {
        float h = MIN_ROW_HEIGHT;

        for (int c = 0; c < numCols; ++c)
            h = juce::jmax(h, measureHeight(seg.cells[(size_t)r][(size_t)c], seg.colWidths[c] - 2.0f * CELL_PAD_X));

        const float rowH = h + 2.0f * CELL_PAD_Y;
        seg.rowHeights.add(rowH);
        total += rowH;
    }

    seg.height = total + TABLE_GAP;

    // The cell layouts, for drawing and for clicks on links
    seg.cellLayouts.assign((size_t)numRows, std::vector<juce::TextLayout>((size_t)numCols));
    for (int r = 0; r < numRows; ++r)
        for (int c = 0; c < numCols; ++c)
            seg.cellLayouts[(size_t)r][(size_t)c].createLayout(seg.cells[(size_t)r][(size_t)c],
                                                               juce::jmax(1.0f, seg.colWidths[c] - 2.0f * CELL_PAD_X));
}

void CtrlrGenericHelp::layoutSegments(float availableWidth)
{
    float y = LINEHEIGHT;
    sectionY.clear();

    for (auto &seg : segments) {
        // Updated v8.0.100. A quote is indented by its depth; every segment keeps its place, for
        // painting, clicks and #section links.
        const float indent = QUOTE_INDENT * (float)seg.quoteDepth;
        seg.x = LEFTMARGIN + indent;
        seg.y = y;
        seg.width = juce::jmax(50.0f, availableWidth - indent);

        switch (seg.type) {
        case Segment::Type::Text: {
            seg.layout.createLayout(seg.text, seg.width);

            float top = 0.0f, h = 0.0f;
            measureLayoutExtent(seg.layout, top, h);

            // DBG("text run: getHeight=" << seg.layout.getHeight() << " extent=" << h << " top=" << top);

            seg.textOffsetY = -top;
            seg.height = h;

            for (const auto &[name, character] : seg.anchors)
                for (const auto &line : seg.layout)
                    if (line.stringRange.contains(character)) {
                        sectionY.emplace(name, y + seg.textOffsetY + line.getLineBoundsY().getStart());
                        break;
                    }
            break;
        }

        case Segment::Type::Rule:
            seg.height = RULE_HEIGHT;
            break;

        case Segment::Type::Table:
            layoutTable(seg, seg.width);
            break;

        case Segment::Type::Image:
            // Scaled down to the width, never up
            seg.imageScale = juce::jmin(1.0f, seg.width / (float)juce::jmax(1, seg.image.getWidth()));
            seg.height = (float)seg.image.getHeight() * seg.imageScale + IMAGE_GAP;
            break;
        }

        y += seg.height;
    }

    contentHeight = y + LEFTMARGIN;
}

void CtrlrGenericHelp::drawTable(juce::Graphics &g, const Segment &seg, float x, float y)
{
    if (seg.rowHeights.isEmpty())
        return;

    float tableW = 0.0f, tableH = 0.0f;
    for (float w : seg.colWidths)
        tableW += w;
    for (float h : seg.rowHeights)
        tableH += h;

    // Header background
    g.setColour(juce::Colour(0xfff0f0f0));
    g.fillRect(x, y, tableW, seg.rowHeights[0]);

    // Cell text
    float cy = y;
    for (int r = 0; r < seg.rowHeights.size(); ++r) {
        float cx = x;
        for (int c = 0; c < seg.colWidths.size(); ++c) {
            const juce::Rectangle<float> area(cx + CELL_PAD_X, cy + CELL_PAD_Y, seg.colWidths[c] - 2.0f * CELL_PAD_X,
                                              seg.rowHeights[r] - 2.0f * CELL_PAD_Y);

            seg.cellLayouts[(size_t)r][(size_t)c].draw(g, area);

            cx += seg.colWidths[c];
        }
        cy += seg.rowHeights[r];
    }

    // Grid
    g.setColour(juce::Colour(0xffbbbbbb));
    g.drawRect(x, y, tableW, tableH, 1.0f);

    float ly = y;
    for (int r = 0; r < seg.rowHeights.size() - 1; ++r) {
        ly += seg.rowHeights[r];
        g.drawHorizontalLine((int)ly, x, x + tableW);
    }

    float lx = x;
    for (int c = 0; c < seg.colWidths.size() - 1; ++c) {
        lx += seg.colWidths[c];
        g.drawVerticalLine((int)lx, y, y + tableH);
    }
}

void CtrlrGenericHelp::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colours::white);

    for (const auto &seg : segments) {
        const float y = seg.y;

        // A bar for each level of quote
        g.setColour(juce::Colour(0xffd0d7de));
        for (int k = 0; k < seg.quoteDepth; ++k)
            g.fillRect(LEFTMARGIN + QUOTE_INDENT * (float)k, y, QUOTE_BAR, seg.height);

        switch (seg.type) {
        case Segment::Type::Text:
            seg.layout.draw(g, juce::Rectangle<float>(seg.x, y + seg.textOffsetY, seg.width, seg.layout.getHeight()));
            break;

        case Segment::Type::Rule:
            g.setColour(juce::Colours::lightgrey);
            g.drawHorizontalLine((int)(y + RULE_HEIGHT * 0.5f), seg.x, seg.x + seg.width * 0.9f);
            break;

        case Segment::Type::Table:
            drawTable(g, seg, seg.x, y);
            break;

        case Segment::Type::Image:
            g.drawImage(seg.image, juce::Rectangle<float>(seg.x, y, (float)seg.image.getWidth() * seg.imageScale,
                                                          (float)seg.image.getHeight() * seg.imageScale));
            break;
        }
    }
}

// Updated v8.0.100. The height follows the text: a narrower window wraps more lines, and the
// component used to keep its old height, so the end of the document was cut off. The setSize()
// here runs resized() once more, with the width unchanged, so it stops there.
void CtrlrGenericHelp::resized()
{
    if (getWidth() != laidOutWidth) {
        layoutSegments(juce::jmax(100.0f, (float)getWidth() - (LEFTMARGIN + RIGHTMARGIN)));
        laidOutWidth = getWidth();
    }

    if (getHeight() != getWantedHeight())
        setSize(getWidth(), getWantedHeight());

    repaint();
}

// At least as high as the viewport, so the white background fills it
int CtrlrGenericHelp::getWantedHeight() const
{
    const int minimum = getParentComponent() != nullptr ? getParentHeight() : 600;
    return juce::jmax(minimum, getRequiredHeight());
}

void CtrlrGenericHelp::mouseDown(const juce::MouseEvent &e)
{
    // Right-click or Ctrl+Click to copy all text
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(1, "Copy All Text", true);

        menu.showMenuAsync(juce::PopupMenu::Options(), [safeThis = SafePointer<CtrlrGenericHelp>(this)](int result) {
            if (result == 1 && safeThis != nullptr)
                juce::SystemClipboard::copyTextToClipboard(safeThis->plainText);
        });
    }
}

void CtrlrGenericHelp::mouseUp(const juce::MouseEvent &e)
{
    if (!e.mods.isPopupMenu() && e.mouseWasClicked())
        followLinkAt(e.position);
}

void CtrlrGenericHelp::mouseMove(const juce::MouseEvent &e)
{
    setMouseCursor(findLinkAt(e.position) != nullptr ? juce::MouseCursor::PointingHandCursor
                                                     : juce::MouseCursor::NormalCursor);
}

void CtrlrGenericHelp::parentSizeChanged()
{
    const int newWidth = getParentWidth();
    if (newWidth <= 0)
        return;

    if (newWidth != getWidth())
        setSize(newWidth, getHeight());
    else if (getHeight() != getWantedHeight())
        setSize(getWidth(), getWantedHeight());
}

void CtrlrGenericHelp::setMarkdownContent(const juce::String &markdown)
{
    current.markdown = markdown;
    buildSegments(markdown);
    layoutSegments(juce::jmax(100.0f, (float)getWidth() - (LEFTMARGIN + RIGHTMARGIN)));
    laidOutWidth = getWidth();
    setSize(getWidth(), getWantedHeight());
    repaint();
}

// ----------------------------- Documents, links, Back (added v8.0.100) -----------------------

bool CtrlrGenericHelp::showDocument(const juce::String &path, const juce::String &title, const juce::String &section)
{
    const juce::String markdown = sources.document != nullptr ? sources.document(path) : juce::String();
    if (markdown.isEmpty())
        return false;

    juce::String shownTitle = title;
    if (shownTitle.isEmpty()) {
        for (const auto &b : CtrlrMarkdownParser::parseToBlocks(markdown))
            if (b.anchor.isNotEmpty()) {
                shownTitle = b.content.getText().trim();
                break;
            }
        if (shownTitle.isEmpty())
            shownTitle = path;
    }

    rememberPlace();
    load({path, shownTitle, markdown, 0});
    scrollToSection(section);

    if (onDocumentChanged != nullptr)
        onDocumentChanged();
    return true;
}

bool CtrlrGenericHelp::goBack()
{
    if (history.empty())
        return false;

    const Place place = history.back();
    history.pop_back();
    load(place);
    scrollTo(place.scrollY);

    if (onDocumentChanged != nullptr)
        onDocumentChanged();
    return true;
}

void CtrlrGenericHelp::load(const Place &place)
{
    current = place;
    setMarkdownContent(place.markdown);
    scrollTo(0);
}

// The shown document and where it is scrolled to go on the Back list
void CtrlrGenericHelp::rememberPlace()
{
    if (current.markdown.isEmpty())
        return;

    Place place = current;
    if (auto *viewport = findParentComponentOfClass<juce::Viewport>())
        place.scrollY = viewport->getViewPositionY();
    history.push_back(place);
}

void CtrlrGenericHelp::scrollTo(int y)
{
    if (auto *viewport = findParentComponentOfClass<juce::Viewport>())
        viewport->setViewPosition(0, y);
}

bool CtrlrGenericHelp::scrollToSection(const juce::String &anchor)
{
    if (anchor.isEmpty() || getSectionY(anchor) < 0.0f)
        return false;
    scrollTo(juce::roundToInt(getSectionY(anchor)));
    return true;
}

float CtrlrGenericHelp::getSectionY(const juce::String &anchor) const
{
    const auto it = sectionY.find(anchor);
    return it != sectionY.end() ? it->second : -1.0f;
}

juce::Rectangle<float> CtrlrGenericHelp::cellArea(const Segment &seg, int row, int col) const
{
    float cx = seg.x, cy = seg.y;
    for (int c = 0; c < col; ++c)
        cx += seg.colWidths[c];
    for (int r = 0; r < row; ++r)
        cy += seg.rowHeights[r];
    return {cx + CELL_PAD_X, cy + CELL_PAD_Y, seg.colWidths[col] - 2.0f * CELL_PAD_X,
            seg.rowHeights[row] - 2.0f * CELL_PAD_Y};
}

const CtrlrMarkdownParser::Link *CtrlrGenericHelp::findLinkAt(juce::Point<float> p) const
{
    for (const auto &seg : segments) {
        if (p.y < seg.y || p.y >= seg.y + seg.height)
            continue;

        if (seg.type == Segment::Type::Text) {
            const int index = characterAt(seg.layout, p - juce::Point<float>(seg.x, seg.y + seg.textOffsetY));
            return index >= 0 ? linkAtCharacter(seg.links, index) : nullptr;
        }

        if (seg.type == Segment::Type::Table) {
            for (int r = 0; r < seg.rowHeights.size(); ++r)
                for (int c = 0; c < seg.colWidths.size(); ++c) {
                    const auto area = cellArea(seg, r, c);
                    if (!area.contains(p))
                        continue;
                    const int index = characterAt(seg.cellLayouts[(size_t)r][(size_t)c], p - area.getPosition());
                    return index >= 0 ? linkAtCharacter(seg.cellLinks[(size_t)r][(size_t)c], index) : nullptr;
                }
        }

        return nullptr;
    }

    return nullptr;
}

juce::String CtrlrGenericHelp::getLinkTargetAt(juce::Point<float> position) const
{
    const auto *link = findLinkAt(position);
    return link != nullptr ? link->target : juce::String();
}

juce::Rectangle<float> CtrlrGenericHelp::getLinkArea(const juce::String &target) const
{
    for (const auto &seg : segments) {
        if (seg.type == Segment::Type::Text) {
            for (const auto &link : seg.links)
                if (link.target == target)
                    return rangeArea(seg.layout, link.range) + juce::Point<float>(seg.x, seg.y + seg.textOffsetY);
        }
        else if (seg.type == Segment::Type::Table) {
            for (size_t r = 0; r < seg.cellLinks.size(); ++r)
                for (size_t c = 0; c < seg.cellLinks[r].size(); ++c)
                    for (const auto &link : seg.cellLinks[r][c])
                        if (link.target == target)
                            return rangeArea(seg.cellLayouts[r][c], link.range) +
                                   cellArea(seg, (int)r, (int)c).getPosition();
        }
    }

    return {};
}

bool CtrlrGenericHelp::followLinkAt(juce::Point<float> position)
{
    const auto *link = findLinkAt(position);
    if (link == nullptr)
        return false;

    const juce::String target = link->target; // the segments change when another document loads

    if (isWebLink(target)) {
        if (sources.openUrl != nullptr)
            sources.openUrl(target);
    }
    else if (target.startsWithChar('#')) {
        if (getSectionY(target.substring(1)) >= 0.0f) {
            rememberPlace();
            scrollTo(juce::roundToInt(getSectionY(target.substring(1))));
            if (onDocumentChanged != nullptr)
                onDocumentChanged();
        }
    }
    else {
        // Updated v8.0.100. Another document by its path: "other.md", "../other.md",
        // "lua/other.md#section". Outside the documents, or not a document: the repository's page.
        const juce::String section = target.fromFirstOccurrenceOf("#", false, false);
        const juce::String path = resolvePath(current.name, target.upToFirstOccurrenceOf("#", false, false));

        if (!path.startsWith("..") && path.endsWithIgnoreCase(".md"))
            showDocument(path, {}, section);
        else if (const juce::String url = repositoryUrlFor(path, section);
                 url.isNotEmpty() && sources.openUrl != nullptr)
            sources.openUrl(url);
    }

    return true;
}

int CtrlrGenericHelp::getRequiredHeight() const
{
    return juce::roundToInt(contentHeight);
}
