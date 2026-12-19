#include "test_ProcessorFixture.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include <chrono>
#include <thread>
#if JUCE_LINUX
#include <elf.h>
#endif

TEST_F(ProcessorInstance, basic_processor_properties)
{
    EXPECT_EQ(processor->getName().toStdString(), "CtrlrX");
    EXPECT_EQ(processor->getTotalNumInputChannels(), 2);
    EXPECT_EQ(processor->getTotalNumOutputChannels(), 2);
}

TEST_F(ProcessorInstance, midi_io_capabilities)
{
    EXPECT_TRUE(processor->acceptsMidi());
    EXPECT_TRUE(processor->producesMidi());
    EXPECT_FALSE(processor->isMidiEffect());
}

// JUCE 8's LookAndFeel::findColour() asserts on an undefined colour ID; 5.6.37's JUCE 6 returned
// black silently. CtrlrX's components read Label's "when editing" and ScrollBar's track colours in
// their constructors with findColourOrBlack(). The LookAndFeel itself must not get them: JUCE does
// something else without them (black ones made every label's text field black).
TEST_F(ProcessorInstance, find_colour_or_black_leaves_the_lookandfeel_as_it_is)
{
    juce::LookAndFeel_V3 v3;
    juce::Component component;
    component.setLookAndFeel(&v3);
    for (const int id : {(int)juce::Label::textWhenEditingColourId, (int)juce::Label::backgroundWhenEditingColourId,
                         (int)juce::Label::outlineWhenEditingColourId, (int)juce::ScrollBar::trackColourId}) {
        EXPECT_EQ(gui::findColourOrBlack(component, id), juce::Colours::black);
        EXPECT_FALSE(v3.isColourSpecified(id)) << id;
        EXPECT_FALSE(juce::LookAndFeel::getDefaultLookAndFeel().isColourSpecified(id)
                     && id != juce::Label::textWhenEditingColourId && id != juce::ScrollBar::trackColourId)
            << id << ": JUCE's default (V4) has only the text and the track colour";
        component.setColour(id, juce::Colours::red);
        EXPECT_EQ(gui::findColourOrBlack(component, id), juce::Colours::red);
    }
    v3.setColour(juce::ScrollBar::thumbColourId, juce::Colours::green);
    EXPECT_EQ(gui::findColourOrBlack(component, juce::ScrollBar::thumbColourId), juce::Colours::green);
    component.setLookAndFeel(nullptr);
}

// patches/juce8_codeeditor_setfont.patch (5.6.37: v5.6.34, #140): a font of size 0, e.g. a Lua
// editor font size set to 0 by the user, must not give the code editor a zero char width or line
// height; it divides by them.
TEST_F(ProcessorInstance, code_editor_font_of_size_zero_keeps_a_non_zero_cell)
{
    juce::CodeDocument document;
    juce::CodeEditorComponent editor(document, nullptr);

    editor.setFont(juce::Font(juce::FontOptions(0.0f))); // without the patch: SIGFPE here

    EXPECT_GT(editor.getCharWidth(), 0.0f);
    EXPECT_GE(editor.getLineHeight(), 1);
}

void ProcessorInstance::expectNoMidiMessagesInBuffer(std::string message) {
    EXPECT_EQ(midiMessages.getNumEvents(), 0) << "Unexpected midi events " << message;
    // print, to help to debug:
    for (auto it = midiMessages.begin(); it != midiMessages.end(); it++) {
        std::cout << "at sample " << (*it).samplePosition << ": " << (*it).getMessage().getDescription() << std::endl;
    }
}

/**
 * This test will check that for incoming midi messages from the host, 
 * - the message and the timing are preserved at the output to the host, 
 * - and are not echoed in later processing blocks.
 * The problem is that MidiMessageCollector depends on a 'real time' counter (juce::Time::getMillisecondCounterHiRes).
 * Therefore, we allow some delta in the answers, as we can't mock juce::Time::getMillisecondCounterHiRes
 * 
 * The client of this function can indicate how many 'idle' processBlocks can be called and what to check then.
 */
