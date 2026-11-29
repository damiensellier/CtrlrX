#pragma once
#include "CtrlrMarkdownParser.h"
#include <JuceHeader.h>

class CtrlrGenericHelp : public juce::Component
{
    public:
        // Added v8.0.100. Where the help finds other documents and images, and what a web link
        // does. binaryDataSources() looks both up in BinaryData by file name and opens the
        // browser; tests pass their own.
        struct Sources
        {
                std::function<juce::String(const juce::String &fileName)> document; // empty: not found
                std::function<juce::Image(const juce::String &fileName)> image;     // invalid: not found
                std::function<void(const juce::String &url)> openUrl;
        };
        static Sources binaryDataSources();

        CtrlrGenericHelp(const char *mdData, int mdSize);
        explicit CtrlrGenericHelp(Sources helpSources);
        void paint(juce::Graphics &g) override;
        void resized() override;
        void mouseDown(const juce::MouseEvent &e) override;
        void mouseUp(const juce::MouseEvent &e) override;
        void mouseMove(const juce::MouseEvent &e) override;
        void parentSizeChanged() override;
        void setMarkdownContent(const juce::String &markdown);
        int getRequiredHeight() const;

        // Shows a document from the sources (a file name such as "Expressions.md"), at a section
        // if one is given; the document shown before goes on the Back list. False if there is no
        // such document; then nothing changes. An empty title takes the first heading.
        bool showDocument(const juce::String &fileName, const juce::String &title = {},
                          const juce::String &section = {});
        bool canGoBack() const
        {
            return !history.empty();
        }
        bool goBack();
        const juce::String &getDocumentName() const
        {
            return current.name;
        }
        const juce::String &getTitle() const
        {
            return current.title;
        }
        std::function<void()> onDocumentChanged; // after showDocument(), goBack() and a #section link

        // What a click at this point does: a web link opens the URL, a link to another document
        // shows it, a #section link scrolls there. False if there is no link at the point.
        bool followLinkAt(juce::Point<float> position);
        juce::String getLinkTargetAt(juce::Point<float> position) const;
        juce::Rectangle<float> getLinkArea(const juce::String &target) const; // the first one; empty if none
        float getSectionY(const juce::String &anchor) const;                  // -1 if there is no such heading
        const juce::String &getPlainText() const
        {
            return plainText;
        }

    private:
        // One drawable piece of the document: a run of text, a horizontal rule, a table or an image
        struct Segment
        {
                enum class Type
                {
                    Text,
                    Rule,
                    Table,
                    Image
                };

                Type type = Type::Text;
                juce::AttributedString text;
                juce::TextLayout layout;
                float textOffsetY = 0.0f; // Text: shifts the layout so its top line sits at the segment top
                std::vector<std::vector<juce::AttributedString>> cells; // Table (row 0 = header)
                juce::Array<float> colWidths, rowHeights;               // Table, set by layoutTable()
                float height = 0.0f;

                int quoteDepth = 0;
                float x = 0.0f, y = 0.0f, width = 0.0f;            // set by layoutSegments()
                std::vector<CtrlrMarkdownParser::Link> links;      // Text: in `text`
                std::vector<std::pair<juce::String, int>> anchors; // Text: name, first character
                std::vector<std::vector<std::vector<CtrlrMarkdownParser::Link>>> cellLinks; // Table
                std::vector<std::vector<juce::TextLayout>> cellLayouts;                     // Table
                juce::Image image;                                                          // Image
                float imageScale = 1.0f;                                                    // Image
        };

        // A document as shown, for the Back list
        struct Place
        {
                juce::String name, title, markdown;
                int scrollY = 0;
        };

        void buildSegments(const juce::String &markdown);
        void layoutSegments(float availableWidth);
        static void layoutTable(Segment &seg, float availableWidth);
        static void drawTable(juce::Graphics &g, const Segment &seg, float x, float y);
        int getWantedHeight() const;
        void load(const Place &place);
        void rememberPlace();
        void scrollTo(int y);
        const CtrlrMarkdownParser::Link *findLinkAt(juce::Point<float> position) const;
        juce::Rectangle<float> cellArea(const Segment &seg, int row, int col) const;

        Sources sources;
        std::vector<Segment> segments;
        std::map<juce::String, float> sectionY;
        juce::String plainText;
        float contentHeight = 0.0f;
        int laidOutWidth = 0; // the width the segments were laid out for
        Place current;
        std::vector<Place> history;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CtrlrGenericHelp)
};
