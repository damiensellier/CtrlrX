#include "stdafx.h"
#include "CtrlrInstanceExport.h"
#include "CtrlrLog.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelResource.h"
#include "CtrlrPanel/CtrlrPanelResourceManager.h"

namespace CtrlrInstanceExport
{
namespace
{
    std::unique_ptr<Drawable> parseSvg (const MemoryBlock &svg)
    {
        const auto xml = parseXML (svg.toString());
        if (xml == nullptr || ! xml->hasTagNameIgnoringNamespace ("svg"))
            return nullptr;
        auto drawable = Drawable::createFromSVG (*xml);
        // JUCE's parser accepts a damaged file, which can leave nothing to draw
        return drawable != nullptr && ! drawable->getDrawableBounds().isEmpty() ? std::move (drawable) : nullptr;
    }

    MemoryBlock renderPng (const Drawable &drawable, const int size)
    {
        // A software image: the native type can need a window (Direct2D)
        Image image (Image::ARGB, size, size, true, SoftwareImageType());
        {
            Graphics g (image);
            drawable.drawWithin (g, Rectangle<float> (0, 0, (float) size, (float) size), RectanglePlacement::centred, 1.0f);
        }
        MemoryOutputStream out;
        PNGImageFormat().writeImageToStream (image, out);
        return out.getMemoryBlock();
    }

    // A block of a version resource. Every block starts at a multiple of 4 bytes, so the padding
    // inside it can be counted from its own start. The length leaves out the padding after it.
    MemoryBlock makeVersionBlock (const String &key, const MemoryBlock &value, const int valueLength, const bool isText,
                                  const std::vector<MemoryBlock> &children)
    {
        MemoryOutputStream out;
        const auto pad = [&out] { out.writeRepeatedByte (0, (4 - out.getDataSize() % 4) % 4); };
        const auto writeText = [&out] (const String &text)
        {
            const auto utf16 = text.toUTF16();
            for (size_t i = 0; i < utf16.sizeInBytes() / 2; ++i)
                out.writeShort ((short) utf16.getAddress()[i]);
        };

        out.writeShort (0); // the length, set below
        out.writeShort ((short) valueLength);
        out.writeShort (isText ? 1 : 0);
        writeText (key);
        if (value.getSize() > 0)
        {
            pad();
            out << value;
        }
        for (const auto &child : children)
        {
            pad();
            out << child;
        }

        MemoryBlock block = out.getMemoryBlock();
        const uint16 length = ByteOrder::swapIfBigEndian ((uint16) block.getSize());
        block.copyFrom (&length, 0, sizeof (length));
        return block;
    }

    MemoryBlock makeVersionString (const String &key, const String &text)
    {
        MemoryOutputStream value;
        const auto utf16 = text.toUTF16();
        const auto units = utf16.sizeInBytes() / 2; // with the terminating zero
        for (size_t i = 0; i < units; ++i)
            value.writeShort ((short) utf16.getAddress()[i]);
        return makeVersionBlock (key, value.getMemoryBlock(), (int) units, true, {});
    }

    uint32 codeToInt (const String &code, const int firstByte)
    {
        // The first four bytes, zeros after a shorter code, as the text replacement writes them
        char bytes[4] = {};
        const auto *utf8 = code.toRawUTF8();
        std::memcpy (bytes, utf8, jmin (sizeof (bytes), std::strlen (utf8)));
        return (uint32) (uint8) bytes[firstByte] | ((uint32) (uint8) bytes[firstByte + 1] << 8);
    }

    int replaceSplitCodesInCode (uint8 *code, const size_t size, const String &newForCTrX, const String &newForCTrl)
    {
        // The two codes as one 64-bit little-endian number, in the 16-bit parts that movz (lowest)
        // and movk write
        const uint32 oldParts[] = { codeToInt ("cTrX", 0), codeToInt ("cTrX", 2), codeToInt ("cTrl", 0), codeToInt ("cTrl", 2) };
        const uint32 newParts[] = { codeToInt (newForCTrX, 0), codeToInt (newForCTrX, 2), codeToInt (newForCTrl, 0), codeToInt (newForCTrl, 2) };
        constexpr uint32 movz = 0xd2800000, movk = 0xf2800000; // 64-bit registers
        // Another instruction may stand between the four
        constexpr size_t maxDistance = 16;

        const size_t numInstructions = size / 4;
        const auto read = [code] (size_t i) { return ByteOrder::littleEndianInt (code + i * 4); };
        const auto encode = [] (uint32 op, uint32 part, uint32 value, uint32 reg) { return op | (part << 21) | (value << 5) | reg; };
        int count = 0;

        for (size_t i = 0; i < numInstructions; ++i)
        {
            const uint32 reg = read (i) & 31;
            if (read (i) != encode (movz, 0, oldParts[0], reg))
                continue;

            size_t found[4] = { i, 0, 0, 0 };
            int numFound = 1;
            for (size_t j = i + 1; j < numInstructions && j <= i + maxDistance && numFound < 4; ++j)
                for (uint32 part = 1; part < 4; ++part)
                    if (found[part] == 0 && read (j) == encode (movk, part, oldParts[part], reg))
                    {
                        found[part] = j;
                        ++numFound;
                    }
            if (numFound < 4)
                continue;

            for (uint32 part = 0; part < 4; ++part)
            {
                const uint32 instruction = ByteOrder::swapIfBigEndian (encode (part == 0 ? movz : movk, part, newParts[part], reg));
                std::memcpy (code + found[part] * 4, &instruction, 4);
            }
            ++count;
        }
        return count;
    }

