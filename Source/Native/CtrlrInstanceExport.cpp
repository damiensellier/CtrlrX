#include "stdafx.h"
#include "CtrlrInstanceExport.h"

namespace CtrlrInstanceExport
{
namespace
{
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
}
