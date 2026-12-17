#include "test_ProcessorFixture.h"
#include "CtrlrPanel.h"
#include "Native/CtrlrNative.h"

class CliExport : public ProcessorInstance {};

TEST_F(CliExport, getCleanPanelTree_removes_uiWindowManager)
{
    allowAndRecordDeviceSends();
    CtrlrPanel* panel = loadPanel("fixture_host2device_cc.panel");
    ASSERT_NE(panel, nullptr);

    juce::ValueTree wm = panel->getPanelTree().getOrCreateChildWithName(Ids::uiWindowManager, nullptr);
    juce::ValueTree childWin(Ids::uiChildWindow);
    childWin.setProperty(Ids::uiChildWindowName, "LuaMethodEditor", nullptr);
    wm.addChild(childWin, -1, nullptr);
    ASSERT_TRUE(panel->getPanelTree().getChildWithName(Ids::uiWindowManager).isValid());

    const juce::ValueTree clean = panel->getCleanPanelTree();
    EXPECT_FALSE(clean.getChildWithName(Ids::uiWindowManager).isValid())
        << "getCleanPanelTree() must strip uiWindowManager so development windows do not reopen in exported instances";
}

#if JUCE_LINUX

#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

namespace {

struct ScopedTempDir
{
    juce::File dir;
    ScopedTempDir()
    {
        dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                  .getChildFile("ctrlrx-cli-export-" + juce::Uuid().toString());
        dir.createDirectory();
    }
    ~ScopedTempDir() { dir.deleteRecursively(); }
};

struct ScopedEnvVar
{
    std::string key;
    bool hadPrev = false;
    std::string prev;
    ScopedEnvVar(const char* k, const std::string& v) : key(k)
    {
        if (const char* old = std::getenv(k))
        {
            hadPrev = true;
            prev = old;
        }
        setenv(k, v.c_str(), 1);
    }
    ~ScopedEnvVar()
    {
        if (hadPrev)
            setenv(key.c_str(), prev.c_str(), 1);
        else
            unsetenv(key.c_str());
    }
};

bool readEmbeddedLinuxSection(const juce::File& soFile, const std::string& sectionName, juce::MemoryBlock& out)
{
    juce::MemoryBlock data;
    if (!soFile.loadFileAsData(data) || data.getSize() < 64)
        return false;

    const std::string magic = "\n\n__CTRLR_EMBEDDED_DATA_V2__\n";
    const std::string endDelim = "__END_SECTIONS__";
    const size_t searchSize = std::min<size_t>(8192, data.getSize());
    const size_t searchStart = data.getSize() - searchSize;
    const std::string tail(static_cast<const char*>(data.getData()) + searchStart, searchSize);

    const size_t pos = tail.rfind(magic);
    if (pos == std::string::npos)
        return false;

    std::istringstream iss(tail.substr(pos + magic.size()));
    std::string line;
    while (std::getline(iss, line))
    {
        if (line == endDelim)
            break;
        std::istringstream ls(line);
        std::string name, offStr, sizeStr, compStr;
        if (std::getline(ls, name, ':') && std::getline(ls, offStr, ':')
            && std::getline(ls, sizeStr, ':') && std::getline(ls, compStr))
        {
            if (name == sectionName)
            {
                const size_t off = std::stoull(offStr);
                const size_t sz = std::stoull(sizeStr);
                if (off + sz > data.getSize())
                    return false;
                out.replaceAll(static_cast<const char*>(data.getData()) + off, sz);
                return true;
            }
        }
    }
    return false;
}

bool containsBytes(const juce::MemoryBlock& haystack, const void* needle, size_t len)
{
    if (haystack.getSize() < len || len == 0)
        return false;
    const auto* base = static_cast<const uint8_t*>(haystack.getData());
    for (size_t i = 0; i <= haystack.getSize() - len; ++i)
        if (std::memcmp(base + i, needle, len) == 0)
            return true;
    return false;
}

} // namespace

