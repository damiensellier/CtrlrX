#include "test_ProcessorLuaFixture.h" // test_ProcessorFixture.h and the Lua headers

#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrIDs.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrManager.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel.h"
#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrPanel/CtrlrPanelComponentProperties.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPropertyEditors/CtrlrPropertyComponent.h"

#include <iostream>
#include <vector>

/**
 * The look of the panel components.
 *
 * ComponentLookAndFeel: the LookAndFeel each component makes for itself.
 * A component makes a LookAndFeel when its ui*LookAndFeel property names one (V1..V4 and the V4
 * schemes), and the slider and button constructors make one for V1..V3 panels. Each must be
 * deleted when the component gets another one, and when the component is deleted.
 *
 * The tests see a deletion through a WeakReference. JUCE's ~LookAndFeel asserts once for each
 * reference still held (juce_LookAndFeel.cpp:80), so those tests show that assertion by design.
 *
 * ToggleColours: the colour properties a uiToggleButton writes for a LookAndFeel.
 *
 * Fixture fixture_component_lookandfeel.panel: one modulator per component type (V4 Light panel,
 * no MIDI devices). A test that needs another panel LookAndFeel loads a copy with it.
 */

namespace juce
{
inline void PrintTo (const Colour& c, std::ostream* os) { *os << c.toDisplayString (true); }
} // namespace juce

namespace
{
struct ComponentCase
{
    const char* modulator;
    const char* uiType;
    const char* lookAndFeelProperty;
};

void PrintTo (const ComponentCase& c, std::ostream* os) { *os << c.uiType; }

const ComponentCase componentCases[] = {
    { "sl", "uiSlider", "uiSliderLookAndFeel" },
    { "fs", "uiFixedSlider", "uiSliderLookAndFeel" },
    { "is", "uiImageSlider", "uiSliderLookAndFeel" },
    { "fis", "uiFixedImageSlider", "uiSliderLookAndFeel" },
    { "bt", "uiButton", "uiButtonLookAndFeel" },
    { "tg", "uiToggleButton", "uiButtonLookAndFeel" },
    { "cb", "uiCombo", "uiButtonLookAndFeel" },
    { "gr", "uiGroup", "uiButtonLookAndFeel" },
};
} // namespace

class ComponentLookFixture : public ProcessorInstance
{
protected:
    CtrlrPanel* panel = nullptr;
    juce::File panelCopy;

    void TearDown() override
    {
        panel = nullptr;
        ProcessorInstance::TearDown();
        if (panelCopy != juce::File())
            panelCopy.deleteFile();
    }

    // The fixture, or a copy of it with another panel LookAndFeel.
    void load (const juce::String& panelLookAndFeel = "V4 Light")
    {
        if (panelLookAndFeel == "V4 Light")
        {
            panel = loadPanel ("fixture_component_lookandfeel.panel");
        }
        else
        {
            const auto fixture = juce::File::getCurrentWorkingDirectory().getChildFile ("fixtures/fixture_component_lookandfeel.panel");
            if (panelCopy != juce::File())
                panelCopy.deleteFile();
            panelCopy = juce::File::createTempFile (".panel");
            ASSERT_TRUE (panelCopy.replaceWithText (fixture.loadFileAsString().replace (
                "uiPanelLookAndFeel=\"V4 Light\"", "uiPanelLookAndFeel=\"" + panelLookAndFeel + "\"")));
            processor->openFileFromCli (panelCopy);
            panel = processor->getManager().getPanel (processor->getManager().getNumPanels() - 1);
        }
        ASSERT_NE (panel, nullptr);
        ASSERT_NE (panel->getEditor(), nullptr);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }

    CtrlrComponent* comp (const char* name)
    {
        auto* m = panel->getModulator (name);
        return m != nullptr ? m->getComponent() : nullptr;
    }
};

class ComponentLookAndFeel : public ComponentLookFixture, public ::testing::WithParamInterface<ComponentCase>
{
protected:
    CtrlrComponent* component() { return comp (GetParam().modulator); }

    // The LookAndFeel the component set on itself; nullptr when it uses its parent's.
    juce::LookAndFeel* ownLookAndFeel()
    {
        auto* c = component();
        auto* parent = c->getParentComponent();
        auto* lnf = &c->getLookAndFeel();
        return (parent != nullptr && lnf == &parent->getLookAndFeel()) ? nullptr : lnf;
    }

    void setComponentLookAndFeel (const juce::String& name)
    {
        component()->setProperty (juce::Identifier (GetParam().lookAndFeelProperty), name);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    }
};

