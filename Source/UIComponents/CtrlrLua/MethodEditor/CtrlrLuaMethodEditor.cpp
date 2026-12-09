#include "stdafx.h"
#include "CtrlrManager/CtrlrManager.h"
#include "CtrlrLog.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrLuaManager.h"
#include "CtrlrWindowManagers/CtrlrManagerWindowManager.h"
#include "CtrlrLuaMethodEditor.h"
#include "CtrlrLuaMethodFind.h"
#include "CtrlrLuaMethodEditorTabs.h"
#include "CtrlrLuaMethodCodeEditor.h"
#include "CtrlrPropertyEditors/CtrlrPropertyComponent.h"
#include "CtrlrLuaMethodCodeEditorSettings.h"
#include "CtrlrWindowManagers/CtrlrDialogWindow.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditorCommandIDs.h" // Added v5.6.34.

String sanitizeClassName(String name)
{
	name = name.trim();
	if (name.isNotEmpty()) {
		// Capitalize the first letter for standard class convention
		name = name.substring(0, 1).toUpperCase() + name.substring(1);
	}
	DBG("Sanitized " << name);
	return name;
}

CtrlrLuaMethodEditor::CtrlrLuaMethodEditor (CtrlrPanel &_owner)
    : owner(_owner),
      methodEditArea (nullptr),
      methodTree(nullptr),
      resizer(nullptr),
      caseCansitive(true),
      lookInString("Current"),
      searchInString("Editor"),
      findDialogActive(false),
      currentSearchString("")
{
    addAndMakeVisible (resizer           = new StretchableLayoutResizerBar (&layoutManager, 1, true));
    addAndMakeVisible (methodTree        = new CtrlrValueTreeEditorTree ("LUA METHOD TREE", owner));
    addAndMakeVisible (methodEditArea    = new CtrlrLuaMethodEditArea(*this));
    
    methodTree->setRootItem (new CtrlrValueTreeEditorItem(*this, getMethodManager().getManagerTree(), Ids::luaMethodName));
    methodTree->setMultiSelectEnabled (true);
    
    getMethodManager().setMethodEditor (this);
       
    layoutManager.setItemLayout (0, -0.001, -1.0, -0.29);
     layoutManager.setItemLayout (1, 8, 8, 8);
     layoutManager.setItemLayout (2, -0.001, -1.0, -0.69);

    addKeyListener (this);
    componentTree.addListener (this);
    setSize (900, 700); // Updated v5.6.35
}

CtrlrLuaMethodEditor::~CtrlrLuaMethodEditor()
{
    deleteAndZero (methodEditArea);
    componentTree.removeListener (this);
    masterReference.clear();
    methodTree->deleteRootItem();
    deleteAndZero (methodTree);
    deleteAndZero (resizer);
}

void CtrlrLuaMethodEditor::paint (Graphics& g)
{
    g.fillAll(Colours::lightgrey.brighter(0.2f));
}

TabbedComponent *CtrlrLuaMethodEditor::getTabs()
{
    if (methodEditArea)
    {
        return (methodEditArea->getTabs());
    }

    return (nullptr);
}

void CtrlrLuaMethodEditor::valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property)
{
    if (property == Ids::luaMethodEditorFont
        || property == Ids::luaMethodEditorBgColour
        || property == Ids::luaMethodEditorLineNumbersColour
        || property == Ids::luaMethodEditorLineNumbersBgColour // Added v8.0.100 Apply of this colour alone did nothing
        || property == Ids::luaMethodEditorFontColour)
    {
        for (int i=0; i<methodEditArea->getTabs()->getNumTabs(); i++)
        {
            CtrlrLuaMethodCodeEditor *ed = dynamic_cast<CtrlrLuaMethodCodeEditor*>(methodEditArea->getTabs()->getTabContentComponent(i));
            if (ed != nullptr)
            {
                ed->setFontAndColour (owner.getCtrlrManagerOwner().getFontManager().getFontFromString (componentTree.getProperty(Ids::luaMethodEditorFont)), VAR2COLOUR(componentTree.getProperty(Ids::luaMethodEditorBgColour)));
				
                ed->getCodeComponent()->setColour(CodeEditorComponent::lineNumberTextId, VAR2COLOUR(componentTree.getProperty(Ids::luaMethodEditorLineNumbersColour)));
				
                ed->getCodeComponent()->setColour(CodeEditorComponent::lineNumberBackgroundId, VAR2COLOUR(componentTree.getProperty(Ids::luaMethodEditorLineNumbersBgColour)));
				
                ed->getCodeComponent()->setColour(CodeEditorComponent::defaultTextColourId, VAR2COLOUR(componentTree.getProperty(Ids::luaMethodEditorFontColour)));
            }
        }
    }
}

void CtrlrLuaMethodEditor::restoreState(const ValueTree &savedState)
{
    restoreProperties (savedState, componentTree, nullptr);

    std::unique_ptr<XmlElement> treeState(XmlDocument::parse (savedState.getProperty(Ids::luaMethodEditor).toString().upToLastOccurrenceOf(";", false, true)));

    if (treeState)
    {
        methodTree->restoreOpennessState (*treeState, true);
    }

    StringArray openedMethods;
    openedMethods.addTokens (savedState.getProperty(Ids::luaMethodEditor).toString().fromLastOccurrenceOf(";", false, true), ":", "");

    for (int i=0; i<openedMethods.size(); i++)
    {
        setEditedMethod (Uuid (openedMethods[i]));
    }

    updateTabs();
}

void CtrlrLuaMethodEditor::updateRootItem()
{
    if (methodTree->getRootItem())
    {
        std::unique_ptr<XmlElement> state(methodTree->getOpennessState(true));
        methodTree->deleteRootItem();
        methodTree->setRootItem (new CtrlrValueTreeEditorItem(*this, owner.getCtrlrLuaManager().getMethodManager().getManagerTree(), Ids::luaMethodName));
        if (state)
        {
            methodTree->restoreOpennessState (*state, false);
        }
    }
}

void CtrlrLuaMethodEditor::resized()
{
    Component* comps[] = { methodTree, resizer, methodEditArea  };
    layoutManager.layOutComponents (comps, 3, 0, 0, getWidth(), getHeight(), false, true);
}

