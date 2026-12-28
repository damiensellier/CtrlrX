#ifndef __CTRLR_MIDI_INPUT_COMPARATOR__
#define __CTRLR_MIDI_INPUT_COMPARATOR__

#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrMidiMessage.h"
#include "CtrlrMidiInputComparatorMulti.h"
#include "CtrlrMidiInputComparatorSingle.h"

class CtrlrMidiInputComparator
{
	public:
		CtrlrMidiInputComparator(CtrlrPanel &_owner, const CtrlrMIDIDeviceType _source = inputDevice);
		~CtrlrMidiInputComparator();
		void addMatchTarget (CtrlrModulator *modulatorToAdd);
		void match (const MidiMessage &m);
		void match (const MidiBuffer &buffer);

		/** Added v8.0.100. For a list of messages that is known as a whole (a snapshot file). Gives
			message `index` to the modulators. `nextSequence` is where the next message of a "Multi"
			modulator may start; start with 0. Returns whether the message belongs to a modulator. */
		bool matchInList (const Array<MidiMessage> &messages, int index, int &nextSequence);
		void clear();
		void panelEditModeChanged (const bool _panelEditMode);
		CtrlrMidiMessage &getSingleContainer() { return (singleContainer); }
		void rehashComparator();
        static void wrapForLua (lua_State *L);
		const String dumpTables();
		JUCE_LEAK_DETECTOR(CtrlrMidiInputComparator)

	private:
		CtrlrPanel &owner;
		CtrlrMidiInputComparatorSingle comparatorSingle;
		CtrlrMidiInputComparatorMulti comparatorMulti;
		CtrlrMidiMessage singleContainer, multiContainer;
		bool lastPanelMode;
		CtrlrMIDIDeviceType source;
};

#endif