/** A LookAndFeel chosen in the component's property is deleted when another one replaces it. */
TEST_P (ComponentLookAndFeel, replaced_lookandfeel_is_deleted)
{
    load();
    ASSERT_NE (component(), nullptr);

    std::vector<juce::WeakReference<juce::LookAndFeel>> made;
    for (const char* name : { "V2", "V3", "V4 Dark", "V4 Midnight", "Default" })
    {
        setComponentLookAndFeel (name);
        if (juce::String (name) != "Default")
        {
            ASSERT_NE (ownLookAndFeel(), nullptr) << name;
            made.emplace_back (ownLookAndFeel());
        }
        else
        {
            EXPECT_EQ (ownLookAndFeel(), nullptr) << "Default uses the panel's LookAndFeel";
        }
    }

    for (size_t i = 0; i < made.size(); i++)
        EXPECT_EQ (made[i].get(), nullptr) << "LookAndFeel " << i << " still exists";
}

/** The LookAndFeel a constructor makes for a V3 panel is deleted when the component gets another. */
TEST_P (ComponentLookAndFeel, lookandfeel_made_for_a_v3_panel_is_deleted)
{
    load ("V3");
    ASSERT_NE (component(), nullptr);

    juce::WeakReference<juce::LookAndFeel> first (ownLookAndFeel());
    setComponentLookAndFeel ("V2");
    setComponentLookAndFeel ("Default");

    EXPECT_EQ (first.get(), nullptr);
    EXPECT_EQ (ownLookAndFeel(), nullptr);
}

/** Closing the panel deletes the LookAndFeel its components made. */
TEST_P (ComponentLookAndFeel, closing_the_panel_deletes_the_lookandfeel)
{
    load();
    ASSERT_NE (component(), nullptr);
    setComponentLookAndFeel ("V2");
    juce::WeakReference<juce::LookAndFeel> made (ownLookAndFeel());
    ASSERT_NE (made.get(), nullptr);

    processor->getManager().removePanel (panel->getEditor (false));
    panel = nullptr;
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    EXPECT_EQ (made.get(), nullptr);
}

/**
 * The same changes and the close without a test reference to any LookAndFeel. The tests above hold
 * a WeakReference to see the deletion, and JUCE's ~LookAndFeel asserts once per reference it still
 * has (juce_LookAndFeel.cpp:80). This test shows that CtrlrX itself holds none: its run has no such
 * assertion (checked in the assertion sweep).
 */
TEST_P (ComponentLookAndFeel, lookandfeel_changes_and_close_hold_no_reference)
{
    load ("V3");
    ASSERT_NE (component(), nullptr);
    for (int round = 0; round < 2; round++)
        for (const char* name : { "V2", "V3", "V4 Dark", "Default", "V4 Light" })
            setComponentLookAndFeel (name);

    EXPECT_NE (ownLookAndFeel(), nullptr);
    processor->getManager().removePanel (panel->getEditor (false));
    panel = nullptr;
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
}

INSTANTIATE_TEST_SUITE_P (AllComponents, ComponentLookAndFeel, ::testing::ValuesIn (componentCases),
                          [] (const ::testing::TestParamInfo<ComponentCase>& info) { return std::string (info.param.uiType); });

//==============================================================================
// uiToggleButton colours

namespace
{
// The four colour properties of a uiToggleButton, as its constructor and
// resetLookAndFeelOverrides() derive them from a LookAndFeel.
void expectToggleColours (CtrlrComponent* toggle, const juce::LookAndFeel& lnf, bool withLabel)
{
    auto prop = [toggle] (const juce::Identifier& id) { return juce::Colour::fromString (toggle->getProperty (id).toString()); };
    const auto text = lnf.findColour (juce::ToggleButton::textColourId);

    EXPECT_EQ (prop (Ids::uiButtonTextColourOn), text);
    EXPECT_EQ (prop (Ids::uiButtonColourOff), text.withAlpha (0.7f));
    EXPECT_EQ (prop (Ids::uiToggleButtonFocusOutline), lnf.findColour (juce::ToggleButton::tickDisabledColourId).withAlpha (0.5f));
    EXPECT_EQ (prop (Ids::uiToggleButtontickColour), lnf.findColour (juce::ToggleButton::tickColourId));
    if (withLabel)
        EXPECT_EQ (prop (Ids::componentLabelColour), lnf.findColour (juce::Label::textColourId));
}
} // namespace

class ToggleColours : public ComponentLookFixture, public ::testing::WithParamInterface<const char*>
{
};

/**
 * Choosing a LookAndFeel for the toggle (uiButtonLookAndFeel) writes that LookAndFeel's colours
 * into its colour properties. V4 Light is left out: it has fixed colours on purpose (its scheme
 * gives white on white).
 */
TEST_P (ToggleColours, choosing_a_lookandfeel_takes_its_colours)
{
    load ("V4 Midnight");
    auto* toggle = comp ("tg");
    ASSERT_NE (toggle, nullptr);
    toggle->setProperty (Ids::uiToggleButtontickColour, "ff00aa00");

    toggle->setProperty (Ids::uiButtonLookAndFeel, GetParam());

    std::unique_ptr<juce::LookAndFeel> chosen (gui::createLookAndFeelFromDescription (GetParam(), juce::var()));
    expectToggleColours (toggle, *chosen, true);
}

