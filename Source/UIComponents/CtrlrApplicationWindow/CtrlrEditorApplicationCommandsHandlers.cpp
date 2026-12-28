#include "stdafx.h"
#include "CtrlrEditor.h"
#include "CtrlrLuaManager.h" // Added v5.6.34.
#include "CtrlrAbout.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditor.h" // Added v5.6.34.
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodCodeEditorSettings.h" // Added v5.6.34.
#include "CtrlrWindowManagers/CtrlrDialogWindow.h"
#include "CtrlrMIDI/CtrlrMIDISettingsDialog.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditorCommandIDs.h" // Added v5.6.34.
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrHelpWindow.h"

void CtrlrEditor::performLuaEditorCommand(const int commandID) // Added v5.6.34. Declare the functions to call depending on the LUA method editor menu item selected from the GUI.
{
    _DBG("performLuaEditorCommand called with ID: " + String(commandID));

    if (auto* activePanel = getActivePanel())
    {
        _DBG("getActivePanel() is valid.");
        auto& winManager = activePanel->getPanelWindowManager();

        if (auto* luaMethodEditor = (CtrlrLuaMethodEditor*)winManager.getContent(CtrlrPanelWindowManager::LuaMethodEditor))
        {
            _DBG("luaMethodEditor is valid.");

            if (commandID == LuaMethodEditorCommandIDs::fileSave)
            {
                if (auto* editor = luaMethodEditor->getCurrentEditor())
                    editor->saveDocument();
            }
            else if (commandID == LuaMethodEditorCommandIDs::fileSaveAndCompile)
            {
                if (auto* editor = luaMethodEditor->getCurrentEditor())
                    editor->saveAndCompileDocument();
            }
            else if (commandID == LuaMethodEditorCommandIDs::fileSaveAndCompileAll)
            {
                luaMethodEditor->saveAndCompilAllMethods();
            }
            else if (commandID == LuaMethodEditorCommandIDs::fileCloseCurrentTab)
            {
                luaMethodEditor->closeCurrentTab();
            }
            else if (commandID == LuaMethodEditorCommandIDs::fileCloseAllTabs)
            {
                luaMethodEditor->closeAllTabs();
            }
            else if (commandID == LuaMethodEditorCommandIDs::fileConvertToFiles)
            {
                luaMethodEditor->convertToFiles();
            }
            else if (commandID == LuaMethodEditorCommandIDs::fileClose)
            {
                winManager.toggle(CtrlrPanelWindowManager::LuaMethodEditor, false);
            }
            else if (commandID == LuaMethodEditorCommandIDs::editSearch)
            {
                if (auto* editor = luaMethodEditor->getCurrentEditor())
                {
                    if (auto* codeComponent = editor->getCodeComponent())
                    {
                        codeComponent->showFindPanel(false);
                    }
                }
            }
            else if (commandID == LuaMethodEditorCommandIDs::editFindAndReplace)
            {
                if (auto* editor = luaMethodEditor->getCurrentEditor())
                {
                    if (auto* codeComponent = editor->getCodeComponent())
                    {
                        codeComponent->showFindPanel(true);
                    }
                }
            }
            else if (commandID == LuaMethodEditorCommandIDs::editDebugger)
            {
                luaMethodEditor->getMethodEditArea()->showDebuggerTab();
            }
            else if (commandID == LuaMethodEditorCommandIDs::editConsole)
            {
                luaMethodEditor->getMethodEditArea()->showConsoleTab();
            }
            else if (commandID == LuaMethodEditorCommandIDs::editClearOutput)
            {
                luaMethodEditor->getMethodEditArea()->clearOutputText();
            }
            else if (commandID == LuaMethodEditorCommandIDs::editPreferences)
            {
                auto settings = std::make_unique<CtrlrLuaMethodCodeEditorSettings>(*luaMethodEditor, SharedValues::getSearchTabsValue());
                
                _DBG("Attempting to show modal dialog.");

                // Updated v8.0.100. The window's OK and Apply buttons store the settings. Closing it
                // with X or Escape is Cancel: what was not applied is dropped, so nothing is
                // stored here any more.
                CtrlrDialogWindow::showModalDialogAsync ("Code editor preferences", std::move (settings), false, luaMethodEditor,
                                                         nullptr);
            }
            else if (commandID == LuaMethodEditorCommandIDs::editSingleLineComment)
            {
                if (auto* editor = luaMethodEditor->getCurrentEditor())
                    editor->toggleLineComment();
            }
            else if (commandID == LuaMethodEditorCommandIDs::editMultiLineComment)
            {
                if (auto* editor = luaMethodEditor->getCurrentEditor())
                    editor->toggleLongLineComment();
            }
            else if (commandID == LuaMethodEditorCommandIDs::editDuplicateLine)
            {
                if (auto* editor = luaMethodEditor->getCurrentEditor())
                    editor->duplicateCurrentLine();
            }
            else if (commandID == LuaMethodEditorCommandIDs::editGoToLine)
            {
                if (auto* editor = luaMethodEditor->getCurrentEditor())
                    if (auto* codeComponent = editor->getCodeComponent())
                        codeComponent->showGoTOPanel();
            }
        }
        else
        {
            _DBG("luaMethodEditor is a nullptr.");
        }
    }
    else
    {
        _DBG("activePanel is a nullptr.");
    }
}