bool CtrlrLuaMethodEditor::keyPressed (const KeyPress& key, Component* originatingComponent)
{
    if (scanKeyPressed (key))
    {
        return (true);
    }

    const auto modifiers = key.getModifiers();

    // Updated v8.0.100 Windows reports letter keys in upper case, Linux/X11 in lower case, so on
    // Linux none of these shortcuts worked. Normalise (John Goodland's fix).
    int code = key.getKeyCode();
    if (code > 0 && code < 128)
        code = (int) CharacterFunctions::toUpperCase ((juce_wchar) code);
    String modifiersString;
    if (modifiers.isShiftDown())    modifiersString << "Shift ";
    if (modifiers.isCtrlDown())     modifiersString << "Ctrl ";
    if (modifiers.isAltDown())      modifiersString << "Alt ";
    if (modifiers.isCommandDown())  modifiersString << "Cmd ";
    
    _DBG("CtrlrLuaMethodEditor::keyPressed called. Key Code: " + String(key.getKeyCode()) + ", Modifiers: " + modifiersString);

    auto* currentEditor = getCurrentEditor();
    int commandID = 0;

    if (modifiers.isCommandDown())
    {
        if (code == 'S' && !modifiers.isShiftDown())
            commandID = LuaMethodEditorCommandIDs::fileSave;
        else if (code == 'S' && modifiers.isShiftDown())
            commandID = LuaMethodEditorCommandIDs::fileSaveAndCompile;
        else if (code == 'F' && !modifiers.isShiftDown())
        {
            _DBG("Attempting to map Cmd+F to editSearch.");
            commandID = LuaMethodEditorCommandIDs::editSearch;
        }
		else if (code == 'R' && !modifiers.isShiftDown())
		{
			_DBG("Attempting to map Cmd+R to editFindAndReplace.");
			commandID = LuaMethodEditorCommandIDs::editFindAndReplace;
		}
        else if (code == 'F' && modifiers.isShiftDown())
        {
            _DBG("Attempting to map Cmd+Shift+F to editFindAndReplace.");
            commandID = LuaMethodEditorCommandIDs::editFindAndReplace;
        }
        else if (code == 'P')
        {
            _DBG("Attempting to map Cmd+P to editPreferences;.");
            commandID = LuaMethodEditorCommandIDs::editPreferences;
        }
        else if (code == 'W' && !modifiers.isShiftDown())
            commandID = LuaMethodEditorCommandIDs::fileCloseCurrentTab;
        else if (code == 'W' && modifiers.isShiftDown())
            commandID = LuaMethodEditorCommandIDs::fileCloseAllTabs;
        else if (code == 'D' && !modifiers.isShiftDown())
            commandID = LuaMethodEditorCommandIDs::editDuplicateLine;
        else if (code == 'G')
            commandID = LuaMethodEditorCommandIDs::editGoToLine;
        else if (code == '/' && !modifiers.isShiftDown())
            commandID = LuaMethodEditorCommandIDs::editSingleLineComment;
        else if ((code == '/' || code == '?') && modifiers.isShiftDown()) // Updated v8.0.100 X11 reports Shift+/ as '?'
            commandID = LuaMethodEditorCommandIDs::editMultiLineComment;
    }
    else if (key.getKeyCode() == KeyPress::F7Key)
        commandID = LuaMethodEditorCommandIDs::fileSaveAndCompile;
    else if (key.getKeyCode() == KeyPress::F8Key)
        commandID = LuaMethodEditorCommandIDs::fileSaveAndCompileAll;

    if (commandID != 0)
    {
        ApplicationCommandTarget::InvocationInfo info(commandID);
        info.originatingComponent = originatingComponent;
        
        _DBG("Calling CtrlrEditor::perform with shortcut for ID: " + String(commandID));
        // This is the single, crucial line that needs to be updated.
        owner.getOwner().getEditor()->perform(info);
        return true;
    }
    
    if (methodEditArea)
    {
        if (methodEditArea->keyPressed(key, originatingComponent))
            return true;
    }

    return false;
}

// Added v8.0.100. Alt+N scans the scripts folder (as in the main window) while external editing
// is on. The code editor asks too, except on macOS, where Option+N types a character.
bool CtrlrLuaMethodEditor::scanKeyPressed (const KeyPress &key)
{
    const ModifierKeys mods = key.getModifiers();
    if (!mods.isAltDown() || mods.isCommandDown() || mods.isCtrlDown() || mods.isShiftDown()
        || (key.getKeyCode() != 'n' && key.getKeyCode() != 'N')
        || owner.getCtrlrLuaManager().getWorkspaceInUse() == File())
    {
        return (false);
    }

    owner.getCtrlrLuaManager().scanAndImportNewFilesFromWorkspace();
    return (true);
}

void CtrlrLuaMethodEditor::highlightCode (const String &methodName, const int lineNumber)
{
    CtrlrLuaMethod *method = setEditedMethod(methodName);

    if (method)
    {
        CtrlrLuaMethodCodeEditor *editor = getEditorForMethod (method);

        if (editor)
        {
            editor->gotoLine (lineNumber, true);
        }
    }
}

CtrlrLuaMethod *CtrlrLuaMethodEditor::setEditedMethod (const String &methodName)
{
    CtrlrLuaMethod *method = getMethodManager().getMethodByName(methodName);
    if (method != nullptr)
    {
        return (setEditedMethod (method->getUuid()));
    }

    return (nullptr);
}

CtrlrLuaMethod *CtrlrLuaMethodEditor::setEditedMethod (const Uuid &methodUuid)
{
    CtrlrLuaMethod *method = getMethodManager().getMethodByUuid(methodUuid);

    if (method != nullptr)
    {
        if (method->getCodeEditor() == nullptr)
        {
            /* the method is not yest being edited */
            createNewTab (method);
        }
        else
        {
            /* it looks like the method is edited, switch to the tab that has it */
            setCurrentTab (method);
        }

        return (method);
    }

    return (nullptr); // A method has been selected that's invalid
}

void CtrlrLuaMethodEditor::addNewMethod(ValueTree parentGroup)
{
    auto wnd = std::make_unique<AlertWindow>(METHOD_NEW, "", AlertWindow::InfoIcon, this);
    wnd->addTextEditor ("methodName", "myNewMethod", "Method name", false);
    wnd->addComboBox ("templateList", getMethodManager().getTemplateList(), "Initialize from template");

    wnd->addButton ("OK", 1, KeyPress(KeyPress::returnKey));
    wnd->addButton ("Cancel", 0, KeyPress(KeyPress::escapeKey));

    // The dialog is asynchronous; the code after it runs in the callback, if the editor still exists.
    Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
    AW::runModalAsync<AlertWindow> (std::move (wnd), [this, safeThis, parentGroup] (int result, AlertWindow &wnd)
    {
        if (safeThis == nullptr)
            return;

        if (result)
        {
            const String methodName = wnd.getTextEditorContents("methodName");

            if (getMethodManager().isValidMethodName(methodName))
            {
                const String initialCode = getMethodManager().getDefaultMethodCode(methodName, wnd.getComboBoxComponent("templateList")->getText());

                getMethodManager().addMethod (parentGroup, wnd.getTextEditorContents("methodName"), initialCode, "");
            }
            else
            {
                AW::showMessageBox (AlertWindow::WarningIcon, "WARNING", "Invalid method name, please correct", "OK");
            }
        }

        updateRootItem();

        saveSettings(); // save settings
    });
}