INSTANTIATE_TEST_SUITE_P (Themes, ToggleColours,
                          ::testing::Values ("V4 Grey", "V4 Dark", "V4 Midnight", "V4 JetBlack", "V3", "V2"),
                          [] (const ::testing::TestParamInfo<const char*>& info) {
                              return juce::String (info.param).replaceCharacter (' ', '_').toStdString();
                          });

/** Default (no own LookAndFeel) takes the panel's colours. */
TEST_F (ComponentLookFixture, toggle_default_lookandfeel_takes_the_panel_colours)
{
    load ("V4 Midnight");
    auto* toggle = comp ("tg");
    ASSERT_NE (toggle, nullptr);

    toggle->setProperty (Ids::uiButtonLookAndFeel, "V2");
    toggle->setProperty (Ids::uiButtonLookAndFeel, "Default");

    expectToggleColours (toggle, panel->getEditor()->getLookAndFeel(), true);
}

/** A toggle made in a V4 panel other than Light takes that panel's colours. */
TEST_F (ComponentLookFixture, new_toggle_takes_the_colours_of_its_v4_panel)
{
    for (const char* scheme : { "V4 Midnight", "V4 Grey" })
    {
        SCOPED_TRACE (scheme);
        load (scheme);
        auto* toggle = comp ("tg");
        ASSERT_NE (toggle, nullptr);
        std::unique_ptr<juce::LookAndFeel> theme (gui::createLookAndFeelFromDescription (scheme, juce::var()));
        expectToggleColours (toggle, *theme, false);
    }
}

//==============================================================================
// Inc/dec button colours of uiSlider and uiFixedSlider (uiSliderIncDecButtonColour,
// uiSliderIncDecTextColour) in the IncDecButtons style, per panel LookAndFeel

namespace
{
const juce::Colour green (0xff00aa00);
const juce::Colour red (0xffaa0000);

juce::String hex (juce::Colour c) { return c.toDisplayString (true).toLowerCase(); }

juce::Colour themeColour (const juce::String& description, int colourId)
{
    std::unique_ptr<juce::LookAndFeel> lnf (gui::createLookAndFeelFromDescription (description, juce::var()));
    return lnf->findColour (colourId);
}

// A theme other than the panel's, for the slider's own LookAndFeel.
juce::String otherTheme (const juce::String& panelLookAndFeel)
{
    return panelLookAndFeel == "V4 Midnight" ? "V4 Grey" : "V4 Midnight";
}
} // namespace

class IncDecColours : public ComponentLookFixture,
                      public ::testing::WithParamInterface<std::tuple<const char*, const char*>>
{
protected:
    // "V3 + Default": a V3 panel whose slider has the Default LookAndFeel (no own LookAndFeel).
    juce::String panelLookAndFeel() const { return juce::String (std::get<0> (GetParam())).upToFirstOccurrenceOf (" + ", false, false); }
    bool sliderDefault() const { return juce::String (std::get<0> (GetParam())).endsWith (" + Default"); }
    const char* slider() const { return std::get<1> (GetParam()); }

    void loadIncDec()
    {
        load (panelLookAndFeel());
        ASSERT_NE (comp (slider()), nullptr);
        if (sliderDefault())
            comp (slider())->setProperty (Ids::uiSliderLookAndFeel, "Default");
        comp (slider())->setProperty (Ids::uiSliderStyle, "IncDecButtons");
    }

    juce::TextButton* incButton()
    {
        juce::Array<juce::TextButton*> buttons;
        for (auto* child : comp (slider())->getChildren())
            for (auto* grandChild : child->getChildren())
                if (auto* b = dynamic_cast<juce::TextButton*> (grandChild))
                    buttons.add (b);
        for (auto* b : buttons)
            if (b->getButtonText() == "+")
                return b;
        return nullptr;
    }

    // Saves the panel tree and loads it as a new panel, which becomes `panel`.
    void saveAndReload()
    {
        const auto saved = juce::File::createTempFile (".panel");
        ASSERT_TRUE (saved.replaceWithText (panel->getPanelTree().toXmlString()));
        processor->openFileFromCli (saved);
        panel = processor->getManager().getPanel (processor->getManager().getNumPanels() - 1);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        saved.deleteFile();
    }
};

/** Setting the two colour properties colours the buttons. */
TEST_P (IncDecColours, colour_properties_colour_the_buttons)
{
    loadIncDec();
    comp (slider())->setProperty (Ids::uiSliderIncDecButtonColour, hex (green));
    comp (slider())->setProperty (Ids::uiSliderIncDecTextColour, hex (red));

    auto* b = incButton();
    ASSERT_NE (b, nullptr);
    EXPECT_EQ (b->findColour (juce::TextButton::buttonColourId), green);
    EXPECT_EQ (b->findColour (juce::TextButton::textColourOffId), red);
}