bool CtrlrEditor::perform (const InvocationInfo &info) // Updated v5.6.34. Will now perform the different switch case function for all menu including the LUA method editor menu items.
{
    _DBG("perform called with commandID: " + juce::String(info.commandID));
    
    if (Time::getCurrentTime().toMilliseconds() - lastCommandInvocationMillis < 20)
    {
        return (true);
    }

    lastCommandInvocationMillis = Time::getCurrentTime().toMilliseconds();

    // Check for the new Lua editor commands using the corrected range.
    // This is the dispatch point for all the shortcuts we added.
    // Correct range check for the LuaMethodEditorCommandIDs enum
    if (info.commandID >= LuaMethodEditorCommandIDs::fileClose && info.commandID <= LuaMethodEditorCommandIDs::editPreferences)
    {
        performLuaEditorCommand(info.commandID);
        return true;
    }

    // Existing command dispatch logic.
    switch (info.commandID)
    {
        case CtrlrEditor::showKeyboardMappingDialog:
            performShowKeyboardMappingDialog(info.commandID);
            break;

        case CtrlrEditor::showMidiMonitor:
            owner.getWindowManager().toggle(CtrlrManagerWindowManager::MidiMonWindow, true);
            break;

        case CtrlrEditor::showLogViewer:
            owner.getWindowManager().toggle(CtrlrManagerWindowManager::LogViewer, true);
            break;

        case CtrlrEditor::showMidiCalculator:
            owner.getWindowManager().toggle(CtrlrManagerWindowManager::MIDICalculator, true);
            break;

        case CtrlrEditor::doSaveState:
            owner.saveStateToDisk();
            break;

        case CtrlrEditor::doRemoveProperty:
            performRemoveProperty();
            break;

        case CtrlrEditor::doOpenPanel:
            owner.openPanelFromFile(nullptr);
            break;

        case CtrlrEditor::doNewPanel:
            owner.addPanel(ValueTree());
            break;

        case CtrlrEditor::doRefreshPropertyLists:
            if (isPanelActive())
            {
                if (getActivePanel()->getEditor(false))
                {
                    CtrlrPanelProperties *props = getActivePanel()->getEditor(false)->getPropertiesPanel();
                    if (props)
                    {
                        props->refreshAll();
                    }
                }
            }
            break;

        case CtrlrEditor::showGlobalSettingsDialog:
            #if JUCE_LINUX
                // Use toggle() on all Linux to avoid Wayland/compositor issues
                owner.getWindowManager().toggle(CtrlrManagerWindowManager::GlobalSettings, true);
            #else
                // Modal dialog on Windows/macOS
                {
                    auto* settingsComp = new CtrlrSettings(owner);

                    juce::DialogWindow::LaunchOptions options;
                    options.dialogTitle                   = "CtrlrX/Settings";
                    options.dialogBackgroundColour        = juce::LookAndFeel::getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId);
                    options.content.setOwned(settingsComp);
                    options.escapeKeyTriggersCloseButton  = true;
                    options.useNativeTitleBar             = true;
                    options.resizable                     = false;

                    if (auto* dw = options.create())
                    {
                        void* nativeHandle = getPeer() ? getPeer()->getNativeHandle() : nullptr;

                        int flags = juce::ComponentPeer::windowAppearsOnTaskbar
                                  | juce::ComponentPeer::windowIsTemporary;

                        dw->addToDesktop(flags, nativeHandle);

                        // --- CENTER-TO-CENTER ALIGNMENT ---
                        // Gets the absolute screen center of the CtrlrEditor frame
                        const juce::Point<int> editorScreenCenter = getScreenBounds().getCentre();
                        
                        // Align the center of the DialogWindow to the editor's screen center
                        dw->setCentrePosition(editorScreenCenter);

                        dw->setAlwaysOnTop(true);
                        dw->setVisible(true);
                        dw->enterModalState(true, nullptr, true);
                    }
                }
            #endif
            break;

        case CtrlrEditor::showAboutDialog:
            #if JUCE_LINUX
                // Use toggle() on all Linux to avoid Wayland/compositor issues
                owner.getWindowManager().toggle(CtrlrManagerWindowManager::AboutWindow, true);
            #else
                // Modal dialog on Windows/macOS
                {
                    auto* aboutComp = new CtrlrAbout(owner);

                    juce::DialogWindow::LaunchOptions options;
                    options.dialogTitle                   = "CtrlrX/About";
                    options.dialogBackgroundColour        = juce::LookAndFeel::getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId);
                    options.content.setOwned(aboutComp);
                    options.escapeKeyTriggersCloseButton  = true;
                    options.useNativeTitleBar             = true;
                    options.resizable                     = false;

                    if (auto* dw = options.create())
                    {
                        void* nativeHandle = getPeer() ? getPeer()->getNativeHandle() : nullptr;

                        int flags = juce::ComponentPeer::windowAppearsOnTaskbar
                                  | juce::ComponentPeer::windowIsTemporary;

                        dw->addToDesktop(flags, nativeHandle);

                        // --- CENTER-TO-CENTER ALIGNMENT ---
                        // Gets the absolute screen center of the CtrlrEditor frame
                        const juce::Point<int> editorScreenCenter = getScreenBounds().getCentre();
                        
                        // Align the center of the DialogWindow to the editor's screen center
                        dw->setCentrePosition(editorScreenCenter);

                        dw->setAlwaysOnTop(true);
                        dw->setVisible(true);
                        dw->enterModalState(true, nullptr, true);
                    }
                }
            #endif
            break;

        case CtrlrEditor::doZoomIn:
            if (getActivePanelEditor())
            {
                double newZoomFactor = (double)getActivePanelEditor()->getProperty(Ids::uiPanelZoom) + 0.1;
                if (newZoomFactor < MINZOOM || newZoomFactor > MAXZOOM)
                    return true;
                getActivePanelEditor()->setProperty(Ids::uiPanelZoom, newZoomFactor);
            }
            break;

        case CtrlrEditor::doZoomOut: // Updated v5.6.36. Thanks to @dnaldoog.
            if (getActivePanelEditor())
            {
                // FIX: Get the property, but default to 1.0 if it doesn't exist yet
                double currentZoom = getActivePanelEditor()->getProperty(Ids::uiPanelZoom);
                if (currentZoom <= 0.0) currentZoom = 1.0;
                double newZoomFactor = currentZoom - 0.1;
                _DBG("ZoomOut Triggered inside VM. Current: " + juce::String(currentZoom) + " New: " + juce::String(newZoomFactor));

                // If it trips the bounds guard, log it so we know!
                if (newZoomFactor < MINZOOM || newZoomFactor > MAXZOOM)
                {
                    _DBG("ZoomOut rejected: Out of bounds (MINZOOM: " + juce::String(MINZOOM) + ")");
                    return true;
                }
                getActivePanelEditor()->setProperty(Ids::uiPanelZoom, newZoomFactor);
            }
            break;

        case CtrlrEditor::doZoomZero: // Added v5.6.36. Thanks to @dnaldoog
            if (getActivePanelEditor())
            {
                double newZoomFactor = 1.0; // Reset to 100% zoom
                _DBG("Resetting zoom factor to: " + String(newZoomFactor));
                getActivePanelEditor()->setProperty(Ids::uiPanelZoom, newZoomFactor);
            }
            break;

        case CtrlrEditor::doCopy:
            getActivePanel()->getCanvas()->copy();
            break;

        case CtrlrEditor::doCut:
            getActivePanel()->getCanvas()->cut();
            break;

        case CtrlrEditor::doPaste:
            getActivePanel()->getCanvas()->paste();
            break;

        case CtrlrEditor::doUndo:
            getActivePanel()->undo();
            break;

        case CtrlrEditor::doRedo:
            getActivePanel()->redo();
            break;

        case CtrlrEditor::doSearchForProperty:
            getActivePanelEditor()->searchForProperty();
            break;

        case CtrlrEditor::doSave:
            getActivePanel()->savePanel();
            break;

        case CtrlrEditor::doClose:
            {
                // The editor is removed after the answer, if it still exists.
                Component::SafePointer<CtrlrPanelEditor> editor (getActivePanelEditor());
                CtrlrManager *manager = &owner;
                getActivePanel()->canClose (true, [manager, editor] (bool canClose)
                {
                    if (canClose && editor != nullptr)
                        manager->removePanel (editor.getComponent());
                });
            }
            break;

        case CtrlrEditor::doSaveAs:
            getActivePanel()->savePanelAs(doExportFileText);
            break;

        case CtrlrEditor::doSaveVersioned:
            getActivePanel()->savePanelVersioned();
            break;

        case CtrlrEditor::doExportFileText:
        case CtrlrEditor::doExportFileZText:
        case CtrlrEditor::doExportFileBin:
        case CtrlrEditor::doExportFileZBin:
        case CtrlrEditor::doExportFileZBinRes:
        case CtrlrEditor::doExportFileInstance:
        case CtrlrEditor::doExportGenerateUID:
        case CtrlrEditor::doExportFileInstanceRestricted:
            getActivePanel()->savePanelAs (info.commandID);
            break;

        case CtrlrEditor::doViewPropertyDisplayIDs:
            if (getActivePanel()) getActivePanel()->setProperty (Ids::panelPropertyDisplayIDs, !getActivePanel()->getProperty(Ids::panelPropertyDisplayIDs));
            break;

        case CtrlrEditor::doPanelMode:
            DBG("doPanelMode");
            if (getActivePanelEditor()) getActivePanelEditor()->setProperty (Ids::uiPanelEditMode, !getActivePanelEditor()->getProperty(Ids::uiPanelEditMode));
            break;

        case CtrlrEditor::doPanelLock:
            if (getActivePanelEditor()) getActivePanelEditor()->setProperty (Ids::uiPanelLock, !(bool)getActivePanelEditor()->getProperty(Ids::uiPanelLock));
            break;

        case CtrlrEditor::doPanelDisableCombosOnEdit:
            if (getActivePanelEditor()) getActivePanelEditor()->setProperty (Ids::uiPanelDisableCombosOnEdit, !(bool)getActivePanelEditor()->getProperty(Ids::uiPanelDisableCombosOnEdit));
            break;

        case CtrlrEditor::doPanelToggleExternalLuaEdit: // Added v8.0.100. After John Goodland's
            if (CtrlrPanel *panel = getActivePanel())
            {
                panel->setProperty (Ids::ctrlrLuaExternalEditorEnabled, !(bool)panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled));

                const File folder = panel->getCtrlrLuaManager().getWorkspaceInUse();
                if (folder != File())
                {
                    SystemClipboard::copyTextToClipboard (folder.getFullPathName());
                    AW::showMessageBox (AlertWindow::InfoIcon, "External Lua editing",
                                        "The panel's Lua methods are now files in this folder (the path is on the clipboard):\n\n"
                                        + folder.getFullPathName() + "\n\n"
                                        "- Open the folder in an editor such as VS Code. A file you save there is compiled within a second, and its tab in the Lua editor shows the new code.\n"
                                        "- New files become methods with Panel > Scan workspace for new files (Alt+N).\n"
                                        "- When you move, rename or delete methods and groups in the Lua editor, the files follow.\n"
                                        "- Save puts the code back into the panel file and saves external editing as off. After opening the panel again, switch it on again.");
                }
            }
            break;

        case CtrlrEditor::doPanelScanExternalFolder:
            if (getActivePanel()) getActivePanel()->getCtrlrLuaManager().scanAndImportNewFilesFromWorkspace();
            break;

        case CtrlrEditor::showLuaEditor:
            if (getActivePanel()) getActivePanel()->getPanelWindowManager().toggle (CtrlrPanelWindowManager::LuaMethodEditor, true);
            break;

        case CtrlrEditor::doRefreshDeviceList:
            AlertWindow::showMessageBoxAsync(AlertWindow::InfoIcon, "Refresh devices", "Device list refreshed");
            performMidiDeviceRefresh();
            break;

        case CtrlrEditor::showLuaConsole:
            if (getActivePanel()) getActivePanel()->getPanelWindowManager().toggle (CtrlrPanelWindowManager::LuaConsole, true);
            break;

        case CtrlrEditor::showComparatorTables:
            if (getActivePanel()) getActivePanel()->dumpComparatorTables();
            break;

        case CtrlrEditor::showModulatorList:
            if (getActivePanel()) getActivePanel()->getPanelWindowManager().toggle (CtrlrPanelWindowManager::ModulatorList, true);
            break;

        case CtrlrEditor::showLayers:
            if (getActivePanel()) getActivePanel()->getPanelWindowManager().toggle (CtrlrPanelWindowManager::LayerEditor, true);
            break;

        case CtrlrEditor::doSendSnapshot:
            if (getActivePanel()) getActivePanel()->sendSnapshot();
            break;

        case CtrlrEditor::doSnapshotSaveToFile:
            if (getActivePanel()) getActivePanel()->saveSnapshotToFile();
            break;

        case CtrlrEditor::doSnapshotLoadFromFile:
            if (getActivePanel()) getActivePanel()->loadSnapshotFromFile();
            break;

        case CtrlrEditor::doSavePatchToJSON:
            if (getActivePanel()) getActivePanel()->savePatchToJSON();
            break;

        case CtrlrEditor::doLoadPatchFromJSON:
            if (getActivePanel()) getActivePanel()->loadPatchFromJSON();
            break;

        // The maximum of both is the one in CtrlrIDs.xml
        case CtrlrEditor::doSetGlobalMidiDelay:
            performSetDelay (Ids::panelMidiGlobalDelay, "Global MIDI output delay",
                             "All MIDI messages of the panel are sent this much later, in ms (0 to 5000).", 5000);
            break;

        case CtrlrEditor::doSetSnapshotDelay:
            performSetDelay (Ids::panelMidiSnapshotDelay, "Snapshot delay",
                             "The pause between two messages of a snapshot, in ms (0 to 20000).\nA slow synth may need more.", 20000);
            break;

        case CtrlrEditor::doShowMidiSettingsDialog:
            if (getActivePanel()) getActivePanel()->getPanelWindowManager().toggle (CtrlrPanelWindowManager::MIDISettings, true);
            break;

        case CtrlrEditor::optMidiInputFromHost:
        case CtrlrEditor::optMidiInputFromHostCompare:
        case CtrlrEditor::optMidiOutuptToHost:
            performMidiHostOptionChange(info.commandID);
            break;

        case CtrlrEditor::optMidiSnapshotOnLoad:
        case CtrlrEditor::optMidiSnapshotOnProgramChange:
            performMidiOptionChange(info.commandID);
            break;

        case CtrlrEditor::optMidiThruD2D:
        case CtrlrEditor::optMidiThruD2H:
        case CtrlrEditor::optMidiThruH2D:
        case CtrlrEditor::optMidiThruH2H:
        case CtrlrEditor::optMidiThruD2DChannelize:
        case CtrlrEditor::optMidiThruD2HChannelize:
        case CtrlrEditor::optMidiThruH2DChannelize:
        case CtrlrEditor::optMidiThruH2HChannelize:
            performMidiThruChange(info.commandID);
            break;

        case CtrlrEditor::doCrash:
            invalidCtrlrPtr->cancelPendingUpdate();
            break;

        case CtrlrEditor::showUserManual:
            showHelp ("README.md");
            break;

        case CtrlrEditor::showExpressionHelp:
            showHelp ("05-value-mapping.md", "expression-properties-math-without-lua");
            break;

        case CtrlrEditor::showDumpByLuaHelp:
            showHelp ("08-sending-receiving.md", "bulk-dumps--many-modulators-in-one-message");
            break;

        case CtrlrEditor::showDebuggerHelp:
            showHelp ("lua/03-lua-debugger.md");
            break;

        case CtrlrEditor::doDumpVstTables:
            owner.getVstManager().dumpDebugData();
            if (isPanelActive())
            {
                getActivePanel()->dumpDebugData();
            }
            break;

        case CtrlrEditor::doQuit:
            owner.canCloseWindow ([] (bool canClose)
            {
                if (canClose)
                    JUCEApplication::quit();
            });
            break;

        case CtrlrEditor::doRegisterExtension:
            tempResult = owner.getNativeObject().registerFileHandler();
            if (tempResult.wasOk())
            {
                INFO("Register file handler", "Registration successful");
            }
            else
            {
                WARN("Registration failed");
            }
            break;

        default:
            break;
    }

    return (true);
}

