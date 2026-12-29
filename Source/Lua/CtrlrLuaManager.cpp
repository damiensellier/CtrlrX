#include "stdafx.h"
#include "stdafx_luabind.h"
#include "CtrlrLuaManager.h"
#include "CtrlrLuaCallback.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrLuaMultiTimer.h"
#include "CtrlrLuaObject.h"
#include "CtrlrProperties.h"
#include "CtrlrManager/CtrlrManager.h"
#include "CtrlrLog.h"
#include "CtrlrPanel/CtrlrPanelCanvasLayer.h"
#include "CtrlrLuaObjectWrapper.h"
#include "CtrlrMidiInputComparator.h"
#include "CtrlrPanel/CtrlrPanelResourceManager.h"
#include "MIDI/CtrlrMidiInputComparator.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrComponents/Specials/CtrlrWaveform.h"
#include "CtrlrComponents/Specials/CtrlrListBox.h"
#include "CtrlrComponents/Specials/CtrlrFileListBox.h"
#include "CtrlrComponents/CtrlrCustomComponent.h"
#include "CtrlrComponents/CtrlrCombo.h"
#include "CtrlrComponents/Labels/CtrlrLabel.h"
#include "CtrlrComponents/Labels/CtrlrLCDLabel.h"
#include "CtrlrComponents/Buttons/CtrlrToggleButton.h"
#include "CtrlrComponents/Buttons/CtrlrButton.h"
#include "CtrlrComponents/Buttons/CtrlrImageButton.h"
#include "CtrlrComponents/Groups/CtrlrGroup.h"
#include "CtrlrComponents/Sliders/CtrlrFixedImageSlider.h"
#include "CtrlrComponents/Sliders/CtrlrFixedSlider.h"
#include "CtrlrComponents/Sliders/CtrlrImageSlider.h"
#include "CtrlrComponents/Sliders/CtrlrSlider.h"
#include "CtrlrValueMap.h"
#include "JuceClasses/LAudioFormat.h"
#include "JuceClasses/LGlobalFunctions.h"
#include "CtrlrLuaUtils.h"
#include "CtrlrLuaMultiTimer.h"
#include "CtrlrLuaAudioConverter.h"
#include "CtrlrLuaDebugger.h"

// Deprecated classes
#include "Deprecated/CtrlrLuaBigInteger.h"
#include "Deprecated/CtrlrLuaMemoryBlock.h"
#include "Deprecated/CtrlrLuaRectangle.h"
#include "Deprecated/CtrlrLuaComponentAnimator.h"

#include "luabind/class_info.hpp"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaPanelScriptWatcher.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaWorkspaceSync.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditArea.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodCodeEditor.h"

namespace
{
// The Lua managers whose panel has external editing on. One list for the process: plugin
// instances in one host share it, and two of them must not write one scripts folder. Message
// thread only.
Array<CtrlrLuaManager *> &workspaceUsers()
{
	static Array<CtrlrLuaManager *> users;
	return (users);
}

// A Lua name: letters, digits and _, not a digit first, not a keyword. A method's name is the name
// of its function.
bool isLuaName(const String &name)
{
	static const StringArray keywords { "and", "break", "do", "else", "elseif", "end", "false", "for", "function", "goto", "if",
										"in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while" };

	return (name.isNotEmpty()
			&& name.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789")
			&& !CharacterFunctions::isDigit(name[0])
			&& !keywords.contains(name));
}

void collectWorkspaceLinks(CtrlrLuaManager &manager, const ValueTree &parent, Array<ValueTree> &out)
{
	for (int i = 0; i < parent.getNumChildren(); i++)
	{
		const ValueTree child = parent.getChild(i);
		if (manager.isWorkspaceLink(child))
			out.add(child);
		else if (child.hasType(Ids::luaMethodGroup))
			collectWorkspaceLinks(manager, child, out);
	}
}

// The group whose folder is `folder` (the exporter's folder names), made where missing. Invalid
// for a folder in the Built-In group's place: that group takes no files.
ValueTree getOrMakeGroupForFolder(CtrlrLuaManager &manager, ValueTree root, const File &folder)
{
	const File workspace = manager.getWorkspaceInUse();
	if (folder == workspace)
		return (root);

	StringArray parts = StringArray::fromTokens(folder.getRelativePathFrom(workspace), "/\\", "");
	parts.removeEmptyStrings();

	ValueTree current = root;

	for (const auto &part : parts)
	{
		ValueTree next;

		for (int i = 0; i < current.getNumChildren() && !next.isValid(); i++)
		{
			const ValueTree child = current.getChild(i);
			const String name = CtrlrLuaManager::getWorkspaceFolderName(child.getProperty(Ids::name).toString());

			if (child.hasType(Ids::luaMethodGroup) && (File::areFileNamesCaseSensitive() ? name == part : name.equalsIgnoreCase(part)))
				next = child;
		}

		if (!next.isValid())
		{
			if (current == root && part.equalsIgnoreCase("Built-In"))
				return (ValueTree());

			next = manager.getMethodManager().getDefaultGroupTree(part);
			current.addChild(next, -1, nullptr);
		}

		if (CtrlrLuaMethodManager::isInBuiltInGroup(next))
			return (ValueTree());

		current = next;
	}

	return (current);
}
}

CtrlrLuaManager::CtrlrLuaManager(CtrlrPanel& _owner)
	: owner(_owner),
	luaManagerTree(Ids::luaManager),
	luaAudioFormatManager(nullptr),
	ctrlrLuaDebugger(nullptr),
	utils(nullptr),
	audioConverter(nullptr),
	luaStateAudio(nullptr),
	luaState(nullptr)
{
	methodManager = new CtrlrLuaMethodManager(*this);

	if ((bool)owner.getCtrlrManagerOwner().getProperty(Ids::ctrlrLuaDisabled))
	{
		_INF("CtrlrLuaManager::ctor, lua is disabled");
		luaManagerTree.addChild(methodManager->getManagerTree(), -1, 0);
		return;
	}

	createLuaState();
	createLuaStateAudio();

	luaManagerTree.addListener(this);

	multiTimer = new CtrlrLuaMultiTimer();
	luaAudioFormatManager = new LAudioFormatManager();
	audioConverter = new CtrlrLuaAudioConverter();
	utils = new CtrlrLuaUtils();

	LGlobalFunctions::wrapForLua(luaState);
	LGlobalFunctions::wrapForLua(luaStateAudio);

	wrapCore(luaState);
	wrapJuceClasses(luaState);

	wrapCore(luaStateAudio);
	wrapJuceClasses(luaStateAudio);

	wrapCtrlrClasses(luaState);
	assignDefaultObjects(luaState);

	ctrlrLuaDebugger = new CtrlrLuaDebugger(*this);

	luaManagerTree.addChild(methodManager->getManagerTree(), -1, 0);
}

CtrlrLuaManager::~CtrlrLuaManager()
{
	// Added v8.0.100. Drops the Lua callbacks that dialogs still wait to call, while the state is open.
	pendingCallbacks.reset();

	// The watcher and the sync call into the method manager: they go first.
	workspaceSync.reset();
	scriptWatcher.reset();
	workspaceUsers().removeAllInstancesOf(this);
	workspaceLock.reset();

	deleteAndZero(methodManager);

	if (luaState)
	{
		deleteAndZero(utils);
		deleteAndZero(audioConverter);
		luaManagerTree.removeListener(this);
		deleteAndZero(multiTimer);
		deleteAndZero(luaAudioFormatManager);
		lua_close(luaState);
		lua_close(luaStateAudio);
		deleteAndZero(ctrlrLuaDebugger);
	}
}

void CtrlrLuaManager::createLuaState()
{
	luaState = luaL_newstate();
	if (luaState == nullptr)
	{
		_ERR("Failed to create Lua state");
		return;
	}
	luaL_openlibs(luaState);

	lua_pushcfunction(luaState, luaopen_bit);
	lua_pushliteral(luaState, "bit");
	lua_call(luaState, 1, 0);

	// luaopen_usb removed - no implementation exists

	using namespace luabind;
	open(luaState);
	luabind::bind_class_info(luaState);
	set_pcall_callback(add_file_and_line);

	pendingCallbacks = std::make_unique<CtrlrLuaPendingCallbacks>(luaState);
}

int CtrlrLuaManager::getNumPendingCallbacks() const
{
	return pendingCallbacks != nullptr ? pendingCallbacks->size() : 0;
}

// Added v8.0.100. External editing, after John Goodland (his v8.67 to v8.73): the panel's methods
// live as .lua files in <CtrlrX settings folder>/<panelUID>/scripts/, next to the panel's
// resources, so an external editor can work on them.
File CtrlrLuaManager::getPanelWorkspaceDir()
{
	return (owner.getPanelDirectory().getChildFile("scripts"));
}