/** Choosing the slider's own LookAndFeel resets the button colour to that theme's. */
TEST_P (IncDecColours, choosing_the_slider_lookandfeel_resets_the_colours_to_its_theme)
{
    loadIncDec();
    const auto theme = otherTheme (panelLookAndFeel());
    comp (slider())->setProperty (Ids::uiSliderIncDecButtonColour, hex (green));

    comp (slider())->setProperty (Ids::uiSliderLookAndFeel, theme);

    const auto expected = themeColour (theme, juce::TextButton::buttonColourId);
    EXPECT_EQ (juce::Colour::fromString (comp (slider())->getProperty (Ids::uiSliderIncDecButtonColour).toString()), expected);
    auto* b = incButton();
    ASSERT_NE (b, nullptr);
    EXPECT_EQ (b->findColour (juce::TextButton::buttonColourId), expected);
}

/** A saved and reloaded panel keeps the colours. */
TEST_P (IncDecColours, save_and_reload_keep_the_colours)
{
    loadIncDec();
    comp (slider())->setProperty (Ids::uiSliderIncDecButtonColour, hex (green));
    comp (slider())->setProperty (Ids::uiSliderIncDecTextColour, hex (red));

    saveAndReload();

    auto* b = incButton();
    ASSERT_NE (b, nullptr);
    EXPECT_EQ (b->findColour (juce::TextButton::buttonColourId), green);
    EXPECT_EQ (b->findColour (juce::TextButton::textColourOffId), red);
}

INSTANTIATE_TEST_SUITE_P (PanelLookAndFeels, IncDecColours,
                          ::testing::Combine (::testing::Values ("V4 Light", "V4 Midnight", "V3", "V2", "V3 + Default"),
                                              ::testing::Values ("sl", "fs")),
                          [] (const auto& info) {
                              return (juce::String (std::get<0> (info.param)).replace (" + ", "_").replaceCharacter (' ', '_') + "_"
                                      + (juce::String (std::get<1> (info.param)) == "sl" ? "uiSlider" : "uiFixedSlider"))
                                  .toStdString();
                          });

//==============================================================================
// Radio style of uiToggleButton (uiButtonIsRadioButton), per panel LookAndFeel

namespace
{
int countPixels (const juce::Image& image, juce::Colour colour)
{
    int n = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            if (image.getPixelAt (x, y).getARGB() == colour.getARGB())
                ++n;
    return n;
}

template <typename T> void findAll (juce::Component& parent, juce::Array<T*>& found)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* t = dynamic_cast<T*> (child))
            found.add (t);
        findAll<T> (*child, found);
    }
}
} // namespace

class RadioStyle : public ComponentLookFixture, public ::testing::WithParamInterface<const char*>
{
protected:
    CtrlrComponent* toggle() { return comp ("tg"); }

    juce::ToggleButton* button()
    {
        juce::Array<juce::ToggleButton*> found;
        findAll (*toggle(), found);
        return found.isEmpty() ? nullptr : found.getFirst();
    }

    void loadRadio()
    {
        load (GetParam());
        ASSERT_NE (toggle(), nullptr);
        ASSERT_NE (button(), nullptr);
        toggle()->setProperty (Ids::uiButtonIsRadioButton, true);
    }

    int greenPixelsWhenOn()
    {
        button()->setToggleState (true, juce::dontSendNotification);
        return countPixels (button()->createComponentSnapshot (button()->getLocalBounds(), true, 1.0f), green);
    }
};

/** Off by default: a toggle writes the property as false, and draws its check box. */
TEST_P (RadioStyle, off_by_default)
{
    load (GetParam());
    ASSERT_NE (toggle(), nullptr);
    ASSERT_TRUE (toggle()->getObjectTree().hasProperty (Ids::uiButtonIsRadioButton));
    EXPECT_FALSE ((bool) toggle()->getProperty (Ids::uiButtonIsRadioButton));
    EXPECT_EQ (&button()->getLookAndFeel(), &toggle()->getLookAndFeel());
}

/** The radio circle and dot are drawn in the toggle's tick colour property. */
TEST_P (RadioStyle, draws_with_the_toggle_colour_properties)
{
    loadRadio();
    toggle()->setProperty (Ids::uiToggleButtontickColour, hex (green));

    EXPECT_EQ (button()->findColour (juce::ToggleButton::tickColourId), green);
    EXPECT_NE (&button()->getLookAndFeel(), &toggle()->getLookAndFeel()) << "no radio LookAndFeel";
    EXPECT_GT (greenPixelsWhenOn(), 10) << "the radio dot is not drawn in the tick colour";
}

/** Choosing the toggle's LookAndFeel keeps the radio style and takes that theme's colours. */
TEST_P (RadioStyle, choosing_the_toggle_lookandfeel_keeps_the_style_and_takes_its_colours)
{
    loadRadio();
    toggle()->setProperty (Ids::uiToggleButtontickColour, hex (green));
    auto* radio = &button()->getLookAndFeel();
    const auto theme = otherTheme (GetParam());

    toggle()->setProperty (Ids::uiButtonLookAndFeel, theme);

    EXPECT_EQ (&button()->getLookAndFeel(), radio) << "the radio style was lost";
    const auto expected = themeColour (theme, juce::ToggleButton::tickColourId);
    EXPECT_EQ (juce::Colour::fromString (toggle()->getProperty (Ids::uiToggleButtontickColour).toString()), expected);
    EXPECT_EQ (button()->findColour (juce::ToggleButton::tickColourId), expected);
}

