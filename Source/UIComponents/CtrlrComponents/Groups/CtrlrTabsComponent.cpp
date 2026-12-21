#include "stdafx.h"

#ifdef _WIN32
#pragma warning(disable:4244)
#endif

#include "CtrlrTabsComponent.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrLuaManager.h"
#include "CtrlrInlineUtilitiesGUI.h"

CtrlrTabsLF::CtrlrTabsLF(CtrlrTabsComponent &_owner) : owner(_owner)
{
}

// Sets a tab colour, or leaves it to the automatic one when the panel never chose it: the value CtrlrX
// used to save for every uiTabs, or a transparent colour. These colours were never drawn before v8.0.100,
// and most panels have the old values saved (grey and black text can't be read on a dark tab).
static void setTabColourIfChosen (TabbedButtonBar &bar, const int colourId, const Colour colour, const Colour oldDefault)
{
    if (colour == oldDefault || colour.isTransparent())
        bar.removeColour (colourId);
    else
        bar.setColour (colourId, colour);
}

int CtrlrTabsLF::getTabButtonBestWidth (int tabIndex,
                                        const String& text,
                                        int tabDepth,
                                        Button &button)
{
	Font f = owner.getOwner().getOwnerPanel().getCtrlrManagerOwner().getFontManager().getFontFromString (owner.getProperty(Ids::uiTabsTabFont));
    return f.getStringWidth (text.trim()) + getTabButtonOverlap (tabDepth) * 2;
}



void CtrlrTabsLF::drawTabButtonText (TabBarButton& button, Graphics& g, bool isMouseOver, bool isMouseDown)
{
	const Rectangle<float> area (button.getTextArea().toFloat());

    float length = area.getWidth();
    float depth  = area.getHeight();

    if (button.getTabbedButtonBar().isVertical())
        std::swap (length, depth);

	Font otherTabFont  = owner.getOwner().getOwnerPanel().getCtrlrManagerOwner().getFontManager().getFontFromString (owner.getProperty(Ids::uiTabsTabFont));
	Font activeTabFont = owner.getOwner().getOwnerPanel().getCtrlrManagerOwner().getFontManager().getFontFromString (owner.getProperty(Ids::uiTabsFrontTabFont));

    otherTabFont.setUnderline (button.hasKeyboardFocus (false));
	activeTabFont.setUnderline (button.hasKeyboardFocus (false));

    GlyphArrangement textLayout;
	textLayout.addFittedText (button.isFrontTab() ? activeTabFont : otherTabFont, button.getButtonText().trim(),
				                0.0f, 0.0f, (float) length, (float) depth,
								Justification::centred,
								jmax<int> (1, depth / 12));
    AffineTransform t;

    switch (button.getTabbedButtonBar().getOrientation())
    {
        case TabbedButtonBar::TabsAtLeft:   t = t.rotated (float_Pi * -0.5f).translated (area.getX(), area.getBottom()); break;
        case TabbedButtonBar::TabsAtRight:  t = t.rotated (float_Pi *  0.5f).translated (area.getRight(), area.getY()); break;
        case TabbedButtonBar::TabsAtTop:
        case TabbedButtonBar::TabsAtBottom: t = t.translated (area.getX(), area.getY()); break;
        default:                            jassertfalse; break;
    }

    Colour col;

    if (button.isFrontTab() && (button.isColourSpecified (TabbedButtonBar::frontTextColourId)
                                    || isColourSpecified (TabbedButtonBar::frontTextColourId)))
        col = findColour (TabbedButtonBar::frontTextColourId);
    else if (button.isColourSpecified (TabbedButtonBar::tabTextColourId)
                 || isColourSpecified (TabbedButtonBar::tabTextColourId))
        col = findColour (TabbedButtonBar::tabTextColourId);
    else
        col = button.getTabBackgroundColour().contrasting();

    const float alpha = button.isEnabled() ? ((isMouseOver || isMouseDown) ? 1.0f : 0.8f) : 0.3f;

    g.setColour (col.withMultipliedAlpha (alpha));
    textLayout.draw (g, t);
}