void CtrlrLuaManager::setExternalScriptSyncEnabled(const bool enabled)
{
	if (enabled)
	{
		if (workspaceInUse != File())
			return;

		const File workspace = getPanelWorkspaceDir();

		// Copies of one panel share its panelUID, so they would share the folder: the second one
		// is refused.
		for (auto *other : workspaceUsers())
		{
			if (other != this && other->getWorkspaceInUse() == workspace)
			{
				AW::showMessageBox(MessageBoxIconType::WarningIcon, "External editing",
								   "Another open panel with the same panel UID uses this scripts folder already:\n"
								   + workspace.getFullPathName()
								   + "\n\nSwitch external editing off in that panel first.");
				owner.setProperty(Ids::ctrlrLuaExternalEditorEnabled, false, false);
				return;
			}
		}

		// The list above is one process. A plugin host may run each instance in a process of its
		// own: a lock on the folder's name covers those. It is taken after the list, because the
		// lock is per process on Linux and macOS (and per thread on Windows).
		auto lock = std::make_unique<InterProcessLock>(getWorkspaceLockName(workspace));
		if (!lock->enter(0))
		{
			AW::showMessageBox(MessageBoxIconType::WarningIcon, "External editing",
							   "A panel with the same panel UID in another CtrlrX (a plugin instance or the standalone) uses this scripts folder already:\n"
							   + workspace.getFullPathName()
							   + "\n\nSwitch external editing off in that panel first.");
			owner.setProperty(Ids::ctrlrLuaExternalEditorEnabled, false, false);
			return;
		}
		workspaceLock = std::move(lock);

		StringArray notes;
		const Result exported = owner.exportMethodsToWorkspace(workspace, &notes);

		workspaceInUse = workspace;
		workspaceUID = owner.getProperty(Ids::panelUID).toString();
		workspaceUsers().addIfNotAlreadyThere(this);

		if (exported.failed())
		{
			AW::showMessageBox(MessageBoxIconType::WarningIcon, "External editing",
							   "Could not write the Lua methods to files:\n" + exported.getErrorMessage());
			owner.setProperty(Ids::ctrlrLuaExternalEditorEnabled, false, false); // the methods written so far come back
			return;
		}

		scriptWatcher = std::make_unique<CtrlrLuaPanelScriptWatcher>(workspace, [this](const File &changedFile) {
			reloadScriptFromDisk(changedFile);
		});
		workspaceSync = std::make_unique<CtrlrLuaWorkspaceSync>(*this, luaManagerTree.getChildWithName(Ids::luaManagerMethods));

		if (notes.size() > 0)
			AW::showMessageBox(MessageBoxIconType::InfoIcon, "External editing", notes.joinIntoString("\n"));
	}
	else
	{
		workspaceSync.reset(); // first: the code coming back below is no tree change to follow
		scriptWatcher.reset();
		workspaceUsers().removeAllInstancesOf(this);
		workspaceLock.reset();
		workspaceInUse = File();
		workspaceUID.clear();

		// The code comes back into the panel; the files stay where they are.
		StringArray missing;
		if (owner.inlineExternalLuaMethods(luaManagerTree.getChildWithName(Ids::luaManagerMethods), &missing) > 0)
			owner.luaManagerChanged();

		if (missing.size() > 0)
		{
			AW::showMessageBox(MessageBoxIconType::WarningIcon, "External editing switched off",
							   "These methods had no script file and no copy in the panel, so they are empty now:\n\n"
							   + missing.joinIntoString("\n"));
		}
	}
}

// A script file changed outside CtrlrX: its method takes the new code and is compiled, and its
// open tab shows the code, unless the tab has unsaved changes. A file gone from the folder takes
// its method away, as Delete in the Lua editor does.
void CtrlrLuaManager::reloadScriptFromDisk(const File &changedFile)
{
	CtrlrLuaMethodManager &methods = getMethodManager();
	CtrlrLuaMethod *method = nullptr;

	for (int i = 0; i < methods.getNumMethods(); i++)
	{
		CtrlrLuaMethod *candidate = methods.getMethodByIndex(i);
		if (candidate != nullptr && candidate->isSourceInFile() && candidate->getSourceFile() == changedFile)
		{
			method = candidate;
			break;
		}
	}

	if (method == nullptr)
		return;

	CtrlrLuaMethodEditor *editor = methods.getMethodEditor();

	if (!changedFile.existsAsFile())
	{
		methods.removeMethod(method->getUuid()); // closes its tab
		owner.luaManagerChanged();

		if (editor != nullptr)
			editor->updateRootItem();
		return;
	}

	method->reload();

	if (editor != nullptr)
	{
		CtrlrLuaMethodCodeEditor *tab = method->getCodeEditor();
		if (tab != nullptr && !tab->reloadFromMethod())
		{
			editor->getMethodEditArea()->insertOutput(changedFile.getFileName() + " changed on disk, but its tab has unsaved changes and keeps them. "
													  "Save the tab to keep its code, or close it without saving to see the file.\n",
													  Colours::darkred);
		}
		editor->getMethodEditArea()->insertOutput(method->getLastError());
		editor->updateTabs();
	}
}

// The panelUID names the scripts folder: a new UID while external editing is on would leave the
// links in the old folder. The panel calls this after its UID changed. With external editing on,
// the old UID comes back at once and the user is asked: OK switches external editing off (the code
// comes back into the panel) and then sets the new UID; Cancel keeps the old one. Returns true when
// the panel must not act on the change (it was taken back, or it is the taking back).
bool CtrlrLuaManager::holdPanelUIDChange()
{
	if (restoringUID)
		return (true);

	const String newUID = owner.getProperty(Ids::panelUID).toString();
	if (workspaceInUse == File() || newUID == workspaceUID)
		return (false);

	{
		const ScopedValueSetter<bool> restoring(restoringUID, true);
		owner.setProperty(Ids::panelUID, workspaceUID, false);
	}

	WeakReference<CtrlrPanel> panel(&owner);
	AW::showOkCancelBox(MessageBoxIconType::QuestionIcon, "Change the panel UID",
						"External editing is on. Its scripts folder is named after the panel UID:\n"
						+ workspaceInUse.getFullPathName()
						+ "\n\nOK switches external editing off (the code comes back into the panel, the files stay) "
						  "and then changes the UID. Cancel keeps the UID.",
						"OK", "Cancel", nullptr, [panel, newUID](bool ok) {
							if (panel == nullptr || !ok)
								return;
							panel->setProperty(Ids::ctrlrLuaExternalEditorEnabled, false, false);
							panel->setProperty(Ids::panelUID, newUID, false);
						});
	return (true);
}

void CtrlrLuaManager::scriptFileWritten(const File &file)
{
	if (scriptWatcher != nullptr)
		scriptWatcher->fileWritten(file);
}

// A group's folder name in the scripts folder: the name without the characters a file name can't
// have, and without dots and spaces at the end (Windows drops them). Empty when nothing is left,
// or for "." and "..": such a group has no folder, and its methods stay in the panel.
String CtrlrLuaManager::getWorkspaceFolderName(const String &groupName)
{
	return (File::createLegalFileName(groupName).trim().trimCharactersAtEnd(". "));
}

// The folder of a group (or of the method tree's root) in the scripts folder, as the exporter
// lays it out. None while external editing is off, for the Built-In group, or when a group on the
// way has no folder name.
File CtrlrLuaManager::getWorkspaceFolderFor(const ValueTree &groupOrRoot)
{
	if (workspaceInUse == File() || CtrlrLuaMethodManager::isInBuiltInGroup(groupOrRoot))
		return (File());

	StringArray folders;
	ValueTree node = groupOrRoot;

	for (; node.isValid() && !node.hasType(Ids::luaManagerMethods); node = node.getParent())
	{
		const String folder = node.hasType(Ids::luaMethodGroup) ? getWorkspaceFolderName(node.getProperty(Ids::name).toString()) : String();
		if (folder.isEmpty())
			return (File());

		folders.insert(0, folder);
	}

	if (!node.isValid())
		return (File()); // not in the method tree

	File folder = workspaceInUse;
	for (const auto &name : folders)
		folder = folder.getChildFile(name);

	return (folder);
}

// Where a method's file belongs: <group folder>/<method>.lua. None when the group has no folder,
// or the method's name can't be a file name (the exporter keeps such a method in the panel).
File CtrlrLuaManager::getWorkspaceFileFor(const ValueTree &method)
{
	const String name = method.getProperty(Ids::luaMethodName).toString();
	if (!method.hasType(Ids::luaMethod) || name.isEmpty() || File::createLegalFileName(name) != name)
		return (File());

	const File folder = getWorkspaceFolderFor(method.getParent());
	return (folder == File() ? File() : folder.getChildFile(name + ".lua"));
}

// True for a method whose code is in a file of the scripts folder. Files elsewhere (Convert to
// files) are not part of external editing.
bool CtrlrLuaManager::isWorkspaceLink(const ValueTree &method)
{
	return (workspaceInUse != File()
			&& method.hasType(Ids::luaMethod)
			&& (int)method.getProperty(Ids::luaMethodSource) == (int)CtrlrLuaMethod::codeInFile
			&& owner.getLuaMethodSourceFile(&method).isAChildOf(workspaceInUse));
}

// The file of a deleted method goes too, else the next scan would import it again.
void CtrlrLuaManager::deleteWorkspaceFile(const File &file)
{
	if (workspaceInUse == File() || !file.isAChildOf(workspaceInUse))
		return;

	file.deleteFile();
	removeEmptyWorkspaceFolders(file.getParentDirectory());
}

// Removes `folder` if nothing is left in it, then each parent that is empty then, up to the
// scripts folder (which stays). With alsoSubfolders, the empty folders inside it go first (the
// folders of a removed group's groups). A folder with any file in it stays.
void CtrlrLuaManager::removeEmptyWorkspaceFolders(const File &folder, const bool alsoSubfolders)
{
	if (workspaceInUse == File() || !folder.isAChildOf(workspaceInUse))
		return;

	if (alsoSubfolders)
	{
		for (const auto &sub : folder.findChildFiles(File::findDirectories, false))
			removeEmptyWorkspaceFolders(sub, true);
	}

	for (File dir = folder; dir.isAChildOf(workspaceInUse); dir = dir.getParentDirectory())
	{
		if (dir.isDirectory())
		{
			if (dir.getNumberOfChildFiles(File::findFilesAndDirectories) > 0)
				break;

			dir.deleteFile();
		}
	}
}

// The name of the lock on a scripts folder, the same in every process.
String CtrlrLuaManager::getWorkspaceLockName(const File &workspace)
{
	return ("CtrlrX-scripts-" + String::toHexString(workspace.getFullPathName().hashCode64()));
}

// The files in the way when `node` (a method or a group) moves under `newParent`, or a group is
// renamed to `newGroupName`: the files its workspace links would move to that exist already.
// The Lua editor refuses such a move or rename, so the tree and the folder stay in step.
StringArray CtrlrLuaManager::getWorkspaceMoveClashes(const ValueTree &node, const ValueTree &newParent, const String &newGroupName)
{
	StringArray clashes;
	const File base = getWorkspaceFolderFor(newParent);
	if (base == File())
		return (clashes); // no folder there: nothing moves on disk

	std::function<void (const ValueTree &, const File &)> visit = [&](const ValueTree &n, const File &folder)
	{
		if (n.hasType(Ids::luaMethod))
		{
			const File current = owner.getLuaMethodSourceFile(&n);
			const File target = folder.getChildFile(n.getProperty(Ids::luaMethodName).toString() + ".lua");
			if (isWorkspaceLink(n) && target != current && target.exists())
				clashes.add(target.getFullPathName());
		}
		else if (n.hasType(Ids::luaMethodGroup))
		{
			for (int i = 0; i < n.getNumChildren(); i++)
			{
				const ValueTree child = n.getChild(i);
				const String name = getWorkspaceFolderName(child.getProperty(Ids::name).toString());
				if (child.hasType(Ids::luaMethod))
					visit(child, folder);
				else if (name.isNotEmpty())
					visit(child, folder.getChildFile(name));
			}
		}
	};

	if (node.hasType(Ids::luaMethodGroup))
	{
		const String name = getWorkspaceFolderName(newGroupName.isNotEmpty() ? newGroupName : node.getProperty(Ids::name).toString());
		if (name.isNotEmpty())
			visit(node, base.getChildFile(name));
	}
	else
	{
		visit(node, base);
	}

	return (clashes);
}