/** Save and reload keep the radio style and its colours. */
TEST_P (RadioStyle, save_and_reload_keep_the_style_and_colours)
{
    loadRadio();
    toggle()->setProperty (Ids::uiToggleButtontickColour, hex (green));

    const auto saved = juce::File::createTempFile (".panel");
    ASSERT_TRUE (saved.replaceWithText (panel->getPanelTree().toXmlString()));
    processor->openFileFromCli (saved);
    panel = processor->getManager().getPanel (processor->getManager().getNumPanels() - 1);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    saved.deleteFile();

    ASSERT_NE (toggle(), nullptr);
    EXPECT_TRUE ((bool) toggle()->getProperty (Ids::uiButtonIsRadioButton));
    EXPECT_NE (&button()->getLookAndFeel(), &toggle()->getLookAndFeel()) << "no radio LookAndFeel";
    EXPECT_GT (greenPixelsWhenOn(), 10);
}

/** Switching the style off draws the check box again, with the toggle's LookAndFeel. */
TEST_P (RadioStyle, switching_off_draws_the_check_box_again)
{
    loadRadio();
    toggle()->setProperty (Ids::uiButtonLookAndFeel, "V2");
    toggle()->setProperty (Ids::uiButtonIsRadioButton, false);

    EXPECT_EQ (&button()->getLookAndFeel(), &toggle()->getLookAndFeel());
}

INSTANTIATE_TEST_SUITE_P (PanelLookAndFeels, RadioStyle, ::testing::Values ("V4 Light", "V4 Midnight", "V3", "V2"),
                          [] (const ::testing::TestParamInfo<const char*>& info) {
                              return juce::String (info.param).replaceCharacter (' ', '_').toStdString();
                          });

/**
 * In the radio style the property pane names the four colour rows after what they colour, and
 * names them as before when the style is switched off.
 */
TEST_F (ComponentLookFixture, radio_style_renames_the_colour_rows)
{
    std::unique_ptr<CtrlrEditor> appEditor (dynamic_cast<CtrlrEditor*> (processor->createEditor()));
    ASSERT_NE (appEditor, nullptr);
    load();
    auto* toggle = comp ("tg");
    ASSERT_NE (toggle, nullptr);

    auto labels = [&] {
        panel->getEditor()->getSelection()->deselectAll();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        panel->getEditor()->getSelection()->selectOnly (toggle);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        juce::StringPairArray result;
        juce::Array<CtrlrPanelComponentProperties*> panes;
        findAll (*panel->getEditor(), panes);
        juce::Array<CtrlrPropertyComponent*> rows;
        for (auto* pane : panes)
            findAll (*pane, rows);
        for (auto* r : rows)
            result.set (r->getPropertyName(), r->getVisibleText());
        return result;
    };

    const auto before = labels();
    ASSERT_TRUE (before.containsKey ("uiToggleButtontickColour"));

    toggle->setProperty (Ids::uiButtonIsRadioButton, true);
    const auto radio = labels();
    EXPECT_EQ (radio["uiToggleButtontickColour"], "Radio button colour");
    EXPECT_EQ (radio["uiButtonTextColourOn"], "Radio button text colour");
    EXPECT_EQ (radio["uiButtonColourOff"], "Radio background colour");
    EXPECT_EQ (radio["uiToggleButtonFocusOutline"], "Unused in radio style");

    toggle->setProperty (Ids::uiButtonIsRadioButton, false);
    const auto after = labels();
    for (const char* id : { "uiToggleButtontickColour", "uiButtonTextColourOn", "uiButtonColourOff", "uiToggleButtonFocusOutline" })
        EXPECT_EQ (after[id], before[id]) << id;

    panel = nullptr;
    appEditor.reset();
}

//==============================================================================
// uiTabs: the tab text colours, and the current tab set through its property

namespace
{
// Pixels of `area` whose colour is close to `hue` (one channel high, the other two low): the
// tab text is drawn with alpha 0.8 over the tab's grey background.
int countNear (const juce::Image& image, juce::Rectangle<int> area, juce::Colour hue)
{
    int n = 0;
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            const auto c = image.getPixelAt (x, y);
            const auto near = [] (int channel, int want) { return want > 128 ? channel > 140 : channel < 90; };
            if (near (c.getRed(), hue.getRed()) && near (c.getGreen(), hue.getGreen()) && near (c.getBlue(), hue.getBlue()))
                ++n;
        }
    return n;
}
} // namespace

class TabsLook : public ComponentLookFixture, public ::testing::WithParamInterface<const char*>
{
protected:
    juce::TabbedComponent* tabs()
    {
        juce::Array<juce::TabbedComponent*> found;
        findAll (*comp ("tb"), found);
        return found.isEmpty() ? nullptr : found.getFirst();
    }
};