void CtrlrEditor::performRecentFileOpen(const int menuItemID)
{
	File f = getRecentOpenedFilesList() [menuItemID - 0x9000];

	if (f.existsAsFile())
	{
		const ValueTree panelTree = CtrlrPanel::openPanel (f);
		if (panelTree.hasType (Ids::panel))
			owner.addPanel (panelTree, true);
		else
			owner.panelFileNotOpened (f);
	}
}

void CtrlrEditor::performShowKeyboardMappingDialog(const int menuItemID)
{
// Updated v5.6.36. Thanks to @dnaldoog. SEE : https://github.com/damiensellier/CtrlrX/issues/278
#if JUCE_LINUX
	
	// 0) Cancel visible popups immediately
	if (auto* mm = ModalComponentManager::getInstanceWithoutCreating())
		mm->cancelAllModalComponents();
	
	// 1) First defer: exit menu callback
	MessageManager::callAsync([this]
	{
		_DBG("KBMap: first async (exited menu callback)");
		
		// 2) Second defer: next event loop tick
		MessageManager::callAsync([this]
								  {
			_DBG("KBMap: second async (next frame)");
			
			const int extraDelayMs = 20;
			
			Timer::callAfterDelay(extraDelayMs, [this]()
								  {
				_DBG("KBMap: final launch (after extraDelay)");
				
				auto* keys = new KeyMappingEditorComponent(
														   *owner.getCommandManager().getKeyMappings(), true);
				
				keys->setSize(600, 400);
				
				DialogWindow::LaunchOptions options;
				options.content.setOwned(keys);
				options.dialogTitle = "Keyboard mapping";
				options.resizable = true;
				options.useNativeTitleBar = false;
				options.dialogBackgroundColour = Colours::lightgrey;
				options.escapeKeyTriggersCloseButton = true;
				
				// Launch the window asynchronously
				auto* dialog = options.launchAsync();
				
				if (dialog != nullptr)
				{
					// Create a SafePointer that automatically turns null when the window is destroyed
					Component::SafePointer<Component> safeDialog(dialog);
					
					// Check periodically if the window has been closed by the user
					// Using a lambda timer lambda capture to monitor the safe pointer
					struct SaveTimer : public Timer
					{
						Component::SafePointer<Component> targetDialog;
						decltype(owner)& ownerRef; // Automatically infers the exact class type of 'owner'
						
						SaveTimer(Component* d, decltype(owner)& o)
						: targetDialog(d), ownerRef(o)
						{
							startTimer(200); // Check every 200ms
						}
						
						void timerCallback() override
						{
							// If the window is gone, it means the user closed it!
							if (targetDialog == nullptr)
							{
								stopTimer();
								_DBG("KBMap: Dialog closed by user. Saving configuration mappings to XML properties...");
								
								if (auto xml = ownerRef.getCommandManager().getKeyMappings()->createXml(true))
								{
									ownerRef.setProperty(Ids::ctrlrKeyboardMapping, xml->createDocument(""));
								}
								
								delete this; // Safely self-destruct the tracker timer
							}
						}
					};
					
					// Instantiate the tracker
					new SaveTimer(dialog, owner);
				}
			}); // end Timer::callAfterDelay
		}); // end second callAsync
	}); // end first callAsync
	
	return;
	
#else
    // Modal on macOS/Windows attached to host peer
    auto* keys = new KeyMappingEditorComponent(*owner.getCommandManager().getKeyMappings(), true);
    keys->setSize(600, 400);

    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle                  = "Keyboard mapping";
    options.dialogBackgroundColour       = juce::Colours::lightgrey;
    options.content.setOwned(keys);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar            = true;
    options.resizable                    = true;

    if (auto* dw = options.create())
    {
        void* nativeHandle = getPeer() ? getPeer()->getNativeHandle() : nullptr;

        int flags = juce::ComponentPeer::windowAppearsOnTaskbar
                  | juce::ComponentPeer::windowIsTemporary;

        dw->addToDesktop(flags, nativeHandle);

        // Center-to-center placement over the editor frame
        const juce::Point<int> editorScreenCenter = getScreenBounds().getCentre();
        dw->setCentrePosition(editorScreenCenter);

        dw->setAlwaysOnTop(true);
        dw->setVisible(true);

        // Blocks execution modally until the user closes the dialog
        dw->enterModalState(true, nullptr, true);
    }

    // Save mapping updates immediately after the modal window is dismissed
    if (auto keysXml = owner.getCommandManager().getKeyMappings()->createXml(true))
    {
        owner.setProperty(Ids::ctrlrKeyboardMapping, keysXml->createDocument(""));
    }
#endif
}