// Panel > Scan workspace for new files, after John Goodland (his v8.68 and later). Methods whose
// file in the scripts folder is gone are removed; .lua files that no method uses are added, in the
// group that matches their folder (made if needed). A file is skipped when its name is not a Lua
// name, when a method of that name exists, or when it is in a Built-In folder.
void CtrlrLuaManager::scanAndImportNewFilesFromWorkspace()
{
	const String title = "Scan workspace";

	if (workspaceInUse == File())
	{
		AW::showMessageBox(MessageBoxIconType::WarningIcon, title, "External editing is off for this panel.");
		return;
	}

	if (!workspaceInUse.isDirectory())
	{
		AW::showMessageBox(MessageBoxIconType::WarningIcon, title, "The scripts folder is not there:\n" + workspaceInUse.getFullPathName());
		return;
	}

	CtrlrLuaMethodManager &methods = getMethodManager();
	CtrlrLuaMethodEditor *editor = methods.getMethodEditor();
	ValueTree root = luaManagerTree.getChildWithName(Ids::luaManagerMethods);

	Array<ValueTree> links;
	collectWorkspaceLinks(*this, root, links);

	// 1. Links to files that are gone. The watcher does the same after two looks.
	int removed = 0;
	Array<File> linkedFiles;

	for (auto &m : links)
	{
		const File file = owner.getLuaMethodSourceFile(&m);
		if (file.existsAsFile())
		{
			linkedFiles.add(file);
			continue;
		}

		methods.removeMethod(Uuid(m.getProperty(Ids::uuid).toString())); // closes its tab
		removed++;
	}

	// 2. Files that no method uses.
	Array<File> found = workspaceInUse.findChildFiles(File::findFiles, true, "*.lua");
	found.sort();

	int added = 0;
	StringArray skipped;

	for (const auto &file : found)
	{
		if (linkedFiles.contains(file))
			continue;

		const String name = file.getFileNameWithoutExtension();
		const String where = file.getRelativePathFrom(workspaceInUse);

		if (!isLuaName(name))
		{
			skipped.add(where + " (the file name is not a Lua name)");
			continue;
		}

		if (methods.getMethodByName(name) != nullptr)
		{
			skipped.add(where + " (a method of that name exists)");
			continue;
		}

		ValueTree group = getOrMakeGroupForFolder(*this, root, file.getParentDirectory());
		if (!group.isValid())
		{
			skipped.add(where + " (the Built-In group takes no files)");
			continue;
		}

		// The path is stored absolute, as the exporter stores it.
		ValueTree method = methods.getDefaultMethodTree(file, Uuid());
		method.setProperty(Ids::luaMethodSourcePath, file.getFullPathName(), nullptr);
		group.addChild(method, -1, nullptr);
		scriptFileWritten(file);
		added++;
	}

	if (added > 0 || removed > 0)
		owner.luaManagerChanged();

	if (editor != nullptr)
		editor->updateRootItem();

	String message = (added > 0 || removed > 0) ? String() : String("No new script files.\n\n");
	if (added > 0)
		message << "Added: " << added << " method(s) from new files\n";
	if (removed > 0)
		message << "Removed: " << removed << " method(s) whose file is gone\n";
	if (added > 0 || removed > 0)
		message << "\n";

	message << "Folder: " << workspaceInUse.getFullPathName() << "\n"
			<< "Lua files: " << found.size() << ", skipped: " << skipped.size();

	if (skipped.size() > 0)
		message << "\n\nNot added:\n" << skipped.joinIntoString("\n");

	AW::showMessageBox(MessageBoxIconType::InfoIcon, title, message);
}

void CtrlrLuaManager::createLuaStateAudio()
{
	luaStateAudio = luaL_newstate();
	if (luaStateAudio == nullptr)
	{
		_ERR("Failed to create Lua audio state");
		return;
	}

	lua_pushcfunction(luaStateAudio, luaopen_base);
	lua_pushliteral(luaStateAudio, "base");
	lua_call(luaStateAudio, 1, 0);

	lua_pushcfunction(luaStateAudio, luaopen_table);
	lua_pushliteral(luaStateAudio, "table");
	lua_call(luaStateAudio, 1, 0);

	lua_pushcfunction(luaStateAudio, luaopen_string);
	lua_pushliteral(luaStateAudio, "string");
	lua_call(luaStateAudio, 1, 0);

	lua_pushcfunction(luaStateAudio, luaopen_math);
	lua_pushliteral(luaStateAudio, "math");
	lua_call(luaStateAudio, 1, 0);

	lua_pushcfunction(luaStateAudio, luaopen_debug);
	lua_pushliteral(luaStateAudio, "debug");
	lua_call(luaStateAudio, 1, 0);

	lua_pushcfunction(luaStateAudio, luaopen_package);
	lua_pushliteral(luaStateAudio, "package");
	lua_call(luaStateAudio, 1, 0);

	lua_pushcfunction(luaStateAudio, luaopen_bit);
	lua_pushliteral(luaStateAudio, "bit");
	lua_call(luaStateAudio, 1, 0);

	using namespace luabind;
	open(luaStateAudio);
	luabind::bind_class_info(luaStateAudio);
	set_pcall_callback(add_file_and_line);
}

CtrlrLuaMethodManager& CtrlrLuaManager::getMethodManager()
{
	return (*methodManager);
}

void CtrlrLuaManager::wrapUtilities(lua_State* L)
{
	if (methodManager)
	{
		methodManager->wrapUtilities();
	}
}

void CtrlrLuaManager::wrapCore(lua_State* L)
{
	using namespace luabind;

	CtrlrLuaObject::wrapForLua(L);

	module(L)
		[
			class_<CtrlrLuaObjectWrapper>("CtrlrLuaObjectWrapper")
				.def(constructor<luabind::object const&>())
				.def(constructor<>())
				.def("getObject", &CtrlrLuaObjectWrapper::getObject)
		];
}

void CtrlrLuaManager::wrapCtrlrClasses(lua_State* L)
{
	CtrlrValueMap::wrapForLua(L);
	CtrlrModulator::wrapForLua(L);
	CtrlrPanel::wrapForLua(L);
	CtrlrMidiMessage::wrapForLua(L);
	CtrlrLuaUtils::wrapForLua(L);
	CtrlrPanelEditor::wrapForLua(L);
	CtrlrPanelCanvas::wrapForLua(L);
	CtrlrLuaMultiTimer::wrapForLua(L);
	CtrlrPanelResourceManager::wrapForLua(L);
	CtrlrPanelCanvasLayer::wrapForLua(L);
	CtrlrLuaAudioConverter::wrapForLua(L);
	CtrlrLuaBigInteger::wrapForLua(L);
	CtrlrLuaMemoryBlock::wrapForLua(L);
	CtrlrLuaRectangle::wrapForLua(L);
	CtrlrLuaComponentAnimator::wrapForLua(L);
	CtrlrComponent::wrapForLua(L);
	CtrlrMIDIDevice::wrapForLua(L);
	CtrlrMIDIDeviceManager::wrapForLua(L);

	CtrlrCustomComponent::wrapForLua(L);
	CtrlrToggleButton::wrapForLua(L);
	CtrlrButton::wrapForLua(L);
	CtrlrImageButton::wrapForLua(L);
	CtrlrLabel::wrapForLua(L);
	CtrlrLCDLabel::wrapForLua(L);
	CtrlrWaveform::wrapForLua(L);
	CtrlrCombo::wrapForLua(L);
	CtrlrListBox::wrapForLua(L);
	CtrlrFileListBox::wrapForLua(L);
	CtrlrFixedImageSlider::wrapForLua(L);
	CtrlrImageSlider::wrapForLua(L);
	CtrlrFixedSlider::wrapForLua(L);
	CtrlrSlider::wrapForLua(L);
	CtrlrGroup::wrapForLua(L);
}

void CtrlrLuaManager::assignDefaultObjects(lua_State* L)
{
	luabind::globals(L)["panel"] = &owner;
	luabind::globals(L)["utils"] = utils;
	luabind::globals(L)["timer"] = multiTimer;
	luabind::globals(L)["afm"] = luaAudioFormatManager;
	luabind::globals(L)["atc"] = &owner.getCtrlrManagerOwner().getAudioThumbnailCache();
	luabind::globals(L)["converter"] = audioConverter;
	luabind::globals(L)["resources"] = &owner.getResourceManager();
	// Reuse the manager-owned native object (a non-owning pointer, like the globals around it).
	// Do NOT call the static getNativeObject() factory here: it allocates a fresh CtrlrNative on
	// every panel load that nothing frees. The owned instance is set unconditionally in
	// CtrlrManager::initEmbeddedInstance() before any panel's Lua state is assigned.
	luabind::globals(L)["native"] = &owner.getCtrlrManagerOwner().getNativeObject();
	luabind::globals(L)["devices"] = &owner.getCtrlrManagerOwner().getCtrlrMIDIDeviceManager();
}

void CtrlrLuaManager::restoreState(const ValueTree& savedState)
{
	if (savedState.isValid())
	{
		if (savedState.getChildWithName(Ids::luaManagerMethods).isValid())
		{
			methodManager->restoreState(savedState.getChildWithName(Ids::luaManagerMethods));
		}
	}

	methodManager->wrapUtilities();
}

void CtrlrLuaManager::valueTreePropertyChanged(ValueTree& treeWhosePropertyHasChanged, const Identifier& property)
{
}

int func_panic(lua_State* L)
{
	String err;
	err << lua_tostring(L, -1);
	lua_getglobal(L, "ERROR");
	return(0);
}

bool CtrlrLuaManager::runCode(const String& code, const String name)
{
	if (luaState && !isLuaDisabled())
	{
		if (luaL_loadbuffer(luaState, code.toUTF8(), std::strlen(code.toUTF8()), name.isEmpty() ? "_runtime" : name.toUTF8())
			|| lua_pcall(luaState, 0, 0, 0))
		{
			const char* a = lua_tostring(luaState, -1);
			_LERR("ERROR: " + String(a));
			lastError = "ERROR: " + String(a);
			lua_pop(luaState, 1);
			return (false);
		}

		return (true);
	}
	else
	{
		return (false);
	}
}

