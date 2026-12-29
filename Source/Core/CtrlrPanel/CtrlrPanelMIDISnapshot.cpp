#include "stdafx.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrLog.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanelMIDISnapshot.h"
#include "CtrlrLuaManager.h"

CtrlrPanelMIDISnapshot::CtrlrPanelMIDISnapshot(CtrlrPanel &_owner)
	:	owner(_owner),
		Thread("MIDI Snapshot"),
		snapshotDelay(50),
		showDialog(false),
		alertWindow(nullptr),
		wasCancelledByUser(false),
		luaPanelMidiSnapshotPreCbk(nullptr),
		luaPanelMidiSnapshotPostCbk(nullptr)
{
	buffer.ensureSize(8192);
}

CtrlrPanelMIDISnapshot::~CtrlrPanelMIDISnapshot()
{
    stop();
}

void CtrlrPanelMIDISnapshot::stop()
{
    cancelPendingUpdate();
    stopTimer();
    stopThread (2000);
    alertWindow.reset();
}

void CtrlrPanelMIDISnapshot::stopLoad()
{
    if (loading && isThreadRunning())
        stop();
}

void CtrlrPanelMIDISnapshot::sendSnapshot()
{
	triggerAsyncUpdate();
}

void CtrlrPanelMIDISnapshot::handleAsyncUpdate()
{
    stopThread (2000); // Updated v8.0.100. A snapshot that is still being sent makes way for this one
    gatherSnapshotData();
    prepareProgressWindow();

    loading = false;
    messages.clearQuick();
    for (const auto metadata : buffer)
        messages.add (metadata.getMessage());

    start();
}

void CtrlrPanelMIDISnapshot::start()
{
    progress = 0.0;
    wasCancelledByUser = false;
    startThread();
    startTimer (100);

    if (alertWindow)
    {
        const ScopedLock sl (messageLock);
        alertWindow->setMessage (message);
        alertWindow->setVisible (true);
        alertWindow->enterModalState();
    }
}

// The messages of all values that belong in a snapshot, in the order of the modulators.
void CtrlrPanelMIDISnapshot::collectMessages (MidiBuffer &destination)
{
    destination.clear();

    for (int i = 0; i < owner.getModulators().size(); i++)
    {
        CtrlrModulator *m = owner.getModulators()[i];

        if (m->getMidiMessagePtr() == nullptr || m->getComponent() == nullptr || (bool) m->getProperty (Ids::modulatorExcludeFromSnapshot))
            continue;

        // Of a radio group, only the button that is on
        if ((int) m->getComponent()->getProperty (Ids::componentRadioGroupId) > 0 && ! m->getComponent()->getToggleState())
            continue;

        addCtrlrMidiMessageToBuffer (destination, m->getMidiMessage());
    }
}

void CtrlrPanelMIDISnapshot::gatherSnapshotData()
{
    collectMessages (buffer);

    if (luaPanelMidiSnapshotPreCbk && ! luaPanelMidiSnapshotPreCbk.wasObjectDeleted())
    {
        if (luaPanelMidiSnapshotPreCbk->isValid())
        {
            owner.getCtrlrLuaManager().getMethodManager().call (luaPanelMidiSnapshotPreCbk, &buffer);
        }
    }
}

void CtrlrPanelMIDISnapshot::prepareProgressWindow()
{
    showDialog = owner.getProperty (Ids::panelMidiSnapshotShowProgress);

    if (showDialog)
    {
        if (alertWindow == nullptr)
        {
            alertWindow.reset (LookAndFeel::getDefaultLookAndFeel().createAlertWindow ("MIDI Snapshot", String(), "Stop", String(), String(), AlertWindow::NoIcon, 1, nullptr));
            alertWindow->setEscapeKeyCancels (false);
            alertWindow->addProgressBarComponent (progress);
        }
    }
    else
    {
        alertWindow.reset();
    }
}

void CtrlrPanelMIDISnapshot::setStatusMessage (const String& newStatusMessage)
{
    const ScopedLock sl (messageLock);
    message = newStatusMessage;
}