void CtrlrEditor::performMidiChannelChange(const int menuItemID)
{
	if (isPanelActive())
	{
		if (menuItemID >= 0x6100 && menuItemID <= 0x6111)
		{
			getActivePanel()->setProperty (Ids::panelMidiInputChannelDevice, menuItemID - 0x6100);
		}
		else if (menuItemID >= 0x6200 && menuItemID <= 0x6211)
		{
			getActivePanel()->setProperty (Ids::panelMidiOutputChannelDevice, menuItemID - 0x6200);
		}
		else if (menuItemID >= 0x6300 && menuItemID <= 0x6311)
		{
			getActivePanel()->setProperty (Ids::panelMidiControllerChannelDevice, menuItemID - 0x6300);
		}
		else if (menuItemID >= 0x6400 && menuItemID <= 0x6411)
		{
			getActivePanel()->setProperty (Ids::panelMidiInputChannelHost, menuItemID - 0x6400);
		}
		else if (menuItemID >= 0x6500 && menuItemID <= 0x6511)
		{
			getActivePanel()->setProperty (Ids::panelMidiOutputChannelHost, menuItemID - 0x6500);
		}
	}
}

void CtrlrEditor::performMidiDeviceChange(const int menuItemID)
{
	if (isPanelActive())
	{
		if (menuItemID > MENU_OFFSET_MIDI_DEV_IN && menuItemID < MENU_OFFSET_MIDI_DEV_OUT)
		{
			getActivePanel()->setProperty(Ids::panelMidiInputDevice, owner.getCtrlrMidiDeviceManager().getDeviceName(menuItemID - MENU_OFFSET_MIDI_DEV_IN - 2, inputDevice));
		}
		else if (menuItemID > MENU_OFFSET_MIDI_DEV_OUT && menuItemID < MENU_OFFSET_MIDI_DEV_CTRLR)
		{
			getActivePanel()->setProperty(Ids::panelMidiOutputDevice, owner.getCtrlrMidiDeviceManager().getDeviceName(menuItemID - MENU_OFFSET_MIDI_DEV_OUT - 2, outputDevice));
		}
		else if (menuItemID > MENU_OFFSET_MIDI_DEV_CTRLR && menuItemID < MENU_OFFSET_MIDI_HOST_IN)
		{
			getActivePanel()->setProperty(Ids::panelMidiControllerDevice, owner.getCtrlrMidiDeviceManager().getDeviceName(menuItemID - MENU_OFFSET_MIDI_DEV_CTRLR - 2, controllerDevice));
		}
	}
}