void ProcessorInstance::testMidiBlockProcessing(
    const juce::MidiBuffer messages_to_send, 
    const std::function <void (std::string)>& function_to_call_after_idle_processing,
    int num_iterations_to_idle)
{
    int SAMPLE_RATE = 44100;
    int ALLOWED_DELTA = 3; // 4 samples < 0.1ms

    for (auto msg = messages_to_send.begin(); msg != messages_to_send.end(); msg++)
    {
        midiMessages.addEvent((*msg).getMessage(), (*msg).samplePosition);
    }
    // midiMessages.addEvent(juce::MidiMessage::noteOn(1,2, 1.0f), FIRST_SAMPLE_POS);
    // midiMessages.addEvent(juce::MidiMessage::noteOff(2,3, 0.5f), SECOND_SAMPLE_POS);

    processor->prepareToPlay(SAMPLE_RATE, BLOCK_SIZE);
    ///////////// Round 1 ////////////////////
    // host midi messages directly after a 'prepareToPlay'
    //////////////////////////////////////////
    // Function under test:
    processor->processBlock(buffer, midiMessages);

    // Expecting pass-through behavior.
    // Since MidiMessageCollector depends on a 'real time' counter (getMillisecondCounterHiRes), we allow some delta...
    EXPECT_EQ(midiMessages.getNumEvents(), messages_to_send.getNumEvents()) << "Was expecting an equal amount of midi events back after we have sent them";
    for (auto expected_message = messages_to_send.begin(), received_message = midiMessages.begin()
        ; expected_message != messages_to_send.end() && received_message != midiMessages.end()
        ; expected_message++, received_message++)
    {
        int expected_samplePosition = (*expected_message).samplePosition;
        EXPECT_EQ((*received_message).getMessage(), (*expected_message).getMessage());
        EXPECT_GE((*received_message).samplePosition, expected_samplePosition - ALLOWED_DELTA) << "midi event of first processBlock should be around sample position " << expected_samplePosition;
        EXPECT_LE((*received_message).samplePosition, expected_samplePosition + ALLOWED_DELTA) << "midi event of first processBlock should be around sample position " << expected_samplePosition;
    }

    ///////////// Round 2 ////////////////////
    // host midi messages after a previous 'processBlock'
    // 1024 samples at 44100 is about 23.22ms.
    // Sleeping longer means the event comes 'earlier' in terms of sample position.
    //////////////////////////////////////////
    using namespace std::chrono_literals;
    double time_start = Time::getMillisecondCounterHiRes();
    std::this_thread::sleep_for(23.22ms);
    double time_finish = Time::getMillisecondCounterHiRes();

    // Since MidiMessageCollector depends on a 'real time' counter (getMillisecondCounterHiRes),
    // and sleeping is never super accurate, we correct the FIRST_/SECOND_SAMPLE_POS for the actual time slept.
    double block_time = static_cast<double>(BLOCK_SIZE) / SAMPLE_RATE * 1000.0f; // in ms
    int samples_shifted_wrt_sleep = SAMPLE_RATE * (block_time - (time_finish - time_start)) / 1000.0f;
    if (samples_shifted_wrt_sleep < 0)
        samples_shifted_wrt_sleep /= 2; // half of what you'd expect if we sleep longer?
    // std::cout << "Samples shifted wrt sleep = " << samples_shifted_wrt_sleep << std::endl;
    // std::cout << "FIRST_SAMPLE_POS after sleep = " << FIRST_SAMPLE_POS << std::endl;
    // std::cout << "SECOND_SAMPLE_POS after sleep = " << SECOND_SAMPLE_POS << std::endl;

    // Re-using the same midiMessages
    // Function under test:
    processor->processBlock(buffer, midiMessages);

    // Expecting pass-through behavior again:
    EXPECT_EQ(midiMessages.getNumEvents(), messages_to_send.getNumEvents()) << "Was expecting midi events back after we have sent them again...";

    for (auto expected_message = messages_to_send.begin(), received_message = midiMessages.begin()
        ; expected_message != messages_to_send.end() && received_message != midiMessages.end()
        ; expected_message++, received_message++)
    {
        int expected_samplePosition = (*expected_message).samplePosition;
        expected_samplePosition += samples_shifted_wrt_sleep;
        expected_samplePosition = juce::jlimit(0, BLOCK_SIZE, expected_samplePosition);

        EXPECT_EQ((*received_message).getMessage(), (*expected_message).getMessage());
        EXPECT_GE((*received_message).samplePosition, expected_samplePosition - ALLOWED_DELTA) << "midi event of next processBlock should be around sample position " << expected_samplePosition;
        EXPECT_LE((*received_message).samplePosition, expected_samplePosition + ALLOWED_DELTA) << "midi event of next processBlock should be around sample position " << expected_samplePosition;
    }

    ///////////// Round 3 -- 3+num_iterations_to_wait ////////////////////
    // no more host messages, see what processing does
    for (int i = 0; i < num_iterations_to_idle; i++) {
        processBlockWithoutMidiMessages("in idle round " + std::to_string(i), function_to_call_after_idle_processing);
    }
}

/**
 * This test will check that calling processBlock after a 23.22ms wait some expectations hold.
 * (note: output to devices is checked by having a StrictMock)
 */
void ProcessorInstance::processBlockWithoutMidiMessages(
    std::string message,
    const std::function <void (std::string)>& function_to_call_after_processing)
{
    midiMessages.clear();

    using namespace std::chrono_literals;
    // don't care for the timing, just need to know that there were no more midi messages to the host...
    // 1024 samples at 44100 is about 23.22ms.
    std::this_thread::sleep_for(23.22ms);

    // Function under test:
    processor->processBlock(buffer, midiMessages);

    if (function_to_call_after_processing)
        function_to_call_after_processing(message);
}