void CtrlrTabsLF::fillTabButtonShape (TabBarButton& button, Graphics& g, const Path& path,  bool /*isMouseOver*/, bool /*isMouseDown*/)
{
	const Colour tabBackground (button.getTabBackgroundColour());
    const bool isFrontTab = button.isFrontTab();

    g.setColour (isFrontTab ? tabBackground
                            : tabBackground.withMultipliedAlpha (0.9f));

    g.fillPath (path);

    g.setColour (button.findColour (isFrontTab ? TabbedButtonBar::frontOutlineColourId
                                               : TabbedButtonBar::tabOutlineColourId, false)
                    .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));

    g.strokePath (path, PathStrokeType (isFrontTab ? owner.getProperty(Ids::uiTabsFrontTabOutline) : owner.getProperty(Ids::uiTabsTabOutline)));
}




CtrlrTabsContentComponent::CtrlrTabsContentComponent(const ValueTree &_tabTree, CtrlrTabsComponent &_owner)
	: tabTree(_tabTree), owner(_owner)
{
	tabTree.addListener(this);
	tabBackgroundImage = owner.getOwner().getOwnerPanel().getResourceManager().getResourceAsImage(getProperty(Ids::uiTabsTabBackgroundImage));
}

CtrlrTabsContentComponent::~CtrlrTabsContentComponent()
{
	tabTree.removeListener(this);
}

const var &CtrlrTabsContentComponent::getProperty (const Identifier& name) const
{
	return (tabTree.getProperty(name));
}

void CtrlrTabsContentComponent::resized()
{
}

void CtrlrTabsContentComponent::paint (Graphics &g)
{
	g.fillAll(VAR2COLOUR(getProperty(Ids::uiTabsTabContentBackgroundColour)));

	if (tabBackgroundImage.isValid())
	{
		if ((int)getProperty (Ids::uiTabsTabBackgroundImageLayout) == 8192)
		{
			g.setTiledImageFill (tabBackgroundImage, 0, 0, (float)getProperty (Ids::uiTabsTabBackgroundImageAlpha)/255.0f);
			g.fillAll();
		}
		else
		{
			g.setColour (Colours::black.withAlpha ((float)getProperty (Ids::uiTabsTabBackgroundImageAlpha)/255.0f));
			g.drawImageWithin (tabBackgroundImage,
								0,
								0,
								getWidth(),
								getHeight(),
								RectanglePlacement(getProperty (Ids::uiTabsTabBackgroundImageLayout)));
		}
	}
}

void CtrlrTabsContentComponent::valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property)
{
	if (property == Ids::uiTabsTabBackgroundImage)
	{
		tabBackgroundImage = owner.getOwner().getOwnerPanel().getResourceManager().getResourceAsImage(getProperty(Ids::uiTabsTabBackgroundImage));
	}

	repaint();
}

void CtrlrTabsContentComponent::parentNameChanged(const String &newName)
{
	for (int i=0; i<getNumChildComponents(); i++)
	{
		CtrlrComponent *c = dynamic_cast<CtrlrComponent*>(getChildComponent(i));
		if (c!=0)
		{
			c->setProperty (Ids::componentTabName, newName);
		}
	}
}

void CtrlrTabsContentComponent::customLookAndFeelChanged(LookAndFeelBase *customLookAndFeel)
{
    for (int i=0; i<getNumChildComponents(); i++)
	{
		CtrlrComponent *c = dynamic_cast<CtrlrComponent*>(getChildComponent(i));
		if (c!=0)
		{
			c->setCustomLookAndFeel (customLookAndFeel);
		}
	}
}

CtrlrTabsInternal::CtrlrTabsInternal(CtrlrTabsComponent &_owner) : owner(_owner), TabbedComponent(TabbedButtonBar::TabsAtTop)
{
}

CtrlrTabsInternal::~CtrlrTabsInternal()
{
}

void CtrlrTabsInternal::currentTabChanged (int newCurrentTabIndex, const String &newCurrentTabName)
{
	owner.setProperty (Ids::uiTabsCurrentTab, newCurrentTabIndex);
}
//[/MiscUserDefs]

