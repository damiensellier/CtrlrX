#include "test_ProcessorFixture.h"

#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrManager.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel.h"

#include <iostream>
#include <vector>

/**
 * The look of the panel components: the LookAndFeel each component makes for itself.
 *
 * A component makes a LookAndFeel when its ui*LookAndFeel property names one (V1..V4 and the V4
 * schemes), and the slider and button constructors make one for V1..V3 panels. Each must be
 * deleted when the component gets another one, and when the component is deleted.
 *
 * The tests see a deletion through a WeakReference. JUCE's ~LookAndFeel asserts once for each
 * reference still held (juce_LookAndFeel.cpp:80), so those tests show that assertion by design.
 *
 * Fixture fixture_component_lookandfeel.panel: one modulator per component type (V4 Light panel,
 * no MIDI devices). A test that needs another panel LookAndFeel loads a copy with it.
 */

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

class ComponentLookAndFeel : public ProcessorInstance, public ::testing::WithParamInterface<ComponentCase>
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
            panelCopy = juce::File::createTempFile (".panel");
            ASSERT_TRUE (panelCopy.replaceWithText (fixture.loadFileAsString().replace (
                "uiPanelLookAndFeel=\"V4 Light\"", "uiPanelLookAndFeel=\"" + panelLookAndFeel + "\"")));
            processor->openFileFromCli (panelCopy);
            panel = processor->getManager().getPanel (processor->getManager().getNumPanels() - 1);
        }
        ASSERT_NE (panel, nullptr);
        ASSERT_NE (panel->getEditor(), nullptr);
        ASSERT_NE (component(), nullptr);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }

    CtrlrComponent* component() { return panel->getModulator (GetParam().modulator)->getComponent(); }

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
