#ifndef CTRLR_LUA_WORKSPACE_SYNC
#define CTRLR_LUA_WORKSPACE_SYNC

#include "JuceHeader.h"

class CtrlrLuaManager;

// Added v8.0.100. External editing, after John Goodland (his v8.69): keeps the scripts folder in
// step with the method tree while external editing is on. When a method moves to another group,
// or its group is renamed, its file moves to the group's folder. A method added in the Lua editor
// gets its file. Only methods linked to a file in the scripts folder, and methods with their code
// in the panel, are looked at. Built-In methods, files elsewhere (Convert to files), and methods
// whose name or group can't be a file or folder name stay as they are.
// CtrlrLuaMethodManager::removeMethod() deletes the file of a deleted method.
class CtrlrLuaWorkspaceSync : public juce::ValueTree::Listener, private juce::AsyncUpdater
{
  public:
    CtrlrLuaWorkspaceSync(CtrlrLuaManager &luaManager, juce::ValueTree methodsRoot);
    ~CtrlrLuaWorkspaceSync() override;

    // Does a pending update now. The listener only schedules it, so that a drag and drop (remove,
    // then add) is seen as one move.
    void syncNow();

  private:
    void valueTreeChildAdded(juce::ValueTree &, juce::ValueTree &) override { triggerAsyncUpdate(); }
    void valueTreeChildRemoved(juce::ValueTree &, juce::ValueTree &, int) override { triggerAsyncUpdate(); }
    void valueTreePropertyChanged(juce::ValueTree &, const juce::Identifier &property) override;
    void handleAsyncUpdate() override;

    juce::String keyOf(const juce::File &file) const;
    static juce::String noteKey(const juce::ValueTree &method, const juce::File &target);

    CtrlrLuaManager &owner;
    juce::ValueTree root;
    juce::StringArray reported; // methods (and their target) the Lua editor's output named already
    bool syncing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CtrlrLuaWorkspaceSync)
};

#endif
