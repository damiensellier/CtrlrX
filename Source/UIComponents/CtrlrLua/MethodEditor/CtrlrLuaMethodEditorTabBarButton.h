/*
  ==============================================================================

    CtrlrLuaMethodEditorTabBarButton.h
    Created: 19 Nov 2026 7:50:49am
    Author:  zan64

  ==============================================================================
*/

#pragma once

#include "CtrlrLuaMethodEditorTabs.h"
#include "CtrlrLuaMethodEditor.h"

// A Lua editor tab: drag it left or right to move it, right-click for "Reveal in Method Tree".
// Its tooltip is the folder of the tab's method in the method tree ("COMPONENT/TVF").
class CtrlrLuaMethodEditorTabBarButton : public TabBarButton
{
public:
    CtrlrLuaMethodEditorTabBarButton (const String& name, TabbedButtonBar& ownerBar, CtrlrLuaMethodEditorTabs& ownerTabs)
        : TabBarButton (name, ownerBar), ownerTabs (ownerTabs)
    {
    }

    String getTooltip() override
    {
        return ownerTabs.getFolderPathForTab (getIndex());
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            Component::SafePointer<CtrlrLuaMethodEditorTabBarButton> safeThis (this);

            PopupMenu menu;
            menu.addItem (1, "Reveal in Method Tree");
            menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safeThis] (int result) {
                if (safeThis == nullptr || result != 1)
                    return;

                if (auto* method = safeThis->ownerTabs.getMethodForTab (safeThis->getIndex()))
                    safeThis->ownerTabs.getMethodEditor().revealMethodInTree (method);
            });
            return; // a right-click doesn't select the tab or start a drag
        }

        dragStartX = e.getScreenX();
        isDraggingTab = false;
        TabBarButton::mouseDown (e);
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (e.mods.isLeftButtonDown())
        {
            if (!isDraggingTab && std::abs (e.getScreenX() - dragStartX) > 6)
            {
                isDraggingTab = true;
                toFront (true);
                repaint();
            }

            if (isDraggingTab)
            {
                TabbedButtonBar& bar = getTabbedButtonBar();
                const int index = bar.indexOfTabButton (this);
                const int x = e.getScreenX();

                // Move one place per event, and only when the mouse is a quarter into the next
                // tab, so the tabs don't race past each other.
                if (auto* left = bar.getTabButton (index - 1))
                {
                    const auto bounds = left->getScreenBounds();
                    if (x < bounds.getRight() - bounds.getWidth() / 4)
                    {
                        ownerTabs.moveTab (index, index - 1, false);
                        return;
                    }
                }

                if (auto* right = bar.getTabButton (index + 1))
                {
                    const auto bounds = right->getScreenBounds();
                    if (x > bounds.getX() + bounds.getWidth() / 4)
                    {
                        ownerTabs.moveTab (index, index + 1, false);
                        return;
                    }
                }
            }
        }

        TabBarButton::mouseDrag (e);
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (isDraggingTab)
        {
            isDraggingTab = false;
            repaint();
            ownerTabs.getMethodEditor().saveSettings(); // the open methods are saved in tab order
        }

        TabBarButton::mouseUp (e);
    }

    void paint (Graphics& g) override
    {
        TabBarButton::paint (g);

        if (isDraggingTab)
        {
            g.setColour (Colours::lightgreen.withAlpha (0.2f));
            g.fillRect (getLocalBounds());
        }
    }

private:
    CtrlrLuaMethodEditorTabs& ownerTabs;
    int dragStartX = 0;
    bool isDraggingTab = false;
};