/** uiTabsFrontTabTextColour colours the front tab's text, uiTabsTextTabColour the others'. */
TEST_P (TabsLook, text_colour_properties_colour_the_tab_text)
{
    load (GetParam());
    ASSERT_NE (comp ("tb"), nullptr);
    ASSERT_NE (tabs(), nullptr);
    ASSERT_EQ (tabs()->getNumTabs(), 2);
    tabs()->setCurrentTabIndex (0, false);

    const juce::Colour front (0xffcc0000), other (0xff00cc00);
    comp ("tb")->setProperty (Ids::uiTabsFrontTabTextColour, hex (front));
    comp ("tb")->setProperty (Ids::uiTabsTextTabColour, hex (other));

    auto& bar = tabs()->getTabbedButtonBar();
    const auto shot = bar.createComponentSnapshot (bar.getLocalBounds(), true, 1.0f);
    const auto frontArea = bar.getTabButton (0)->getBounds();
    const auto otherArea = bar.getTabButton (1)->getBounds();

    EXPECT_GT (countNear (shot, frontArea, front), 5) << "front tab text not in uiTabsFrontTabTextColour";
    EXPECT_GT (countNear (shot, otherArea, other), 5) << "tab text not in uiTabsTextTabColour";
    EXPECT_EQ (countNear (shot, frontArea, other), 0);
}

/**
 * The colours CtrlrX used to save for every uiTabs (grey text, black text on the front tab), and a
 * transparent one, count as "not set": the text keeps the automatic colour that contrasts with the
 * tab. Panels have them saved without anybody choosing them, and on a dark tab they can't be read.
 */
TEST_P (TabsLook, old_default_text_colours_keep_the_automatic_text_colour)
{
    load (GetParam());
    ASSERT_NE (comp ("tb"), nullptr);
    ASSERT_NE (tabs(), nullptr);
    ASSERT_EQ (tabs()->getNumTabs(), 2);
    tabs()->setCurrentTabIndex (0, false);
    for (int i = 0; i < 2; ++i)
        tabs()->setTabBackgroundColour (i, juce::Colour (0xff202020));

    auto& bar = tabs()->getTabbedButtonBar();
    const juce::Colour white (0xffffffff), red (0xffcc0000);
    auto textPixels = [&] (int tab, juce::Colour colour) {
        return countNear (bar.createComponentSnapshot (bar.getLocalBounds(), true, 1.0f), bar.getTabButton (tab)->getBounds(), colour);
    };

    const std::pair<const char*, const char*> notSet[] = { { "0xff000000", "0xff909090" }, { "ff000000", "ff909090" }, { "0", "0" } };
    for (const auto& [front, other] : notSet)
    {
        SCOPED_TRACE (other);
        comp ("tb")->setProperty (Ids::uiTabsFrontTabTextColour, front);
        comp ("tb")->setProperty (Ids::uiTabsTextTabColour, other);
        EXPECT_GT (textPixels (0, white), 5) << "front tab text can't be read";
        EXPECT_GT (textPixels (1, white), 5) << "tab text can't be read";
    }

    // One chosen colour is drawn, the other text stays automatic
    comp ("tb")->setProperty (Ids::uiTabsTextTabColour, hex (red));
    EXPECT_GT (textPixels (1, red), 5);
    EXPECT_GT (textPixels (0, white), 5);
}

/** The old default outline colours don't change the tabs either; a chosen one does. */
TEST_P (TabsLook, old_default_outline_colours_are_not_set)
{
    load (GetParam());
    ASSERT_NE (tabs(), nullptr);
    auto& bar = tabs()->getTabbedButtonBar();

    comp ("tb")->setProperty (Ids::uiTabsOutlineTabColour, "0xff303030");
    comp ("tb")->setProperty (Ids::uiTabsFrontTabOutlineColour, "0xff000000");
    EXPECT_FALSE (bar.isColourSpecified (juce::TabbedButtonBar::tabOutlineColourId));
    EXPECT_FALSE (bar.isColourSpecified (juce::TabbedButtonBar::frontOutlineColourId));

    comp ("tb")->setProperty (Ids::uiTabsOutlineTabColour, "ff00cc00");
    EXPECT_EQ (bar.findColour (juce::TabbedButtonBar::tabOutlineColourId), juce::Colour (0xff00cc00));
}

INSTANTIATE_TEST_SUITE_P (PanelLookAndFeels, TabsLook, ::testing::Values ("V4 Light", "V4 Midnight", "V2"),
                          [] (const ::testing::TestParamInfo<const char*>& info) {
                              return juce::String (info.param).replaceCharacter (' ', '_').toStdString();
                          });

/**
 * Setting uiTabsCurrentTab (from Lua or the property pane) selects that tab and runs the
 * "current tab changed" method once, with the tab's index.
 */
