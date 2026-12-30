#include "test_ProcessorFixture.h"

#include "CtrlrApplicationWindow/CtrlrEditor.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelComponentProperties.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel/CtrlrPanelResource.h"
#include "CtrlrPanel/CtrlrPanelResourceManager.h"
#include "CtrlrPropertyEditors/CtrlrPropertyComponent.h"
#include "CtrlrLuaManager.h"
#include "Lua/Methods/CtrlrLuaMethodManager.h"
#include "Native/CtrlrInstanceExport.h"
#include "Native/CtrlrNative.h"

#if JUCE_WINDOWS
 #include <windows.h>
 #pragma comment(lib, "version.lib")
#endif

namespace
{
const char *redSquare = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 10 10\"><rect width=\"10\" height=\"10\" fill=\"#ff0000\"/></svg>";

juce::MemoryBlock block (const juce::String &text)
{
    return juce::MemoryBlock (text.toRawUTF8(), text.getNumBytesAsUTF8());
}

// The image in a PNG at this place, or an invalid one
juce::Image png (const juce::MemoryBlock &data, size_t offset, size_t size)
{
    if (offset + size > data.getSize())
        return {};
    return juce::ImageFileFormat::loadFrom (static_cast<const char *> (data.getData()) + offset, size);
}

void expectRedSquare (const juce::Image &image, int size)
{
    ASSERT_TRUE(image.isValid());
    EXPECT_EQ(image.getWidth(), size);
    EXPECT_EQ(image.getHeight(), size);
    EXPECT_EQ(image.getPixelAt (size / 2, size / 2), juce::Colours::red);
}

const juce::uint8 *bytes (const juce::MemoryBlock &data) { return static_cast<const juce::uint8 *> (data.getData()); }
}

// ---- The icon ----

TEST(ExportIcon, png_is_centred_and_in_proportion)
{
    expectRedSquare (png (CtrlrInstanceExport::renderIconPng (block (redSquare), 64), 0, CtrlrInstanceExport::renderIconPng (block (redSquare), 64).getSize()), 64);

    // Twice as wide as high: empty above and below
    const auto wide = CtrlrInstanceExport::renderIconPng (block (juce::String (redSquare).replace ("viewBox=\"0 0 10 10\"", "viewBox=\"0 0 10 5\"").replace ("height=\"10\"", "height=\"5\"")), 64);
    const juce::Image image = png (wide, 0, wide.getSize());
    ASSERT_TRUE(image.isValid());
    EXPECT_EQ(image.getPixelAt (32, 32), juce::Colours::red);
    EXPECT_EQ(image.getPixelAt (32, 4).getAlpha(), 0);
    EXPECT_EQ(image.getPixelAt (32, 60).getAlpha(), 0);
}

TEST(ExportIcon, icns_holds_each_size)
{
    const auto icns = CtrlrInstanceExport::makeIcns (block (redSquare));
    ASSERT_GT(icns.getSize(), 8u);
    EXPECT_EQ(std::memcmp (icns.getData(), "icns", 4), 0);
    EXPECT_EQ(juce::ByteOrder::bigEndianInt (bytes (icns) + 4), icns.getSize());

    const std::vector<std::pair<std::string, int>> expected { { "icp4", 16 }, { "icp5", 32 }, { "icp6", 64 }, { "ic07", 128 }, { "ic08", 256 }, { "ic09", 512 } };
    size_t offset = 8;
    for (const auto &[tag, size] : expected)
    {
        ASSERT_LE(offset + 8, icns.getSize());
        EXPECT_EQ(std::string (reinterpret_cast<const char *> (bytes (icns)) + offset, 4), tag);
        const size_t length = juce::ByteOrder::bigEndianInt (bytes (icns) + offset + 4);
        ASSERT_GT(length, 8u);
        expectRedSquare (png (icns, offset + 8, length - 8), size);
        offset += length;
    }
    EXPECT_EQ(offset, icns.getSize());
}