void CtrlrEditor::performMidiThruChange(const int menuItemID)
{
	const Identifier optionId = CtrlrPanel::getMidiOptionIdentifier((const CtrlrPanelMidiOption)(menuItemID - MENU_OFFSET_MIDI));

	if (isPanelActive() && optionId != Ids::null)
	{
		getActivePanel()->setProperty (optionId, !getActivePanel()->getProperty(optionId));
	}
}

void CtrlrEditor::performMidiOptionChange(const int menuItemID)
{
	if (menuItemID == optMidiSnapshotOnLoad)
	{
		if (isPanelActive())
		{
			getActivePanel()->setProperty (Ids::panelMidiSnapshotAfterLoad, !getPanelProperty(Ids::panelMidiSnapshotAfterLoad));
		}
	}
	else if (menuItemID == optMidiSnapshotOnProgramChange)
	{
		if (isPanelActive())
		{
			getActivePanel()->setProperty (Ids::panelMidiSnapshotAfterProgramChange, !getPanelProperty(Ids::panelMidiSnapshotAfterProgramChange));
		}
	}
}

void CtrlrEditor::performProgramChange(const int menuItemID)
{
	if (isPanelActive())
	{
		// getActivePanel()->getCtrlrMIDILibrary().setProgram (menuItemID);
	}
}