//==============================================================================
CtrlrTabsComponent::CtrlrTabsComponent (CtrlrModulator &owner)
    : CtrlrComponent(owner), lf(*this),
      ctrlrTabs (0)
{
    addAndMakeVisible (ctrlrTabs = new CtrlrTabsInternal (*this));
    ctrlrTabs->setName (L"ctrlrTabs");


    //[UserPreSize]
	ctrlrTabs->setLookAndFeel (&lf);
	owner.setProperty (Ids::modulatorVstExported, false);

	setProperty (Ids::uiTabsCurrentTabChanged, "");
	setProperty (Ids::uiTabsDepth, 24);
	setProperty (Ids::uiTabsOutlineThickness, 1);
	setProperty (Ids::uiTabsTabOutline, 0.5f);
	setProperty (Ids::uiTabsIndentThickness, 0);
	setProperty (Ids::uiTabsOrientation, 0);

	setProperty (Ids::uiTabsTabFont, FONT2STR(Font(16)));
    setProperty (Ids::uiTabsTextTabColour, (String)findColour(TextButton::textColourOffId).toString()); // 0xff909090
    setProperty (Ids::uiTabsOutlineTabColour, (String)findColour(TextButton::textColourOffId).brighter(0.2f).toString()); // 0xff303030

	setProperty (Ids::uiTabsOutlineGlobalBackgroundColour, (String)findColour(TextButton::textColourOffId).darker(0.25f).toString()); // 0x40000000 Container L,R,BTM outline
    setProperty (Ids::uiTabsOutlineGlobalColour, "0x00000000"); // 0x00000000 Main container background colour
    
    setProperty (Ids::uiTabsFrontTabOutline, 1.0f);
    setProperty (Ids::uiTabsFrontTabFont, FONT2STR(Font(16)));
	setProperty (Ids::uiTabsFrontTabTextColour, (String)findColour(TextButton::textColourOffId).toString()); // 0xff000000
    setProperty (Ids::uiTabsFrontTabOutlineColour, (String)findColour(TextButton::textColourOffId).brighter(0.5f).toString()); // 0xff000000
    
	setProperty (Ids::uiTabsAddTab, 0);
	setProperty (Ids::uiTabsRemoveTab, 0);
    //[/UserPreSize]

    setSize (256, 256);


    //[Constructor] You can add your own custom stuff here..
    //[/Constructor]
}

CtrlrTabsComponent::~CtrlrTabsComponent()
{
    //[Destructor_pre]. You can add your own custom destruction code here..
	owner.getModulatorTree().removeListener (this);
    //[/Destructor_pre]

    deleteAndZero (ctrlrTabs);


    //[Destructor]. You can add your own custom destruction code here..
    //[/Destructor]
}

//==============================================================================
void CtrlrTabsComponent::paint (Graphics& g)
{
    //[UserPrePaint] Add your own custom painting code here..
    //[/UserPrePaint]

    //[UserPaint] Add your own custom painting code here..
    //[/UserPaint]
}

void CtrlrTabsComponent::resized()
{
    //ctrlrTabs->setBounds (0, 0, getWidth() - 0, getHeight() - 0);
    //[UserResized] Add your own custom resize handling here..
	ctrlrTabs->setBounds (getUsableRect());
    //[/UserResized]
}



//[MiscUserCode] You can add your own definitions of your custom methods or any other code here...
void CtrlrTabsComponent::setComponentValue (const double newValue, const bool sendChangeMessage)
{
	if (newValue >= ctrlrTabs->getNumTabs())
		ctrlrTabs->setCurrentTabIndex(0);
	else
		ctrlrTabs->setCurrentTabIndex(newValue);

	if (sendChangeMessage)
	{
		owner.getProcessor().setValueGeneric (CtrlrModulatorValue(newValue,CtrlrModulatorValue::changedByGUI));
	}
}

double CtrlrTabsComponent::getComponentValue()
{
	return (ctrlrTabs->getCurrentTabIndex());
}

int CtrlrTabsComponent::getComponentMidiValue()
{
	return (getComponentValue());
}

double CtrlrTabsComponent::getComponentMaxValue()
{
	return (ctrlrTabs->getNumTabs()-1);
}

void CtrlrTabsComponent::modulatorChanged (CtrlrModulator *modulatorThatChanged)
{
}

