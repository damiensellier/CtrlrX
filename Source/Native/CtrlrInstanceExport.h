#pragma once

#include "CtrlrMacros.h"

class CtrlrPanel;

// Added v8.0.100. The parts of the instance export that don't depend on the OS they run on: the
// native classes (CtrlrLinux, CtrlrMac, CtrlrWindows) write the results into the exported file.
namespace CtrlrInstanceExport
{
    /** The SVG text of the resource that the panel's uiPanelIconResource names. Empty if none is
        chosen, or if the resource is missing or is not an SVG: the export keeps the CtrlrX logo. */
    juce::MemoryBlock getPanelIconSvg (CtrlrPanel &panel);

    /** The SVG drawn on a square PNG, centred and in proportion. Empty if it is not an SVG. */
    juce::MemoryBlock renderIconPng (const juce::MemoryBlock &svg, int size);

    /** A macOS .icns file with PNG images. Empty if it is not an SVG. */
    juce::MemoryBlock makeIcns (const juce::MemoryBlock &svg);

    /** The Windows resources of an icon: images[i] is the RT_ICON with the id firstId + i, and
        group is the RT_GROUP_ICON that lists them. No images if it is not an SVG. */
    struct WindowsIcon
    {
        juce::MemoryBlock group;
        std::vector<juce::MemoryBlock> images;
    };
    WindowsIcon makeWindowsIcon (const juce::MemoryBlock &svg, int firstId);

    /** What the version info of an exported Windows file says (Explorer, Task Manager). */
    struct VersionInfo
    {
        juce::String name, company;
        int major = 0, minor = 0;
        bool isPlugin = false;
    };
    /** The data of an RT_VERSION resource, in US English and code page 1252 like JUCE's own. */
    juce::MemoryBlock makeVersionResource (const VersionInfo &info);

    /** arm64 code can hold CtrlrX's two VST3 codes, "cTrX" and "cTrl", in the immediates of a
        movz and three movk instructions, where a search for the text doesn't find them. Replaces
        them in every arm64 part of a Mach-O file and returns the number of places. */
    int replaceSplitArm64Codes (juce::MemoryBlock &machO, const juce::String &newForCTrX, const juce::String &newForCTrl);

    /** $XDG_DATA_HOME, or ~/.local/share: application launchers and icons of the user. */
    juce::File getUserDataDirectory();
    /** ~/.local/bin. The XDG standard has no variable for it. */
    juce::File getUserBinDirectory();

    /** The file name of an instance on Linux: lower case, '-' for a space, never empty. */
    juce::String getInstanceFileName (const juce::String &panelName);

    /** Where the panel's Linux Standalone export goes without a file dialog, or an empty File if the
        panel (uiPanelLinuxExpDest) or this build asks for a place. */
    juce::File getInstallTarget (CtrlrPanel &panel);

    /** The text of a .desktop launcher. */
    juce::String makeDesktopEntry (const juce::String &name, const juce::File &executable, const juce::File &icon);
}