void CtrlrLuaMethodEditor::addNewTable(ValueTree parentGroup)
{
	auto wnd = std::make_shared<juce::AlertWindow>("New Lua Table", "Create a new Lua table file",
												   juce::AlertWindow::InfoIcon, this);

	wnd->addTextEditor("tableName", "myTable", "Table name", false);

	// Optional table type preset selector
	StringArray tableTypes;
	tableTypes.add("Empty Table ({})");
	tableTypes.add("Key-Value Map ({ [1] = 'Value' })");
	tableTypes.add("2D Array / Grid");
	tableTypes.add("Class / Object with Metatable (__index & rawset)"); // <--- NEW OPTION
	wnd->addComboBox("tableType", tableTypes, "Table Template");

	wnd->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
	wnd->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

	Component::SafePointer<CtrlrLuaMethodEditor> safeThis(this);

	wnd->enterModalState(
		true, juce::ModalCallbackFunction::create([safeThis, wnd, parentGroup](int result) {
			if (safeThis == nullptr || result != 1)
				return;

			const String tableName = wnd->getTextEditorContents("tableName");

			if (safeThis->getMethodManager().isValidMethodName(tableName)) {
				int templateChoice = 1;
				if (auto *combo = wnd->getComboBoxComponent("tableType")) {
					templateChoice = combo->getSelectedId();
				}

				// Build initial Lua table code
				// Build initial Lua table code
				String initialCode;
				if (templateChoice == 2) {
					initialCode << tableName << " = {\n";
					initialCode << "    [0] = \"Default\",\n";
					initialCode << "    [1] = \"Option 1\",\n";
					initialCode << "    [2] = \"Option 2\"\n";
					initialCode << "}\n";
				} else if (templateChoice == 3) {
					initialCode << tableName << " = {\n";
					initialCode << "    { 0, 0, 0 },\n";
					initialCode << "    { 0, 0, 0 }\n";
					initialCode << "}\n";
				} else if (templateChoice == 4) { // <--- METATABLE / OOP BOILERPLATE
					initialCode << "-- ====================================================================\n";
					initialCode << "-- " << tableName << " Object / Metatable Definition\n";
					initialCode << "-- ====================================================================\n\n";
					initialCode << tableName << " = {}\n";
					initialCode << tableName << ".__index = " << tableName << "\n\n";

					initialCode << "-- Constructor\n";
					initialCode << "function " << tableName << ":new(initData)\n";
					initialCode << "    local instance = setmetatable({}, " << tableName << ")\n";
					initialCode << "    \n";
					initialCode << "    -- Safe raw initialization using rawset\n";
					initialCode << "    rawset(instance, \"id\", 1)\n";
					initialCode << "    rawset(instance, \"data\", initData or {})\n";
					initialCode << "    \n";
					initialCode << "    return instance\n";
					initialCode << "end\n\n";

					initialCode << "-- Safe Property Setter using rawset\n";
					initialCode << "function " << tableName << ":set(key, value)\n";
					initialCode << "    rawset(self, key, value)\n";
					initialCode << "end\n\n";

					initialCode << "-- Safe Property Getter using rawget\n";
					initialCode << "function " << tableName << ":get(key)\n";
					initialCode << "    return rawget(self, key)\n";
					initialCode << "end\n";
				} else {
					initialCode << tableName << " = {}\n";
				}

				// Register as a Lua file/method in the manager
				safeThis->getMethodManager().addMethod(parentGroup, tableName, initialCode, "");
			} else {
				AW::showMessageBox (AlertWindow::WarningIcon, "WARNING", "Invalid table name, please correct", "OK");
			}

			safeThis->updateRootItem();
			safeThis->saveSettings();
		}));
}

void CtrlrLuaMethodEditor::addNewClass(ValueTree parentGroup)
{
	auto wnd = std::make_shared<juce::AlertWindow>("New Lua Class", "Create a callable Lua class structure",
												   juce::AlertWindow::InfoIcon, this);

	// Default text shown to the user
	wnd->addTextEditor("className", "MyNewClass", "Class name", false);

	StringArray classTypes;
	classTypes.add("Callable Factory Object (__call -> creates instance)");
	classTypes.add("Direct Callable Object (__call -> executes main logic)");
	classTypes.add("Base Inheritable Class (__index & constructor)");
	wnd->addComboBox("classType", classTypes, "Class Pattern");

	wnd->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
	wnd->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

	Component::SafePointer<CtrlrLuaMethodEditor> safeThis(this);

	wnd->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, wnd, parentGroup](int result) {
							 if (safeThis == nullptr || result != 1)
								 return;

							 // 1. Fetch whatever the user typed into the box (e.g. "myNewClass" or " myFilter ")
							 String rawInputName = wnd->getTextEditorContents("className");

							 // 2. Convert user input to PascalCase ("myNewClass" -> "MyNewClass")
							 const String className = sanitizeClassName(rawInputName);

							 if (safeThis->getMethodManager().isValidMethodName(className)) {
								 int typeChoice = 1;
								 if (auto *combo = wnd->getComboBoxComponent("classType")) {
									 typeChoice = combo->getSelectedId();
								 }

								 String code;
								 code << "-- ====================================================================\n";
								 code << "-- " << className << " Class Definition\n";
								 code << "-- ====================================================================\n\n";

								 if (typeChoice == 1) {
									 code << className << " = {}\n";
									 code << className << ".__index = " << className << "\n\n";

									 code << "-- Constructor\n";
									 code << "function " << className << ":new(initValue)\n";
									 code << "    local instance = setmetatable({}, " << className << ")\n";
									 code << "    rawset(instance, \"value\", initValue or 0)\n";
									 code << "    return instance\n";
									 code << "end\n\n";

									 code << "setmetatable(" << className << ", {\n";
									 code << "    __call = function(cls, ...)\n";
									 code << "        return cls:new(...)\n";
									 code << "    end\n";
									 code << "})\n\n";

									 code << "function " << className << ":getValue()\n";
									 code << "    return rawget(self, \"value\")\n";
									 code << "end\n";

								 } else if (typeChoice == 2) {
									 code << className << " = {}\n";
									 code << className << ".__index = " << className << "\n\n";

									 code << "setmetatable(" << className << ", {\n";
									 code << "    __call = function(self, ...)\n";
									 code << "        return self:execute(...)\n";
									 code << "    end\n";
									 code << "})\n\n";

									 code << "function " << className << ":execute(...)\n";
									 code << "    console(\"Executing " << className << "\")\n";
									 code << "end\n";

								 } else {
									 code << className << " = {}\n";
									 code << className << ".__index = " << className << "\n\n";

									 code << "function " << className << ":new(o)\n";
									 code << "    o = o or {}\n";
									 code << "    setmetatable(o, self)\n";
									 code << "    self.__index = self\n";
									 code << "    return o\n";
									 code << "end\n";
								 }

								 safeThis->getMethodManager().addMethod(parentGroup, className, code, "");
							 } else {
								 AW::showMessageBox (AlertWindow::WarningIcon, "WARNING", "Invalid class name, please correct", "OK");
							 }

							 safeThis->updateRootItem();
							 safeThis->saveSettings();
						 }));
}

void CtrlrLuaMethodEditor::addMethodFromFile(ValueTree parentGroup)
{
    // See if group folder exists
    File groupFolder = owner.getLuaMethodGroupDir(parentGroup);
    if (groupFolder.exists() && groupFolder.isDirectory())
    {
        lastBrowsedSourceDir = groupFolder;
    }

    // The chooser is asynchronous; the callback does nothing if the editor was closed.
    Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
    FC::openMultipleFilesAsync ("Select LUA files",
                    lastBrowsedSourceDir,
                    "*.lua;*.txt",
                    owner.getCtrlrManagerOwner().getProperty(Ids::ctrlrNativeFileDialogs),
                    [this, safeThis, parentGroup] (const Array<File> &results)
    {
        if (safeThis == nullptr)
            return;

        if (!results.isEmpty())
        {
            for (int i=0; i<results.size(); i++)
            {    // Check that a method with that name does not already exist
                String methodName = results[i].getFileNameWithoutExtension();
                bool nameOK = true;
                for (int j = 0; j < parentGroup.getNumChildren(); j++)
                {
                    ValueTree child = parentGroup.getChild(j);
                    if (child.hasType(Ids::luaMethod))
                    {
                        if (methodName == child.getProperty(Ids::luaMethodName).toString())
                        {
                            nameOK = false;
                            break;
                        }
                    }
                }
                if (nameOK)
                {
                    getMethodManager().addMethodFromFile(parentGroup, results[i]);
                }
                else
                {
                    AW::showMessageBox(AlertWindow::WarningIcon, "Add Files", "A method named '"+ methodName +"' already exists in this group, file will be ignored.");
                }
            }
        }

        updateRootItem();

        saveSettings(); // save settings
    });
}