void CtrlrEditor::performMidiHostOptionChange(const int menuItemID)
{
	if (isPanelActive())
	{
		CtrlrPanel *p = getActivePanel();

		switch (menuItemID)
		{
			case optMidiInputFromHost:
				p->setProperty(Ids::panelMidiInputFromHost, !(bool)p->getProperty(Ids::panelMidiInputFromHost));
				break;
			case optMidiInputFromHostCompare:
				p->setProperty(Ids::panelMidiInputFromHostCompare, !(bool)p->getProperty(Ids::panelMidiInputFromHostCompare));
				break;
			case optMidiOutuptToHost:
				p->setProperty(Ids::panelMidiOutputToHost, !(bool)p->getProperty(Ids::panelMidiOutputToHost));
				break;
		}

		//getActivePanel()->setMidiOptionBool ((const CtrlrPanelMidiOption)(menuItemID - MENU_OFFSET_MIDI), !getActivePanel()->getMidiOptionBool((const CtrlrPanelMidiOption)(menuItemID - MENU_OFFSET_MIDI)));
	}
}

void CtrlrEditor::sliderValueChanged (Slider* slider)
{
	if (slider->getName() == "Snapshot delay")
	{
		if (isPanelActive())
		{
			getActivePanel()->setProperty(Ids::panelMidiSnapshotDelay, slider->getValue());
		}
	}
}

