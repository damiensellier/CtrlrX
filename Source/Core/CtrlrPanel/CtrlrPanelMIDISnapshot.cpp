#include "stdafx.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrLog.h"
#include "CtrlrPanel/CtrlrPanel.h"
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

void CtrlrPanelMIDISnapshot::sendSnapshot()
{
	triggerAsyncUpdate();
}

void CtrlrPanelMIDISnapshot::handleAsyncUpdate()
{
    stopThread (2000); // Updated v8.0.100. A snapshot that is still being sent makes way for this one
    gatherSnapshotData();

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

    if (luaPanelMidiSnapshotPreCbk && ! luaPanelMidiSnapshotPreCbk.wasObjectDeleted())
    {
        if (luaPanelMidiSnapshotPreCbk->isValid())
        {
            owner.getCtrlrLuaManager().getMethodManager().call (luaPanelMidiSnapshotPreCbk, &buffer);
        }
    }
}

void CtrlrPanelMIDISnapshot::setStatusMessage (const String& newStatusMessage)
{
    const ScopedLock sl (messageLock);
    message = newStatusMessage;
}

void CtrlrPanelMIDISnapshot::run()
{
    for (int i = 0; i < messages.size() && ! threadShouldExit(); ++i)
    {
        progress = i / (double) messages.size();
        owner.sendMidi (messages.getReference (i));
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
