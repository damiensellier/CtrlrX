#include "test_ProcessorLuaFixture.h"

#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrIDs.h"
#include "CtrlrManager.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>

/**
 * Sliders in edit mode: what a user's gesture does while the host and the device send values for
 * the same modulator.
 *
 * CtrlrSlider::sliderValueChanged() returns early in edit mode; the other three sliders don't. The
 * guard is meant to keep the sliders inert in edit mode, so that the property pane, the host values
 * and the device MIDI input can't run into loops. These tests drive each slider type the way a
 * mouse drag does (Slider::setValue with sendNotificationSync), with host automation
 * (setParameter) and device input (the mock, also as a loopback device that sends every message
 * back), and count the method calls, the device sends and the host notifications.
 *
 * Fixture fixture_slider_edit_mode.panel: four modulators on CC 20..23, channel 1, values 0..7, VST
 * index 0..3, each with the method countChange (counts calls in the Lua global cnt<VST index>).
 */

namespace
{
template <typename T> void findChildren (juce::Component& parent, juce::Array<T*>& found)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* t = dynamic_cast<T*> (child))
            found.add (t);
        findChildren<T> (*child, found);
    }
}

template <typename T> T* findChild (juce::Component& parent)
{
    juce::Array<T*> found;
    findChildren (parent, found);
    return found.isEmpty() ? nullptr : found.getFirst();
}

struct SliderCase
{
    const char* modulator;
    const char* uiType;
    int cc;
    int vstIndex;
};

void PrintTo (const SliderCase& c, std::ostream* os) { *os << c.uiType; }

const SliderCase sliderCases[] = {
    { "sl", "uiSlider", 20, 0 },
    { "fs", "uiFixedSlider", 21, 1 },
    { "is", "uiImageSlider", 22, 2 },
    { "fis", "uiFixedImageSlider", 23, 3 },
};
} // namespace

class SliderEditMode : public LuaPanel, public ::testing::WithParamInterface<SliderCase>
{
protected:
    HostRecorder host;
    std::atomic<bool> loopback { false };

    void SetUp() override
    {
        LuaPanel::SetUp();
        processor->addListener (&host);
    }

    void TearDown() override
    {
        processor->removeListener (&host);
        LuaPanel::TearDown();
    }

    // Like allowAndRecordDeviceSends(), but a send can also come back as device input: a device
    // that echoes what it gets (MIDI thru on the synth, or a loopback port).
    void loadFixture()
    {
        if (midi_mock.hasSubsystemMock())
        {
            EXPECT_CALL (midi_mock, openOutput (::testing::_, ::testing::_)).Times (::testing::AnyNumber());
            EXPECT_CALL (midi_mock, openInput (::testing::_, ::testing::_)).Times (::testing::AnyNumber());
            EXPECT_CALL (midi_mock, sendMidiEvent (::testing::_, ::testing::_, ::testing::_))
                .Times (::testing::AnyNumber())
                .WillRepeatedly (::testing::Invoke ([this] (int, int, juce::MidiMessage m) {
                    {
                        std::lock_guard<std::mutex> l (sendsMutex);
                        deviceSends.push_back (m);
                    }
                    if (loopback.load())
                        MockMidi::getInstance()->injectMidiInput (m);
                }));
        }
        panel = loadPanel ("fixture_slider_edit_mode.panel");
        ASSERT_NE (panel, nullptr);
        ASSERT_NE (panel->getEditor(), nullptr);
        processor->prepareToPlay (44100, BLOCK_SIZE);
        pumpInputThreads (100);
        settle();
        host.indices.clear();
    }

    const SliderCase& param() const { return GetParam(); }
    CtrlrModulator* mod() { return panel->getModulator (param().modulator); }
    juce::Slider* slider() { return findChild<juce::Slider> (*mod()->getComponent()); }

    void setEditMode (bool on)
    {
        panel->getEditor()->setProperty (Ids::uiPanelEditMode, on);
        pumpInputThreads (50);
    }

    // The JUCE slider as a mouse drag moves it.
    void gesture (double value) { slider()->setValue (value, juce::sendNotificationSync); }

