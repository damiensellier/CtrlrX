#ifndef CTRLRPANELVIEWPORT_H
#define CTRLRPANELVIEWPORT_H

#include "CtrlrPanelCanvas.h"
#include "CtrlrViewport.h"
#include "CtrlrMacros.h"
#include "CtrlrWindowManagers/CtrlrChildWindowContent.h"
#include "luabind/object_fwd.hpp"

class CtrlrPanelEditor;
class CtrlrPanelViewport;
class CtrlrChildWindowStatusbar;

class CtrlrMagnifierComponent  : public Component
{
	public:
		CtrlrMagnifierComponent (Component* content_) : scaleFactor (1.0), content (content_)
		{
			addAndMakeVisible (content.get());
			childBoundsChanged (content.get());
		}

		void childBoundsChanged (Component* child)
		{
			const Rectangle<int> childArea (getLocalArea (child, child->getLocalBounds()));
			setSize (childArea.getWidth(), childArea.getHeight());
		}

		double getScaleFactor() const   { return scaleFactor; }

		void setScaleFactor (double newScale)
		{
			scaleFactor = newScale;
			transform();
		}

		void setViewedComponent (Component* content_)
		{
			removeAllChildren();
			addAndMakeVisible (content.get());
			childBoundsChanged (content.get());
		}

		void transform()
		{
			const Rectangle<int> childArea (getLocalArea (content.get(), content->getLocalBounds()));
			content->setTransform (AffineTransform::scale ((float) scaleFactor, (float) scaleFactor));
		}

		JUCE_LEAK_DETECTOR(CtrlrMagnifierComponent)

	private:
		double scaleFactor;
		std::unique_ptr<Component> content;
};

class CtrlrViewportImpl : public CtrlrViewport, public KeyListener
{
	public:
		CtrlrViewportImpl(CtrlrPanelViewport *_panelViewport);
		~CtrlrViewportImpl();
		bool keyPressed (const KeyPress &key, Component *originatingComponent);
		bool keyStateChanged (bool isKeyDown, Component *originatingComponent);
		void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& wheel);

		JUCE_LEAK_DETECTOR(CtrlrViewportImpl)

	private:
		CtrlrPanelViewport *panelViewport;
};

class CtrlrDraggerOverlayComp    : public Component
{
	public:
		CtrlrDraggerOverlayComp(CtrlrViewport *_viewport) : viewport(_viewport)
		{
			setMouseCursor (MouseCursor::DraggingHandCursor);
			setAlwaysOnTop (true);
		}

		~CtrlrDraggerOverlayComp()
		{
		}

		void mouseDown (const MouseEvent& e)
		{
			if (viewport != 0)
			{
				startX = viewport->getViewPositionX();
				startY = viewport->getViewPositionY();
			}
		}

		void mouseDrag (const MouseEvent& e)
		{
			if (viewport != 0)
			{
				viewport->setViewPosition (jlimit (0, jmax (0, viewport->getViewedComponent()->getWidth() - viewport->getViewWidth()),
												startX - e.getDistanceFromDragStartX()),
											jlimit (0, jmax (0, viewport->getViewedComponent()->getHeight() - viewport->getViewHeight()),
												startY - e.getDistanceFromDragStartY()));
			}
		}

		JUCE_LEAK_DETECTOR(CtrlrDraggerOverlayComp)

		private:
			int startX, startY;
			CtrlrViewport *viewport;
};

class CtrlrPanelViewport  : public Component
{
public:
		CtrlrPanelViewport (CtrlrPanelEditor &_owner);
		~CtrlrPanelViewport();
		CtrlrPanelCanvas *getCanvas(const int canvasIndex=0)		{ return (canvasList[canvasIndex]); }
		CtrlrPanelEditor &getOwner()								{ return (owner); }
		CtrlrMagnifierComponent *getMagnifier()						{ return (magnifier); }
		void setZoom (const double zoom, int anchorX, int anchorY);
		const double getZoom ();
		void setScrollBarsShown (const bool shown);
		void dragKeyHeldDown (const bool isKeyDown);
		void setCurrentEditedCanvas(const int canvasIndex);
		void addCanvas(const String &canvasName="New Layer");
		void removeCanvas(const int canvasIndex);
		const int getNumCanvases();
		void moveCanvasUp(const int canvasIndex);
		void moveCanvasDown(const int canvasIndex);
		CtrlrPanelCanvas *getCurrentCanvas();
		void paint (Graphics& g);
		void resized();
		bool keyStateChanged (bool isKeyDown);
		void lookAndFeelChanged();
        CtrlrPanel &getPanel();
        void valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property);
        void setProperty (const Identifier& name, const var &newValue, const bool isUndoable=false);
        const var &getProperty (const Identifier& name) const;
        const var getProperty (const Identifier& name, const var &defaultReturnValue) const;
        ValueTree &getViewPortTree();

		JUCE_LEAK_DETECTOR(CtrlrPanelViewport)

	private:
		CtrlrPanelEditor &owner;
		CtrlrViewport *viewport;
		OwnedArray <CtrlrPanelCanvas> canvasList;
		CtrlrMagnifierComponent *magnifier;
		bool isSpaceDown;
		double currentZoom;
        bool vpScrollBarsShown;
};


#endif