void CtrlrTabsComponent::valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property)
{
	if (property == Ids::uiTabsOutlineThickness
		|| property == Ids::uiTabsIndentThickness)
	{
		ctrlrTabs->setOutline(getProperty(Ids::uiTabsOutlineThickness));
		ctrlrTabs->setIndent(getProperty(Ids::uiTabsIndentThickness));

		repaint();
	}

	else if (property == Ids::uiTabsCurrentTabChanged)
	{
		if (getProperty(property) == "")
			return;

		tabChangedCbk = owner.getOwnerPanel().getCtrlrLuaManager().getMethodManager().getMethod(getProperty(property));
	}

	else if (property == Ids::uiTabsCurrentTab)
	{
		if (ctrlrTabs->getCurrentTabIndex() != (int)getProperty (property))
		{
			ctrlrTabs->setCurrentTabIndex (getProperty(property), false);
		}

		if (tabChangedCbk && !tabChangedCbk.wasObjectDeleted())
		{
			if (tabChangedCbk->isValid())
			{
				owner.getOwnerPanel().getCtrlrLuaManager().getMethodManager().call (tabChangedCbk, &owner, (int)getProperty(property));
			}
		}
	}

	else if (property == Ids::uiTabsOutlineGlobalColour
		|| property == Ids::uiTabsOutlineGlobalBackgroundColour
		|| property == Ids::uiTabsOutlineTabColour
		|| property == Ids::uiTabsTextTabColour
		|| property == Ids::uiTabsFrontTabOutlineColour
		|| property == Ids::uiTabsFrontTabTextColour)
	{
		ctrlrTabs->setColour ( TabbedComponent::backgroundColourId, VAR2COLOUR(getProperty(Ids::uiTabsOutlineGlobalColour)) );
		ctrlrTabs->setColour ( TabbedComponent::outlineColourId, VAR2COLOUR(getProperty(Ids::uiTabsOutlineGlobalBackgroundColour)) );

		// Updated v8.0.100. The tab colours go on the TabbedButtonBar (John Goodland, v8.45): set on the
		// TabbedComponent they never reached the tab buttons, so the text had the fallback colour
		auto &bar = ctrlrTabs->getTabbedButtonBar();
		setTabColourIfChosen (bar, TabbedButtonBar::tabOutlineColourId, VAR2COLOUR(getProperty(Ids::uiTabsOutlineTabColour)), Colour (0xff303030));
		setTabColourIfChosen (bar, TabbedButtonBar::tabTextColourId, VAR2COLOUR(getProperty(Ids::uiTabsTextTabColour)), Colour (0xff909090));
		setTabColourIfChosen (bar, TabbedButtonBar::frontOutlineColourId, VAR2COLOUR(getProperty(Ids::uiTabsFrontTabOutlineColour)), Colours::black);
		setTabColourIfChosen (bar, TabbedButtonBar::frontTextColourId, VAR2COLOUR(getProperty(Ids::uiTabsFrontTabTextColour)), Colours::black);
		bar.sendLookAndFeelChange();

		repaint();
	}

	else if (property == Ids::uiTabsFrontTabFont
		|| property == Ids::uiTabsTabFont
		|| property == Ids::uiTabsFrontTabOutline
		|| property == Ids::uiTabsTabOutline)
	{
		ctrlrTabs->setLookAndFeel(0);
		ctrlrTabs->setLookAndFeel(&lf);
	}

	else if (property == Ids::uiTabsDepth)
	{
		ctrlrTabs->setTabBarDepth(getProperty(property));
	}

	else if (property == Ids::uiTabsOrientation)
	{
		ctrlrTabs->setOrientation ((TabbedButtonBar::Orientation)(int)getProperty(property));
	}

	else if (property == Ids::uiTabsTabName)
	{
		const int tabIndex = treeWhosePropertyHasChanged.getProperty(Ids::uiTabsTabIndex);
		ctrlrTabs->setTabName (tabIndex, treeWhosePropertyHasChanged.getProperty(property));
	}

	else if (property == Ids::uiTabsTabBackgroundColour)
	{
		const int tabIndex = treeWhosePropertyHasChanged.getProperty(Ids::uiTabsTabIndex);
		ctrlrTabs->setTabBackgroundColour (tabIndex, VAR2COLOUR(treeWhosePropertyHasChanged.getProperty(property)));
	}

	else if (property == Ids::uiTabsAddTab)
	{
		if (CtrlrComponent::restoreStateInProgress)
			return;

		if ((bool)getProperty(property) == true)
		{
			ValueTree v(Ids::uiTabsTab);
			getComponentTree().addChild (v, -1, 0);
		}

		setProperty(property, false);
        updatePropertiesPanel(); // Updates the property pane with new tab props
	}

	else if (property == Ids::uiTabsRemoveTab)
	{
		if (CtrlrComponent::restoreStateInProgress)
			return;

		if ((bool)getProperty(property) == true)
		{
			PopupMenu m;
			for (int i=0; i<ctrlrTabs->getNumTabs(); i++)
			{
				m.addItem (i+1, ctrlrTabs->getTabNames() [i]);
			}
			// The menu is asynchronous; the removal runs in the callback, which
			// does nothing if the tabs component is gone. The property is reset at once, as
			// before. The properties panel is refreshed in the callback, after the menu, as
			// before: a refresh scrolls the panel to the top, which must not happen under the
			// open menu.
			Component::SafePointer<CtrlrTabsComponent> safeThis (this);
			PU::show (m, [this, safeThis] (const int ret)
			{
				if (safeThis == nullptr)
					return;
				const auto afterAnswer = [this]
				{
					updatePropertiesPanel();  // Updates the property pane with new tab props
					if (restoreStateInProgress == false)
						resized();
				};
				if (ret > 0)
				{
					// The question is asynchronous too; the removal and the refresh run after it.
					AW::showOkCancelBox(AlertWindow::QuestionIcon, "Removing tab", "Are you sure you want to remove this tab? All child components in it will also be removed",
					                    String(), String(), nullptr, [this, safeThis, ret, afterAnswer] (bool remove)
					{
						if (safeThis == nullptr)
							return;
						if (remove)
						{
							getComponentTree().removeChild (ret-1, 0);
						}
						afterAnswer();
					});
					return;
				}
				afterAnswer();
			});

			// The reset comes back here with false; that call must not refresh the panel.
			const ScopedValueSetter<bool> resetting (resettingRemoveTab, true);
			setProperty(property, false);
		}
		else if (resettingRemoveTab == false)
		{
			setProperty(property, false);
			updatePropertiesPanel();  // Updates the property pane with new tab props
		}
	}
	else
	{
		CtrlrComponent::valueTreePropertyChanged(treeWhosePropertyHasChanged, property);
	}

	if (restoreStateInProgress == false)
	{
		resized();
	}
}

