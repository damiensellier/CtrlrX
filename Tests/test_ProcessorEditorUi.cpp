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
 * Text selected in a property's text field can be read: 5.6.37 gave the selected text the colour
 * of the selection itself.
 */
TEST_F(PropertyRows, selected_text_in_a_text_field_has_contrast)
{
    for (const bool improvedLegibility : {false, true}) {
        SCOPED_TRACE(improvedLegibility ? "improved legibility" : "theme colours");
        processor->getManager().setProperty(Ids::ctrlrPropertyLineImprovedLegibility, improvedLegibility);
        for (const char *theme : {"V4 Light", "V4 Midnight", "V3"}) {
            SCOPED_TRACE(theme);
            showProperties(theme);
            auto *name = row(Ids::name);
            ASSERT_NE(name, nullptr);
            auto *label = findChild<juce::Label>(*name);
            ASSERT_NE(label, nullptr);
            label->showEditor();
            auto *editor = label->getCurrentTextEditor();
            ASSERT_NE(editor, nullptr);
            EXPECT_GE(contrast(editor->findColour(juce::TextEditor::highlightedTextColourId),
                               editor->findColour(juce::TextEditor::highlightColourId)),
                      4.5);
            EXPECT_GE(contrast(editor->findColour(juce::TextEditor::highlightColourId),
                               editor->findColour(juce::TextEditor::backgroundColourId)),
                      1.5)
                << "the selection shows on the field";
            label->hideEditor(true);
        }
    }
}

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

/**
 * The key rows have their tint, and their text can be read on what is drawn, in every theme. The
 * text colour must come from the drawn colour: the translucent amber is bright by itself, but on
 * a dark theme's row it gives a dark row (John's form chose black text there).
 */
TEST_F(PropertyRows, key_rows_are_tinted_and_their_text_has_contrast_in_every_theme)
{
    for (const char *theme : themes) {
        SCOPED_TRACE(theme);
        showProperties(theme);
        for (const auto &id : {Ids::name, Ids::midiMessageType, Ids::midiMessageSysExFormula, Ids::luaModulatorValueChange,
                               Ids::modulatorMute, Ids::componentVisibleName}) {
            SCOPED_TRACE(id.toString());
            auto *r = row(id);
            ASSERT_NE(r, nullptr);
            EXPECT_FALSE(r->getRowTint().isTransparent());
            const auto drawn = drawnRowColour(*r);
            EXPECT_GE(contrast(r->getLabelColour(), drawn), 4.0)
                << r->getLabelColour().toString() << " on " << drawn.toString();
            EXPECT_NE(drawn.toString(), drawnRowColour(*row(Ids::modulatorVstExported)).toString());
        }
        EXPECT_TRUE(row(Ids::modulatorVstExported)->getRowTint().isTransparent());
    }
}

/** The preference switches the highlight off: the rows are drawn as the theme draws them. */
TEST_F(PropertyRows, highlight_preference_off_gives_the_themes_rows)
{
    showProperties();
    auto *name = row(Ids::name);
    ASSERT_NE(name, nullptr);
    EXPECT_TRUE((bool)processor->getManager().getProperty(Ids::ctrlrPropertyLineHighlight)) << "on by default";
    EXPECT_NE(drawnRowColour(*name), drawnRowColour(*row(Ids::modulatorVstExported)));

    processor->getManager().setProperty(Ids::ctrlrPropertyLineHighlight, false);
    EXPECT_EQ(drawnRowColour(*name), drawnRowColour(*row(Ids::modulatorVstExported)));
    EXPECT_EQ(name->getLabelColour(), name->findColour(juce::PropertyComponent::labelTextColourId));
}

/** The panel has a name too; only the name of a modulator is a key row. */
TEST_F(PropertyRows, the_panels_name_is_not_a_key_row)
{
    showProperties();
    panel->getEditor()->getSelection()->deselectAll();
    pumpInputThreads(50);
    ASSERT_NE(row(Ids::name), nullptr);
    EXPECT_TRUE(row(Ids::name)->getRowTint().isTransparent());
}
