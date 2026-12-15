#ifndef __CTRLR_SETTINGS__
#define __CTRLR_SETTINGS__

#include "CtrlrManager/CtrlrManager.h"


class CtrlrSettings  : public Component
{
	public:
		CtrlrSettings (CtrlrManager &_owner);
		~CtrlrSettings();
		void paint (Graphics& g);
		void resized();
		static void restart(); // static: it is called after this component was deleted
		bool settingsChanged() const; // since the window was opened
		static int getHeightFor (int contentHeight, const juce::Rectangle<int> &workArea);
		JUCE_LEAK_DETECTOR(CtrlrSettings)

	private:
		CtrlrManager &owner;
		PropertyPanel* propertyPanel;
		NamedValueSet settingsWhenOpened;
};


#endif