void CtrlrEditor::performMidiDeviceRefresh()
{
	owner.getCtrlrMidiDeviceManager().refreshDevices();
}

// Added v8.0.100. Tools > Remove property..., after John Goodland's "Clean Orphan Properties" (his
// v8.59): remove one of the properties that this version of CtrlrX doesn't know.
void CtrlrEditor::performRemoveProperty()
{
    CtrlrPanel *panel = getActivePanel();
    if (panel == nullptr)
        return;

    // The panel's own properties. To search more of the panel (its modulators, its layers), add
    // their trees here: the rest works on any list of trees.
    Array<ValueTree> nodes { panel->getPanelTree() };
    if (CtrlrPanelEditor *panelEditor = panel->getEditor (false))
        nodes.add (panelEditor->getPanelEditorTree());

    const auto unknown = owner.getIDManager().findUnknownProperties (nodes);
    if (unknown.empty())
    {
        AW::showMessageBox (AlertWindow::InfoIcon, "Remove property",
                            "All properties of this panel are known to this version of CtrlrX. There is nothing to remove.");
        return;
    }

    StringArray names;
    for (const auto &property : unknown)
        names.add (property.name.toString());

    auto dialog = std::make_unique<AlertWindow> ("Remove property",
                                                 "This version of CtrlrX doesn't know these properties of the panel. They can belong "
                                                 "to another version of CtrlrX, or the panel's Lua methods can use them.\n\n"
                                                 "Remove a property only when you are sure that the panel doesn't need it. "
                                                 "Edit > Undo brings it back.",
                                                 AlertWindow::QuestionIcon);
    dialog->addComboBox ("property", names);
    dialog->addButton ("Remove", 1, KeyPress (KeyPress::returnKey));
    dialog->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));

    WeakReference<CtrlrPanel> safePanel (panel);
    AW::runModalAsync<AlertWindow> (std::move (dialog), [safePanel, unknown] (int result, AlertWindow &window)
    {
        const int selected = window.getComboBoxComponent ("property")->getSelectedItemIndex();
        if (result != 1 || safePanel == nullptr || ! isPositiveAndBelow (selected, (int) unknown.size()))
            return;

        // One undo step of its own; the panel counts it as a change
        CtrlrPanelUndoManager *undoManager = safePanel->getPanelUndoManager();
        const auto &property = unknown[(size_t) selected];
        undoManager->beginNewTransaction ("Remove property " + property.name.toString());
        for (ValueTree node : property.nodes)
            node.removeProperty (property.name, undoManager);
        undoManager->beginNewTransaction();

        // The property panel still has a row for it
        if (CtrlrPanelEditor *panelEditor = safePanel->getEditor (false))
            panelEditor->getPropertiesPanel()->refreshAll();
    });
}

