#include "stdafx.h"
#include "CtrlrLuaMethodEditorTabs.h"
#include "CtrlrLuaMethodEditor.h"
#include "CtrlrLuaMethodCodeEditor.h"
#include "CtrlrLuaMethodEditorTabBarButton.h"
#include "Core/CtrlrPanel/CtrlrPanel.h"

// Tabbed component
CtrlrLuaMethodEditorTabs::CtrlrLuaMethodEditorTabs(CtrlrLuaMethodEditor &_owner)
	:	owner(_owner),
		TabbedComponent(TabbedButtonBar::TabsAtTop)
{
	setTabBarDepth(owner.getOwner().getOwner().getProperty(Ids::ctrlrTabBarDepth)); // Tab height for horizontal bar
    getTabbedButtonBar().setMinimumTabScaleFactor(1.0); // Min tab width ratio, when total tabBar width exceeds the window width, a + sign is displayed
}

CtrlrLuaMethodEditorTabs::~CtrlrLuaMethodEditorTabs()
{
}

TabBarButton *CtrlrLuaMethodEditorTabs::createTabButton (const String &tabName, int tabIndex)
{
	TabBarButton *btn = new CtrlrLuaMethodEditorTabBarButton (tabName, getTabbedButtonBar(), *this); // Updated v8.0.100 drag to move, right-click menu, folder tooltip (John Goodland)

    CtrlrMethodEditorTabCloseButton *close = new CtrlrMethodEditorTabCloseButton(owner, tabIndex); // Added v5.6.30. Creates extra component *close
    close->setMouseCursor (MouseCursor::PointingHandCursor);
    close->setSize (22, 20); // Added v5.6.30
    btn->setExtraComponent (close, TabBarButton::afterText); // Added v5.6.30. Defines *close as extraComponent and sets its position

	return (btn);
}

void CtrlrLuaMethodEditorTabs::currentTabChanged(int newCurrentTabIndex, const String &newCurrentTabName)
{
	CtrlrLuaMethodCodeEditor * codeEditor = dynamic_cast<CtrlrLuaMethodCodeEditor*> (getCurrentContentComponent());
	if (owner.findDialogActive == true)
	{
		if (codeEditor)
			codeEditor->getCodeComponent()->showFindPanel(false);
	}
	else
	{
		if (codeEditor)
			codeEditor->getCodeComponent()->hideFindPanel();
	}
}

CtrlrLuaMethod *CtrlrLuaMethodEditorTabs::getMethodForTab (int tabIndex) const
{
    auto *codeEditor = dynamic_cast<CtrlrLuaMethodCodeEditor *> (getTabContentComponent (tabIndex));
    return codeEditor != nullptr ? codeEditor->getMethod() : nullptr;
}

// Added v8.0.100 The tab's tooltip: the groups the method is in, "COMPONENT/TVF", empty at the top
// level (John Goodland's idea).
String CtrlrLuaMethodEditorTabs::getFolderPathForTab (int tabIndex) const
{
    CtrlrLuaMethod *method = getMethodForTab (tabIndex);
    if (method == nullptr)
        return {};

    StringArray groups;
    for (ValueTree parent = method->getMethodTree().getParent(); parent.hasType (Ids::luaMethodGroup); parent = parent.getParent())
        groups.insert (0, parent.getProperty (Ids::name).toString());

    return groups.joinIntoString ("/");
}
