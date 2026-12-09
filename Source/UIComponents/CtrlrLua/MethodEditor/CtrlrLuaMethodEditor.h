#ifndef __CTRLR_LUA_METHOD_EDITOR__
#define __CTRLR_LUA_METHOD_EDITOR__

#include "CtrlrPanel/CtrlrPanelModulatorListTree.h"
#include "CtrlrWindowManagers/CtrlrPanelWindowManager.h"
#include "CtrlrLuaMethodFind.h"
#include "CtrlrLuaMethodEditArea.h"
#include "CtrlrValueTreeEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditorCommandIDs.h" // Added v5.6.34.
#include "CtrlrLuaMethodAutoCompleteManager.h" // Added v5.6.35.

class CtrlrManager;
class CtrlrLookAndFeel;
class CtrlrLuaMethodManager;
class CtrlrLuaMethodCodeEditor;
class LuaAutocompleteManager; // Added v5.6.35.

#define METHOD_NEW              "Add new method"
#define METHOD_DEL              "Delete method"
#define METHOD_FROM_TEMPLATE    "Replace with template"
#define METHOD_SAVE             "Save method"
#define FIND_AND_REPLACE        "Find and replace"
#define GROUP_NEW               "Add new group"


class ChildSorter
{
    public:
        ChildSorter (const bool _sortByName, CtrlrLuaMethodEditor &_parent);
        int compareElements (ValueTree first, ValueTree second);

    private:
        bool sortByName;
        CtrlrLuaMethodEditor &parent;
};