void CtrlrLuaMethodEditor::addNewGroup(ValueTree parentGroup)
{
    auto wnd = std::make_unique<AlertWindow>(GROUP_NEW, "", AlertWindow::InfoIcon, this);
    wnd->addTextEditor ("groupName", "New Group", "Group name", false);
    wnd->addButton ("OK", 1, KeyPress(KeyPress::returnKey));
    wnd->addButton ("Cancel", 0, KeyPress(KeyPress::escapeKey));

    // The dialog is asynchronous; the code after it runs in the callback, if the editor still exists.
    Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
    AW::runModalAsync<AlertWindow> (std::move (wnd), [this, safeThis, parentGroup] (int result, AlertWindow &wnd)
    {
        if (safeThis == nullptr)
            return;

        if (result)
        {
            if (parentGroup.hasType (Ids::luaMethodGroup))
            {
                getMethodManager().addGroup (wnd.getTextEditorContents("groupName"), parentGroup.getProperty(Ids::uuid).toString());
            }
            else
            {
                getMethodManager().addGroup (wnd.getTextEditorContents("groupName"));
            }
        }

        updateRootItem();

        saveSettings(); // save settings
    });
}

void CtrlrLuaMethodEditor::removeGroup(ValueTree parentGroup)
{
    // A group with children asks first; the code after the question runs in its callback.
    Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
    const auto remove = [this, safeThis, parentGroup] (bool sure)
    {
        if (safeThis == nullptr)
            return;

        if (sure)
        {
            getMethodManager().removeGroup(parentGroup);
        }

        updateRootItem();

        saveSettings(); // save settings
    };

    if (parentGroup.getNumChildren() > 0)
    {
        String question = "Remove group: "+parentGroup.getProperty(Ids::name).toString()+" ?";
        const File folder = owner.getCtrlrLuaManager().getWorkspaceFolderFor (parentGroup);
        if (folder.isDirectory())
        {
            question << "\n\nThe files of its methods in the scripts folder are deleted too:\n" << folder.getFullPathName();
        }

        AW::showOkCancelBox (AlertWindow::QuestionIcon, "Are you sure?", question, "Yes", "No", this, remove);
    }
    else
    {
        remove (true);
    }
}

