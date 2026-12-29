#include "test_ProcessorFixture.h"

#include "Native/CtrlrInstanceExport.h"

namespace
{
const juce::uint8 *bytes (const juce::MemoryBlock &data) { return static_cast<const juce::uint8 *> (data.getData()); }
}

// ---- The VST3 codes on Apple Silicon ----

namespace
{
constexpr juce::uint32 nop = 0xd503201f;

// What clang writes for x10 = "cTrXcTrl" (seen in the CI's macOS builds)
const std::vector<juce::uint32> splitCodes { 0xd28a8c6a, 0xf2ab0e4a, 0xf2ca8c6a, 0xf2ed8e4a };

juce::MemoryBlock thinMachO (juce::uint32 cpu, const std::vector<juce::uint32> &code)
{
    juce::MemoryOutputStream out;
    out.writeInt ((int) 0xfeedfacf);
    out.writeInt ((int) cpu);
    for (auto instruction : code)
        out.writeInt ((int) instruction);
    return out.getMemoryBlock();
}

// The register's value after the movz and movk instructions, as text
std::string valueOf (const juce::MemoryBlock &data, size_t offset, size_t count, juce::uint32 reg)
{
    juce::uint64 value = 0;
    for (size_t i = 0; i < count; ++i)
    {
        const auto x = juce::ByteOrder::littleEndianInt (bytes (data) + offset + i * 4);
        if ((x & 31) != reg || (x & 0x1f800000) != 0x12800000)
            continue;
        const int shift = (int) ((x >> 21) & 3) * 16;
        if ((x >> 29) == 6) // movz clears the rest
            value = 0;
        value = (value & ~((juce::uint64) 0xffff << shift)) | ((juce::uint64) ((x >> 5) & 0xffff) << shift);
    }
    char text[8];
    for (int i = 0; i < 8; ++i)
        text[i] = (char) (value >> (i * 8));
    return std::string (text, 8);
}
}

TEST(ExportArm64Codes, the_four_instructions_get_the_panel_codes)
{
    auto data = thinMachO (0x0100000c, { nop, splitCodes[0], splitCodes[1], splitCodes[2], splitCodes[3], nop });
    ASSERT_EQ(valueOf (data, 12, 4, 10), "cTrXcTrl") << "the test's own instructions";
    EXPECT_EQ(CtrlrInstanceExport::replaceSplitArm64Codes (data, "AbCd", "wXyZ"), 1);
    EXPECT_EQ(valueOf (data, 12, 4, 10), "AbCdwXyZ");
    EXPECT_EQ(CtrlrInstanceExport::replaceSplitArm64Codes (data, "AbCd", "wXyZ"), 0) << "nothing left";
}

TEST(ExportArm64Codes, instructions_between_them_and_another_register)
{
    std::vector<juce::uint32> code;
    for (auto i : splitCodes)
    {
        code.push_back ((i & ~31u) | 9);
        code.push_back (nop);
    }
    auto data = thinMachO (0x0100000c, code);
    EXPECT_EQ(CtrlrInstanceExport::replaceSplitArm64Codes (data, "AbCd", "wXyZ"), 1);
    EXPECT_EQ(valueOf (data, 8, 8, 9), "AbCdwXyZ");
}

TEST(ExportArm64Codes, other_code_stays)
{
    const std::vector<std::vector<juce::uint32>> others {
        { splitCodes[0], splitCodes[1], splitCodes[2], nop },                   // one part missing
        { splitCodes[0], splitCodes[1], splitCodes[2], splitCodes[3] ^ 1 },     // another register
    };
    for (const auto &code : others)
    {
        auto data = thinMachO (0x0100000c, code);
        const auto before = data;
        EXPECT_EQ(CtrlrInstanceExport::replaceSplitArm64Codes (data, "AbCd", "wXyZ"), 0);
        EXPECT_EQ(data, before);
    }

    auto intel = thinMachO (0x01000007, splitCodes);
    EXPECT_EQ(CtrlrInstanceExport::replaceSplitArm64Codes (intel, "AbCd", "wXyZ"), 0);
    juce::MemoryBlock noMachO ("abc", 3);
    EXPECT_EQ(CtrlrInstanceExport::replaceSplitArm64Codes (noMachO, "AbCd", "wXyZ"), 0);
}