TEST_F (ComponentLookFixture, tabs_current_tab_property_selects_the_tab_and_runs_the_method)
{
    load();
    auto* tb = comp ("tb");
    ASSERT_NE (tb, nullptr);
    juce::Array<juce::TabbedComponent*> found;
    findAll (*tb, found);
    ASSERT_FALSE (found.isEmpty());

    lua_State* L = panel->getCtrlrLuaManager().getLuaState();
    auto luaInt = [L] (const char* name) {
        lua_getglobal (L, name);
        const int v = lua_isnumber (L, -1) ? (int) lua_tonumber (L, -1) : -1;
        lua_pop (L, 1);
        return v;
    };
    // The load makes the first tab current, which runs the method once with 0 (as on 5.6.37).
    const int callsAfterLoad = juce::jmax (0, luaInt ("_tabCalls"));

    tb->setProperty (Ids::uiTabsCurrentTab, 1);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    EXPECT_EQ (found.getFirst()->getCurrentTabIndex(), 1);
    EXPECT_EQ (luaInt ("_tabCalls"), callsAfterLoad + 1) << "the method did not run exactly once";
    EXPECT_EQ (luaInt ("_lastTab"), 1);
}

//==============================================================================
// uiCombo fuzzy search (uiComboSearch): the search popup on each click

namespace
{
// A left click at the centre of `target`, delivered to the component that gets it there.
juce::Component* clickAtCentre (juce::Component& target)
{
    const auto centre = target.getLocalBounds().getCentre();
    juce::Component* hit = target.getComponentAt (centre);
    if (hit == nullptr)
        return nullptr;

    const auto local = hit->getLocalPoint (&target, centre).toFloat();
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), local,
                              juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                              juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                              juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                              juce::MouseInputSource::defaultTiltY, hit, hit, now, local, now, 1, false);
    hit->mouseDown (e);
    hit->mouseUp (e.withNewPosition (local));
    return hit;
}

juce::CallOutBox* openCallOutBox()
{
    for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
        if (auto* box = dynamic_cast<juce::CallOutBox*> (juce::Desktop::getInstance().getComponent (i)))
            return box;
    return nullptr;
}
} // namespace

/**
 * A combo with fuzzy search opens the search popup on every click, not only the first: after the
 * search popup was dismissed, the next click goes to the search again and not to the combo's own
 * list. (John Goodland's line lost this and fixed it in 03edbd1f2.)
 */
TEST_F (ComponentLookFixture, combo_search_popup_opens_again_on_the_second_click)
{
    load();
    auto* cb = comp ("cb");
    ASSERT_NE (cb, nullptr);
    juce::Array<juce::ComboBox*> boxes;
    findAll (*cb, boxes);
    ASSERT_FALSE (boxes.isEmpty());
    auto* list = boxes.getFirst();

    cb->setProperty (Ids::uiComboSearch, true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400); // the combo's 250 ms timer

    for (int click = 1; click <= 2; ++click)
    {
        SCOPED_TRACE ("click " + juce::String (click));
        auto* hit = clickAtCentre (*cb);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        EXPECT_EQ (hit, cb) << "the click went to the combo's own list";
        EXPECT_FALSE (list->isPopupActive()) << "the combo's own list opened";
        auto* box = openCallOutBox();
        ASSERT_NE (box, nullptr) << "no search popup";

        box->dismiss(); // a click elsewhere
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        EXPECT_EQ (openCallOutBox(), nullptr);
    }
}

//==============================================================================
// uiCombo multi-column popups (uiComboMenuMaxColumns, uiComboMenuBoundToPanel,
// uiComboMenuDirection, uiComboMenuMaxWidth), John Goodland and francoisuk

class ComboColumns : public ComponentLookFixture
{
protected:
    CtrlrComponent* cb = nullptr;
    juce::ComboBox* box = nullptr;
    juce::Label* label = nullptr;

    void loadCombo()
    {
        load();
        cb = comp ("cb");
        ASSERT_NE (cb, nullptr);
        juce::Array<juce::ComboBox*> boxes;
        findAll (*cb, boxes);
        ASSERT_FALSE (boxes.isEmpty());
        box = boxes.getFirst();
        juce::Array<juce::Label*> labels;
        findAll (*box, labels);
        ASSERT_FALSE (labels.isEmpty());
        label = labels.getFirst();
    }

    juce::PopupMenu::Options options() { return box->getLookAndFeel().getOptionsForComboBoxPopupMenu (*box, *label); }

    // Opens the search popup by a click and returns its result list.
    juce::ListBox* openSearch()
    {
        cb->setProperty (Ids::uiComboSearch, true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        clickAtCentre (*cb);
        // Not longer than needed: after 200 ms JUCE closes the popup of a process that isn't in front
        auto* callOut = openCallOutBox();
        for (int i = 0; i < 100 && callOut == nullptr; ++i)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
            callOut = openCallOutBox();
        }
        if (callOut == nullptr)
            return nullptr;
        juce::Array<juce::ListBox*> lists;
        findAll (*callOut, lists);
        return lists.isEmpty() ? nullptr : lists.getFirst();
    }