// Added v8.0.100. After John Goodland's v8.62
void CtrlrEditor::performSetDelay (const Identifier &property, const String &title, const String &text, int maximum)
{
    CtrlrPanel *panel = getActivePanel();
    if (panel == nullptr)
        return;

    auto dialog = std::make_unique<AlertWindow> (title, text, AlertWindow::QuestionIcon, this);
    dialog->addTextEditor ("delay", String ((int) panel->getProperty (property)));
    dialog->getTextEditor ("delay")->setInputRestrictions (5, "0123456789");
    dialog->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
    dialog->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));

    WeakReference<CtrlrPanel> safePanel (panel);
    AW::runModalAsync<AlertWindow> (std::move (dialog), [safePanel, property, maximum] (int result, AlertWindow &window)
    {
        const String entered = window.getTextEditorContents ("delay");
        if (result == 1 && safePanel != nullptr && entered.isNotEmpty())
            safePanel->setProperty (property, jlimit (0, maximum, entered.getIntValue()));
    });
}

// Added v8.0.100. One help window per editor: it closes with the editor (and so with the app).
void CtrlrEditor::showHelp (const String &path, const String &section)
{
    if (helpWindow == nullptr)
        helpWindow = std::make_unique<CtrlrHelpWindow>();

    helpWindow->show (path, {}, this, section);
}