void CtrlrLuaMethodEditor::renameGroup(ValueTree parentGroup)
{
    auto w = std::make_unique<AlertWindow> ("Rename group", "", AlertWindow::QuestionIcon, this);
    w->addTextEditor("name", parentGroup.getProperty (Ids::name).toString());
    w->addButton ("OK", 1, KeyPress(KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress(KeyPress::escapeKey));

    // The dialog is asynchronous; the code after it runs in the callback, if the editor still exists.
    Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
    AW::runModalAsync<AlertWindow> (std::move (w), [this, safeThis, parentGroup] (int result, AlertWindow &w) mutable
    {
        if (safeThis == nullptr)
            return;

        if (result && !refusedForWorkspaceClash (parentGroup, parentGroup.getParent(), w.getTextEditorContents("name")))
        {
            parentGroup.setProperty (Ids::name, w.getTextEditorContents("name"), nullptr);
            updateRootItem();
        }

        saveSettings(); // save settings
    });
}

CtrlrLuaMethodCodeEditor *CtrlrLuaMethodEditor::getCurrentEditor()
{
    return (dynamic_cast<CtrlrLuaMethodCodeEditor*>(methodEditArea->getTabs()->getCurrentContentComponent()));
}

void CtrlrLuaMethodEditor::setPositionLabelText (const String &text)
{
}

CtrlrPanel &CtrlrLuaMethodEditor::getOwner()
{
    return (owner);
}

CtrlrLuaMethodManager &CtrlrLuaMethodEditor::getMethodManager()
{
    return (owner.getCtrlrLuaManager().getMethodManager());
}

void CtrlrLuaMethodEditor::itemChanged (ValueTree &itemTreeThatChanged)
{
}

void CtrlrLuaMethodEditor::closeCurrentTab()
{
    closeTab(methodEditArea->getTabs()->getCurrentTabIndex());
}

void CtrlrLuaMethodEditor::closeAllTabs()
{
    // One tab after the other; a tab whose question is answered No stops there, as before.
    Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
    if (methodEditArea->getTabs()->getNumTabs() > 0)
    {
        closeTab (0, [safeThis] (bool closed)
        {
            if (closed && safeThis != nullptr)
                safeThis->closeAllTabs();
        });
    }
}

// A tab with unsaved changes asks first. The callback gets true if the tab was closed; it runs
// inside the call when nothing had to be asked.
void CtrlrLuaMethodEditor::closeTab(const int tabIndex, std::function<void (bool)> callback)
{
    CtrlrLuaMethodCodeEditor *ed = dynamic_cast<CtrlrLuaMethodCodeEditor*>(methodEditArea->getTabs()->getTabContentComponent(tabIndex));
    if (ed)
    {
        // The tab is looked up again after the answer: tabs before it may have closed meanwhile.
        Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
        Component::SafePointer<CtrlrLuaMethodCodeEditor> safeEditor (ed);
        const auto close = [this, safeThis, safeEditor, callback] (bool sure)
        {
            if (safeThis == nullptr || safeEditor == nullptr)
            {
                if (callback)
                    callback (false);
                return;
            }

            CtrlrLuaMethodEditorTabs *tabs = methodEditArea->getTabs();
            int tabIndex = -1;
            for (int i = 0; i < tabs->getNumTabs(); i++)
            {
                if (tabs->getTabContentComponent(i) == safeEditor.getComponent())
                    tabIndex = i;
            }
            if (tabIndex < 0)
            {
                if (callback)
                    callback (false);
                return;
            }
            int currentlySelectedTab = tabs->getCurrentTabIndex();
            bool closed = true;

            if (sure)
            {
                tabs->removeTab (tabIndex);
            }
            else
            {
                closed = false;
            }

            if (closed)
            {
                if (tabIndex == currentlySelectedTab)
                {    // We closed the selected tab => move to previous tab
                    if (currentlySelectedTab > 0)
                    {
                        currentlySelectedTab = currentlySelectedTab - 1;
                    }
                }
                else if (tabIndex < currentlySelectedTab)
                {
                    currentlySelectedTab = currentlySelectedTab - 1;
                }
                tabs->setCurrentTabIndex(currentlySelectedTab, false);
                saveSettings();
            }
            if (callback)
                callback (closed);
        };

        if (ed->getCodeDocument().hasChangedSinceSavePoint())
        {
            AW::showOkCancelBox (AlertWindow::QuestionIcon, "Are you sure?", "There might be some unsaved changes, are you sure?", "Yes", "No", this, close);
        }
        else
        {
            close (true);
        }
        return;
    }
    if (callback)
        callback (true);
}

// Asynchronous: the callback gets the answer (true = close); it runs inside the
// call when nothing is unsaved.
void CtrlrLuaMethodEditor::canCloseWindow (std::function<void (bool)> callback)
{
    bool hasUnsavedChanges = false;
    CtrlrLuaMethodEditorTabs *tabs = methodEditArea->getTabs();
    CtrlrLuaMethodCodeEditor *ed;
    for (int i = 0; i < tabs->getNumTabs(); i++)
    {
        ed = dynamic_cast<CtrlrLuaMethodCodeEditor*>(methodEditArea->getTabs()->getTabContentComponent(i));
        if (ed)
        {
            if (ed->getCodeDocument().hasChangedSinceSavePoint())
            {
                hasUnsavedChanges = true;
                break;
            }
        }
    }
    if (hasUnsavedChanges)
    {
        Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
        AW::showYesNoCancelBox(AlertWindow::QuestionIcon, "Save changes ("+getOwner().getName()+")", "There are unsaved changes in Lua code. Do you want to save them before closing ?", "Save", "Discard", "Cancel", this,
                               [safeThis, callback] (int ret)
        {
            if (safeThis == nullptr)
            {    // Closed meanwhile
                callback (false);
            }
            else if (ret == 0)
            {    // Cancel
                callback (false);
            }
            else if (ret == 1)
            {    // Save all
                safeThis->saveAndCompilAllMethods();
                callback (true);
            }
            else
            {    // Discard
                callback (true);
            }
        });
    }
    else
    {
        callback (true);
    }
}
void CtrlrLuaMethodEditor::updateTabs()
{
    for (int i=0; i<methodEditArea->getTabs()->getNumTabs(); i++)
    {
        CtrlrLuaMethodCodeEditor *ed = dynamic_cast<CtrlrLuaMethodCodeEditor*>(methodEditArea->getTabs()->getTabContentComponent(i));
        if (ed != nullptr)
        {
            if (ed->getMethod())
            {
                if (ed->getMethod()->isValid())
                {
                    methodEditArea->getTabs()->setTabBackgroundColour(i, Colours::white);
                }
                else
                {
                    methodEditArea->getTabs()->setTabBackgroundColour(i, Colours::red.brighter(0.6f));
                }
            }
        }
    }
}

void CtrlrLuaMethodEditor::tabChanged(CtrlrLuaMethodCodeEditor *codeEditor, const bool save, const bool recompile)
{
    if (codeEditor == nullptr)
    {
        jassertfalse; // that's not nice
        return;
    }

    for (int i=0; i<methodEditArea->getTabs()->getNumTabs(); i++)
    {
        if (methodEditArea->getTabs()->getTabContentComponent(i) == codeEditor)
        {
            const String n = methodEditArea->getTabs()->getTabNames() [i];

            if (codeEditor->getMethod())
            {
                if (!n.endsWith("*"))
                {
                    if (codeEditor->getMethod()->getName() != n)
                    {
                        /* the name of the method changed, update it */
                        methodEditArea->getTabs()->setTabName (i, codeEditor->getMethod()->getName());
                    }
                }
                else
                {
                    if (codeEditor->getMethod()->getName() != n.substring(0, n.length()-1))
                    {
                        methodEditArea->getTabs()->setTabName (i, codeEditor->getMethod()->getName() + "*");
                    }
                }
            }

            if (codeEditor->getCodeDocument().hasChangedSinceSavePoint())
            {
                if (n.endsWith("*"))
                {
                    return;
                }
                else
                {
                    methodEditArea->getTabs()->setTabName (i, n + "*");
                }
            }
            else if (n.endsWith("*"))
            {
                methodEditArea->getTabs()->setTabName (i, n.substring (0,n.length()-1));
            }
        }
    }

    if (codeEditor->getMethod() && (recompile || save))
    {
        // methodEditArea->insertOutput (codeEditor->getMethod()->getLastError(), codeEditor->getMethod()->isValid() ? Colours::green : Colours::red);
        methodEditArea->insertOutput(codeEditor->getMethod()->getLastError());
    }

    updateTabs();
}

void CtrlrLuaMethodEditor::setCurrentTab (CtrlrLuaMethod *methodToSetAsCurrent)
{
    for (int i=0; i<methodEditArea->getTabs()->getNumTabs(); i++)
    {
        if (methodEditArea->getTabs()->getTabContentComponent(i))
        {
            CtrlrLuaMethodCodeEditor *editor = dynamic_cast<CtrlrLuaMethodCodeEditor *>(methodEditArea->getTabs()->getTabContentComponent(i));
            if (editor)
            {
                if (editor->getMethod() == methodToSetAsCurrent)
                {
                    methodEditArea->getTabs()->setCurrentTabIndex (i);
                    return;
                }
            }
        }
    }
}

CtrlrLuaMethodCodeEditor *CtrlrLuaMethodEditor::getEditorForMethod (CtrlrLuaMethod *method)
{
    for (int i=0; i<methodEditArea->getTabs()->getNumTabs(); i++)
    {
        if (methodEditArea->getTabs()->getTabContentComponent(i))
        {
            CtrlrLuaMethodCodeEditor *editor = dynamic_cast<CtrlrLuaMethodCodeEditor *>(methodEditArea->getTabs()->getTabContentComponent(i));
            if (editor)
            {
                if (editor->getMethod() == method)
                    return (editor);
            }
        }
    }
    return (nullptr);
}

void CtrlrLuaMethodEditor::createNewTab(CtrlrLuaMethod* method)
{
    if (method == nullptr)
    {
        jassertfalse; // don't do that
        return;
    }

    CtrlrLuaMethodCodeEditor* methodEditor = new CtrlrLuaMethodCodeEditor(*this, method, sharedSearchTabsValue);
    methodEditor->addKeyListener(this);
    methodEditArea->getTabs()->addTab(method->getName(), Colours::white, methodEditor, true, -1);
    methodEditArea->getTabs()->setCurrentTabIndex(methodEditArea->getTabs()->getNumTabs() - 1, true);
    saveSettings(); // save settings
}
void CtrlrLuaMethodEditor::saveSettings()
{
    String settings;
    StringArray openedMethod;
    for (int i=0; i<methodEditArea->getTabs()->getNumTabs(); i++)
    {
        CtrlrLuaMethodCodeEditor *ed = dynamic_cast<CtrlrLuaMethodCodeEditor*>(methodEditArea->getTabs()->getTabContentComponent(i));
        if (ed != nullptr)
        {
            if (ed->getMethod())
            {
                openedMethod.add (ed->getMethod()->getUuid().toString());
            }
        }
    }

    if (methodTree->getRootItem())
    {
        std::unique_ptr<XmlElement> treeState(methodTree->getOpennessState(true));

        if (treeState)
        {
            settings << treeState->createDocument("");
            settings << ";";
        }
        settings << openedMethod.joinIntoString(":");
        componentTree.setProperty (Ids::luaMethodEditor, settings, nullptr);
    }
}

// Added v8.0.100 "Reveal in Method Tree" of a tab's right-click menu: opens the groups above the
// method in the tree, selects the method and scrolls to it (John Goodland).
void CtrlrLuaMethodEditor::revealMethodInTree (CtrlrLuaMethod *method)
{
    auto *rootItem = methodTree != nullptr ? dynamic_cast<CtrlrValueTreeEditorItem *> (methodTree->getRootItem()) : nullptr;
    if (method == nullptr || rootItem == nullptr)
        return;

    // The trees from the method up to the tree's root
    Array<ValueTree> path;
    for (ValueTree t = method->getMethodTree(); t.isValid(); t = t.getParent())
    {
        path.add (t);
        if (t == rootItem->getTree())
            break;
    }
    if (path.isEmpty() || path.getLast() != rootItem->getTree())
        return;

    // Down from the root, opening each group on the way
    TreeViewItem *item = rootItem;
    for (int i = path.size() - 2; i >= 0; --i)
    {
        item->setOpen (true); // makes its sub-items
        TreeViewItem *next = nullptr;
        for (int j = 0; j < item->getNumSubItems() && next == nullptr; ++j)
            if (auto *child = dynamic_cast<CtrlrValueTreeEditorItem *> (item->getSubItem (j)))
                if (child->getTree() == path[i])
                    next = child;
        if (next == nullptr)
            return;
        item = next;
    }

    item->setSelected (true, true);
    methodTree->scrollToKeepItemVisible (item);
}

// Value tree GUI stuff
const String CtrlrLuaMethodEditor::getUniqueName (const ValueTree &item) const
{
    if (item.hasType (Ids::luaMethod))
    {
        return (item.getProperty(Ids::luaMethodName).toString());
    }
    if (item.hasType(Ids::luaMethodGroup))
    {
        return (item.getProperty (Ids::name).toString());
    }
    if (item.hasType(Ids::luaManagerMethods))
    {
        return ("LUA");
    }

    return ("Unknown");
}

const AttributedString CtrlrLuaMethodEditor::getDisplayString(const ValueTree &item)    const
{
    AttributedString str;
    
    // v5.6.30
    //Font fNormal = owner.getOwner().getFontManager().getDefaultNormalFont();
    //Font fSmall = owner.getOwner().getFontManager().getDefaultSmallFont();

    // Back to v5.3.198 & 5.3.201
    Font fNormal = Font(12.0f, Font::plain); // Added v5.6.31
	// Font fNormal = Font("<Monospaced>", 12.0f, Font::plain);
    Font fMedium = Font(14.0f, Font::plain); // Added v5.6.31
	// Font fMedium = Font("<Monospaced>", 14.0f, Font::plain);
	Font fSmall = Font(10.0f, Font::plain); // Added v5.6.31
    // Font fSmall = Font("<Monospaced>", 10.0f, Font::plain); // Added v5.6.31
    Font fSmallItalic = Font(10.0f, Font::italic);
	// Font fSmallItalic = Font("<Monospaced>", 10.0f, Font::italic);
    
    const bool builtIn = CtrlrLuaMethodManager::isInBuiltInGroup (item); // Added v8.0.100. Read only, in grey (John Goodland's v8.67)

    if (item.getType () == Ids::luaMethod)
    {
        Colour text;

        if (builtIn)
            text = Colours::grey;
        else if ((bool)item.getProperty(Ids::luaMethodValid) == false)
            text = Colours::red;
        else
            text = Colours::black;

        str.append (item.getProperty(Ids::luaMethodName).toString()+"\n", fNormal, text);

        if ((int)item.getProperty(Ids::luaMethodSource) == CtrlrLuaMethod::codeInFile)
        {
            // str.append (File::descriptionOfSizeInBytes (owner.getLuaMethodSourceFile(&item).getSize()), fSmall, text.brighter(0.2f)); // Removed v5.6.31
            str.append(File::descriptionOfSizeInBytes(owner.getLuaMethodSourceFile(&item).getSize()), fSmallItalic, text.brighter(0.2f)); // Added v5.6.31
        }
        else
        {
            str.append (File::descriptionOfSizeInBytes (item.getProperty(Ids::luaMethodCode).toString().length()), fSmall, text.brighter(0.2f));
        }

        str.setJustification (Justification::left);
    }

    if (item.getType() == Ids::luaMethodGroup)
    {
        // str.append(item.getProperty(Ids::name), fNormal, Colours::black); //Removed v5.6.31
        str.append(item.getProperty(Ids::name), fMedium, builtIn ? Colours::grey : Colours::black); // Added v5.6.31
        str.append (" ["+String(item.getNumChildren())+"]", fSmall, builtIn ? Colours::grey : Colours::darkgrey); // Added v5.6.31

        str.setJustification (Justification::left);
    }

    if (item.getType() == Ids::luaManagerMethods)
    {
        str.append ("LUA", fNormal.boldened(), Colours::black);

        str.setJustification (Justification::left);
    }

    return (str);
}

const Font CtrlrLuaMethodEditor::getItemFont(const ValueTree &item) const
{
    if (item.hasType(Ids::luaManagerMethods) || item.hasType(Ids::luaMethodGroup))
    {
        return (Font (14.0, Font::bold));
    }

    return (Font(12.0f, Font::plain));
}

Drawable* CtrlrLuaMethodEditor::getIconForItem (const ValueTree &item) const
{
    if (item.hasType (Ids::luaMethod))
    {
        if ((int)item.getProperty (Ids::luaMethodSource) == (int)CtrlrLuaMethod::codeInProperty)
        {
            return gui::createDrawable(BIN2STR(cog_svg));
        }

        if ((int)item.getProperty (Ids::luaMethodSource) == (int)CtrlrLuaMethod::codeInFile)
        {
            if (owner.getLuaMethodSourceFile(&item).existsAsFile())
            {
                // Added v8.0.100. A file of the scripts folder (external editing). By name: the
                // BinaryData.h of JuceLibraryCode/ comes first on the include path and lists only older files.
                int linkSize = 0;
                const char *link = BinaryData::getNamedResource ("link_svg", linkSize);
                if (link != nullptr && owner.getCtrlrLuaManager().isWorkspaceLink (item))
                {
                    return gui::createDrawable(String (link, (size_t)linkSize));
                }

                return gui::createDrawable(BIN2STR(file_svg));
            }
            else
            {
                return gui::createDrawable(BIN2STR(radio_svg));
            }
        }
    }
    else if (item.hasType (Ids::luaMethodGroup))
    {
        return gui::createDrawable(BIN2STR(folder_svg));
    }
    else if (item.hasType (Ids::luaManagerMethods))
    {
        return gui::createDrawable(BIN2STR(folder_open_svg));
    }

    return gui::createDrawable(BIN2STR(radio_svg));
}

void CtrlrLuaMethodEditor::itemClicked (const MouseEvent &e, ValueTree &item)
{
    if (e.mods.isPopupMenu())
    {
        if ( item.hasType (Ids::luaManagerMethods) || item.hasType (Ids::luaMethodGroup) )
        {
            const bool builtIn = CtrlrLuaMethodManager::isInBuiltInGroup (item); // Added v8.0.100. Read only
            PopupMenu m;
            m.addSectionHeader ("Group operations");
            m.addItem (1, "Add method", !builtIn);
            m.addItem(10, "Add table", !builtIn);
            m.addItem(11, "Add class", !builtIn);
            m.addItem (2, "Add files", !builtIn);
            m.addItem (3, "Add group", !builtIn);
            m.addSeparator();
            bool isMethodGroup = item.hasType(Ids::luaMethodGroup);
            if (isMethodGroup)
            {
                m.addItem (4, "Remove group", !builtIn);
                m.addItem (5, "Rename group", !builtIn);
            }
            else
            {    // Root element => add a menu to convert method to filesto files
                m.addItem(4, "Convert to files...");
            }

            m.addSeparator();
            m.addItem (6, "Sort by name");
            m.addItem (7, "Sort by size");

            if (owner.getCtrlrLuaManager().getWorkspaceInUse() != File())
            {
                m.addSeparator();
                m.addItem (15, "Scan workspace for new files");
            }

            // The menu is asynchronous; the code after it runs in the callback,
            // which does nothing if the editor is gone.
            Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
            PU::show (m, [this, safeThis, item, isMethodGroup] (const int ret)
            {
                if (safeThis == nullptr)
                    return;

                if (ret == 1)
                {
                    addNewMethod (item);
                }
                else if (ret == 2)
                {
                    addMethodFromFile (item);
                }
                else if (ret == 10)
                {
                    addNewTable(item);
                }
                else if (ret == 11)
                {
                    addNewClass(item);
                }
                else if (ret == 3)
                {
                    addNewGroup (item);
                }
                else if (ret == 4)
                {
                    if (isMethodGroup)
                    {    // Case of a method group => remove group
                        removeGroup(item);
                    }
                    else
                    {    // Case of to root element => export to files
                        convertToFiles();
                    }
                }
                else if (ret == 5)
                {
                    renameGroup (item);
                }
                else if (ret == 6)
                {
                    ChildSorter sorter(true,*this);
                    getMethodManager().getManagerTree().sort (sorter, nullptr, false);

                    triggerAsyncUpdate();
                }
                else if (ret == 7)
                {
                    ChildSorter sorter(false,*this);
                    getMethodManager().getManagerTree().sort (sorter, nullptr, false);

                    triggerAsyncUpdate();
                }
                else if (ret == 15)
                {
                    owner.getCtrlrLuaManager().scanAndImportNewFilesFromWorkspace();
                }
            });
        }
        else if (item.hasType(Ids::luaMethod))
        {
            PopupMenu m;
            m.addSectionHeader ("Method " + item.getProperty(Ids::luaMethodName).toString());
            if ((int)item.getProperty(Ids::luaMethodSource) == CtrlrLuaMethod::codeInFile)
            {
                if (!owner.getLuaMethodSourceFile(&item).existsAsFile())
                {
                    m.addItem (12, "Locate file on disk");
                }
                else
                {
#if JUCE_MAC
                    m.addItem (13, "Reveal in Finder");
#elif JUCE_WINDOWS
                    m.addItem (13, "Reveal in Explorer");
#else
                    m.addItem (13, "Reveal in File Manager");
#endif
                }
            }

            m.addSeparator();
            m.addItem (2,"Remove method", !CtrlrLuaMethodManager::isInBuiltInGroup (item));

            // The menu is asynchronous; the code after it runs in the callback,
            // which does nothing if the editor is gone.
            Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
            PU::show (m, [this, safeThis, item] (const int ret)
            {
                if (safeThis == nullptr)
                    return;

                if (ret == 11)
                {
                    /* convert a in-memory method to a file based one */
                }
                else if (ret == 12)
                {
                    /* locate a missing file on disk */
                }
                else if (ret == 13)
                {
                    owner.getLuaMethodSourceFile (&item).revealToUser();
                }
                else if (ret == 10)
                {
                    /* convert a method from a file to a in-memory property */
                }
                else if (ret == 2)
                {
                    /* remove a method */
                    String question = "Delete the selected method?";
                    if (owner.getCtrlrLuaManager().isWorkspaceLink (item))
                    {
                        question << "\n\nIts file in the scripts folder is deleted too:\n" << owner.getLuaMethodSourceFile (&item).getFullPathName();
                    }

                    AW::showOkCancelBox (AlertWindow::QuestionIcon, "Are you sure?", question, "Yes", "No", this,
                                         [this, safeThis, item] (bool sure)
                    {
                        if (safeThis == nullptr || !sure)
                            return;
                        {
                            methodEditArea->closeTabWithMethod (item);
                            getMethodManager().removeMethod (item.getProperty(Ids::uuid).toString());
                        }

                        triggerAsyncUpdate();
                    });
                }
            });
        }
    }
}

void CtrlrLuaMethodEditor::itemDoubleClicked (const MouseEvent &e, ValueTree &item)
{
    setEditedMethod (Uuid(item.getProperty(Ids::uuid).toString()));
}

const bool CtrlrLuaMethodEditor::renameItem(const ValueTree &item, const String &newName) const
{
    return (!item.hasType (Ids::luaMethodGroup) || !refusedForWorkspaceClash (item, item.getParent(), newName));
}

// Added v8.0.100. External editing: a move or rename that would put a method's file where a file
// is already is refused with a message, so the tree and the scripts folder stay in step.
bool CtrlrLuaMethodEditor::refusedForWorkspaceClash (const ValueTree &node, const ValueTree &newParent, const String &newGroupName) const
{
    const StringArray clashes = owner.getCtrlrLuaManager().getWorkspaceMoveClashes (node, newParent, newGroupName);
    if (clashes.isEmpty())
    {
        return (false);
    }

    AW::showMessageBox (AlertWindow::WarningIcon, "Scripts folder",
                        "Not moved: these files are in the way in the scripts folder:\n\n" + clashes.joinIntoString ("\n")
                        + "\n\nMove, rename or delete them first.");
    return (true);
}

const bool CtrlrLuaMethodEditor::canBeRenamed(const ValueTree &item) const
{
    if (CtrlrLuaMethodManager::isInBuiltInGroup (item))
    {
        return (false);
    }

    if ( item.getType() == Ids::luaMethod && ((int)item.getProperty(Ids::luaMethodSource) == CtrlrLuaMethod::codeInProperty) )
    {
        return (true);
    }

    if (item.getType() == Ids::luaMethodGroup)
    {
        return (true);
    }

    return (false);
}

const bool CtrlrLuaMethodEditor::isInterestedInDragSource(const ValueTree &item, const DragAndDropTarget::SourceDetails &dragSourceDetails) const
{
    if (CtrlrLuaMethodManager::isInBuiltInGroup (item))
    {
        return (false); // Added v8.0.100. The Built-In group takes nothing in
    }

    if (item.hasType(Ids::luaMethodGroup) || item.hasType(Ids::luaManagerMethods))
    {
        return (true);
    }

    return (false);
}

var CtrlrLuaMethodEditor::getDragSourceDescription(Array <ValueTree> &selectedTreeItems)
{
    String returnValue;

    for (int i=0; i<methodTree->getNumSelectedItems(); i++)
    {
        CtrlrValueTreeEditorItem *item = dynamic_cast<CtrlrValueTreeEditorItem*>(methodTree->getSelectedItem(i));

        if (item != nullptr)
        {
            returnValue << item->getItemIdentifierString() + ";";
        }
    }

    return (returnValue);
}

void CtrlrLuaMethodEditor::itemDropped (ValueTree &targetItem, const DragAndDropTarget::SourceDetails &dragSourceDetails, int insertIndex)
{
    if ( (targetItem.hasType(Ids::luaMethodGroup) || targetItem.hasType(Ids::luaManagerMethods)) && insertIndex == 0 )
    {
        StringArray ar;
        ar.addTokens (dragSourceDetails.description.toString(), ";", "\"'");

        Array<ValueTree> items;
        for (int i=0; i<ar.size(); i++)
        {
            CtrlrValueTreeEditorItem *sourceItem = dynamic_cast<CtrlrValueTreeEditorItem*>(methodTree->findItemFromIdentifierString (ar[i]));
            if (sourceItem != nullptr)
            {
                items.add (sourceItem->getTree());
            }
        }

        moveToGroup (items, targetItem);
    }
}

void CtrlrLuaMethodEditor::moveToGroup (const Array<ValueTree> &items, ValueTree targetGroup)
{
    for (auto child : items)
    {
        // Built-In items stay: a utility moved out would be added again at the next load.
        if (CtrlrLuaMethodManager::isInBuiltInGroup (child) || refusedForWorkspaceClash (child, targetGroup))
        {
            continue;
        }

        ValueTree parent = child.getParent();
        parent.removeChild (child, nullptr);
        targetGroup.addChild (child, -1, nullptr);
    }

    triggerAsyncUpdate();
}

void CtrlrLuaMethodEditor::handleAsyncUpdate()
{
    updateRootItem();
}



ChildSorter::ChildSorter(const bool _sortByName, CtrlrLuaMethodEditor &_parent) :sortByName(_sortByName),parent(_parent)
{
}

int ChildSorter::compareElements (ValueTree first, ValueTree second)
{
    if (sortByName)
    {
        return (first.getProperty(Ids::luaMethodName).toString().compareNatural (second.getProperty(Ids::luaMethodName).toString()));
    }
    else
    {
        int firstSize, secondSize;

        if ((int)first.getProperty(Ids::luaMethodSource) == CtrlrLuaMethod::codeInFile)
        {
            firstSize = parent.getOwner().getLuaMethodSourceFile(&first).getSize();
        }
        else
        {
            firstSize = first.getProperty (Ids::luaMethodCode).toString().length();
        }

        if ((int)second.getProperty(Ids::luaMethodSource) == CtrlrLuaMethod::codeInFile)
        {
            secondSize = parent.getOwner().getLuaMethodSourceFile(&second).getSize();
        }
        else
        {
            secondSize = second.getProperty (Ids::luaMethodCode).toString().length();
        }

        if (firstSize > secondSize)
        {
            return (-1);
        }
        else
        {
            return (1);
        }
    }
}

StringArray CtrlrLuaMethodEditor::getMenuBarNames()
{
    const char* const names[] = { "File", "Edit", nullptr}; // Removed 5.6.34. Help is now useless since we have the shortcuts displayed in the menu items. nullptr is mandatory to tell the process to stop the at the last member of array.
    return StringArray (names);
}

PopupMenu CtrlrLuaMethodEditor::getMenuForIndex(int topLevelMenuIndex, const String &menuName)
{
    // Make sure your command manager is available before trying to use it.
    auto* commandManager = &owner.getCtrlrManagerOwner().getCommandManager();

    PopupMenu menu;

    if (commandManager == nullptr)
    {
        // The command manager is not available.
        // You should put the original code back here using `menu.addItem()`
        // so that the menu works even if the command manager is not available.
        // I'll provide an example below.
        
        // This is a temporary fix to get your menus working again:
        if (topLevelMenuIndex == 0) // File Menu
        {
            menu.addItem (LuaMethodEditorCommandIDs::fileSave, "Save");
            // ... all the other original addItem() calls
        }
        else if (topLevelMenuIndex == 1) // Edit Menu
        {
            menu.addItem(LuaMethodEditorCommandIDs::editSearch, "Search");
            // ... all the other original addItem() calls
        }
        return menu;
    }

    // This is the correct, permanent solution that uses the command manager.
    // Assuming 'commandManager' is now a valid pointer.
    if (topLevelMenuIndex == 0) // File Menu
    {
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::fileSave);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::fileSaveAndCompile);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::fileSaveAndCompileAll);
        menu.addSeparator();
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::fileCloseCurrentTab);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::fileCloseAllTabs);
        menu.addSeparator();
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::fileConvertToFiles);
        menu.addCommandItem (commandManager, CtrlrEditor::doPanelScanExternalFolder); // Added v8.0.100. External editing
        menu.addSeparator();
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::fileClose);
    }
    else if (topLevelMenuIndex == 1) // Edit Menu
    {
        // Existing Edit commands
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editSearch);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editFindAndReplace);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editDebugger);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editConsole);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editClearOutput);
        menu.addSeparator();
        // Adding the new commands with their shortcuts
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editSingleLineComment);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editMultiLineComment);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editDuplicateLine);
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editGoToLine);
        menu.addSeparator();
        menu.addCommandItem (commandManager, LuaMethodEditorCommandIDs::editPreferences);
    }
        
    // The previous section for "Key Commands" (topLevelMenuIndex == 2)
    // is now obsolete and can be safely removed, as the shortcuts will
    // automatically be displayed next to their commands in the main menus.
    
    return menu;
}