void CtrlrLuaManager::log(const String& message)
{
	if (CtrlrLog::ctrlrLog != nullptr)
		CtrlrLog::ctrlrLog->logMessage(message, CtrlrLog::Info);
}

CtrlrLuaDebugger& CtrlrLuaManager::getDebugger()
{
	return (*ctrlrLuaDebugger);
}

const bool CtrlrLuaManager::isLuaDisabled()
{
	return ((bool)owner.getCtrlrManagerOwner().getProperty(Ids::ctrlrLuaDisabled));
}

//
void CtrlrPanelCanvas::wrapForLua(lua_State* L)
{
	using namespace luabind;

	module(L)
		[
			class_<CtrlrPanelCanvas, bases<Component> >("CtrlrPanelCanvas")
				.def("getLayerByName", &CtrlrPanelCanvas::getLayerByName)
				.def("getLayer", &CtrlrPanelCanvas::getLayer)
				.def("getLayerFromArray", &CtrlrPanelCanvas::getLayerFromArray)
				.def("getNumLayers", &CtrlrPanelCanvas::getNumLayers)
				.def("getLayerName", &CtrlrPanelCanvas::getLayerName)
				.def("setCustomLookAndFeel", (void (CtrlrPanelCanvas::*)(const luabind::object&)) & CtrlrPanelCanvas::setCustomLookAndFeel)
		];
}

//

/** @brief Move the layer up one step

*/
void CtrlrPanelCanvasLayer::moveUp()
{
	owner.moveLayer(this, true);
}

/** @brief Move the layer down one step

*/
void CtrlrPanelCanvasLayer::moveDown()
{
	owner.moveLayer(this, false);
}

void CtrlrPanelCanvasLayer::wrapForLua(lua_State* L)
{
	using namespace luabind;

	module(L)
		[
			class_<CtrlrPanelCanvasLayer, bases<Component, CtrlrLuaObject> >("CtrlrPanelCanvasLayer")
				.def("moveUp", &CtrlrPanelCanvasLayer::moveUp)
				/*Override setVisble to update Layer Editor visible/hidden status */
				.def("setVisible", (void (CtrlrPanelCanvasLayer::*)(bool)) & CtrlrPanelCanvasLayer::setVisible) // Updated v5.5.34. Thanks to @dnaldoog
				.def("moveDown", &CtrlrPanelCanvasLayer::moveDown)
				.def("setCustomLookAndFeel", (void (CtrlrPanelCanvasLayer::*)(const luabind::object&)) & CtrlrPanelCanvasLayer::setCustomLookAndFeel)
		];
}

//


/** @brief Set a value to a global variables

@param	index	the global variable index 0-16
@param	value	the value of the variable
*/
void CtrlrPanel::setGlobalVariable(const int index, const int value)
{
	if (index >= globalVariables.size() || index < 0)
	{
		// _LERR("CtrlrPanel::setGlobalVariable index out of bounds("+String(index)+")");
		return;
	}

	globalVariables.set(index, value);

	if (index < 64)
	{
		setProperty(Ids::panelGlobalVariables, globalsToString(globalVariables));
	}

	if (luaPanelGlobalChangedCbk && !luaPanelGlobalChangedCbk.wasObjectDeleted())
	{
		if (luaPanelGlobalChangedCbk->isValid())
		{
			getCtrlrLuaManager().getMethodManager().call(luaPanelGlobalChangedCbk, index, value);
		}
	}
}

/** @brief Get the value of a global variable

@param	index	the global variable index 0-16
*/
int CtrlrPanel::getGlobalVariable(const int index)
{
	return (globalVariables[index]);
}

/** @brief Get a modulator by it's index (this is the VST index property)

@param	index	the index of the modulator to fetch
*/
CtrlrModulator* CtrlrPanel::getModulatorByIndex(const int index)
{
	if (ctrlrModulators[index] == nullptr)
	{
		_LERR("CtrlrPanel::getModulatorByIndex failed to fetch modulator index=" + String(index));
		return (owner.getInvalidModulator());
	}

	return (ctrlrModulators[index]);
}

CtrlrComponent* CtrlrPanel::getComponent(const String& modulatorName)
{
	CtrlrModulator* m = getModulator(modulatorName);
	if (m)
	{
		if (m->getComponent())
		{
			return (m->getComponent());
		}
	}

	return (owner.getInvalidModulator()->getComponent());
}

/** @brief Get the amount of modulators in the panel

*/
int CtrlrPanel::getNumModulators()
{
	return (ctrlrModulators.size());
}

luabind::object CtrlrPanel::getModulatorsWithPropertyLua(const String& propertyName, const String& propertyValue)
{
	using namespace luabind;
	object table = newtable(getCtrlrLuaManager().getLuaState());

	for (int i = 0; i < ctrlrModulators.size(); i++)
	{
		if (ctrlrModulators[i]->getProperty(propertyName).toString() == propertyValue)
		{
			table[i + 1] = ctrlrModulators[i];
		}
	}

	return (table);
}

/** @brief Get a a modulator with a specified property set to a specified value

@param	propertyName	the property name to look for
@param	propertyValue	value (string) of the property
*/
CtrlrModulator* CtrlrPanel::getModulatorWithProperty(const String& propertyName, const String& propertyValue)
{
	if (propertyName.length() > 512 || propertyValue.length() > 512)
	{
		_WRN("CtrlrPanel::getModulatorWithProperty looks like the propertyName or the propertyValue are longer then 512 bytes, that might indicate a bad call");
	}

	Array <CtrlrModulator*> ret = getModulatorsWithProperty(propertyName, propertyValue);

	if (ret.size() == 0)
	{
		return (owner.getInvalidModulator());
	}
	else
	{
		return (ret[0]);
	}
}

/** @brief Get a a modulator with a specified property set to a specified value

@param	propertyName	the property name to look for
@param	propertyValue	value (numeric) of the property
*/
CtrlrModulator* CtrlrPanel::getModulatorWithProperty(const String& propertyName, const int propertyValue)
{
	if (propertyName.length() > 512)
	{
		_WRN("CtrlrPanel::getModulatorWithProperty looks like the propertyName is longer then 512 bytes, that might indicate a bad call");
	}

	Array <CtrlrModulator*> ret = getModulatorsWithProperty(propertyName, propertyValue);

	if (ret.size() == 0)
	{
		return (owner.getInvalidModulator());
	}
	else
	{
		return (ret[0]);
	}
}

/** @brief Get a list of modulators using a wildcard applied to their names

@param	wildcardMatch	the wildcard to use
@param	ignoreCase		ignore case when matching
*/
luabind::object CtrlrPanel::getModulatorsWildcardLua(const String& wildcardMatch, const bool ignoreCase)
{
	using namespace luabind;
	object table = newtable(getCtrlrLuaManager().getLuaState());

	for (int i = 0; i < ctrlrModulators.size(); i++)
	{
		if (ctrlrModulators[i]->getName().matchesWildcard(wildcardMatch, ignoreCase))
		{
			table[i + 1] = ctrlrModulators[i];
		}
		else
		{
			table[i + 1] = 0;
		}
	}

	return (table);
}

luabind::object CtrlrPanel::getModulatorsWildcardLua(const String& wildcardMatch, const String& propertyToMatch, const bool ignoreCase)
{
	using namespace luabind;
	object table = newtable(getCtrlrLuaManager().getLuaState());

	for (int i = 0; i < ctrlrModulators.size(); i++)
	{
		if (ctrlrModulators[i]->getProperty(propertyToMatch).toString().matchesWildcard(wildcardMatch, ignoreCase))
		{
			table[i + 1] = ctrlrModulators[i];
		}
		else
		{
			table[i + 1] = 0;
		}
	}

	return (table);
}

/** @brief Send a midi message

@param	midiMessage the midi message to send
*/
void CtrlrPanel::sendMidiNow(CtrlrMidiMessage& midiMessage)
{
	sendMidi(midiMessage, 0);
}

/** @brief Get a component as a Waveform component

@param	The name of the component to find
@return	If the component is found and is a Waveform component it is returned, otherwise null
*/

CtrlrWaveform* CtrlrPanel::getWaveformComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);
	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrWaveform*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrLabel* CtrlrPanel::getLabelComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);
	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrLabel*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrLCDLabel* CtrlrPanel::getLCDLabelComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);
	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrLCDLabel*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrToggleButton* CtrlrPanel::getToggleButtonComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);
	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrToggleButton*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrButton* CtrlrPanel::getButtonComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);
	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrButton*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrImageButton* CtrlrPanel::getImageButtonComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);
	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrImageButton*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrCombo* CtrlrPanel::getComboComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);
	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrCombo*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrListBox* CtrlrPanel::getListBoxComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);

	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrListBox*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrFileListBox* CtrlrPanel::getFileListBoxComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);

	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrFileListBox*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrSlider* CtrlrPanel::getSliderComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);

	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrSlider*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrImageSlider* CtrlrPanel::getImageSliderComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);

	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrImageSlider*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrFixedSlider* CtrlrPanel::getFixedSliderComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);

	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrFixedSlider*>(m->getComponent()));
		}
	}
	return (nullptr);
}

CtrlrFixedImageSlider* CtrlrPanel::getFixedImageSliderComponent(const String& componentName)
{
	CtrlrModulator* m = getModulator(componentName);

	if (m)
	{
		if (m->getComponent())
		{
			return (dynamic_cast<CtrlrFixedImageSlider*>(m->getComponent()));
		}
	}
	return (nullptr);
}