    juce::Component* searchPanel (juce::ListBox& list) { return list.getParentComponent(); }

    // Opens the search, types the text and returns the number of rows. JUCE closes the popup of a process that
    // isn't in front (parallel tests on Windows) after 200 ms, and the list with it: then once more.
    int rowsFor (const juce::String& text)
    {
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            auto* list = openSearch();
            if (list == nullptr)
                continue;
            juce::Array<juce::TextEditor*> editors;
            findAll (*searchPanel (*list), editors);
            if (editors.isEmpty())
                return -1;

            // TextEditor tells its listeners by a message; ours comes after it
            auto told = std::make_shared<bool> (false);
            editors.getFirst()->setText (text, juce::sendNotification);
            juce::MessageManager::callAsync ([told] { *told = true; });
            for (int i = 0; i < 400 && ! *told; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (5);

            auto* box = openCallOutBox();
            const int rows = box != nullptr ? list->getModel()->getNumRows() : -1;
            if (box != nullptr)
                box->dismiss();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            if (rows >= 0)
                return rows;
        }
        return -1;
    }
};

/** A combo writes the four properties, and their defaults give JUCE's own popup: old panels don't change. */
TEST_F (ComboColumns, defaults_give_todays_popup)
{
    loadCombo();
    for (const auto& id : { Ids::uiComboMenuMaxColumns, Ids::uiComboMenuBoundToPanel, Ids::uiComboMenuDirection, Ids::uiComboMenuMaxWidth })
        EXPECT_TRUE (cb->getObjectTree().hasProperty (id)) << id.toString();

    juce::LookAndFeel_V4 juce;
    const auto expected = juce.getOptionsForComboBoxPopupMenu (*box, *label);
    const auto actual = options();
    EXPECT_EQ (actual.getMaximumNumColumns(), expected.getMaximumNumColumns());
    EXPECT_EQ (actual.getMinimumNumColumns(), expected.getMinimumNumColumns());
    EXPECT_EQ (actual.getParentComponent(), nullptr);
    EXPECT_EQ (actual.getPreferredPopupDirection(), expected.getPreferredPopupDirection());
    EXPECT_EQ (actual.getMinimumWidth(), expected.getMinimumWidth());
    EXPECT_EQ (actual.getTargetComponent(), box);
    EXPECT_EQ (actual.getStandardItemHeight(), expected.getStandardItemHeight());
}

/** Each property reaches the popup's options. */
TEST_F (ComboColumns, properties_reach_the_popup)
{
    loadCombo();
    cb->setProperty (Ids::uiComboMenuMaxColumns, 3);
    EXPECT_EQ (options().getMaximumNumColumns(), 3);

    cb->setProperty (Ids::uiComboMenuBoundToPanel, true);
    EXPECT_EQ (options().getParentComponent(), panel->getEditor());

    cb->setProperty (Ids::uiComboMenuDirection, "Upwards");
    EXPECT_EQ (options().getPreferredPopupDirection(), juce::PopupMenu::Options::PopupDirection::upwards);
    cb->setProperty (Ids::uiComboMenuDirection, "Downwards");
    EXPECT_EQ (options().getPreferredPopupDirection(), juce::PopupMenu::Options::PopupDirection::downwards);

    cb->setProperty (Ids::uiComboMenuMaxWidth, 80);
    int width = 0, height = 0;
    box->getLookAndFeel().getIdealPopupMenuItemSize (juce::String::repeatedString ("long item text ", 10), false, 20, width, height);
    EXPECT_LE (width, 80);
}

/** The search popup shows its matches in the same number of columns, and keeps to the width cap. */
TEST_F (ComboColumns, search_popup_has_the_columns_and_the_width_cap)
{
    loadCombo();
    cb->setProperty (Ids::uiComboMenuMaxColumns, 3);
    auto* list = openSearch();
    ASSERT_NE (list, nullptr);
    EXPECT_EQ (list->getModel()->getNumRows(), 3) << "8 items in 3 columns";
    EXPECT_EQ (searchPanel (*list)->getWidth(), juce::jmax (220, box->getWidth()) * 3);
    openCallOutBox()->dismiss();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

    cb->setProperty (Ids::uiComboMenuMaxWidth, 300);
    list = openSearch();
    ASSERT_NE (list, nullptr);
    EXPECT_EQ (searchPanel (*list)->getWidth(), 300);
    openCallOutBox()->dismiss();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
}

/** The search lists the items that contain the text, and only on no such item the fuzzy matches. */
TEST_F (ComboColumns, search_prefers_items_that_contain_the_text)
{
    loadCombo();
    cb->setProperty (Ids::uiComboContent, "035: Bass\n35\n135\nBrass");
    EXPECT_EQ (rowsFor ("bass"), 1) << "only \"035: Bass\" contains \"bass\"";
    EXPECT_GE (rowsFor ("brss"), 1) << "a typo still finds \"Brass\"";
}