    // Backslash, and what the caller adds, for a value in a .desktop file. A control character
    // would end the line or is not allowed.
    String escapeDesktopValue (const String &text)
    {
        String result;
        for (auto p = text.getCharPointer(); ! p.isEmpty();)
        {
            const juce_wchar c = p.getAndAdvance();
            if (c < 32 || c == 127)
                result << ' ';
            else if (c == '\\')
                result << "\\\\";
            else
                result << String::charToString (c);
        }
        return result;
    }
}

MemoryBlock getPanelIconSvg (CtrlrPanel &panel)
{
    const String name = panel.getPanelTree().getChildWithName (Ids::uiPanelEditor).getProperty (Ids::uiPanelIconResource).toString();
    if (name.isEmpty() || name == COMBO_NONE_ITEM)
        return {};

    MemoryBlock svg;
    if (auto *resource = panel.getResourceManager().getResource (name))
        resource->getFile().loadFileAsData (svg);
    if (parseSvg (svg) != nullptr)
        return svg;

    _WRN("Instance export: the panel icon \"" + name + "\" is missing or not an SVG, the CtrlrX logo is used");
    return {};
}

MemoryBlock renderIconPng (const MemoryBlock &svg, const int size)
{
    const auto drawable = parseSvg (svg);
    return drawable != nullptr ? renderPng (*drawable, size) : MemoryBlock();
}

// After John Goodland's CtrlrIcnsGenerator (his v8.52)
MemoryBlock makeIcns (const MemoryBlock &svg)
{
    const auto drawable = parseSvg (svg);
    if (drawable == nullptr)
        return {};

    const std::pair<const char *, int> images[] = { { "icp4", 16 }, { "icp5", 32 }, { "icp6", 64 }, { "ic07", 128 }, { "ic08", 256 }, { "ic09", 512 } };
    MemoryOutputStream elements;
    for (const auto &[tag, size] : images)
    {
        const MemoryBlock png = renderPng (*drawable, size);
        elements.write (tag, 4);
        elements.writeIntBigEndian ((int) png.getSize() + 8);
        elements << png;
    }

    MemoryOutputStream out;
    out.write ("icns", 4);
    out.writeIntBigEndian ((int) elements.getDataSize() + 8);
    out << elements.getMemoryBlock();
    return out.getMemoryBlock();
}

// After John Goodland's CtrlrIconGenerator (his v8.51), as resources instead of an .ico file
WindowsIcon makeWindowsIcon (const MemoryBlock &svg, const int firstId)
{
    const auto drawable = parseSvg (svg);
    if (drawable == nullptr)
        return {};

    WindowsIcon icon;
    for (const int size : { 16, 32, 48, 256 })
        icon.images.push_back (renderPng (*drawable, size));

    MemoryOutputStream group;
    group.writeShort (0);
    group.writeShort (1); // an icon
    group.writeShort ((short) icon.images.size());
    int id = firstId;
    for (const int size : { 16, 32, 48, 256 })
    {
        const char dimension = (char) (size == 256 ? 0 : size);
        group.writeByte (dimension);
        group.writeByte (dimension);
        group.writeByte (0); // no palette
        group.writeByte (0);
        group.writeShort (1);  // planes
        group.writeShort (32); // bits per pixel
        group.writeInt ((int) icon.images[(size_t) (id - firstId)].getSize());
        group.writeShort ((short) id);
        ++id;
    }
    icon.group = group.getMemoryBlock();
    return icon;
}

MemoryBlock makeVersionResource (const VersionInfo &info)
{
    const auto limit = [] (int number) { return (uint32) jlimit (0, 0xffff, number); };
    const uint32 high = (limit (info.major) << 16) | limit (info.minor);

    MemoryOutputStream fixed; // VS_FIXEDFILEINFO
    for (const uint32 field : { 0xfeef04bdu, 0x00010000u, high, 0u, high, 0u, 0x3fu, 0u,
                                0x00040004u, info.isPlugin ? 2u : 1u, 0u, 0u, 0u })
        fixed.writeInt ((int) field);

    MemoryOutputStream translation;
    translation.writeShort (0x0409); // US English
    translation.writeShort (1252);

    const String version = String (info.major) + "." + String (info.minor);
    const auto strings = makeVersionBlock ("040904E4", {}, 0, true, {
        makeVersionString ("CompanyName", info.company),
        makeVersionString ("FileDescription", info.name),
        makeVersionString ("FileVersion", version),
        makeVersionString ("ProductName", info.name),
        makeVersionString ("ProductVersion", version) });

    return makeVersionBlock ("VS_VERSION_INFO", fixed.getMemoryBlock(), (int) fixed.getDataSize(), false, {
        makeVersionBlock ("StringFileInfo", {}, 0, true, { strings }),
        makeVersionBlock ("VarFileInfo", {}, 0, true, {
            makeVersionBlock ("Translation", translation.getMemoryBlock(), (int) translation.getDataSize(), false, {}) }) });
}

int replaceSplitArm64Codes (MemoryBlock &machO, const String &newForCTrX, const String &newForCTrl)
{
    constexpr uint32 arm64 = 0x0100000c;
    auto *data = static_cast<uint8 *> (machO.getData());
    const size_t size = machO.getSize();
    if (size < 8)
        return 0;

    // One architecture: the header is little-endian
    if (ByteOrder::littleEndianInt (data) == 0xfeedfacf)
        return ByteOrder::littleEndianInt (data + 4) == arm64 ? replaceSplitCodesInCode (data, size, newForCTrX, newForCTrl) : 0;

    // A universal file: a big-endian table of the parts
    int count = 0;
    if (ByteOrder::bigEndianInt (data) == 0xcafebabe)
    {
        const size_t numParts = ByteOrder::bigEndianInt (data + 4);
        for (size_t i = 0; i < numParts && 8 + (i + 1) * 20 <= size; ++i)
        {
            const uint8 *part = data + 8 + i * 20;
            const size_t offset = ByteOrder::bigEndianInt (part + 8);
            const size_t length = ByteOrder::bigEndianInt (part + 12);
            if (ByteOrder::bigEndianInt (part) == arm64 && offset <= size && length <= size - offset)
                count += replaceSplitCodesInCode (data + offset, length, newForCTrX, newForCTrl);
        }
    }
    return count;
}

File getUserDataDirectory()
{
    const String fromVariable = SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
    // The standard: ignore a path that is not absolute
    if (File::isAbsolutePath (fromVariable))
        return File (fromVariable);
    return File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share");
}

File getUserBinDirectory()
{
    return File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/bin");
}

String getInstanceFileName (const String &panelName)
{
    const String fileName = File::createLegalFileName (panelName).toLowerCase().replaceCharacter (' ', '-');
    return fileName.isEmpty() ? String ("ctrlrx-instance") : fileName;
}

File getInstallTarget (CtrlrPanel &panel)
{
   #if JUCE_LINUX
    if ((bool) panel.getPanelTree().getChildWithName (Ids::uiPanelEditor).getProperty (Ids::uiPanelLinuxExpDest, false))
        return getUserBinDirectory().getChildFile (getInstanceFileName (panel.getProperty (Ids::name).toString()));
   #else
    ignoreUnused (panel);
   #endif
    return {};
}

String makeDesktopEntry (const String &name, const File &executable, const File &icon)
{
    // Exec is quoted: a backslash before " ` $ \, and %% for a percent sign. The escapes of a
    // value come on top of that.
    String exec;
    const String path = executable.getFullPathName();
    for (auto p = path.getCharPointer(); ! p.isEmpty();)
    {
        const juce_wchar c = p.getAndAdvance();
        if (c == '"' || c == '`' || c == '$' || c == '\\')
            exec << '\\';
        else if (c == '%')
            exec << '%';
        exec << String::charToString (c);
    }

    return "[Desktop Entry]\n"
           "Type=Application\n"
           "Name=" + escapeDesktopValue (name) + "\n"
           "Exec=\"" + escapeDesktopValue (exec) + "\"\n"
           "Icon=" + escapeDesktopValue (icon.getFullPathName()) + "\n"
           "Terminal=false\n"
           "Categories=AudioVideo;Audio;\n";
}
}