TEST_F(CliExport, exports_fixture_panel_as_restricted_vst3_via_cli_options)
{
#if !defined(CTRLRX_STANDALONE_BINARY) || !defined(CTRLRX_VST3_BINARY)
    GTEST_SKIP() << "CtrlrX_Standalone / CtrlrX_VST3 targets are not enabled";
#else
    const juce::File standalone(CTRLRX_STANDALONE_BINARY);
    const juce::File vst3So(CTRLRX_VST3_BINARY);
    if (!standalone.existsAsFile() || !vst3So.existsAsFile())
    {
#ifdef CI
        FAIL() << "Built Standalone or VST3 binary missing in CI";
#else
        GTEST_SKIP() << "Build CtrlrX_Standalone and CtrlrX_VST3 to run CLI export test";
#endif
    }

    ScopedTempDir tmp;
    const juce::File tempHome = tmp.dir.getChildFile("home");
    ASSERT_TRUE(tempHome.createDirectory());
    const ScopedEnvVar isolatedHome("HOME", tempHome.getFullPathName().toStdString());

    // Prepare a panel file with unique plugin/manufacturer codes, non-empty uiWindowManager, and MIDI devices.
    const juce::File srcFixture =
        juce::File::getCurrentWorkingDirectory().getChildFile("fixtures/fixture_host2device_cc.panel");
    ASSERT_TRUE(srcFixture.existsAsFile());

    std::unique_ptr<juce::XmlElement> xml(juce::XmlDocument::parse(srcFixture));
    ASSERT_NE(xml, nullptr);
    xml->setAttribute("name", "CliExport Test");
    xml->setAttribute("panelInstanceUID", "ExT1");
    xml->setAttribute("panelInstanceManufacturerID", "ExM1");
    xml->setAttribute("panelMidiInputDevice", "InputToStrip");
    xml->setAttribute("panelMidiOutputDevice", "OutputInFile");
    if (auto* wm = xml->getChildByName("uiWindowManager"))
    {
        auto* child = wm->createNewChildElement("uiChildWindow");
        child->setAttribute("uiChildWindowName", "LuaMethodEditor");
    }

    const juce::File inputPanel = tmp.dir.getChildFile("cli_export_input.panel");
    ASSERT_TRUE(xml->writeTo(inputPanel));

    const juce::File outputBundle = tmp.dir.getChildFile("CliExport Test.vst3");

    juce::ChildProcess child;
    juce::StringArray cmd{
        standalone.getFullPathName(),
        "--export-vst3=" + outputBundle.getFullPathName(),
        "--export-template=" + vst3So.getFullPathName(),
        "--export-midi-output=KeptHardwareOut",
        inputPanel.getFullPathName()
    };
    ASSERT_TRUE(child.start(cmd));
    const juce::String processOutput = child.readAllProcessOutput();
    ASSERT_TRUE(child.waitForProcessToFinish(60000)) << "CLI export timed out";
    EXPECT_EQ(child.getExitCode(), 0) << "CLI output:\n" << processOutput.toStdString();
    EXPECT_TRUE(processOutput.contains("EXPORT OK")) << "CLI output:\n" << processOutput.toStdString();

    const juce::File exportedSo =
        outputBundle.getChildFile("Contents").getChildFile(vst3So.getParentDirectory().getFileName())
            .getChildFile("CliExport Test.so");
    ASSERT_TRUE(exportedSo.existsAsFile()) << exportedSo.getFullPathName().toStdString();

    // 1. Embedded compressed panel tree must exist, be restricted, strip uiWindowManager and
    //    unspecified MIDI ports, and keep the explicitly requested --export-midi-output port.
    juce::MemoryBlock embeddedPanel;
    ASSERT_TRUE(readEmbeddedLinuxSection(exportedSo, CTRLR_INTERNAL_PANEL_SECTION, embeddedPanel));
    const juce::ValueTree exportedTree = CtrlrPanel::openBinPanel(embeddedPanel, true);
    ASSERT_TRUE(exportedTree.isValid());
    EXPECT_EQ(exportedTree.getProperty(Ids::name).toString(), juce::String("CliExport Test"));
    EXPECT_EQ((int)exportedTree.getProperty(Ids::restricted), (int)InstanceSingleRestricted);
    EXPECT_FALSE(exportedTree.getChildWithName(Ids::uiWindowManager).isValid());
    EXPECT_FALSE(exportedTree.hasProperty(Ids::panelMidiInputDevice));
    EXPECT_EQ(exportedTree.getProperty(Ids::panelMidiOutputDevice).toString(), juce::String("KeptHardwareOut"));

    // 2. Both ASCII and little-endian 4-byte plugin/manufacturer codes must be patched in the .so
    //    (GCC emits 32-bit little-endian movl immediates "XrTc"/"lrTc" + bswap, whereas Clang folds
    //    bswap into ASCII-order "cTrX"/"cTrl"), and the exported VST3 factory must report the new
    //    class ID and instantiate its component.
    juce::MemoryBlock soBytes;
    ASSERT_TRUE(exportedSo.loadFileAsData(soBytes));
    EXPECT_TRUE(containsBytes(soBytes, "ExT1", 4));
    EXPECT_TRUE(containsBytes(soBytes, "ExM1", 4));
    EXPECT_FALSE(containsBytes(soBytes, "cTrX", 4));
    EXPECT_FALSE(containsBytes(soBytes, "XrTc", 4));
    EXPECT_FALSE(containsBytes(soBytes, "cTrl", 4));
    EXPECT_FALSE(containsBytes(soBytes, "lrTc", 4));

#ifdef CTRLRX_VST3_FACTORY_PROBE
    juce::ChildProcess factoryProbe;
    ASSERT_TRUE(factoryProbe.start(juce::StringArray{CTRLRX_VST3_FACTORY_PROBE, exportedSo.getFullPathName()}));
    const juce::String probeOut = factoryProbe.readAllProcessOutput();
    factoryProbe.waitForProcessToFinish(30000);
    EXPECT_TRUE(probeOut.contains("CLASS ABCDEF019182FAEB4578543145784D31 component"))
        << "Factory probe output:\n" << probeOut.toStdString();
#endif
#endif
}