    void hostAutomation (double value)
    {
        processor->setParameter (param().vstIndex, (float) (value / 7.0));
        processor->processBlock (buffer, midiMessages);
        midiMessages.clear();
    }

    void deviceCc (int value) { MockMidi::getInstance()->injectMidiInput (juce::MidiMessage::controllerEvent (1, param().cc, value)); }

    // Message loop (async value updates, Lua) and the input threads, then the device output thread.
    void settle (int ms = 400)
    {
        pumpInputThreads (ms);
        std::this_thread::sleep_for (std::chrono::milliseconds (100));
    }

    int calls()
    {
        const auto key = "cnt" + juce::String (param().vstIndex);
        const double n = luaNumber (key.toRawUTF8());
        return std::isnan (n) ? 0 : (int) n;
    }

    int sendsOfOwnCc()
    {
        std::lock_guard<std::mutex> l (sendsMutex);
        int n = 0;
        for (const auto& m : deviceSends)
            if (m.isController() && m.getControllerNumber() == param().cc)
                n++;
        return n;
    }

    void resetCounts()
    {
        {
            std::lock_guard<std::mutex> l (sendsMutex);
            deviceSends.clear();
        }
        host.indices.clear();
        ASSERT_TRUE (runLua ("cnt" + juce::String (param().vstIndex) + " = 0"));
    }

    void report (const char* what)
    {
        std::cout << "[slider-edit-mode] " << param().uiType << " " << what
                  << ": calls=" << calls() << " deviceSends=" << sendsOfOwnCc()
                  << " hostNotifications=" << host.count (param().vstIndex)
                  << " modulator=" << mod()->getModulatorValue() << " slider=" << slider()->getValue() << std::endl;
    }
};

/** Run mode, the reference: one gesture runs the method once, sends once, tells the host once. */
TEST_P (SliderEditMode, run_mode_gesture_runs_method_and_sends_once)
{
    loadFixture();
    ASSERT_NE (slider(), nullptr);
    resetCounts();

    gesture (5);
    settle();
    report ("run mode, one gesture");

    EXPECT_EQ (calls(), 1);
    EXPECT_EQ (sendsOfOwnCc(), 1);
    EXPECT_EQ (host.count (param().vstIndex), 1);
    EXPECT_EQ (mod()->getModulatorValue(), 5.0);
    EXPECT_EQ (slider()->getValue(), 5.0);
}

/**
 * Edit mode, today: uiSlider ignores the gesture (no method, no MIDI, no host), but its knob has
 * moved, so it shows a value the modulator doesn't have. The other three behave as in run mode.
 */
TEST_P (SliderEditMode, edit_mode_gesture_today)
{
    loadFixture();
    ASSERT_NE (slider(), nullptr);
    setEditMode (true);
    resetCounts();

    gesture (5);
    settle();
    report ("edit mode, one gesture");

    if (juce::String (param().uiType) == "uiSlider")
    {
        EXPECT_EQ (calls(), 0);
        EXPECT_EQ (sendsOfOwnCc(), 0);
        EXPECT_EQ (host.count (param().vstIndex), 0);
        EXPECT_EQ (mod()->getModulatorValue(), 0.0);
        EXPECT_EQ (slider()->getValue(), 5.0) << "the knob moved although the modulator didn't";
    }
    else
    {
        EXPECT_EQ (calls(), 1);
        EXPECT_EQ (sendsOfOwnCc(), 1);
        EXPECT_EQ (host.count (param().vstIndex), 1);
        EXPECT_EQ (mod()->getModulatorValue(), 5.0);
        EXPECT_EQ (slider()->getValue(), 5.0);
    }
}

/** Edit mode empties the MIDI input comparator: device input doesn't reach the modulator. */
TEST_P (SliderEditMode, edit_mode_ignores_device_input)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "no MIDI subsystem mock on this platform";

    loadFixture();
    deviceCc (3);
    settle();
    ASSERT_EQ (mod()->getModulatorValue(), 3.0) << "run mode: device input sets the modulator";

    setEditMode (true);
    resetCounts();
    deviceCc (6);
    settle();
    report ("edit mode, device CC 6");

    EXPECT_EQ (mod()->getModulatorValue(), 3.0);
    EXPECT_EQ (calls(), 0);
    EXPECT_EQ (host.count (param().vstIndex), 0);
}