class CtrlrLuaMethodEditor  : public CtrlrChildWindowContent,
                              public CtrlrValueTreeEditorLookProvider,
                              public KeyListener,
                              public DragAndDropContainer,
                              public ValueTree::Listener
{
    public:
        CtrlrLuaMethodEditor (CtrlrPanel &_owner);
        ~CtrlrLuaMethodEditor();
        enum ToolbarItems
        {
            _none,
            saveMethod,
            saveAndCompileMethod,
            findInMethod
        };

        CtrlrLuaMethod *setEditedMethod (const Uuid &methodUuid);
        CtrlrLuaMethod *setEditedMethod (const String &methodName);
        CtrlrLuaMethodCodeEditor *getEditorForMethod (CtrlrLuaMethod *method);
        void highlightCode (const String &methodName, const int lineNumber);
        void createNewTab(CtrlrLuaMethod* method);
        CtrlrLuaMethodCodeEditor *getCurrentEditor();
        CtrlrLuaMethodEditArea *getMethodEditArea();
        void restoreState(const ValueTree &savedState);
        void setPositionLabelText (const String &text);

        void addNewMethod(ValueTree parentGroup=ValueTree());
        void addNewTable(ValueTree parentGroup);
        void addNewClass(ValueTree parentGroup);
        void addMethodFromFile(ValueTree parentGroup=ValueTree());

        void addNewGroup(ValueTree parentGroup=ValueTree());
        void removeGroup(ValueTree parentGroup=ValueTree());
        void renameGroup(ValueTree parentGroup=ValueTree());

        const String getUniqueName(const ValueTree &item) const;
        Drawable* getIconForItem(const ValueTree &item)    const;
        void itemClicked (const MouseEvent &e, ValueTree &item);
        void itemDoubleClicked (const MouseEvent &e, ValueTree &item);
        const bool renameItem(const ValueTree &item, const String &newName) const;
        const bool canBeRenamed(const ValueTree &item) const;
        const AttributedString    getDisplayString(const ValueTree &item)    const;
        const Font getItemFont(const ValueTree &item) const;
        const bool isInterestedInDragSource(const ValueTree &item, const DragAndDropTarget::SourceDetails &dragSourceDetails) const;
        void itemDropped (ValueTree &item, const DragAndDropTarget::SourceDetails &dragSourceDetails, int insertIndex);
        void moveToGroup (const Array<ValueTree> &items, ValueTree targetGroup);
        bool refusedForWorkspaceClash (const ValueTree &node, const ValueTree &newParent, const String &newGroupName = String()) const;
        bool scanKeyPressed (const KeyPress &key);
        void handleAsyncUpdate();
        CtrlrLuaMethodManager &getMethodManager();
        String getContentName()                    { return ("LUA Editor"); }
        uint8 getType()                            { return (CtrlrPanelWindowManager::LuaMethodEditor); }
        CtrlrPanel &getOwner();
        void paint (Graphics& g);
        void resized();
        bool keyPressed (const KeyPress& key, Component* originatingComponent);
        void closeCurrentTab();
        void closeAllTabs();
        void closeTab(const int tabIndex, std::function<void (bool)> callback = nullptr);
        void canCloseWindow (std::function<void (bool)> callback) override;
        
        void tabChanged(CtrlrLuaMethodCodeEditor *codeEditor, const bool save=false, const bool recompile=false);
        void updateTabs();
        void valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property);
        void valueTreeChildrenChanged (ValueTree &treeWhoseChildHasChanged){}
        void valueTreeParentChanged (ValueTree &treeWhoseParentHasChanged){}
        void valueTreeChildAdded (ValueTree& parentTree, ValueTree& child){}
        void valueTreeChildRemoved (ValueTree& parentTree, ValueTree& childWhichHasBeenRemoved, int){}
        void valueTreeChildOrderChanged (ValueTree& parentTreeWhoseChildrenHaveMoved, int, int){}
        TabbedComponent *getTabs();
        void updateRootItem();
        void itemChanged (ValueTree &itemTreeThatChanged);
        var getDragSourceDescription(Array <ValueTree> &selectedTreeItems);
        void setCurrentTab (CtrlrLuaMethod *methodToSetAsCurrent);
        void saveSettings();
        void revealMethodInTree (CtrlrLuaMethod *method);
        ValueTree &getComponentTree();
        StringArray getMenuBarNames();
        PopupMenu getMenuForIndex(int topLevelMenuIndex, const String &menuName);
        void menuItemSelected(int menuItemID, int topLevelMenuIndex);
        void searchResultClicked (const String &methodName, const int lineNumber, const int resultPositionStart, const int resultPositionEnd);
        void saveAndCompilAllMethods();
        void convertToFiles();
	
        /* Debugger stuff */
        void insertRawDebuggerOutput(const String &debuggerOutput);
        //void setRawDebuggerOutput(const String &debuggerOutput); JG 1/19/2025
        void setJsonDebuggerOutput(const String &jsonData);
        int waitForCommand();
        const String getCurrentDebuggerCommand(const bool clearTheReturnedCommand=true);
        void setOpenSearchTabsEnabled(bool shouldOpen); // used for toggling search closed files
        bool getOpenSearchTabsEnabled() const; // getter

        bool caseCansitive, findDialogActive;
        String lookInString, searchInString, currentSearchString;
	
        /** Autocomplete typing feature. */
        CtrlrLuaMethodAutoCompleteManager& getAutocompleteManager() { return autocompleteManager; };
	
        /** Returns the current GenericCodeEditorComponent, or nullptr if not available. */
        GenericCodeEditorComponent* getEditorComponent()
        {
            return editorComponent;
        }
		
		JUCE_LEAK_DETECTOR(CtrlrLuaMethodEditor)

private:
        juce::Value sharedSearchTabsValue;
        bool openSearchTabsEnabledState = false; // Add this private member variable
        WeakReference<CtrlrLuaMethodEditor>::Master masterReference;
        friend class WeakReference<CtrlrLuaMethodEditor>;
        File lastBrowsedSourceDir;
        CtrlrValueTreeEditorTree *methodTree;
        StretchableLayoutManager layoutManager;
        StretchableLayoutResizerBar *resizer;
        CtrlrPanel &owner;
        CtrlrLuaMethodEditArea *methodEditArea;
        CtrlrLuaMethodAutoCompleteManager autocompleteManager; // Added v5.6.35. Autocomplete typing feature.
        GenericCodeEditorComponent* editorComponent;
};

class SharedValues
{
public:
    static Value& getSearchTabsValue()
    {
        static Value searchTabsValue(var(true)); // default to true
        return searchTabsValue;
    }
    static const String& getSearchTabsLabel()
    {
        static const String label("Keep methods opened after a match");
        return label;
    }
    static const String& getAutoCompleteLabel()
    {
        static const String label("Autocomplete lua methods");
        return label;
    }
    static const String& getAutoCompleteOptionsLabel()
    {
        static const String label("Autocomplete Full (on)/Light (off)");
        return label;
    }
};
#endif
