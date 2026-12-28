#ifndef __CTRLR_MIDI_MON__
#define __CTRLR_MIDI_MON__

#include "CtrlrMacros.h"
#include "CtrlrLog.h"
#include "CtrlrWindowManagers/CtrlrChildWindowContent.h"
class CtrlrManager;

// Added v8.0.100, by @dnaldoog. A pane of the monitor: a code editor with "Clear" in its right-click menu
class MidiMonitorEditor : public CodeEditorComponent
{
    public:
        MidiMonitorEditor (CodeDocument &document) : CodeEditorComponent (document, nullptr) {}
        void addPopupMenuItems (PopupMenu &menuToAddTo, const MouseEvent *mouseClickEvent) override;
        void performPopupMenuAction (int menuItemID) override;
        void appendLine (const String &line);

    private:
        enum { ClearMonitorID = 1000 };
};

class CtrlrMIDIMon  : public CtrlrChildWindowContent,
                      public CtrlrLog::Listener,
                      private ValueTree::Listener,
                      private ChangeListener,
                      private AsyncUpdater
{

	public:
		CtrlrMIDIMon (CtrlrManager &_owner);
		~CtrlrMIDIMon();
		void messageLogged (CtrlrLog::CtrlrLogMessage _message);
		String getContentName()					{ return ("MIDI Monitor"); }
		uint8 getType()							{ return (CtrlrManagerWindowManager::MidiMonWindow); }

		void paint (Graphics& g);
		void resized();

		StringArray getMenuBarNames();
		PopupMenu getMenuForIndex(int topLevelMenuIndex, const String &menuName);
		void menuItemSelected(int menuItemID, int topLevelMenuIndex);
		bool shouldFilterMessage(const MidiMessage& m, int filterMask);

		JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CtrlrMIDIMon)

	private:
		enum MenuItemIDs
		{
			// File menu
			CloseWindow = 1,
			ClearInputLog = 2,
			ClearOutputLog = 3,

			// View menu base
			ViewMenuBase = 10,

			// Filter menu
			FilterMenuBase = 10000,
			SelectAllFilters = 99999,
			DeselectAllFilters = 99998
		};

		// The titles name the devices of the active panel. A property can change on any thread, so
		// the change is handled in a message.
		void valueTreePropertyChanged (ValueTree &, const Identifier &property) override;
		void changeListenerCallback (ChangeBroadcaster *) override;
		void handleAsyncUpdate() override;
		void updateDeviceLabels();

		CtrlrManager &owner;
		ValueTree managerTree; // our own handle: the manager's goes before its windows
		CodeDocument docOut, docIn;
		StretchableLayoutManager layoutManager;
		bool logIn, logOut;
		CodeDocument outputDocument, inputDocument;
		StretchableLayoutResizerBar* resizer;
		MidiMonitorEditor* outMon;
		MidiMonitorEditor* inMon;
		Label* outLabel;
		Label* inLabel;
};


#endif