void CtrlrLuaMethodEditor::menuItemSelected(int menuItemID, int topLevelMenuIndex) // Updated v5.6.34.
{
    // This function should be empty or handle only menu items NOT registered with the ApplicationCommandManager.
    // The command manager will handle the rest.
    switch (menuItemID)
    {
        case LuaMethodEditorCommandIDs::fileClose:
        {
            // This close handle seems to be doing some custom modal state handling,
            // so it may be necessary to keep it here.
            if (isCurrentlyModal())
                exitModalState(-1);

            Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
            canCloseWindow ([safeThis] (bool canClose)
            {
                if (canClose && safeThis != nullptr)
                    safeThis->owner.getWindowManager().toggle(CtrlrPanelWindowManager::LuaMethodEditor, false);
            });
        }
        break;

        // All other command IDs (save, compile, search, etc.) should be handled by the
        // performLuaEditorCommand function and NOT here.
        default:
            break;
    }
}

void CtrlrLuaMethodEditor::saveAndCompilAllMethods()
{
    for (int i=0; i<getTabs()->getNumTabs(); i++)
    {
        CtrlrLuaMethodCodeEditor *ed = dynamic_cast<CtrlrLuaMethodCodeEditor*> (getTabs()->getTabContentComponent (i));

        if (ed)
        {
            ed->saveAndCompileDocument();
        }
    }
}