LMemoryBlock CtrlrPanel::getModulatorValuesAsData(const String& propertyToIndexBy,
	const CtrlrByteEncoding byteEncoding,
	const int bytesPerValue,
	const bool useMappedValues)
{
	int maxIndex = -1;
	for (int i = 0; i < getNumModulators(); i++)
	{
		CtrlrModulator* mod = getModulatorByIndex(i);
		if (mod->hasProperty(propertyToIndexBy))
		{
			const var propertyValue = mod->getProperty(propertyToIndexBy);
			const String strValue = propertyValue.toString().trim();

			// Check if property is a valid non-negative integer
			if (!strValue.isEmpty() && strValue.containsOnly("0123456789"))
			{
				const int index = strValue.getIntValue();
				if (index > maxIndex)
					maxIndex = index;
			}
		}
	}

	if (maxIndex < 0)
	{
		return MemoryBlock();
	}

	MemoryBlock modulatorData((maxIndex + 1) * bytesPerValue, true);
	uint32 modulatorValue;

	for (int i = 0; i < getNumModulators(); i++)
	{
		CtrlrModulator* mod = getModulatorByIndex(i);
		if (mod->hasProperty(propertyToIndexBy))
		{
			const var propertyValue = mod->getProperty(propertyToIndexBy);
			const String strValue = propertyValue.toString().trim();

			if (!strValue.isEmpty() && strValue.containsOnly("0123456789"))
			{
				const int index = strValue.getIntValue();
				if (index >= 0 && index <= maxIndex)
				{
					if (useMappedValues)
						modulatorValue = mod->getValueMapped();
					else
						modulatorValue = mod->getValueNonMapped();

					switch (byteEncoding)
					{
					case EncodeNormal:
						if (bytesPerValue == 1)
							modulatorData[index] = (uint8)modulatorValue;
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeMSBFirst:
						if (bytesPerValue == 2)
						{
							uint8 msb = (modulatorValue >> 7) & 0x7F;
							uint8 lsb = modulatorValue & 0x7F;
							modulatorData[index * 2] = msb;
							modulatorData[index * 2 + 1] = lsb;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeLSBFirst:
						if (bytesPerValue == 2)
						{
							uint8 msb = (modulatorValue >> 7) & 0x7F;
							uint8 lsb = modulatorValue & 0x7F;
							modulatorData[index * 2] = lsb;
							modulatorData[index * 2 + 1] = msb;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeNibbleMsbFirst:
						if (bytesPerValue == 2)
						{
							uint8 msbNibble = (modulatorValue >> 4) & 0x0F;
							uint8 lsbNibble = modulatorValue & 0x0F;
							modulatorData[index * 2] = msbNibble;
							modulatorData[index * 2 + 1] = lsbNibble;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeNibbleLsbFirst:
						if (bytesPerValue == 2)
						{
							uint8 msbNibble = (modulatorValue >> 4) & 0x0F;
							uint8 lsbNibble = modulatorValue & 0x0F;
							modulatorData[index * 2] = lsbNibble;
							modulatorData[index * 2 + 1] = msbNibble;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeSignedNibbleMsbFirst:
						if (bytesPerValue == 2)
						{
							int8 signedValue = (int8)modulatorValue;
							uint8 unsignedByte = (uint8)signedValue;
							uint8 msbNibble = (unsignedByte >> 4) & 0x0F;
							uint8 lsbNibble = unsignedByte & 0x0F;
							modulatorData[index * 2] = msbNibble;
							modulatorData[index * 2 + 1] = lsbNibble;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeSignedNibbleLsbFirst:
						if (bytesPerValue == 2)
						{
							int8 signedValue = (int8)modulatorValue;
							uint8 unsignedByte = (uint8)signedValue;
							uint8 msbNibble = (unsignedByte >> 4) & 0x0F;
							uint8 lsbNibble = unsignedByte & 0x0F;
							modulatorData[index * 2] = lsbNibble;
							modulatorData[index * 2 + 1] = msbNibble;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
                    
					case Encode16bitLsbFirst:
						if (bytesPerValue == 4)
						{
							uint8 nibble0 = modulatorValue & 0x0F;           // bits 0-3
							uint8 nibble1 = (modulatorValue >> 4) & 0x0F;    // bits 4-7
							uint8 nibble2 = (modulatorValue >> 8) & 0x0F;    // bits 8-11
							uint8 nibble3 = (modulatorValue >> 12) & 0x0F;   // bits 12-15
							
							modulatorData[index * 4] = nibble0;
							modulatorData[index * 4 + 1] = nibble1;
							modulatorData[index * 4 + 2] = nibble2;
							modulatorData[index * 4 + 3] = nibble3;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
					
					case Encode16bitMsbFirst:
						if (bytesPerValue == 4)
						{
							uint8 nibble3 = (modulatorValue >> 12) & 0x0F;   // bits 12-15
							uint8 nibble2 = (modulatorValue >> 8) & 0x0F;    // bits 8-11
							uint8 nibble1 = (modulatorValue >> 4) & 0x0F;    // bits 4-7
							uint8 nibble0 = modulatorValue & 0x0F;           // bits 0-3
							
							modulatorData[index * 4] = nibble3;
							modulatorData[index * 4 + 1] = nibble2;
							modulatorData[index * 4 + 2] = nibble1;
							modulatorData[index * 4 + 3] = nibble0;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
					}
				}
			}
		}
	}

	return (modulatorData);
}

/** @brief Get modulator values as raw data */

LMemoryBlock CtrlrPanel::getModulatorValuesAsData(const String& propertyToIndexBy,
	const CtrlrByteEncoding byteEncoding,
	const int propertyValueStart,
	const int howMany,
	const int bytesPerValue,
	const bool useMappedValues)
{
	MemoryBlock modulatorData(howMany * bytesPerValue, true);
	uint32 modulatorValue;

	for (int i = 0; i < getNumModulators(); i++)
	{
		CtrlrModulator* mod = getModulatorByIndex(i);
		if (mod->hasProperty(propertyToIndexBy))
		{
			const var propertyValue = mod->getProperty(propertyToIndexBy);
			const String strValue = propertyValue.toString().trim();

			if (!strValue.isEmpty() && strValue.containsOnly("0123456789"))
			{
				const int index = strValue.getIntValue();
				if (index >= propertyValueStart && index < propertyValueStart + howMany)
				{
					if (useMappedValues)
						modulatorValue = mod->getValueMapped();
					else
						modulatorValue = mod->getValueNonMapped();

					const int relativeIndex = index - propertyValueStart;

					switch (byteEncoding)
					{
					case EncodeNormal:
						if (bytesPerValue == 1)
							modulatorData[relativeIndex] = (uint8)modulatorValue;
						else
							modulatorData.setBitRange(relativeIndex * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeMSBFirst:
						if (bytesPerValue == 2)
						{
							uint8 msb = (modulatorValue >> 7) & 0x7F;
							uint8 lsb = modulatorValue & 0x7F;
							modulatorData[relativeIndex * 2] = msb;
							modulatorData[relativeIndex * 2 + 1] = lsb;
						}
						else
							modulatorData.setBitRange(relativeIndex * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeLSBFirst:
						if (bytesPerValue == 2)
						{
							uint8 msb = (modulatorValue >> 7) & 0x7F;
							uint8 lsb = modulatorValue & 0x7F;
							modulatorData[relativeIndex * 2] = lsb;
							modulatorData[relativeIndex * 2 + 1] = msb;
						}
						else
							modulatorData.setBitRange(relativeIndex * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeNibbleMsbFirst:
						if (bytesPerValue == 2)
						{
							uint8 msbNibble = (modulatorValue >> 4) & 0x0F;
							uint8 lsbNibble = modulatorValue & 0x0F;
							modulatorData[relativeIndex * 2] = msbNibble;
							modulatorData[relativeIndex * 2 + 1] = lsbNibble;
						}
						else
							modulatorData.setBitRange(relativeIndex * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeNibbleLsbFirst:
						if (bytesPerValue == 2)
						{
							uint8 msbNibble = (modulatorValue >> 4) & 0x0F;
							uint8 lsbNibble = modulatorValue & 0x0F;
							modulatorData[relativeIndex * 2] = lsbNibble;
							modulatorData[relativeIndex * 2 + 1] = msbNibble;
						}
						else
							modulatorData.setBitRange(relativeIndex * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeSignedNibbleMsbFirst:
						if (bytesPerValue == 2)
						{
							int8 signedValue = (int8)modulatorValue;
							uint8 unsignedByte = (uint8)signedValue;
							uint8 msbNibble = (unsignedByte >> 4) & 0x0F;
							uint8 lsbNibble = unsignedByte & 0x0F;
							modulatorData[relativeIndex * 2] = msbNibble;
							modulatorData[relativeIndex * 2 + 1] = lsbNibble;
						}
						else
							modulatorData.setBitRange(relativeIndex * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeSignedNibbleLsbFirst:
						if (bytesPerValue == 2)
						{
							int8 signedValue = (int8)modulatorValue;
							uint8 unsignedByte = (uint8)signedValue;
							uint8 msbNibble = (unsignedByte >> 4) & 0x0F;
							uint8 lsbNibble = unsignedByte & 0x0F;
							modulatorData[relativeIndex * 2] = lsbNibble;
							modulatorData[relativeIndex * 2 + 1] = msbNibble;
						}
						else
							modulatorData.setBitRange(relativeIndex * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
					
					case Encode16bitLsbFirst:
						if (bytesPerValue == 4)
						{
							uint8 nibble0 = modulatorValue & 0x0F;           // bits 0-3
							uint8 nibble1 = (modulatorValue >> 4) & 0x0F;    // bits 4-7
							uint8 nibble2 = (modulatorValue >> 8) & 0x0F;    // bits 8-11
							uint8 nibble3 = (modulatorValue >> 12) & 0x0F;   // bits 12-15
							
							modulatorData[index * 4] = nibble0;
							modulatorData[index * 4 + 1] = nibble1;
							modulatorData[index * 4 + 2] = nibble2;
							modulatorData[index * 4 + 3] = nibble3;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
						
					case Encode16bitMsbFirst:
						if (bytesPerValue == 4)
						{
							uint8 nibble3 = (modulatorValue >> 12) & 0x0F;   // bits 12-15
							uint8 nibble2 = (modulatorValue >> 8) & 0x0F;    // bits 8-11
							uint8 nibble1 = (modulatorValue >> 4) & 0x0F;    // bits 4-7
							uint8 nibble0 = modulatorValue & 0x0F;           // bits 0-3
							
							modulatorData[index * 4] = nibble3;
							modulatorData[index * 4 + 1] = nibble2;
							modulatorData[index * 4 + 2] = nibble1;
							modulatorData[index * 4 + 3] = nibble0;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
					}
				}
			}
		}
	}

	return (modulatorData);
}

LMemoryBlock CtrlrPanel::getModulatorValuesAsData(const ValueTree& programTree,
	const String& propertyToIndexBy,
	const CtrlrByteEncoding byteEncoding,
	const int bytesPerValue,
	const bool useMappedValues)
{
	int maxIndex = -1;
	for (int i = 0; i < getNumModulators(); i++)
	{
		CtrlrModulator* mod = getModulatorByIndex(i);
		if (mod->hasProperty(propertyToIndexBy))
		{
			const var propertyValue = mod->getProperty(propertyToIndexBy);
			const String strValue = propertyValue.toString().trim();

			if (!strValue.isEmpty() && strValue.containsOnly("0123456789"))
			{
				const int index = strValue.getIntValue();
				if (index > maxIndex)
					maxIndex = index;
			}
		}
	}

	if (maxIndex < 0)
	{
		return MemoryBlock();
	}

	MemoryBlock modulatorData((maxIndex + 1) * bytesPerValue, true);
	uint32 modulatorValue;

	for (int i = 0; i < getNumModulators(); i++)
	{
		CtrlrModulator* mod = getModulatorByIndex(i);
		if (mod->hasProperty(propertyToIndexBy))
		{
			const var propertyValue = mod->getProperty(propertyToIndexBy);
			const String strValue = propertyValue.toString().trim();

			if (!strValue.isEmpty() && strValue.containsOnly("0123456789"))
			{
				const int index = strValue.getIntValue();
				if (index >= 0 && index <= maxIndex)
				{
					if (useMappedValues)
						modulatorValue = mod->getValueMapped();
					else
						modulatorValue = mod->getValueNonMapped();

					switch (byteEncoding)
					{
					case EncodeNormal:
						if (bytesPerValue == 1)
							modulatorData[index] = (uint8)modulatorValue;
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeMSBFirst:
						if (bytesPerValue == 2)
						{
							uint8 msb = (modulatorValue >> 7) & 0x7F;
							uint8 lsb = modulatorValue & 0x7F;
							modulatorData[index * 2] = msb;
							modulatorData[index * 2 + 1] = lsb;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeLSBFirst:
						if (bytesPerValue == 2)
						{
							uint8 msb = (modulatorValue >> 7) & 0x7F;
							uint8 lsb = modulatorValue & 0x7F;
							modulatorData[index * 2] = lsb;
							modulatorData[index * 2 + 1] = msb;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeNibbleMsbFirst:
						if (bytesPerValue == 2)
						{
							uint8 msbNibble = (modulatorValue >> 4) & 0x0F;
							uint8 lsbNibble = modulatorValue & 0x0F;
							modulatorData[index * 2] = msbNibble;
							modulatorData[index * 2 + 1] = lsbNibble;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeNibbleLsbFirst:
						if (bytesPerValue == 2)
						{
							uint8 msbNibble = (modulatorValue >> 4) & 0x0F;
							uint8 lsbNibble = modulatorValue & 0x0F;
							modulatorData[index * 2] = lsbNibble;
							modulatorData[index * 2 + 1] = msbNibble;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeSignedNibbleMsbFirst:
						if (bytesPerValue == 2)
						{
							int8 signedValue = (int8)modulatorValue;
							uint8 unsignedByte = (uint8)signedValue;
							uint8 msbNibble = (unsignedByte >> 4) & 0x0F;
							uint8 lsbNibble = unsignedByte & 0x0F;
							modulatorData[index * 2] = msbNibble;
							modulatorData[index * 2 + 1] = lsbNibble;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;

					case EncodeSignedNibbleLsbFirst:
						if (bytesPerValue == 2)
						{
							int8 signedValue = (int8)modulatorValue;
							uint8 unsignedByte = (uint8)signedValue;
							uint8 msbNibble = (unsignedByte >> 4) & 0x0F;
							uint8 lsbNibble = unsignedByte & 0x0F;
							modulatorData[index * 2] = lsbNibble;
							modulatorData[index * 2 + 1] = msbNibble;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
							
					case Encode16bitLsbFirst:
						if (bytesPerValue == 4)
						{
							uint8 nibble0 = modulatorValue & 0x0F;           // bits 0-3
							uint8 nibble1 = (modulatorValue >> 4) & 0x0F;    // bits 4-7
							uint8 nibble2 = (modulatorValue >> 8) & 0x0F;    // bits 8-11
							uint8 nibble3 = (modulatorValue >> 12) & 0x0F;   // bits 12-15
							
							modulatorData[index * 4] = nibble0;
							modulatorData[index * 4 + 1] = nibble1;
							modulatorData[index * 4 + 2] = nibble2;
							modulatorData[index * 4 + 3] = nibble3;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
						
					case Encode16bitMsbFirst:
						if (bytesPerValue == 4)
						{
							uint8 nibble3 = (modulatorValue >> 12) & 0x0F;   // bits 12-15
							uint8 nibble2 = (modulatorValue >> 8) & 0x0F;    // bits 8-11
							uint8 nibble1 = (modulatorValue >> 4) & 0x0F;    // bits 4-7
							uint8 nibble0 = modulatorValue & 0x0F;           // bits 0-3
							
							modulatorData[index * 4] = nibble3;
							modulatorData[index * 4 + 1] = nibble2;
							modulatorData[index * 4 + 2] = nibble1;
							modulatorData[index * 4 + 3] = nibble0;
						}
						else
							modulatorData.setBitRange(index * (bytesPerValue * 8), bytesPerValue * 8, modulatorValue);
						break;
					}
				}
			}
		}
	}

	return (modulatorData);
}

void CtrlrPanel::setModulatorValuesFromData(const MemoryBlock& dataSource,
	const String& propertyToIndexBy,
	const CtrlrByteEncoding byteEncoding,
	int propertyOffset,
	int bytesPerValue,
	const bool useMappedValues)
{
	// propertyOffset is the byte position where data starts (header size)
	// If negative, treat absolute value as header size, modulators start at index 0
	// If positive, data starts at byte 0, modulators start at propertyOffset

	int dataStartByte;
	int modulatorStartIndex;

	if (propertyOffset < 0)
	{
		// Negative: skip this many header bytes, modulators start at 0
		dataStartByte = -propertyOffset;
		modulatorStartIndex = 0;
	}
	else
	{
		// Positive: data starts at byte 0, modulator indices start at propertyOffset
		dataStartByte = 0;
		modulatorStartIndex = propertyOffset;
	}

	const int availableBytes = (int)dataSource.getSize() - dataStartByte;
	if (availableBytes <= 0)
		return;

	const int numValues = availableBytes / bytesPerValue;

	for (int i = 0; i < numValues; i++)
	{
		const int dataIndex = dataStartByte + (i * bytesPerValue);
		const int targetIndex = modulatorStartIndex + i;

		const String targetIndexStr(targetIndex);
		CtrlrModulator* m = getModulatorWithProperty(propertyToIndexBy, targetIndexStr);

		if (m && !m->isStatic())
		{
			if (m->hasProperty(propertyToIndexBy))
			{
				const var propertyValue = m->getProperty(propertyToIndexBy);
				const String strValue = propertyValue.toString().trim();
				if (strValue.isEmpty() || !strValue.containsOnly("0123456789"))
					continue;
			}

			int decodedValue = 0;

			switch (byteEncoding)
			{
			case EncodeNormal:
				if (bytesPerValue == 1)
					decodedValue = dataSource[dataIndex];
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;

			case EncodeMSBFirst:
				if (bytesPerValue == 2)
				{
					uint8 msb = dataSource[dataIndex];
					uint8 lsb = dataSource[dataIndex + 1];
					decodedValue = ((msb & 0x7F) << 7) | (lsb & 0x7F);
				}
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;

			case EncodeLSBFirst:
				if (bytesPerValue == 2)
				{
					uint8 lsb = dataSource[dataIndex];
					uint8 msb = dataSource[dataIndex + 1];
					decodedValue = ((msb & 0x7F) << 7) | (lsb & 0x7F);
				}
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;

			case EncodeNibbleMsbFirst:
				if (bytesPerValue == 2)
				{
					uint8 msbNibble = dataSource[dataIndex];
					uint8 lsbNibble = dataSource[dataIndex + 1];
					decodedValue = ((msbNibble & 0x0F) << 4) | (lsbNibble & 0x0F);
				}
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;

			case EncodeNibbleLsbFirst:
				if (bytesPerValue == 2)
				{
					uint8 lsbNibble = dataSource[dataIndex];
					uint8 msbNibble = dataSource[dataIndex + 1];
					decodedValue = ((msbNibble & 0x0F) << 4) | (lsbNibble & 0x0F);
				}
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;

			case EncodeSignedNibbleMsbFirst:
				if (bytesPerValue == 2)
				{
					uint8 msbNibble = dataSource[dataIndex];
					uint8 lsbNibble = dataSource[dataIndex + 1];
					uint8 unsignedByte = ((msbNibble & 0x0F) << 4) | (lsbNibble & 0x0F);
					int8 signedValue = (int8)unsignedByte;
					decodedValue = (int)signedValue;
				}
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;

			case EncodeSignedNibbleLsbFirst:
				if (bytesPerValue == 2)
				{
					uint8 lsbNibble = dataSource[dataIndex];
					uint8 msbNibble = dataSource[dataIndex + 1];
					uint8 unsignedByte = ((msbNibble & 0x0F) << 4) | (lsbNibble & 0x0F);
					int8 signedValue = (int8)unsignedByte;
					decodedValue = (int)signedValue;
				}
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;
					
			case Encode16bitMsbFirst:
				if (bytesPerValue == 4)
				{
					uint8 nibble3 = dataSource[dataIndex];
					uint8 nibble2 = dataSource[dataIndex + 1];
					uint8 nibble1 = dataSource[dataIndex + 2];
					uint8 nibble0 = dataSource[dataIndex + 3];
					decodedValue = ((nibble3 & 0x0F) << 12) | ((nibble2 & 0x0F) << 8) | ((nibble1 & 0x0F) << 4) | (nibble0 & 0x0F);
				}
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;
				
			case Encode16bitLsbFirst:
				if (bytesPerValue == 4)
				{
					uint8 nibble0 = dataSource[dataIndex];
					uint8 nibble1 = dataSource[dataIndex + 1];
					uint8 nibble2 = dataSource[dataIndex + 2];
					uint8 nibble3 = dataSource[dataIndex + 3];
					decodedValue = ((nibble3 & 0x0F) << 12) | ((nibble2 & 0x0F) << 8) | ((nibble1 & 0x0F) << 4) | (nibble0 & 0x0F);
				}
				else
					decodedValue = dataSource.getBitRange(dataIndex * 8, bytesPerValue * 8);
				break;
			}

			if (useMappedValues)
				m->setValueMapped(decodedValue, false, true);
			else
				m->setValueNonMapped(decodedValue, false, true);
		}
	}
}

// Helper to allow Lua to send raw hex strings directly. Added v5.6.35.
void sendMidiMessageNow_String(CtrlrPanel* panel, std::string hexData)
{
    if (panel)
    {
        // 1. Convert std::string to juce::String
        String juceHex(hexData);

        // 2. Create the MIDI message object using the String constructor
        CtrlrMidiMessage msg(juceHex);
        
        // 3. Pass the object to the panel
        panel->sendMidiNow(msg);
    }
}

std::string CtrlrMidiMessage_toString(CtrlrMidiMessage* msg) // Added v5.6.35.
{
    if (msg) {
        return msg->toString().toStdString();
    }
    return std::string();
}

void CtrlrPanel::wrapForLua(lua_State* L)
{
	using namespace luabind;

	module(L)
		[
			class_<CtrlrPanel, CtrlrLuaObject>("CtrlrPanel")
				.def("getModulatorByName", (CtrlrModulator * (CtrlrPanel::*)(const String&) const) & CtrlrPanel::getModulator)
				.def("getModulator", (CtrlrModulator * (CtrlrPanel::*)(const String&) const) & CtrlrPanel::getModulator)
				.def("getModulatorByIndex", &CtrlrPanel::getModulatorByIndex)
				.def("getNumModulators", &CtrlrPanel::getNumModulators)
				.def("savePatchToJSON", &CtrlrPanel::savePatchToJSON) // Added v8.0.100. From John Goodland's v8.62
				.def("loadPatchFromJSON", &CtrlrPanel::loadPatchFromJSON)
				.def("sendMidiMessageNow", (void (CtrlrPanel::*)(CtrlrMidiMessage&)) & CtrlrPanel::sendMidiNow) // 1. The Original (Object-based)
				.def("sendMidiMessageNow", &::sendMidiMessageNow_String) // 2. Add String Support (For "B0 0C 40" style)
				.def("sendMidi", (void (CtrlrPanel::*)(CtrlrMidiMessage&, double)) & CtrlrPanel::sendMidi)
				.def("sendMidi", (void (CtrlrPanel::*)(const MidiMessage&, double)) & CtrlrPanel::sendMidi)
				.def("sendMidi", (void (CtrlrPanel::*)(const MidiBuffer&, double)) & CtrlrPanel::sendMidi)
				.def("getPanelEditor", &CtrlrPanel::getPanelEditor)
				.def("isLoading", &CtrlrPanel::isLoading)
				.def("getRestoreState", &CtrlrPanel::getRestoreState)
				.def("getBootstrapState", &CtrlrPanel::getBootstrapState)
				.def("isWaylandSession", +[](const CtrlrPanel &) { return CtrlrManager::isWaylandSession(); })
				.def("isRestoring", &CtrlrPanel::getRestoreState)
				.def("setRestoreState", &CtrlrPanel::setRestoreState)
				.def("setProgramState", &CtrlrPanel::setProgramState)
				.def("getProgramState", &CtrlrPanel::getProgramState)
				.def("getComponent", &CtrlrPanel::getComponent)
				.def("getGlobalVariable", &CtrlrPanel::getGlobalVariable)
				.def("setGlobalVariable", &CtrlrPanel::setGlobalVariable)
				.def("getCanvas", &CtrlrPanel::getCanvas)
				.def("getWaveformComponent", &CtrlrPanel::getWaveformComponent)
				.def("getWaveform", &CtrlrPanel::getWaveformComponent)
				.def("getLabelComponent", &CtrlrPanel::getLabelComponent)
				.def("getLabel", &CtrlrPanel::getLabelComponent)
				.def("getLCDLabelComponent", &CtrlrPanel::getLCDLabelComponent)
				.def("getLCDLabel", &CtrlrPanel::getLCDLabelComponent)
				.def("getToggleButtonComponent", &CtrlrPanel::getToggleButtonComponent)
				.def("getToggleButton", &CtrlrPanel::getToggleButtonComponent)
				.def("getImageButtonComponent", &CtrlrPanel::getImageButtonComponent)
				.def("getImageButton", &CtrlrPanel::getImageButtonComponent)
				.def("getButtonComponent", &CtrlrPanel::getButtonComponent)
				.def("getButton", &CtrlrPanel::getButtonComponent)
				.def("getComboComponent", &CtrlrPanel::getComboComponent)
				.def("getCombo", &CtrlrPanel::getComboComponent)
				.def("getListBoxComponent", &CtrlrPanel::getListBoxComponent)
				.def("getListBox", &CtrlrPanel::getListBoxComponent)
				.def("getFileListBoxComponent", &CtrlrPanel::getFileListBoxComponent)
				.def("getFileListBox", &CtrlrPanel::getFileListBoxComponent)
				.def("getSliderComponent", &CtrlrPanel::getSliderComponent)
				.def("getSlider", &CtrlrPanel::getSliderComponent)
				.def("getFixedImageSliderComponent", &CtrlrPanel::getFixedImageSliderComponent)
				.def("getFixedImageSlider", &CtrlrPanel::getFixedImageSliderComponent)
				.def("getFixedSliderComponent", &CtrlrPanel::getFixedSliderComponent)
				.def("getFixedSlider", &CtrlrPanel::getFixedSliderComponent)
				.def("getImageSliderComponent", &CtrlrPanel::getImageSliderComponent)
				.def("getImageSlider", &CtrlrPanel::getImageSliderComponent)
				.def("getModulatorWithProperty", (CtrlrModulator * (CtrlrPanel::*)(const String&, const int)) & CtrlrPanel::getModulatorWithProperty)
				.def("getModulatorWithProperty", (CtrlrModulator * (CtrlrPanel::*)(const String&, const String&)) & CtrlrPanel::getModulatorWithProperty)
				.def("getModulatorsWithProperty", &CtrlrPanel::getModulatorsWithPropertyLua)
				.def("getModulatorsWildcard", (luabind::object(CtrlrPanel::*)(const String&, const bool)) & CtrlrPanel::getModulatorsWildcardLua)
				.def("getModulatorsWildcard", (luabind::object(CtrlrPanel::*)(const String&, const String&, const bool)) & CtrlrPanel::getModulatorsWildcardLua)
				.def("getInputComparator", &CtrlrPanel::getInputComparator)
				.def("getModulatorValuesAsData", (LMemoryBlock(CtrlrPanel::*)(const String&, const CtrlrByteEncoding, const int, const bool)) & CtrlrPanel::getModulatorValuesAsData)
				.def("getModulatorValuesAsData", (LMemoryBlock(CtrlrPanel::*)(const ValueTree&, const String&, const CtrlrByteEncoding, const int, const bool)) & CtrlrPanel::getModulatorValuesAsData)
				.def("getModulatorValuesAsData", (LMemoryBlock(CtrlrPanel::*)(const String&, const CtrlrByteEncoding, const int, const int, const int, const bool)) & CtrlrPanel::getModulatorValuesAsData)
				.def("setModulatorValuesFromData", &CtrlrPanel::setModulatorValuesFromData)
				.def("dumpDebugData", &CtrlrPanel::dumpDebugData)
				.enum_("CtrlrPanelFileType")
				[
					value("PanelFileXML", 0),
					value("PanelFileXMLCompressed", 1),
					value("PanelFileBinary", 2),
					value("PanelFileBinaryCompressed", 3),
					value("PanelFileExport", 4)
				]
			.enum_("CtrlrNotificationType")
				[
					value("NotifySuccess", (uint8)NotifySuccess),
					value("NotifyFailure", (uint8)NotifyFailure),
					value("NotifyInformation", (uint8)NotifyInformation),
					value("NotifyWarning", (uint8)NotifyWarning)
				]
				.enum_("CtrlrByteEncoding")
				[
					value("EncodeNormal", EncodeNormal),
					value("Encode7bitMSBFirst", EncodeMSBFirst),
					value("Encode7bitLSBFirst", EncodeLSBFirst),
					value("EncodeMSBFirst", EncodeMSBFirst),
					value("EncodeLSBFirst", EncodeLSBFirst),
					value("Encode4bitMsbFirst", EncodeNibbleMsbFirst),
					value("Encode4bitLsbFirst", EncodeNibbleLsbFirst),
					value("EncodeMsbFirst", EncodeNibbleMsbFirst),
					value("EncodeLsbFirst", EncodeNibbleLsbFirst),
					value("EncodeNibbleMsbFirst", EncodeNibbleMsbFirst),
					value("EncodeNibbleLsbFirst", EncodeNibbleLsbFirst),
					value("EncodeSignedNibbleMsbFirst", EncodeSignedNibbleMsbFirst),
					value("EncodeSignedNibbleLsbFirst", EncodeSignedNibbleLsbFirst),
					value("Encode16bitLsbFirst", Encode16bitLsbFirst),
					value("Encode16bitMsbFirst", Encode16bitMsbFirst)
				]
			.enum_("CtrlrByteSplit")
				[
					value("SplitNone", (uint8)SplitNone),
					value("Split4Bits", (uint8)Split4Bits),
					value("Split7Bits", (uint8)Split7Bits),
					value("Split8Bits", (uint8)Split8Bits)
				]
				.enum_("CtrlrInstance")
				[
					value("InstanceSingle", (uint8)InstanceSingle),
					value("InstanceMulti", (uint8)InstanceMulti),
					value("InstanceSingleRestricted", (uint8)InstanceSingleRestricted),
					value("InstanceSingleEngine", (uint8)InstanceSingleEngine),
					value("InstanceMultiEngine", (uint8)InstanceMultiEngine),
					value("InstanceSingleRestrictedEngine", (uint8)InstanceSingleRestrictedEngine)
				]
			];
				
}

//

CtrlrLuaMultiTimer::CtrlrLuaMultiTimer()
{
}

CtrlrLuaMultiTimer::~CtrlrLuaMultiTimer()
{
}

void CtrlrLuaMultiTimer::wrapForLua(lua_State* L)
{
	using namespace luabind;

	module(L)
		[
			class_<CtrlrLuaMultiTimer>("CtrlrLuaMultiTimer")
				.def("setCallback", &CtrlrLuaMultiTimer::setCallback)
				.def("startTimer", &CtrlrLuaMultiTimer::startTimer)
				.def("isRegistered", &CtrlrLuaMultiTimer::isRegistered)
				.def("stopTimer", &CtrlrLuaMultiTimer::stopTimer)
				.def("isTimerRunning", &CtrlrLuaMultiTimer::isTimerRunning)
				.def("getTimerInterval", &CtrlrLuaMultiTimer::getTimerInterval)
		];
}

void CtrlrLuaMultiTimer::setCallback(const int timerId, luabind::object callback)
{
	LuaTimerCallback c;
	c.o = callback;
	c.isValid = true;
	callbacks.set(timerId, c);
}

void CtrlrLuaMultiTimer::startTimer(const int timerId, const int interval)
{
	MultiTimer::startTimer(timerId, interval);
}

void CtrlrLuaMultiTimer::timerCallback(int timerId)
{
	if (callbacks.contains(timerId))
	{
		if (callbacks[timerId].isValid)
		{
			try
			{
				luabind::call_function <void>(callbacks[timerId].o, timerId);
			}
			catch (const luabind::error& e)
			{
				LuaTimerCallback cb = callbacks[timerId];
				cb.isValid = false;

				callbacks.set(timerId, cb);
				const char* a = lua_tostring(e.state(), -1);
				AW::showMessageBox(AlertWindow::WarningIcon, "Timer callback error, timer id that failed was: " + String(timerId), String(e.what()) + "\n" + String(a) + "\n\nCallback disabled");
			}
		}
	}
}

const bool CtrlrLuaMultiTimer::isRegistered(const int timerId)
{
	return (callbacks.contains(timerId));
}

void CtrlrLuaMultiTimer::stopTimer(const int timerId)
{
	MultiTimer::stopTimer(timerId);
}

const bool CtrlrLuaMultiTimer::isTimerRunning(const int timerId)
{
	return (MultiTimer::isTimerRunning(timerId));
}

const int CtrlrLuaMultiTimer::getTimerInterval(const int timerId)
{
	return (MultiTimer::getTimerInterval(timerId));
}

//


void CtrlrModulator::setValue(const int newValue, const bool force)
{
	processor.setValueGeneric(CtrlrModulatorValue(newValue, CtrlrModulatorValue::changedByLua), force, false);
}

/** @brief Set the value of the modulator

@param newValue the new value for the modualtor
*/
void CtrlrModulator::setValue(const int newValue, const bool force, const bool mute)
{
	processor.setValueGeneric(CtrlrModulatorValue(newValue, CtrlrModulatorValue::changedByLua), force, mute);
}

void CtrlrModulator::setValueMapped(const int newValue, const bool force, const bool mute)
{
	processor.setMappedValue(CtrlrModulatorValue(newValue, CtrlrModulatorValue::changedByLua), force, mute);
}

void CtrlrModulator::setValueNonMapped(const int newValue, const bool force, const bool mute)
{
	processor.setValueGeneric(CtrlrModulatorValue(newValue, CtrlrModulatorValue::changedByLua), force, mute);
}

void CtrlrModulator::setModulatorValue(const int newValue, bool vst, bool midi, bool ui)
{
	//processor.setValueGeneric (CtrlrModulatorValue (newValue, CtrlrModulatorValue::changedByLua), true, !midi);
	processor.setValueGeneric(CtrlrModulatorValue(newValue, ui ? CtrlrModulatorValue::changedByProgram : CtrlrModulatorValue::changedByLua), true, !midi); // Added v5.6.31 to help avoid feedback loops between LUA and (delayed) UI commit 6e5a0b2 by midibox
}

double CtrlrModulator::getValueMapped() const // Updated v5.6.32. int to double
{
	return (processor.getValueMapped());
}

int CtrlrModulator::getValueMappedInt() const // Added v5.6.32
{
	int valueMapped = std::floor(processor.getValueMapped());
	return valueMapped;
}

double CtrlrModulator::getValueNonMapped() const // Updated v5.6.32. int to double
{
	return (getModulatorValue());
}

int CtrlrModulator::getValueNonMappedInt() const // Added v5.6.32
{
	int valueNonMappedInt = std::floor(getModulatorValue());
	return valueNonMappedInt;
}

double CtrlrModulator::getMaxMapped() // Updated v5.6.32. int to double
{
	return (processor.getValueMap().getMappedMax());
}

int CtrlrModulator::getMaxMappedInt() // Added v5.6.32
{
	int getMaxMappedInt = std::floor(processor.getValueMap().getMappedMax());
	return getMaxMappedInt;
}

double CtrlrModulator::getMaxNonMapped() // Updated v5.6.32. int to double
{
	return (getMaxModulatorValue());
}

int CtrlrModulator::getMaxNonMappedInt() // Added v5.6.32
{
	int valueMaxNonMappedInt = std::floor(getMaxModulatorValue());
	return valueMaxNonMappedInt;
}

double CtrlrModulator::getMinMapped() // Updated v5.6.32. int to double
{
	return (processor.getValueMap().getMappedMin());
}

int CtrlrModulator::getMinMappedInt() // Added v5.6.32
{
	int getMinMappedInt = std::floor(processor.getValueMap().getMappedMin());
	return getMinMappedInt;
}

double CtrlrModulator::getMinNonMapped() // Updated v5.6.32. int to double
{
	return (getMinModulatorValue());
}

int CtrlrModulator::getMinNonMappedInt() // Added v5.6.32
{
	int valueMinNonMappedInt = std::floor(getMinModulatorValue());
	return valueMinNonMappedInt;
}

void CtrlrModulator::setValueMappedCompat(const int newValue, const bool force)
{
	setValueMapped(newValue, force);
}

void CtrlrModulator::wrapForLua(lua_State* L)
{
	using namespace luabind;

	module(L)
		[
			class_<CtrlrModulator, CtrlrLuaObject>("CtrlrModulator")

				.def("getValue", &CtrlrModulator::getModulatorValue)

				.def("getValueInt", &CtrlrModulator::getModulatorValueInt) // Added v5.6.32.

				.def("setValue", (void (CtrlrModulator::*)(const int, const bool)) & CtrlrModulator::setValue)
				.def("setValue", (void (CtrlrModulator::*)(const int, const bool, const bool)) & CtrlrModulator::setValue)

				.def("setValueMapped", &CtrlrModulator::setValueMapped)
				.def("setValueMapped", &CtrlrModulator::setValueMappedCompat)
				.def("setValueNonMapped", &CtrlrModulator::setValueNonMapped)

				.def("getVstIndex", &CtrlrModulator::getVstIndex)

				.def("getValueMapped", &CtrlrModulator::getValueMapped)
				.def("getValueNonMapped", &CtrlrModulator::getValueNonMapped)

				.def("getModulatorValue", &CtrlrModulator::getModulatorValue)

				.def("getMaxModulatorValue", &CtrlrModulator::getMaxModulatorValue)
				.def("getMinModulatorValue", &CtrlrModulator::getMinModulatorValue)

				.def("getMaxMapped", &CtrlrModulator::getMaxMapped)
				.def("getMaxNonMapped", &CtrlrModulator::getMaxNonMapped)
				.def("getMinMapped", &CtrlrModulator::getMinMapped)
				.def("getMinNonMapped", &CtrlrModulator::getMinNonMapped)

				.def("getValueMappedInt", &CtrlrModulator::getValueMappedInt) // Added v5.6.32.
				.def("getValueNonMappedInt", &CtrlrModulator::getValueNonMappedInt) // Added v5.6.32.

				.def("getModulatorValueInt", &CtrlrModulator::getModulatorValueInt) // Added v5.6.32.

				.def("getMaxModulatorValueInt", &CtrlrModulator::getMaxModulatorValueInt) // Added v5.6.32.
				.def("getMinModulatorValueInt", &CtrlrModulator::getMinModulatorValueInt) // Added v5.6.32.

				.def("getMaxMappedInt", &CtrlrModulator::getMaxMappedInt) // Added v5.6.32.
				.def("getMaxNonMappedInt", &CtrlrModulator::getMaxNonMappedInt) // Added v5.6.32.
				.def("getMinMappedInt", &CtrlrModulator::getMinMappedInt) // Added v5.6.32.
				.def("getMinNonMappedInt", &CtrlrModulator::getMinNonMappedInt) // Added v5.6.32.

				.def("getComponent", &CtrlrModulator::getComponent)
				.def("getRestoreState", &CtrlrModulator::getRestoreState)
				.def("isRestoring", &CtrlrModulator::getRestoreState)
				.def("setRestoreState", &CtrlrModulator::setRestoreState)

				.def("getMidiMessage", (CtrlrMidiMessage & (CtrlrModulator::*)(void)) & CtrlrModulator::getMidiMessagePtr)
				.def("getMidiMessage", (CtrlrMidiMessage & (CtrlrModulator::*)(const CtrlrMIDIDeviceType)) & CtrlrModulator::getMidiMessagePtr)

				.def("getName", &CtrlrModulator::getName)

				.def("setModulatorValue", &CtrlrModulator::setModulatorValue)

				.def("getLuaName", &CtrlrModulator::getName)
				.def("getModulatorName", &CtrlrModulator::getName)

				.enum_("CtrlrModulatorValue")
				[
					value("initialValue", 0),
					value("changedByHost", 1),
					value("changedByMidiIn", 2),
					value("changedByMidiController", 3),
					value("changedByGUI", 4),
					value("changedByLua", 5),
					value("changedByProgram", 6),
					value("changedByLink", 7),
					value("changeByUnknown", 8)
				]
		];

}

//

void CtrlrCustomComponent::wrapForLua(lua_State* L)
{
	using namespace luabind;
	module(L)
		[
			class_<CtrlrCustomComponent, CtrlrComponent>("CtrlrCustomComponent")
				,
				class_<DragAndDropSourceDetails>("DragAndDropSourceDetails")
				.def(constructor<const String&, Component*, int, int>())
				.def(constructor<const String&, Image, int, int>())
				.def(constructor<>())
				.def("getDescription", &DragAndDropSourceDetails::getDescription)
				.def("getSourceComponent", &DragAndDropSourceDetails::getSourceComponent)
				.def("getLocalPositionX", &DragAndDropSourceDetails::getLocalPositionX)
				.def("getLocalPositionY", &DragAndDropSourceDetails::getLocalPositionY)
		];
}

//

void CtrlrPanelEditor::wrapForLua(lua_State* L)
{
	using namespace luabind;

	module(L)
		[
			class_<CtrlrPanelEditor, CtrlrLuaObject>("CtrlrPanelEditor")
				.def("getWidth", &CtrlrPanelEditor::getWidth)
				.def("getHeight", &CtrlrPanelEditor::getHeight)
				.def("getCanvas", &CtrlrPanelEditor::getCanvas)
				.def("getOwner", &CtrlrPanelEditor::getOwner)
		];
}