void CtrlrPanelMIDISnapshot::run()
{
    int nextSequence = 0;

    for (int i = 0; i < messages.size() && ! threadShouldExit(); ++i)
    {
        const MidiMessage &m = messages.getReference (i);
        progress = i / (double) messages.size();
        owner.sendMidi (m);

        if (loading)
        {
            if (! owner.getMIDIInputThread().matchInList (messages, i, nextSequence))
                ++numNotUsed;

            owner.panelReceivedMidi (m, inputDevice); // for Lua: a panel may read SysEx dumps itself
            ++numSent;
        }

        wait (snapshotDelay);
    }
}

void CtrlrPanelMIDISnapshot::setDelay(const int _snapshotDelay)
{
	snapshotDelay = _snapshotDelay;
}

void CtrlrPanelMIDISnapshot::timerCallback()
{
    if (isThreadRunning())
    {
        if (alertWindow && ! alertWindow->isCurrentlyModal (false)) // Updated v8.0.100. The user pressed Stop
        {
            wasCancelledByUser = true;
            stopThread (2000);
        }
        else
        {
            if (alertWindow)
            {
                const ScopedLock sl (messageLock);
                alertWindow->setMessage (message);
            }
            return;
        }
    }

    stopTimer();
    stopThread (500);

    if (alertWindow)
    {
        if (alertWindow->isCurrentlyModal (false))
            alertWindow->exitModalState (1);

        alertWindow->setVisible (false);
    }

    if (loading)
    {
        loadFinished();
        return;
    }

    if (luaPanelMidiSnapshotPostCbk && ! luaPanelMidiSnapshotPostCbk.wasObjectDeleted())
    {
        if (luaPanelMidiSnapshotPostCbk->isValid())
        {
            owner.getCtrlrLuaManager().getMethodManager().call (luaPanelMidiSnapshotPostCbk, &buffer); // (this may be deleted now)
        }
    }
}

void CtrlrPanelMIDISnapshot::setPreLuaCallback(CtrlrLuaMethod *method)
{
    luaPanelMidiSnapshotPreCbk = method;
}

void CtrlrPanelMIDISnapshot::setPostLuaCallback(CtrlrLuaMethod *method)
{
    luaPanelMidiSnapshotPostCbk = method;
}

void CtrlrPanelMIDISnapshot::load (const Array<MidiMessage> &messagesToLoad)
{
    stop();
    prepareProgressWindow();
    loading = true;
    numSent = numNotUsed = 0;
    messages = messagesToLoad;

    for (auto &m : messages)
        m.setTimeStamp (1.0); // as the messages of a snapshot have it, not the time in the file

    start();
}

void CtrlrPanelMIDISnapshot::loadFinished()
{
    String text;
    text << "Snapshot loaded: " << numSent << (wasCancelledByUser ? " of " + String (messages.size()) : String()) << " MIDI messages";

    if (numNotUsed > 0)
        text << ", " << numNotUsed << " of them not used by a control of this panel"
             << (owner.getEditor (false) != nullptr && (bool) owner.getEditor (false)->getProperty (Ids::uiPanelEditMode) ? " (none are in edit mode)" : "");

    owner.notify (text, nullptr, numNotUsed > 0 || wasCancelledByUser ? NotifyWarning : NotifySuccess);
}

bool CtrlrPanelMIDISnapshot::writeFile (const File &file, const Array<MidiMessage> &messages, int delayMs)
{
    MemoryOutputStream data;

    if (file.hasFileExtension (".mid;.midi"))
    {
        // One tick is one millisecond, so a sequencer plays it with the delay of the snapshot
        MidiMessageSequence track;
        track.addEvent (MidiMessage::tempoMetaEvent (500000));
        for (int i = 0; i < messages.size(); ++i)
            track.addEvent (messages[i].withTimeStamp ((i + 1) * (double) jmax (1, delayMs)));

        MidiFile midiFile;
        midiFile.setTicksPerQuarterNote (500);
        midiFile.addTrack (track);
        if (! midiFile.writeTo (data))
            return false;
    }
    else
    {
        for (const auto &m : messages)
            data.write (m.getRawData(), (size_t) m.getRawDataSize());
    }

    return file.replaceWithData (data.getData(), data.getDataSize());
}