TEST(ExportArm64Codes, the_arm64_part_of_a_universal_file)
{
    const auto intel = thinMachO (0x01000007, splitCodes), arm = thinMachO (0x0100000c, splitCodes);
    juce::MemoryOutputStream out;
    out.writeIntBigEndian ((int) 0xcafebabe);
    out.writeIntBigEndian (2);
    int offset = 48;
    for (const auto *part : { &intel, &arm })
    {
        out.writeIntBigEndian ((int) juce::ByteOrder::littleEndianInt (bytes (*part) + 4));
        out.writeIntBigEndian (0);
        out.writeIntBigEndian (offset);
        out.writeIntBigEndian ((int) part->getSize());
        out.writeIntBigEndian (0);
        offset += (int) part->getSize();
    }
    out << intel << arm;
    auto data = out.getMemoryBlock();
    EXPECT_EQ(CtrlrInstanceExport::replaceSplitArm64Codes (data, "AbCd", "wXyZ"), 1);
    EXPECT_EQ(valueOf (data, 48 + 8, 4, 10), "cTrXcTrl");
    EXPECT_EQ(valueOf (data, 48 + intel.getSize() + 8, 4, 10), "AbCdwXyZ");
}

#ifdef CTRLRX_VST3_BINARY
namespace
{
// What a host sees of a plugin: "<class id> component" or "<class id> null" for each processor class
juce::String probeFactory (const juce::File &binary)
{
    juce::ChildProcess probe;
    if (! probe.start (juce::StringArray (CTRLRX_VST3_FACTORY_PROBE, binary.getFullPathName())))
        return "can't start the probe";
    const auto output = probe.readAllProcessOutput();
    for (const auto &line : juce::StringArray::fromLines (output))
        if (line.startsWith ("CLASS "))
            return line.substring (6);
    return output;
}
}

TEST(ExportVst3Factory, the_built_plugin_makes_its_component)
{
    const juce::File plugin (CTRLRX_VST3_BINARY);
    if (! plugin.existsAsFile())
        GTEST_SKIP() << "Build CtrlrX_VST3 to run this test";
    EXPECT_EQ(probeFactory (plugin), "ABCDEF019182FAEB635472586354726C component");
}

#if JUCE_MAC
// The codes replaced as the export does it. Without the split codes, the plugin reports CtrlrX's
// class ID and makes nothing for it. A new compiler that writes the codes in another way fails here.
TEST(ExportVst3Factory, a_plugin_with_new_codes_makes_its_component)
{
    const juce::File bundle = juce::File (CTRLRX_VST3_BINARY).getParentDirectory().getParentDirectory().getParentDirectory();
    if (! bundle.isDirectory())
        GTEST_SKIP() << "Build CtrlrX_VST3 to run this test";
    juce::TemporaryFile temp (".vst3");
    const juce::File copy = temp.getFile();
    ASSERT_TRUE(bundle.copyDirectoryTo (copy));
    const juce::File binary = copy.getChildFile ("Contents/MacOS").getChildFile (juce::File (CTRLRX_VST3_BINARY).getFileName());

    juce::MemoryBlock data;
    ASSERT_TRUE(binary.loadFileAsData (data));
    const auto replaceText = [&data] (const char *from, const char *to) {
        auto *begin = static_cast<char *> (data.getData());
        for (size_t i = 0; i + 4 <= data.getSize(); ++i)
            if (std::memcmp (begin + i, from, 4) == 0)
                std::memcpy (begin + i, to, 4);
    };
    const auto writeAndProbe = [&] {
        EXPECT_TRUE(binary.replaceWithData (data.getData(), data.getSize()));
        juce::ChildProcess sign; // macOS loads no changed file with the old signature
        EXPECT_TRUE(sign.start (juce::StringArray ("codesign", "--force", "--deep", "-s", "-", copy.getFullPathName())));
        sign.waitForProcessToFinish (30000);
        return probeFactory (binary);
    };
    replaceText ("cTrX", "AbCd");
    replaceText ("cTrl", "wXyZ");
    std::cout << "Only the text replaced: " << writeAndProbe() << std::endl;
    CtrlrInstanceExport::replaceSplitArm64Codes (data, "AbCd", "wXyZ");
    EXPECT_EQ(writeAndProbe(), "ABCDEF019182FAEB416243647758795A component");
    copy.deleteRecursively();
}
#endif
#endif