TEST_F(CliExport, missing_panel_exits_with_nonzero_status_without_hanging)
{
#ifndef CTRLRX_STANDALONE_BINARY
    GTEST_SKIP() << "CtrlrX_Standalone target is not enabled";
#else
    const juce::File standalone(CTRLRX_STANDALONE_BINARY);
    if (!standalone.existsAsFile())
    {
#ifdef CI
        FAIL() << "Built Standalone binary missing in CI";
#else
        GTEST_SKIP() << "Build CtrlrX_Standalone to run CLI error-handling test";
#endif
    }

    ScopedTempDir tmp;
    const juce::File tempHome = tmp.dir.getChildFile("home");
    ASSERT_TRUE(tempHome.createDirectory());
    const ScopedEnvVar isolatedHome("HOME", tempHome.getFullPathName().toStdString());

    juce::ChildProcess child;
    juce::StringArray cmd{
        standalone.getFullPathName(),
        "--export-vst3=" + tmp.dir.getChildFile("Missing.vst3").getFullPathName(),
        tmp.dir.getChildFile("does_not_exist.panel").getFullPathName()
    };
    ASSERT_TRUE(child.start(cmd));
    const juce::String output = child.readAllProcessOutput();
    ASSERT_TRUE(child.waitForProcessToFinish(30000));
    EXPECT_NE(child.getExitCode(), 0);
    EXPECT_TRUE(output.contains("EXPORT FAILED")) << output.toStdString();
#endif
}

#endif // JUCE_LINUX