void CtrlrTabsComponent::valueTreeChildAdded (ValueTree& parentTree, ValueTree& childWhichHasBeenAdded)
{
	addTab(childWhichHasBeenAdded);
}

void CtrlrTabsComponent::valueTreeChildRemoved (ValueTree& parentTree, ValueTree& childWhichHasBeenRemoved, int)
{
	removeTab(childWhichHasBeenRemoved);
}

bool CtrlrTabsComponent::isOwned(CtrlrComponent *componentToCheck)
{
	for (int i=0; i<ctrlrTabs->getNumTabs(); i++)
	{
		for (int j=0; j<ctrlrTabs->getTabContentComponent(i)->getNumChildComponents(); j++)
		{
			CtrlrComponent *child = dynamic_cast<CtrlrComponent*>(ctrlrTabs->getTabContentComponent(i)->getChildComponent(j));
			if (child == componentToCheck)
			{
				return (true);
			}
		}
	}

	return (false);
}

void CtrlrTabsComponent::setOwned (CtrlrComponent *componentToOwn, const int subIndexInGroup, const bool shouldOwnThisComponent)
{
	if (componentToOwn == nullptr)
		return;

	if (shouldOwnThisComponent)
	{
		componentToOwn->setProperty (Ids::componentTabName, owner.getName(), true);
		componentToOwn->setProperty (Ids::componentTabId, subIndexInGroup, true);
		componentToOwn->setProperty (Ids::componentGroupped, true, true);
		
		// NEW FIX: If the component is being dragged by the user,
		// we clear the Group property so the Tab becomes the primary owner.
		if (auto* dragContainer = DragAndDropContainer::findParentDragContainerFor(this)) // Updated v5.6.36
		{
			if (dragContainer->isDragAndDropActive())
			{
				if (componentToOwn->getProperty(Ids::componentGroupName).toString().isNotEmpty())
				{
					componentToOwn->setProperty(Ids::componentGroupName, String(), true);
				}
			}
		}
		
		if (ctrlrTabs->getTabContentComponent(subIndexInGroup))
			ctrlrTabs->getTabContentComponent(subIndexInGroup)->addAndMakeVisible (componentToOwn);
	}
	else
	{
		owner.getOwnerPanel().getEditor()->getCanvas()->addAndMakeVisibleNg (componentToOwn);
		componentToOwn->setProperty (Ids::componentGroupped, false, true);

        if (!getOwner().getOwnerPanel().isSchemeAtLeast(1))
		{
            componentToOwn->setProperty (Ids::componentTabName, "", false);
		}
	}
}

