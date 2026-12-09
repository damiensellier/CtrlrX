#ifndef CTRLR_LUA_PANEL_SCRIPT_WATCHER
#define CTRLR_LUA_PANEL_SCRIPT_WATCHER

#include "JuceHeader.h"

#include <functional>
#include <map>

// Added v8.0.100. External editing, after John Goodland (his v8.67 to v8.73): looks at the .lua
// files of a panel's scripts folder once a second (JUCE has no file watcher) and reports a file
// that changed, or that has been gone for two looks in a row (an editor that saves by delete and
// rename leaves a gap). A new file is not reported: the workspace scan imports it.
class CtrlrLuaPanelScriptWatcher : private juce::Timer
{
  public:
    CtrlrLuaPanelScriptWatcher(const juce::File &scriptsFolder, std::function<void(const juce::File &)> onFileChanged,
                               int intervalMs = 1000);
    ~CtrlrLuaPanelScriptWatcher() override;

    // One look at the folder; the timer calls it.
    void checkNow();

    // CtrlrX wrote `file` itself (a save in the Lua editor): not a change to report.
    void fileWritten(const juce::File &file);

  private:
    struct Stamp
    {
        juce::int64 modified = 0;
        juce::int64 size = 0;
        bool operator!=(const Stamp &other) const { return modified != other.modified || size != other.size; }
    };

    static Stamp stampOf(const juce::File &file);
    void timerCallback() override { checkNow(); }

    juce::File folder;
    std::function<void(const juce::File &)> callback;
    std::map<juce::File, Stamp> stamps;
    std::map<juce::File, int> missingLooks;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CtrlrLuaPanelScriptWatcher)
};

#endif
