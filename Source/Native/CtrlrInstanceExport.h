#pragma once

#include "CtrlrMacros.h"

// Added v8.0.100. The parts of the instance export that don't depend on the OS they run on: the
// native classes (CtrlrLinux, CtrlrMac, CtrlrWindows) write the results into the exported file.
namespace CtrlrInstanceExport
{
    /** arm64 code can hold CtrlrX's two VST3 codes, "cTrX" and "cTrl", in the immediates of a
        movz and three movk instructions, where a search for the text doesn't find them. Replaces
        them in every arm64 part of a Mach-O file and returns the number of places. */
    int replaceSplitArm64Codes (juce::MemoryBlock &machO, const juce::String &newForCTrX, const juce::String &newForCTrl);
}