void CtrlrLuaMethodEditor::convertToFiles()
{
    // Show confirmation dialog
    const String location = owner.getPanelLuaDirPath();
    // The conversion runs in the callback, if the editor still exists.
    Component::SafePointer<CtrlrLuaMethodEditor> safeThis (this);
    AW::showOkCancelBox(AlertWindow::QuestionIcon, "Convert to files", "Do you want to convert all Lua methods to files (location=" + location + ")?", "Yes", "No", nullptr,
                        [this, safeThis, location] (bool confirm)
    {
        if (safeThis == nullptr || !confirm)
            return;

        Result res = owner.convertLuaMethodsToFiles(location);
        if (res.wasOk())
        {
            owner.luaManagerChanged();
            triggerAsyncUpdate();
        }
        else
        {
            AW::showMessageBox(AlertWindow::WarningIcon, "Convert to files", "Failed to convert Lua methods to files.\n" + res.getErrorMessage());
        }
    });
}

ValueTree &CtrlrLuaMethodEditor::getComponentTree()
{
    return (componentTree);
}

CtrlrLuaMethodEditArea *CtrlrLuaMethodEditor::getMethodEditArea()
{
    return (methodEditArea);
}

void CtrlrLuaMethodEditor::searchResultClicked (const String &methodName, const int lineNumber, const int resultPositionStart, const int resultPositionEnd)
{
//    _DBG("CtrlrLuaMethodEditor::searchResultClicked");
//    _DBG("\t"+methodName+" ln:"+STR(lineNumber)+" s:"+STR(resultPositionStart)+" e:"+STR(resultPositionEnd));

    CtrlrLuaMethod *method = getMethodManager().getMethodByName(methodName);
    if (method != nullptr)
    {
        setEditedMethod (method->getUuid());

        if (method->getCodeEditor())
        {
            CodeEditorComponent *ed = method->getCodeEditor()->getCodeComponent();
            CodeDocument &doc        = method->getCodeEditor()->getCodeDocument();
            if (ed)
            {
                ed->selectRegion (CodeDocument::Position(doc,resultPositionStart), CodeDocument::Position(doc,resultPositionEnd));
            }
        }
    }
}

void CtrlrLuaMethodEditor::insertRawDebuggerOutput(const String &debuggerOutput)
{
    if (methodEditArea->getLuaDebuggerPrompt())
        methodEditArea->getLuaDebuggerPrompt(true)->insertRawDebuggerOutput (debuggerOutput);
}

void CtrlrLuaMethodEditor::setJsonDebuggerOutput(const String &jsonData)
{
}

const String CtrlrLuaMethodEditor::getCurrentDebuggerCommand(const bool clearTheReturnedCommand)
{
    if (methodEditArea->getLuaDebuggerPrompt())
    {
        return (methodEditArea->getLuaDebuggerPrompt()->getCurrentDebuggerCommand(clearTheReturnedCommand));
    }

    return ("");
}

// Stays blocking: the Lua debugger calls it from inside a Lua hook, with the script paused.
int CtrlrLuaMethodEditor::waitForCommand()
{
    return (getParentComponent()->runModalLoop());
}

void CtrlrLuaMethodEditor::setOpenSearchTabsEnabled(bool shouldOpen)
{
    openSearchTabsEnabledState = shouldOpen;
}

bool CtrlrLuaMethodEditor::getOpenSearchTabsEnabled() const
{
    return openSearchTabsEnabledState;
}