void CtrlrTabsComponent::canvasStateRestored()
{
	Array <CtrlrModulator*> children = owner.getOwnerPanel().getModulatorsWithProperty(Ids::componentTabName, owner.getName());

	for (int i=0; i<children.size(); i++)
	{
		if (children[i]->getComponent())
		{
			if (getOwner().getOwnerPanel().isSchemeAtLeast(1))
			{
				if ((bool)children[i]->getComponent()->getProperty(Ids::componentGroupped))
				{
					setOwned (children[i]->getComponent(), children[i]->getComponent()->getProperty(Ids::componentTabId));
				}
			}
			else
			{
				setOwned (children[i]->getComponent(), children[i]->getComponent()->getProperty(Ids::componentTabId));
			}
		}
	}
}

void CtrlrTabsComponent::addTab(const ValueTree tabToAdd)
{
	ValueTree tabTree = tabToAdd;

	const int tabId = ctrlrTabs->getNumTabs();

	if (!tabTree.hasProperty(Ids::uiTabsTabIndex))
		tabTree.setProperty (Ids::uiTabsTabIndex, tabId, 0);

	if (!tabTree.hasProperty(Ids::uiTabsTabName))
		tabTree.setProperty (Ids::uiTabsTabName, "Tab "+String(tabId), 0);

	if (!tabTree.hasProperty(Ids::uiTabsTabContentBackgroundColour))
		tabTree.setProperty (Ids::uiTabsTabContentBackgroundColour, (String)findColour(DocumentWindow::backgroundColourId).darker(0.1f).toString(), 0); // Colours::yellow.toString()

	if (!tabTree.hasProperty(Ids::uiTabsTabBackgroundColour))
        tabTree.setProperty (Ids::uiTabsTabBackgroundColour, (String)findColour(DocumentWindow::backgroundColourId).darker(0.1f).toString(), 0); // Colours::lightgrey.toString()

	if (!tabTree.hasProperty(Ids::uiTabsTabBackgroundImage))
		tabTree.setProperty (Ids::uiTabsTabBackgroundImage, COMBO_NONE_ITEM, 0);

	if (!tabTree.hasProperty(Ids::uiTabsTabBackgroundImageLayout))
		tabTree.setProperty (Ids::uiTabsTabBackgroundImageLayout, 36, 0);

	if (!tabTree.hasProperty(Ids::uiTabsTabBackgroundImageAlpha))
		tabTree.setProperty (Ids::uiTabsTabBackgroundImageAlpha, 255, 0);

	ctrlrTabs->addTab (	tabTree.getProperty(Ids::uiTabsTabName).toString(),
						VAR2COLOUR(tabTree.getProperty(Ids::uiTabsTabBackgroundColour)),
						new CtrlrTabsContentComponent(tabTree, *this),
						true,
						tabTree.getProperty(Ids::uiTabsTabIndex));
}

void CtrlrTabsComponent::removeTab(const ValueTree tabToRemove)
{
	const int tabId = tabToRemove.getProperty(Ids::uiTabsTabIndex);

	if (tabId >= 0)
	{
		if (ctrlrTabs->getTabContentComponent(tabId))
		{
			for (int i=0; i<ctrlrTabs->getTabContentComponent(tabId)->getNumChildComponents(); i++)
			{
				CtrlrComponent *child = dynamic_cast<CtrlrComponent*>(ctrlrTabs->getTabContentComponent(tabId)->getChildComponent(i));
				if (child != 0)
				{
					owner.getOwnerPanel().getEditor()->getCanvas()->removeComponent(child);
				}
			}
		}

		ctrlrTabs->removeTab(tabId);
	}
}