TEST(ExportIcon, windows_group_lists_the_images)
{
    const auto icon = CtrlrInstanceExport::makeWindowsIcon (block (redSquare), 7);
    const int sizes[] = { 16, 32, 48, 256 };
    ASSERT_EQ(icon.images.size(), 4u);
    ASSERT_EQ(icon.group.getSize(), 6u + 4 * 14);
    const auto *group = bytes (icon.group);
    EXPECT_EQ(juce::ByteOrder::littleEndianShort (group), 0);
    EXPECT_EQ(juce::ByteOrder::littleEndianShort (group + 2), 1);
    EXPECT_EQ(juce::ByteOrder::littleEndianShort (group + 4), 4);
    for (size_t i = 0; i < 4; ++i)
    {
        const auto *entry = group + 6 + i * 14;
        EXPECT_EQ(entry[0], sizes[i] % 256) << "0 stands for 256";
        EXPECT_EQ(entry[1], sizes[i] % 256);
        EXPECT_EQ(juce::ByteOrder::littleEndianShort (entry + 6), 32);
        EXPECT_EQ(juce::ByteOrder::littleEndianInt (entry + 8), icon.images[i].getSize());
        EXPECT_EQ(juce::ByteOrder::littleEndianShort (entry + 12), 7 + i);
        expectRedSquare (png (icon.images[i], 0, icon.images[i].getSize()), sizes[i]);
    }
}

TEST(ExportIcon, what_is_not_an_svg_gives_nothing)
{
    for (const char *text : { "", "no xml", "<svg", "<html></html>" })
    {
        EXPECT_EQ(CtrlrInstanceExport::renderIconPng (block (text), 64).getSize(), 0u) << text;
        EXPECT_EQ(CtrlrInstanceExport::makeIcns (block (text)).getSize(), 0u) << text;
        EXPECT_TRUE(CtrlrInstanceExport::makeWindowsIcon (block (text), 1).images.empty()) << text;
    }
}

// ---- Windows version info ----

namespace
{
CtrlrInstanceExport::VersionInfo longNamedInfo()
{
    CtrlrInstanceExport::VersionInfo info;
    info.name = juce::String::fromUTF8 ("A long panel name \xc3\xa9");
    info.company = "Its author";
    info.major = 3;
    info.minor = 14;
    return info;
}

// Walks the blocks as Windows does: name -> text of the strings
void readVersionBlock (const juce::uint8 *data, size_t size, std::map<juce::String, juce::String> &strings, int &depth)
{
    ASSERT_LT(++depth, 32);
    ASSERT_GE(size, 6u);
    const size_t length = juce::ByteOrder::littleEndianShort (data);
    const size_t valueLength = juce::ByteOrder::littleEndianShort (data + 2);
    const bool isText = juce::ByteOrder::littleEndianShort (data + 4) == 1;
    ASSERT_LE(length, size);
    size_t pos = 6;
    const auto readText = [&] {
        juce::String text;
        while (pos + 2 <= length)
        {
            const auto c = juce::ByteOrder::littleEndianShort (data + pos);
            pos += 2;
            if (c == 0)
                break;
            text << juce::String::charToString (c);
        }
        return text;
    };
    const juce::String key = readText();
    pos = (pos + 3) & ~(size_t) 3;
    if (isText && valueLength > 0)
        strings[key] = readText();
    else
        pos += valueLength;
    for (pos = (pos + 3) & ~(size_t) 3; pos < length; pos = (pos + 3) & ~(size_t) 3)
    {
        const size_t child = juce::ByteOrder::littleEndianShort (data + pos);
        ASSERT_GT(child, 0u);
        readVersionBlock (data + pos, length - pos, strings, depth);
        pos += child;
    }
    --depth;
}
}