TEST_F(ProcessorInstance, midi_block_processing_without_panel)
{
    juce::MidiBuffer messages_to_send;
    messages_to_send.addEvent(juce::MidiMessage::noteOn(1, 2, 1.0f), 0);
    messages_to_send.addEvent(juce::MidiMessage::noteOff(2, 3, 0.5f), BLOCK_SIZE / 2);
    testMidiBlockProcessing(messages_to_send, [=](std::string msg) {
        this->expectNoMidiMessagesInBuffer(msg);
    });
}

TEST_F(ProcessorInstance, audio_processing_clears_audio_buffer)
{
    processor->prepareToPlay(44100, BLOCK_SIZE);
    processor->processBlock(buffer, midiMessages);

    // expecting audio buffer to be cleared:
    for (int i = 0; i < BLOCK_SIZE; i++)
    {
        ASSERT_DOUBLE_EQ(buffer.getSample(0, i), 0.0f);
        ASSERT_DOUBLE_EQ(buffer.getSample(1, i), 0.0f);
    }
}

#if JUCE_LINUX
// CtrlrX builds with JUCE_WEB_BROWSER=0 (and JUCE itself loads browser deps via dlopen only when
// enabled). Linking GTK3 / WebKit2GTK / JavaScriptCoreGTK into CtrlrX.so pulls in system GLib /
// GObject symbols that clash with hosts bundling their own GLib (such as Ardour and Mixbus).
TEST(LinuxBinaryLinkage, vst3_does_not_link_gtk_or_webkit)
{
#ifndef CTRLRX_VST3_BINARY
    GTEST_SKIP() << "CtrlrX_VST3 target is not enabled";
#else
    const juce::File vst3So(CTRLRX_VST3_BINARY);
    if (!vst3So.existsAsFile())
    {
#ifdef CI
        FAIL() << "Built VST3 binary missing in CI: " << vst3So.getFullPathName().toStdString();
#else
        GTEST_SKIP() << "Build CtrlrX_VST3 to run this test (" << vst3So.getFullPathName().toStdString() << ")";
#endif
    }

    juce::MemoryBlock elf;
    ASSERT_TRUE(vst3So.loadFileAsData(elf));
    ASSERT_GT(elf.getSize(), sizeof(Elf64_Ehdr));

    const auto* base = static_cast<const uint8_t*>(elf.getData());
    const auto* ehdr = reinterpret_cast<const Elf64_Ehdr*>(base);
    ASSERT_EQ(std::memcmp(ehdr->e_ident, ELFMAG, SELFMAG), 0);
    ASSERT_EQ(ehdr->e_ident[EI_CLASS], ELFCLASS64);

    ASSERT_LE(ehdr->e_shoff + static_cast<size_t>(ehdr->e_shnum) * sizeof(Elf64_Shdr), elf.getSize());
    const auto* shdrs = reinterpret_cast<const Elf64_Shdr*>(base + ehdr->e_shoff);

    std::vector<std::string> needed;
    for (uint16_t i = 0; i < ehdr->e_shnum; ++i)
    {
        if (shdrs[i].sh_type != SHT_DYNAMIC || shdrs[i].sh_link >= ehdr->e_shnum)
            continue;
        const auto& dynSec = shdrs[i];
        const auto& strSec = shdrs[dynSec.sh_link];
        ASSERT_LE(dynSec.sh_offset + dynSec.sh_size, elf.getSize());
        ASSERT_LE(strSec.sh_offset + strSec.sh_size, elf.getSize());

        const auto* dyns = reinterpret_cast<const Elf64_Dyn*>(base + dynSec.sh_offset);
        const size_t count = dynSec.sh_size / sizeof(Elf64_Dyn);
        const auto* strtab = reinterpret_cast<const char*>(base + strSec.sh_offset);

        for (size_t d = 0; d < count; ++d)
        {
            if (dyns[d].d_tag == DT_NULL)
                break;
            if (dyns[d].d_tag == DT_NEEDED && dyns[d].d_un.d_val < strSec.sh_size)
                needed.emplace_back(strtab + dyns[d].d_un.d_val);
        }
    }

    ASSERT_FALSE(needed.empty()) << "No DT_NEEDED entries found in " << vst3So.getFullPathName().toStdString();
    for (const auto& lib : needed)
    {
        EXPECT_EQ(lib.find("gtk"), std::string::npos) << "Unexpected GTK dependency: " << lib;
        EXPECT_EQ(lib.find("webkit"), std::string::npos) << "Unexpected WebKit dependency: " << lib;
        EXPECT_EQ(lib.find("javascriptcore"), std::string::npos) << "Unexpected JavaScriptCore dependency: " << lib;
        EXPECT_EQ(lib.find("glib-2.0"), std::string::npos) << "Unexpected GLib dependency: " << lib;
    }
#endif
}
#endif