void CtrlrTabsComponent::modulatorNameChanged (const String &newName)
{
	for (int i=0; i<ctrlrTabs->getNumTabs(); i++)
	{
		CtrlrTabsContentComponent *c = dynamic_cast<CtrlrTabsContentComponent*>(ctrlrTabs->getTabContentComponent(i));
		if (c!=0)
		{
			c->parentNameChanged(newName);
		}
	}
}

bool CtrlrTabsComponent::isInterestedInDragSource (const SourceDetails &dragSourceDetails)
{
	if (dragSourceDetails.description == "__ctrlr_component_selection")
	{
		return (true);
	}

	return (false);
}

void CtrlrTabsComponent::itemDropped (const SourceDetails &dragSourceDetails)
{
	if (dragSourceDetails.description == "__ctrlr_component_selection")
	{
		if (owner.getOwnerPanel().getEditor() && owner.getOwnerPanel().getEditor()->getSelection())
		{
			AffineTransform trans = owner.getOwnerPanel().getEditor()->moveSelectionToPosition(dragSourceDetails.localPosition.getX(), dragSourceDetails.localPosition.getY()-ctrlrTabs->getTabBarDepth());

			for (int i=0; i<owner.getOwnerPanel().getEditor()->getSelection()->getNumSelected(); i++)
			{
				CtrlrComponent *c = owner.getOwnerPanel().getEditor()->getSelection()->getSelectedItem(i);

				if (c != nullptr)
				{
					if (c == this || isOwned(c) || (bool)c->getProperty(Ids::componentIsLocked) == true)
						continue;

					setOwned (c, ctrlrTabs->getCurrentTabIndex(), true);

					c->setBounds (c->getBounds().transformedBy(trans));
				}
			}
		}
	}
}

void CtrlrTabsComponent::itemDragExit (const SourceDetails &dragSourceDetails)
{
}

void CtrlrTabsComponent::itemDragEnter (const SourceDetails &dragSourceDetails)
{
}

void CtrlrTabsComponent::customLookAndFeelChanged(LookAndFeelBase *customLookAndFeel)
{
    for (int i=0; i<ctrlrTabs->getNumTabs(); i++)
    {
        dynamic_cast<CtrlrTabsContentComponent*> (ctrlrTabs->getTabContentComponent(i))->customLookAndFeelChanged(customLookAndFeel);
    }
}

Array <CtrlrComponent*> CtrlrTabsComponent::getOwnedChildren()
{
	Array <CtrlrComponent*> ar;

	for (int i=0; i<ctrlrTabs->getNumTabs(); i++)
	{
		for (int j=0; j<ctrlrTabs->getTabContentComponent(i)->getNumChildComponents(); j++)
		{
			CtrlrComponent *child = dynamic_cast<CtrlrComponent*>(ctrlrTabs->getTabContentComponent(i)->getChildComponent(j));
			if (child != nullptr)
			{
				ar.add(child);
			}
		}
	}

	return (ar);
}



void CtrlrTabsComponent::updatePropertiesPanel()
{
    CtrlrPanelProperties *props = owner.getCtrlrManagerOwner().getActivePanel()->getEditor(false)->getPropertiesPanel();
    if (props)
    {
        props->refreshAll(); // Needs extra code to prevent scrolling back to top on refresh
    }
}

//[/MiscUserCode]


//==============================================================================
#if 0
/*  -- Jucer information section --

    This is where the Jucer puts all of its metadata, so don't change anything in here!

BEGIN_JUCER_METADATA

<JUCER_COMPONENT documentType="Component" className="CtrlrTabsComponent" componentName=""
                 parentClasses="public CtrlrComponent, public CtrlrPanel::PanelListener"
                 constructorParams="CtrlrModulator &amp;owner" variableInitialisers="CtrlrComponent(owner), lf(*this)"
                 snapPixels="8" snapActive="1" snapShown="1" overlayOpacity="0.330000013"
                 fixedSize="1" initialWidth="256" initialHeight="256">
  <BACKGROUND backgroundColour="ffffff"/>
  <GENERICCOMPONENT name="ctrlrTabs" id="e0c7af1494f7ba1c" memberName="ctrlrTabs"
                    virtualName="" explicitFocusOrder="0" pos="0 0 0M 0M" class="CtrlrTabsInternal"
                    params="*this"/>
</JUCER_COMPONENT>

END_JUCER_METADATA
*/
#endif