TEST(ExportVersionInfo, holds_the_full_names_and_the_version)
{
    const auto info = longNamedInfo();
    const auto data = CtrlrInstanceExport::makeVersionResource (info);
    std::map<juce::String, juce::String> strings;
    int depth = 0;
    readVersionBlock (bytes (data), data.getSize(), strings, depth);
    EXPECT_EQ(strings["FileDescription"], info.name);
    EXPECT_EQ(strings["ProductName"], info.name);
    EXPECT_EQ(strings["CompanyName"], info.company);
    EXPECT_EQ(strings["FileVersion"], "3.14");
    EXPECT_EQ(strings["ProductVersion"], "3.14");

    // VS_FIXEDFILEINFO follows the key "VS_VERSION_INFO"
    EXPECT_EQ(juce::ByteOrder::littleEndianInt (bytes (data) + 40), 0xfeef04bdu);
    EXPECT_EQ(juce::ByteOrder::littleEndianInt (bytes (data) + 48), 0x0003000eu);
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

// ---- The Linux launcher (the text is tested on every OS that has '/' paths) ----

#if ! JUCE_WINDOWS
TEST(LinuxLauncher, plain_names)
{
    EXPECT_EQ(CtrlrInstanceExport::makeDesktopEntry ("My Panel", juce::File ("/home/me/My Panel"), juce::File ("/home/me/icon.png")),
              "[Desktop Entry]\nType=Application\nName=My Panel\nExec=\"/home/me/My Panel\"\nIcon=/home/me/icon.png\n"
              "Terminal=false\nCategories=AudioVideo;Audio;\n");
}

TEST(LinuxLauncher, special_characters_are_escaped)
{
    const auto text = CtrlrInstanceExport::makeDesktopEntry ("a\nExec=evil\\b", juce::File ("/x/50% $HOME \"q\" `c`"), juce::File ("/x/i.png"));
    const auto lines = juce::StringArray::fromLines (text);
    EXPECT_EQ(lines[2], "Name=a Exec=evil\\\\b") << "a line break can't add a key";
    EXPECT_EQ(lines[3], "Exec=\"/x/50%% \\\\$HOME \\\\\"q\\\\\" \\\\`c\\\\`\"");
}

TEST(LinuxLauncher, file_names)
{
    EXPECT_EQ(CtrlrInstanceExport::getInstanceFileName ("My Panel"), "my-panel");
    EXPECT_EQ(CtrlrInstanceExport::getInstanceFileName ("a/b"), "ab");
    EXPECT_EQ(CtrlrInstanceExport::getInstanceFileName (""), "ctrlrx-instance");
}

#if JUCE_LINUX // macOS doesn't take the home folder from $HOME
TEST(LinuxLauncher, data_directory_follows_the_xdg_variable)
{
    setenv ("HOME", "/home/me", 1);
    setenv ("XDG_DATA_HOME", "/data/me", 1);
    EXPECT_EQ(CtrlrInstanceExport::getUserDataDirectory().getFullPathName(), "/data/me");
    setenv ("XDG_DATA_HOME", "relative/path", 1);
    EXPECT_EQ(CtrlrInstanceExport::getUserDataDirectory().getFullPathName(), "/home/me/.local/share");
    unsetenv ("XDG_DATA_HOME");
    EXPECT_EQ(CtrlrInstanceExport::getUserDataDirectory().getFullPathName(), "/home/me/.local/share");
    EXPECT_EQ(CtrlrInstanceExport::getUserBinDirectory().getFullPathName(), "/home/me/.local/bin");
}
#endif
#endif

// ---- With a panel ----

class ExportInstance : public ProcessorInstance
{
protected:
    juce::File dir;
    juce::StringArray asked;
    juce::Array<juce::File> chooserAnswer;
    bool pressFirstButton = false;
    juce::File panelFolder;

    void SetUp() override
    {
        dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ctrlrx_export_" + juce::Uuid().toString());
        ASSERT_TRUE(dir.createDirectory().wasOk());
       #if JUCE_LINUX
        // The export writes into the user's folders
        ASSERT_TRUE(home().createDirectory().wasOk());
        setenv ("HOME", home().getFullPathName().toRawUTF8(), 1);
        setenv ("XDG_DATA_HOME", dir.getChildFile ("data").getFullPathName().toRawUTF8(), 1);
       #endif
        ProcessorInstance::SetUp();
        allowAndRecordDeviceSends(); // the fixture opens the mock devices; MIDI is not the subject
        FC::testAnswer() = [this] (const juce::String &title, int, const juce::String &) {
            asked.add (title);
            return chooserAnswer;
        };
        AW::testAnswer() = [this] (const AW::Request &request) {
            asked.add (request.title);
            return AW::resultForButton (pressFirstButton ? 0 : request.buttons.size() - 1, request.buttons.size());
        };
    }

    void TearDown() override
    {
        FC::testAnswer() = nullptr;
        AW::testAnswer() = nullptr;
        while (processor != nullptr && processor->getManager().getNumPanels() > 0)
        {
            CtrlrPanelEditor *editor = processor->getManager().getPanel (0)->getEditor (false);
            if (editor == nullptr)
                break;
            processor->getManager().removePanel (editor);
        }
        if (panelFolder != juce::File())
            panelFolder.deleteRecursively();
        ProcessorInstance::TearDown();
        dir.deleteRecursively();
    }

    juce::File home() const { return dir.getChildFile ("home"); }

    // The fixture under a UID of this test's own, with an SVG and a text resource
    CtrlrPanel *makePanel (const juce::String &name, const juce::String &iconResource)
    {
        juce::ValueTree tree = CtrlrPanel::openXmlPanel (juce::File::getCurrentWorkingDirectory().getChildFile ("fixtures/fixture_lua_values.panel"));
        if (! tree.isValid())
            return nullptr;
        tree.setProperty (Ids::panelUID, "test-" + juce::Uuid().toString(), nullptr);
        CtrlrPanel *panel = processor->getManager().addPanel (tree, true);
        if (panel == nullptr)
            return nullptr;
        panelFolder = panel->getPanelDirectory();
        panel->setProperty (Ids::name, name);
        panel->setProperty (Ids::panelAuthorName, "Test Author");
        panel->setProperty (Ids::panelVersionMajor, 3);
        panel->setProperty (Ids::panelVersionMinor, 14);
        for (const auto &[fileName, text] : { std::pair<const char *, const char *> { "logo.svg", redSquare }, { "notes.txt", "text" } })
        {
            const auto file = dir.getChildFile (fileName);
            if (! file.replaceWithText (text) || ! panel->getResourceManager().addResource (file).wasOk())
                return nullptr;
        }
        editorTree (panel).setProperty (Ids::uiPanelIconResource, iconResource, nullptr);
        return panel;
    }

    static juce::ValueTree editorTree (CtrlrPanel *panel) { return panel->getPanelTree().getChildWithName (Ids::uiPanelEditor); }

    juce::Result runExport (CtrlrPanel *panel)
    {
        bool done = false;
        juce::Result result = juce::Result::fail ("no answer");
        processor->getManager().getNativeObject().exportWithDefaultPanel (panel, true, false, [&] (juce::Result r) {
            result = r;
            done = true;
        });
        for (int i = 0; i < 600 && ! done; ++i)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        return result;
    }
};

TEST_F(ExportInstance, icon_comes_from_the_chosen_svg)
{
    CtrlrPanel *panel = makePanel ("Icon", "logo");
    ASSERT_NE(panel, nullptr);
    EXPECT_EQ(CtrlrInstanceExport::getPanelIconSvg (*panel).toString(), redSquare);
    for (const char *name : { "", COMBO_NONE_ITEM, "notes", "missing" })
    {
        editorTree (panel).setProperty (Ids::uiPanelIconResource, name, nullptr);
        EXPECT_EQ(CtrlrInstanceExport::getPanelIconSvg (*panel).getSize(), 0u) << name;
    }
}

namespace
{
template <typename Type>
void findAll (juce::Component &parent, std::vector<Type *> &found)
{
    for (auto *child : parent.getChildren())
    {
        if (auto *c = dynamic_cast<Type *> (child))
            found.push_back (c);
        findAll (*child, found);
    }
}
}

TEST_F(ExportInstance, property_lists_only_svg_resources)
{
    CtrlrPanel *panel = makePanel ("Icon", "logo");
    ASSERT_NE(panel, nullptr);
    CtrlrPanelComponentProperties properties (*panel->getEditor (true));
    properties.setSize (400, 20000);
    properties.refreshAll();
    properties.setTree (panel->getPanelTree(), true);

    std::vector<juce::ComboBox *> combos;
    findAll (properties, combos);
    int withLogoOnly = 0, withBoth = 0;
    for (auto *combo : combos)
    {
        juce::StringArray items;
        for (int i = 0; i < combo->getNumItems(); ++i)
            items.add (combo->getItemText (i));
        withLogoOnly += items == juce::StringArray ({ COMBO_NONE_ITEM, "logo" }) ? 1 : 0;
        withBoth += items == juce::StringArray ({ COMBO_NONE_ITEM, "logo", "notes" }) ? 1 : 0;
    }
    EXPECT_EQ(withLogoOnly, 1) << "the icon";
    EXPECT_EQ(withBoth, 1) << "the background image";
}

#if JUCE_LINUX
TEST_F(ExportInstance, linux_writes_the_icon_and_a_launcher)
{
    CtrlrPanel *panel = makePanel ("My Panel", "logo");
    ASSERT_NE(panel, nullptr);
    const auto target = dir.getChildFile ("exported");
    chooserAnswer = { target };
    const auto result = runExport (panel);
    ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
    EXPECT_TRUE(target.existsAsFile());
    EXPECT_GT(target.getSize(), juce::File ("/proc/self/exe").getLinkedTarget().getSize()) << "the panel is in the copy";

    const auto data = dir.getChildFile ("data");
    const auto pngFile = data.getChildFile ("icons/my-panel.png");
    EXPECT_EQ(data.getChildFile ("icons/my-panel.svg").loadFileAsString(), redSquare);
    expectRedSquare (juce::ImageFileFormat::loadFrom (pngFile), 256);
    EXPECT_EQ(data.getChildFile ("applications/my-panel.desktop").loadFileAsString(),
              CtrlrInstanceExport::makeDesktopEntry ("My Panel", target, pngFile));
    EXPECT_FALSE(home().getChildFile (".local").exists());
}

TEST_F(ExportInstance, linux_installs_for_the_user_and_asks_before_it_replaces_a_file)
{
    CtrlrPanel *panel = makePanel ("My Panel", "");
    ASSERT_NE(panel, nullptr);
    editorTree (panel).setProperty (Ids::uiPanelLinuxExpDest, true, nullptr);
    const auto target = home().getChildFile (".local/bin/my-panel");
    EXPECT_EQ(CtrlrInstanceExport::getInstallTarget (*panel), target);
    ASSERT_TRUE(target.create().wasOk());
    ASSERT_TRUE(target.replaceWithText ("mine"));

    EXPECT_EQ(runExport (panel).getErrorMessage(), "User cancelled the export operation.");
    EXPECT_EQ(target.loadFileAsString(), "mine");

    pressFirstButton = true;
    asked.clear();
    // The panel has resources, so the licence question comes next: its first button is Yes, and
    // the empty licence window is closed
    AW::testAnswer() = [this] (const AW::Request &request) {
        asked.add (request.title);
        return AW::resultForButton (request.title == "License question" ? 1 : 0, 2);
    };
    const auto result = runExport (panel);
    ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
    EXPECT_EQ(asked, juce::StringArray ({ "File Already Exists", "License question" })) << "no chooser, one licence question";
    EXPECT_GT(target.getSize(), 1000);
    const auto data = dir.getChildFile ("data");
    EXPECT_TRUE(data.getChildFile ("applications/my-panel.desktop").loadFileAsString().contains ("ctrlrx_logo.png")) << "no icon chosen: the logo";
    EXPECT_FALSE(data.getChildFile ("icons/my-panel.png").exists());
}

TEST_F(ExportInstance, linux_reports_a_folder_as_target)
{
    CtrlrPanel *panel = makePanel ("My Panel", "");
    ASSERT_NE(panel, nullptr);
    const auto folder = dir.getChildFile ("settings");
    ASSERT_TRUE(folder.getChildFile ("file").create().wasOk());
    chooserAnswer = { folder };
    const auto result = runExport (panel);
    EXPECT_TRUE(result.failed());
    EXPECT_TRUE(result.getErrorMessage().contains (folder.getFullPathName())) << result.getErrorMessage();
    EXPECT_TRUE(folder.getChildFile ("file").existsAsFile());
}
#endif

#if JUCE_WINDOWS
TEST_F(ExportInstance, windows_file_has_the_icon_and_the_version_info)
{
    CtrlrPanel *panel = makePanel ("A Long Panel Name", "logo");
    ASSERT_NE(panel, nullptr);
    const auto target = dir.getChildFile ("exported.exe");
    chooserAnswer = { target };
    const auto result = runExport (panel);
    ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();

    const auto path = target.getFullPathName();
    std::vector<char> info (GetFileVersionInfoSizeW (path.toWideCharPointer(), nullptr));
    ASSERT_FALSE(info.empty());
    ASSERT_TRUE(GetFileVersionInfoW (path.toWideCharPointer(), 0, (DWORD) info.size(), info.data()));
    const std::pair<const wchar_t *, const char *> expected[] = { { L"\\StringFileInfo\\040904E4\\FileDescription", "A Long Panel Name" },
                                                                  { L"\\StringFileInfo\\040904E4\\CompanyName", "Test Author" },
                                                                  { L"\\StringFileInfo\\040904E4\\FileVersion", "3.14" } };
    for (const auto &[key, text] : expected)
    {
        wchar_t *value = nullptr;
        UINT length = 0;
        ASSERT_TRUE(VerQueryValueW (info.data(), key, (void **) &value, &length)) << text;
        EXPECT_EQ(juce::String (value), text);
    }

    HMODULE module = LoadLibraryExW (path.toWideCharPointer(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
    ASSERT_NE(module, nullptr);
    const auto resource = [module] (int type, int id) {
        HRSRC found = FindResourceW (module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(type));
        return found == nullptr ? juce::MemoryBlock() : juce::MemoryBlock (LockResource (LoadResource (module, found)), SizeofResource (module, found));
    };
    const auto icon = CtrlrInstanceExport::makeWindowsIcon (block (redSquare), 1);
    EXPECT_EQ(resource (14, 1), icon.group);
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(resource (3, i + 1), icon.images[(size_t) i]);
    FreeLibrary (module);
}
#endif

// An exported instance that isn't restricted: a host or the Standalone restores its own state over
// the panel that is already there
TEST_F(ExportInstance, a_restored_state_makes_no_second_panel)
{
    CtrlrPanel *panel = makePanel ("My Panel", "");
    ASSERT_NE(panel, nullptr);
    processor->getManager().setInstanceModeForTests (InstanceSingle);
    juce::MemoryBlock state;
    processor->getStateInformation (state);
    processor->setStateInformation (state.getData(), (int) state.getSize());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
    EXPECT_EQ(processor->getManager().getNumPanels(), 1);
}

// ---- The property editor ----

TEST(LuaMethodNames, only_lua_identifiers_are_accepted)
{
    for (const char *name : { "", "1abc", "my function", "my-function", "f()", "a.b", "a:b" })
        EXPECT_FALSE(CtrlrLuaMethodManager::isValidMethodName (name)) << "'" << name << "'";
    for (const char *name : { "a", "_", "_private", "onChange", "my_function2", "ABC_123" })
        EXPECT_TRUE(CtrlrLuaMethodManager::isValidMethodName (name)) << "'" << name << "'";
}

TEST_F(ExportInstance, new_method_with_an_illegal_name_is_refused)
{
    CtrlrPanel *panel = makePanel ("My Panel", "");
    ASSERT_NE(panel, nullptr);
    juce::String typed;
    AW::testAnswer() = [&] (const AW::Request &request) {
        asked.add (request.title);
        if (auto *w = dynamic_cast<juce::AlertWindow *> (request.window))
            if (auto *text = w->getTextEditor ("methodName"))
                text->setText (typed);
        return 1;
    };
    CtrlrLuaMethodProperty property (juce::Value(), Ids::luaModulatorValueChange, panel);
    auto &methods = panel->getCtrlrLuaManager().getMethodManager();
    std::vector<juce::Button *> buttons;
    findAll (property, buttons);
    juce::Button *newMethod = nullptr;
    for (auto *button : buttons)
        if (button->getTooltip() == "Add new method")
            newMethod = button;
    ASSERT_NE(newMethod, nullptr);

    const auto pressWith = [&] (const char *name) {
        typed = name;
        property.buttonClicked (newMethod);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    };
    pressWith ("my function");
    EXPECT_EQ(methods.getMethod ("my function"), nullptr);
    pressWith ("");
    EXPECT_EQ(methods.getMethod (""), nullptr);
    pressWith ("myFunction");
    EXPECT_NE(methods.getMethod ("myFunction"), nullptr);
}

TEST(MultiMidiProperty, can_be_made_and_deleted)
{
    // JUCE's leak detector (Debug, at exit) and valgrind watch the button images
    CtrlrMultiMidiPropertyComponent property { juce::Value() };
    std::vector<juce::DrawableButton *> buttons;
    findAll (property, buttons);
    int withImage = 0;
    for (auto *button : buttons)
        withImage += button->getNormalImage() != nullptr ? 1 : 0;
    EXPECT_EQ(withImage, (int) buttons.size());
    EXPECT_EQ(withImage, 5);
}