/**
 * Edit mode with the property pane showing the slider: gestures and host automation for the same
 * parameter, interleaved. Each value change runs the method at most once and sends at most once
 * (no feedback), the run ends, and at the end modulator and knob agree with the last host value.
 */
TEST_P (SliderEditMode, edit_mode_gestures_with_host_automation_and_property_pane)
{
    loadFixture();
    ASSERT_NE (slider(), nullptr);
    setEditMode (true);
    panel->getEditor()->getSelection()->selectOnly (mod()->getComponent());
    pumpInputThreads (50);
    resetCounts();

    const int rounds = 20;
    for (int i = 0; i < rounds; i++)
    {
        gesture ((i % 7) + 1);
        hostAutomation (7 - (i % 7));
        pumpInputThreads (25);
    }
    hostAutomation (2);
    settle();
    report ("edit mode, 20 gestures + 21 host values");

    const int changes = 2 * rounds + 1;
    EXPECT_LE (calls(), changes);
    EXPECT_LE (sendsOfOwnCc(), changes);
    EXPECT_LE (host.count (param().vstIndex), rounds);
    EXPECT_EQ (mod()->getModulatorValue(), 2.0);
    EXPECT_EQ (slider()->getValue(), 2.0);

    const int sendsBefore = sendsOfOwnCc();
    settle();
    EXPECT_EQ (sendsOfOwnCc(), sendsBefore) << "sends went on after the last change";
}

/**
 * A device that echoes every message (MIDI thru on the synth, a loopback port), in run mode and
 * in edit mode. Each gesture sends once, the echo doesn't send again, and nothing goes on
 * after the gestures stop. In run mode the echo reaches the modulator; edit mode drops it.
 * An echo that comes back after the next gesture (slow runs, e.g. under valgrind) sets the
 * modulator back to the older value once: one more method call and host update, no more sends.
 */
TEST_P (SliderEditMode, loopback_device_does_not_feed_back)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "no MIDI subsystem mock on this platform";

    loadFixture();
    ASSERT_NE (slider(), nullptr);

    for (const bool editMode : { false, true })
    {
        SCOPED_TRACE (editMode ? "edit mode" : "run mode");
        setEditMode (editMode);
        resetCounts();
        loopback = true;

        for (int i = 0; i < 10; i++)
        {
            gesture ((i % 7) + 1);
            pumpInputThreads (25);
        }
        settle();
        loopback = false;
        report (editMode ? "edit mode, loopback device, 10 gestures" : "run mode, loopback device, 10 gestures");

        const int sends = sendsOfOwnCc();
        EXPECT_LE (sends, 10);
        EXPECT_LE (calls(), 20);
        EXPECT_LE (host.count (param().vstIndex), 20);
        settle();
        EXPECT_EQ (sendsOfOwnCc(), sends) << "sends went on after the last gesture";
        EXPECT_EQ (mod()->getModulatorValue(), slider()->getValue());
    }
}

/**
 * Edit mode is not always MIDI-silent: setting the device output channel rehashes the comparator
 * without looking at edit mode, so device input reaches the modulator again.
 */
TEST_P (SliderEditMode, edit_mode_channel_change_lets_device_input_in)
{
    if (!midi_mock.hasSubsystemMock())
        GTEST_SKIP() << "no MIDI subsystem mock on this platform";

    loadFixture();
    setEditMode (true);
    panel->setMidiChannel (panelMidiOutputChannelDevice, 1);
    resetCounts();

    deviceCc (6);
    settle();
    report ("edit mode after a channel change, device CC 6");

    EXPECT_EQ (mod()->getModulatorValue(), 6.0);
    EXPECT_EQ (calls(), 1);
}

INSTANTIATE_TEST_SUITE_P (AllSliders, SliderEditMode, ::testing::ValuesIn (sliderCases),
                          [] (const ::testing::TestParamInfo<SliderCase>& info) { return std::string (info.param.uiType); });
