#pragma once

#include "CtrlrMacros.h"
class CtrlrPanel;

class CtrlrPanelMIDISnapshot : public AsyncUpdater, public Thread, public Timer
{
	public:
		CtrlrPanelMIDISnapshot(CtrlrPanel &_owner);
		~CtrlrPanelMIDISnapshot();
		void sendSnapshot();
		void handleAsyncUpdate() override;
		void gatherSnapshotData();
		void stop(); // ends a snapshot that is being sent
		void run() override;
		void setDelay(const int _snapshotDelay);
		void setStatusMessage (const String& newStatusMessage);
		void setPreLuaCallback(CtrlrLuaMethod *method);
		void setPostLuaCallback(CtrlrLuaMethod *method);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CtrlrPanelMIDISnapshot)

	private:
	    void timerCallback() override;
		void start();
		void collectMessages (MidiBuffer &destination);
        double progress;
        std::unique_ptr<AlertWindow> alertWindow;
        bool wasCancelledByUser;
        String message;
        CriticalSection messageLock;
        bool showDialog;
		CtrlrPanel &owner;
		MidiBuffer buffer; // for the Lua methods; message thread only
		Array<MidiMessage> messages; // what the thread sends; changed only while it is stopped
		int snapshotDelay;
		WeakReference <CtrlrLuaMethod> luaPanelMidiSnapshotPostCbk, luaPanelMidiSnapshotPreCbk;
};
