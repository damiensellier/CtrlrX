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
		void stopLoad(); // ends one that is being loaded from a file

		// Added v8.0.100. Snapshot files: the messages of a snapshot as .syx (their bytes) or .mid,
		// after John Goodland's v8.62
		void saveToFileWithDialog();
		void loadFromFileWithDialog();
		/** Sends the messages as a snapshot, and sets the modulators as if they came from the synth. */
		void load (const Array<MidiMessage> &messagesToLoad);
		static bool writeFile (const File &file, const Array<MidiMessage> &messages, int delayMs);
		/** The MIDI messages of a .syx or .mid file; empty if it has none or can't be read. */
		static Array<MidiMessage> readFile (const File &file);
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
		void prepareProgressWindow();
		void loadFinished();
        double progress = 0.0;
        std::unique_ptr<AlertWindow> alertWindow;
        bool wasCancelledByUser;
        String message;
        CriticalSection messageLock;
        bool showDialog;
		CtrlrPanel &owner;
		MidiBuffer buffer; // for the Lua methods; message thread only
		Array<MidiMessage> messages; // what the thread sends; changed only while it is stopped
		int snapshotDelay;
		bool loading = false; // the messages come from a file
		int numSent = 0, numNotUsed = 0; // of a load; written by the thread, read when it has ended
		WeakReference <CtrlrLuaMethod> luaPanelMidiSnapshotPostCbk, luaPanelMidiSnapshotPreCbk;

		JUCE_DECLARE_WEAK_REFERENCEABLE (CtrlrPanelMIDISnapshot)
};