Array<MidiMessage> CtrlrPanelMIDISnapshot::readFile (const File &file)
{
    Array<MidiMessage> result;

    if (file.hasFileExtension (".mid;.midi"))
    {
        FileInputStream in (file);
        MidiFile midiFile;
        if (! in.openedOk() || ! midiFile.readFrom (in, false))
            return result;

        MidiMessageSequence all;
        for (int i = 0; i < midiFile.getNumTracks(); ++i)
            all.addSequence (*midiFile.getTrack (i), 0.0);

        for (const auto *event : all)
            if (! event->message.isMetaEvent())
                result.add (event->message);

        return result;
    }

    MemoryBlock block;
    if (! file.loadFileAsData (block))
        return result;

    const auto *data = static_cast<const uint8 *> (block.getData());
    const int size = (int) block.getSize();

    for (int pos = 0; pos < size;)
    {
        const uint8 status = data[pos];
        int length = 0; // 0: not the start of a whole message

        if (status == 0xf0)
        {
            int end = pos + 1;
            while (end < size && data[end] < 0x80)
                ++end;
            if (end < size && data[end] == 0xf7)
                length = end - pos + 1;
        }
        else if (status >= 0x80 && status < 0xf0)
        {
            length = MidiMessage::getMessageLengthFromFirstByte (status);
            for (int i = 1; i < length; ++i)
                if (pos + i >= size || data[pos + i] >= 0x80)
                    length = 0;
        }

        if (length > 0)
            result.add (MidiMessage (data + pos, length));

        pos += jmax (1, length);
    }

    return result;
}

void CtrlrPanelMIDISnapshot::saveToFileWithDialog()
{
    // A buffer of its own: `buffer` may belong to a snapshot that is being sent, and the "before
    // snapshot" Lua method is for sending
    MidiBuffer collected;
    collectMessages (collected);

    Array<MidiMessage> toSave;
    for (const auto metadata : collected)
        toSave.add (metadata.getMessage());

    if (toSave.isEmpty())
    {
        owner.notify ("The panel has no MIDI messages to save", nullptr, NotifyFailure);
        return;
    }

    WeakReference<CtrlrPanelMIDISnapshot> safeThis (this);
    const String fileName = File::createLegalFileName (owner.getProperty (Ids::name).toString() + "_Snapshot.syx");

    FC::saveFileWithExtensionAsync ("Save snapshot", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (fileName),
                                    { ".syx", ".mid", ".midi" }, owner.getCtrlrManagerOwner().getProperty (Ids::ctrlrNativeFileDialogs),
                                    [safeThis, toSave] (const File &file) {
        if (safeThis == nullptr || file == File())
            return;

        if (writeFile (file, toSave, safeThis->snapshotDelay))
            safeThis->owner.notify ("Snapshot saved: " + file.getFileName(), nullptr, NotifySuccess);
        else
            safeThis->owner.notify ("Can't write " + file.getFullPathName(), nullptr, NotifyFailure);
    });
}

void CtrlrPanelMIDISnapshot::loadFromFileWithDialog()
{
    WeakReference<CtrlrPanelMIDISnapshot> safeThis (this);

    FC::openFileAsync ("Load snapshot", File::getSpecialLocation (File::userDocumentsDirectory), "*.syx;*.mid;*.midi",
                       owner.getCtrlrManagerOwner().getProperty (Ids::ctrlrNativeFileDialogs), [safeThis] (const File &file) {
        if (safeThis == nullptr || file == File())
            return;

        const auto loaded = readFile (file);
        if (loaded.isEmpty())
            AW::showMessageBox (AlertWindow::WarningIcon, "Load snapshot", file.getFileName() + "\n\nThere are no MIDI messages in this file.");
        else
            safeThis->load (loaded);
    });
}
