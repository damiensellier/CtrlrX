#ifndef CTRLR_LUA_MANAGER
#define CTRLR_LUA_MANAGER
#ifdef _WIN32
#pragma warning(disable:4100)
#endif

#include "Methods/CtrlrLuaMethodManager.h"

class LAudioFormatManager;
class CtrlrPanel;
class CtrlrModulator;
class CtrlrLuaAudioConverter;
class CtrlrLuaUtils;
class CtrlrLuaMultiTimer;
class CtrlrLuaDebugger;
class CtrlrLuaPendingCallbacks;
class CtrlrLuaPanelScriptWatcher;
class CtrlrLuaWorkspaceSync;

class CtrlrLuaManager : public ValueTree::Listener
{
	public:
		CtrlrLuaManager(CtrlrPanel &_owner);
		~CtrlrLuaManager();

		void assignDefaultObjects(lua_State* L);
		void wrapBasicIO(lua_State* L);
		void wrapCore(lua_State* L);
		void wrapCtrlrClasses(lua_State* L);
		void wrapJuceClasses(lua_State* L);
		void wrapJuceCoreClasses(lua_State *L);
		void wrapConverters(lua_State* L);
		void wrapUtilities(lua_State* L);
		bool runCode (const String &code, const String name="");

		void setProperty (const Identifier& name, const var &newValue, const bool isUndoable=false);
		const var &getProperty (const Identifier& name) const											{ return luaManagerTree.getProperty (name); }
		const var getProperty (const Identifier& name, const var &defaultReturnValue) const				{ return luaManagerTree.getProperty (name, defaultReturnValue); }
		UndoManager* getUndoManager()																	{ return (0); }
		ValueTree &getLuaManagerTree()																	{ return (luaManagerTree); }

		void valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property);
		void valueTreeChildrenChanged (ValueTree &treeWhoseChildHasChanged){}
		void valueTreeParentChanged (ValueTree &treeWhoseParentHasChanged){}
		void valueTreeChildAdded (ValueTree& parentTree, ValueTree& child){}
		void valueTreeChildRemoved (ValueTree& parentTree, ValueTree& child, int){}
		void valueTreeChildOrderChanged (ValueTree& parentTreeWhoseChildrenHaveMoved, int, int){}
		static void log(const String &message);
		void createLuaState();
		void createLuaStateAudio();

		void restoreState (const ValueTree &savedState);
		const String getLastError()							{ return (lastError); }
		lua_State *getLuaState()							{ return (luaState); }
		lua_State *getLuaStateAudio()						{ return (luaStateAudio); }

		const bool isRestoring();
		CtrlrPanel &getOwner()								{ return (owner); }
		CtrlrLuaMethodManager &getMethodManager();
        CtrlrLuaDebugger &getDebugger();
		const bool isLuaDisabled();
		int getNumPendingCallbacks() const;

		// External editing (panel property ctrlrLuaExternalEditorEnabled)
		File getPanelWorkspaceDir();
		void setExternalScriptSyncEnabled (const bool enabled);
		const File &getWorkspaceInUse() const				{ return (workspaceInUse); }
		CtrlrLuaPanelScriptWatcher *getScriptWatcher()		{ return (scriptWatcher.get()); }
		void reloadScriptFromDisk (const File &changedFile);
		void scriptFileWritten (const File &file);
		bool holdPanelUIDChange();
		CtrlrLuaWorkspaceSync *getWorkspaceSync()			{ return (workspaceSync.get()); }
		static String getWorkspaceFolderName (const String &groupName);
		File getWorkspaceFolderFor (const ValueTree &groupOrRoot);
		File getWorkspaceFileFor (const ValueTree &method);
		bool isWorkspaceLink (const ValueTree &method);
		void deleteWorkspaceFile (const File &file);
		void removeEmptyWorkspaceFolders (const File &folder, const bool alsoSubfolders = false);
		void scanAndImportNewFilesFromWorkspace();
		StringArray getWorkspaceMoveClashes (const ValueTree &node, const ValueTree &newParent, const String &newGroupName = String());
		static String getWorkspaceLockName (const File &workspace);

	private:
		JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CtrlrLuaManager);
		CtrlrLuaMethodManager *methodManager;
		String lastError;
		ValueTree luaManagerTree;
		File scriptsDir;
		File importersDir;
		CtrlrPanel &owner;
		lua_State* luaState, *luaStateAudio;
		CtrlrLuaUtils *utils;
		CtrlrLuaMultiTimer *multiTimer;
		CtrlrLuaAudioConverter *audioConverter;
		CtrlrLuaDebugger *ctrlrLuaDebugger;
		LAudioFormatManager *luaAudioFormatManager;
		std::unique_ptr<CtrlrLuaPendingCallbacks> pendingCallbacks;
		File workspaceInUse; // the scripts folder while external editing is on, else empty
		std::unique_ptr<CtrlrLuaPanelScriptWatcher> scriptWatcher;
		std::unique_ptr<CtrlrLuaWorkspaceSync> workspaceSync;
		std::unique_ptr<InterProcessLock> workspaceLock; // the scripts folder, against other processes (plugin hosts that run each instance alone)
		String workspaceUID;		// the panelUID that names workspaceInUse
		bool restoringUID = false;
};

#endif
