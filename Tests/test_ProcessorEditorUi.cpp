#include "test_ProcessorLuaFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrApplicationWindow/CtrlrSettings.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel/CtrlrPanelComponentProperties.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPropertyEditors/CtrlrPropertyComponent.h"

/**
 * The editor's own UI: the rows of the property panel (the highlight of the key rows, the
 * selection in a text field, the SysEx formula field), Tools > Remove property, the Preferences
 * window and File > Open.
 */

namespace {
template <typename T> void findChildren(juce::Component &parent, juce::Array<T *> &found)
{
    for (auto *child : parent.getChildren()) {
        if (auto *c = dynamic_cast<T *>(child))
            found.add(c);
        findChildren<T>(*child, found);
    }
}

template <typename T> T *findChild(juce::Component &parent)
{
    juce::Array<T *> found;
    findChildren(parent, found);
    return found.isEmpty() ? nullptr : found.getFirst();
}

double luminance(juce::Colour c)
{
    const auto linear = [](float v) { return v <= 0.03928f ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * linear(c.getFloatRed()) + 0.7152 * linear(c.getFloatGreen()) + 0.0722 * linear(c.getFloatBlue());
}

// The contrast ratio of WCAG 2: 1 = the same brightness, 21 = black on white.
double contrast(juce::Colour a, juce::Colour b)
{
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

const char *const themes[] = {"V4 Light",    "V4 Grey",      "V4 Dark",     "V4 Midnight", "V4 JetBlack",    "V4 YamDX",
                              "V4 AkAPC",    "V4 AkMPC",     "V4 LexiBlue", "V4 KurzGreen", "V4 KorGrey",    "V4 KorGold",
                              "V4 ArturOrange", "V4 AiraGreen", "V3",       "V2",           "V1"};
} // namespace

class PropertyRows : public LuaPanel
{
    protected:
        std::unique_ptr<CtrlrEditor> appEditor;
        CtrlrPanelComponentProperties *properties = nullptr;

        void SetUp() override
        {
            LuaPanel::SetUp();
            appEditor.reset(dynamic_cast<CtrlrEditor *>(processor->createEditor()));
            ASSERT_NE(appEditor, nullptr);
        }

        void TearDown() override
        {
            properties = nullptr;
            appEditor.reset();
            LuaPanel::TearDown();
        }

        // Load the panel in `theme` and show the properties of the modulator "cutoff".
        void showProperties(const juce::String &theme = "V4 Light")
        {
            if (panel == nullptr)
                ASSERT_NE(loadLuaPanel("fixture_modulator_list.panel"), nullptr);
            panel->getEditor()->setProperty(Ids::uiPanelLookAndFeel, theme);
            panel->getEditor()->getSelection()->deselectAll();
            pumpInputThreads(50);
            panel->getEditor()->getSelection()->selectOnly(panel->getModulator("cutoff")->getComponent());
            pumpInputThreads(50);
            properties = findChild<CtrlrPanelComponentProperties>(*panel->getEditor());
            ASSERT_NE(properties, nullptr);
            properties->refreshAll();
        }

        // The modulator's row (not a row of the same name in another section).
        CtrlrPropertyComponent *row(const juce::Identifier &property)
        {
            juce::Array<CtrlrPropertyComponent *> rows;
            findChildren(*properties, rows);
            for (auto *r : rows)
                if (r->getPropertyName() == property.toString())
                    return r;
            return nullptr;
        }

        // The colour drawn at the label's bottom right, where no text is. The property panel is
        // made high enough to show all rows: a row scrolled away is not drawn.
        juce::Colour drawnRowColour(CtrlrPropertyComponent &r)
        {
            properties->setSize(400, 8000);
            const auto area = properties->getLocalArea(&r, r.getLocalBounds());
            const int x = area.getX() + r.getLookAndFeel().getPropertyComponentContentPosition(r).getX() - 4;
            const auto image = properties->createComponentSnapshot(area, true, 1.0f);
            return image.getPixelAt(x - area.getX(), area.getHeight() - 4);
        }
};

/**
 * A label whose "when editing" colours nobody set gives its text field JUCE's text field colours,
 * as on 5.6.37. The LookAndFeel must not get those colours from us: JUCE copies them to the field
 * when the LookAndFeel has them.
 */
TEST_F(PropertyRows, number_field_can_be_read_while_edited)
{
    for (const char *theme : themes) {
        SCOPED_TRACE(theme);
        showProperties(theme);
        auto *number = row(Ids::uiSliderMin);
        ASSERT_NE(number, nullptr);
        auto *box = findChild<juce::Label>(*number);
        ASSERT_NE(box, nullptr);
        box->showEditor();
        auto *editor = box->getCurrentTextEditor();
        ASSERT_NE(editor, nullptr);
        EXPECT_EQ(editor->findColour(juce::TextEditor::backgroundColourId).toString(),
                  box->findColour(juce::TextEditor::backgroundColourId).toString());
        EXPECT_EQ(editor->findColour(juce::TextEditor::textColourId).toString(),
                  box->findColour(box->getLookAndFeel().isColourSpecified(juce::Label::textWhenEditingColourId)
                                      ? (int)juce::Label::textWhenEditingColourId
                                      : (int)juce::TextEditor::textColourId).toString());
        box->hideEditor(true);

        // The same for the scrollbar's track: the V2 theme shades the thumb's colour without it
        std::unique_ptr<juce::LookAndFeel> plain(gui::createLookAndFeelFromDescription(theme));
        EXPECT_EQ(box->getLookAndFeel().isColourSpecified(juce::ScrollBar::trackColourId),
                  plain->isColourSpecified(juce::ScrollBar::trackColourId));
    }
}

/**
 * The SysEx formula field can be read in every theme, shown and while it is edited.
 */
TEST_F(PropertyRows, sysex_formula_field_has_contrast_in_every_theme)
{
    for (const char *theme : themes) {
        SCOPED_TRACE(theme);
        showProperties(theme);
        auto *formula = row(Ids::midiMessageSysExFormula);
        ASSERT_NE(formula, nullptr);
        auto *label = findChild<juce::Label>(*formula);
        ASSERT_NE(label, nullptr);
        EXPECT_GE(contrast(label->findColour(juce::Label::textColourId), label->findColour(juce::Label::backgroundColourId)), 4.5)
            << "shown: " << label->findColour(juce::Label::textColourId).toString() << " on "
            << label->findColour(juce::Label::backgroundColourId).toString();
        label->showEditor();
        auto *editor = label->getCurrentTextEditor();
        ASSERT_NE(editor, nullptr);
        // The text field may be transparent: then the label's background shows
        const auto background = label->findColour(juce::Label::backgroundColourId)
                                    .overlaidWith(editor->findColour(juce::TextEditor::backgroundColourId));
        EXPECT_GE(contrast(editor->findColour(juce::TextEditor::textColourId), background), 4.5)
            << "edited: " << editor->findColour(juce::TextEditor::textColourId).toString() << " on " << background.toString();
        label->hideEditor(true);
    }
}
