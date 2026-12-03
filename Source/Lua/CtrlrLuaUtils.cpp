#include "stdafx.h"
#include "stdafx_luabind.h"
#include "CtrlrLuaUtils.h"
#include "CtrlrLog.h"
#include "JuceClasses/LMemoryBlock.h"
#include "CtrlrLuaCallback.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include <juce_core/juce_core.h>


/*
 * Copyright (c) 2010 The Beige Maze Project
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */
#define DSI_VOICE_DATA_MAX 16535

struct DSIVoiceData
{
	int size;
	unsigned char* data;
};

typedef struct DSIVoiceData UnpackedVoice, PackedVoice;

UnpackedVoice unpackDsiMidiData(PackedVoice packed)
{
	unsigned char data[DSI_VOICE_DATA_MAX];
    int packbyte = 0;  /* Composite of high bits of next 7 bytes */
    int pos = 0;       /* Current position of 7 */
    int ixp;           /* Packed byte index */
    int size = 0;      /* Unpacked voice size */
    unsigned char c;   /* Current source byte */
    for (ixp = 0; ixp < packed.size; ixp++)
    {
        c = packed.data[ixp];
        if (pos == 0) {
            packbyte = c;
        } else {
            if (packbyte & (1 << (pos - 1))) {c |= 0x80;}
            data[size++] = c;
        }
        pos++;
        pos &= 0x07;
        if (size > DSI_VOICE_DATA_MAX) break;
    }

    UnpackedVoice unpacked = {size, data};
    return unpacked;
}

PackedVoice packDsiMidiData(UnpackedVoice unpacked)
{
	uint8 data[DSI_VOICE_DATA_MAX];
    uint8 packbyte = 0;  /* Composite of high bits of next 7 bytes */
    int pos = 0;       /* Current position of 7 */
    int ixu;           /* Unpacked byte index */
    int size = 0;      /* Packed voice size */
    uint8 packet[7];     /* Current packet */
    uint8 i;             /* Packet output index */
    unsigned char c;   /* Current source byte */
    for (ixu = 0; ixu < unpacked.size; ixu++)
    {
        c = unpacked.data[ixu];
        if (pos == 7) {
        	data[size++] = (uint8)packbyte;
            for (i = 0; i < pos; i++)
            {
            	data[size++] = packet[i];
            }
            packbyte = 0;
            pos = 0;
        }
        if (c & 0x80) {
            packbyte += (1 << pos);
            c &= 0x7f;
        }
        packet[pos] = c;
        pos++;
        if ((size + 8) > DSI_VOICE_DATA_MAX) break;
    }
    data[size++] = packbyte;
    for (i = 0; i < pos; i++)
    {
    	data[size++] = packet[i];
    }

	PackedVoice packed = {size, data};
    return packed;
}

LMemoryBlock *CtrlrLuaUtils::unpackDsiData (MemoryBlock &dataToUnpack)
{
	PackedVoice packed;
	packed.data = (uint8 *)dataToUnpack.getData();
	packed.size = (int)dataToUnpack.getSize();

	UnpackedVoice unpacked = unpackDsiMidiData(packed);

	return (new LMemoryBlock ((uint8 *)unpacked.data, unpacked.size));
}

LMemoryBlock *CtrlrLuaUtils::packDsiData (MemoryBlock &dataToPack)
{
	UnpackedVoice unpacked,packed;
	unpacked.data = (uint8*)dataToPack.getData();
	unpacked.size = (int)dataToPack.getSize();

	packed = packDsiMidiData(unpacked);

	return (new LMemoryBlock ((uint8 *)packed.data, packed.size));
}

// The Lua alerts below (and utils.askForTextInputWindow) stay blocking: a script gets the answer
// as the return value, and its code after the call runs once the alert has closed. John Goodland's
// (dnaldoog) JUCE 8 line runs his AW helpers in a loop that pumps messages until the answer.
// utils.questionWindowAsync() and askForTextInputWindowAsync() are the forms with a Lua callback.
void CtrlrLuaUtils::warnWindow (const String title, const String message)
{
	AlertWindow::showMessageBox (AlertWindow::WarningIcon, title, message);
}

void CtrlrLuaUtils::infoWindow (const String title, const String message)
{
	AlertWindow::showMessageBox (AlertWindow::InfoIcon, title, message);
}

bool CtrlrLuaUtils::questionWindow (const String title, const String message, const String button1Text,
									const String button2Text)
{
	return (AlertWindow::showOkCancelBox (AlertWindow::QuestionIcon, title, message, button1Text, button2Text));
}

// The callback forms of John Goodland's v8.26 and v8.30 (3ce0ef5a6, bc0cca774), on
// the AW helpers: the alert waits its turn in the alert queue, and the callback runs once the
// window has closed, through CtrlrLuaCallback.
void CtrlrLuaUtils::questionWindowAsync (const String title, const String message, const String button1Text,
										 const String button2Text, luabind::object const &callback)
{
	const CtrlrLuaCallback luaCallback (callback, "utils.questionWindowAsync");
	AW::showOkCancelBox (AlertWindow::QuestionIcon, title, message, button1Text, button2Text, nullptr,
						 [luaCallback] (bool firstButton) {
							 luaCallback.call (firstButton);
							 luaCallback.release();
						 });
}

// The Lua file windows below stay blocking: a script gets the answer as the return value (or
// the table), and a callback form would be new Lua API. John Goodland's (dnaldoog) JUCE 8 line
// has callback forms of these (his v8.30, FileChooser::launchAsync()).
File CtrlrLuaUtils::openFileWindow(const String &dialogBoxTitle, const File &initialFileOrDirectory,
									const String &filePatternsAllowed, bool useOSNativeDialogBox)
{
	FileChooser dialog(dialogBoxTitle, initialFileOrDirectory, filePatternsAllowed, useOSNativeDialogBox);
	if (dialog.browseForFileToOpen(0))
	{
		return (dialog.getResult());
	}
	else
	{
		return (File());
	}
}

void CtrlrLuaUtils::openMultipleFilesWindow(const String &dialogBoxTitle, const File &initialFileOrDirectory,
											const String &filePatternsAllowed, bool useOSNativeDialogBox,
											luabind::object const& table)
{
	FileChooser dialog(dialogBoxTitle, initialFileOrDirectory, filePatternsAllowed, useOSNativeDialogBox);
	if (dialog.browseForMultipleFilesToOpen(nullptr))
	{
		if (luabind::type(table) == LUA_TTABLE)
		{
			Array <File> res = dialog.getResults();

			for (int i=0; i<res.size(); i++)
			{
				table[i+1] = res[i];
			}
		}
	}
}

File CtrlrLuaUtils::saveFileWindow(const String &dialogBoxTitle, const File &initialFileOrDirectory,
									const String &filePatternsAllowed, bool useOSNativeDialogBox)
{
	FileChooser dialog(dialogBoxTitle, initialFileOrDirectory, filePatternsAllowed, useOSNativeDialogBox);
	if (dialog.browseForFileToSave (true))
	{
		return (dialog.getResult());
	}
	else
	{
		return (File());
	}
}

File CtrlrLuaUtils::getDirectoryWindow(const String &dialogBoxTitle, const File &initialFileOrDirectory)
{
	FileChooser dialog(dialogBoxTitle, initialFileOrDirectory);
	if (dialog.browseForDirectory())
	{
		return (dialog.getResult());
	}
	else
	{
		return (File());
	}
}

String CtrlrLuaUtils::askForTextInputWindow (const String title, const String message, const String initialInputContent, const String onScreenLabel, const bool isPassword, const String button1Text, const String button2Text)
{
	AlertWindow w(title, message, AlertWindow::QuestionIcon, 0);
	w.addTextEditor ("userInput", initialInputContent,  onScreenLabel, isPassword);
	w.addButton (button1Text, 1);
	w.addButton (button2Text, 0);
	if (w.runModalLoop() == 1) // Updated v5.6.34. Thanks to @dobo365
	{
		return (w.getTextEditorContents("userInput"));
	}
	else
	{
		return ("-1");
	}
}

void CtrlrLuaUtils::askForTextInputWindowAsync (const String title, const String message, const String initialInputContent,
												const String onScreenLabel, const bool isPassword, const String button1Text,
												const String button2Text, luabind::object const &callback)
{
	auto w = std::make_unique<AlertWindow> (title, message, AlertWindow::QuestionIcon, nullptr);
	w->addTextEditor ("userInput", initialInputContent, onScreenLabel, isPassword);
	w->addButton (button1Text, 1);
	w->addButton (button2Text, 0);

	const CtrlrLuaCallback luaCallback (callback, "utils.askForTextInputWindowAsync");
	AW::runModalAsync<AlertWindow> (std::move (w), [luaCallback] (int result, AlertWindow &window) {
		luaCallback.call (result == 1 ? window.getTextEditorContents ("userInput") : String ("-1"));
		luaCallback.release();
	});
}

namespace
{
// The content of the colour picker's call-out box, after John Goodland's v8.0.87 (d3d0590c4,
// 30efdf8f0). The box deletes it when it closes.
class ColourPickerContent : public Component, private ChangeListener
{
	public:
		ColourPickerContent (Component *targetLabelComp, Component *repaintTargetComp, const Colour &initialColour,
							 bool liveUpdate, const CtrlrLuaCallback &luaCallback)
			: targetLabel (targetLabelComp), repaintTarget (repaintTargetComp), liveUpdateOnDrag (liveUpdate),
			  callback (luaCallback)
		{
			selector.setCurrentColour (initialColour, dontSendNotification);
			selector.addChangeListener (this);
			addAndMakeVisible (selector);
			setSize (300, 380);
		}

		~ColourPickerContent() override
		{
			selector.removeChangeListener (this);
			const String colour = writeColourToTargets();

			// Lua runs one message later, not inside the box's teardown.
			const CtrlrLuaCallback luaCallback = callback;
			MessageManager::callAsync ([luaCallback, colour] {
				luaCallback.call (colour.toStdString());
				luaCallback.release();
			});
		}

		void resized() override { selector.setBounds (getLocalBounds()); }

	private:
		void changeListenerCallback (ChangeBroadcaster *source) override
		{
			if (source == &selector && liveUpdateOnDrag)
				callback.call (writeColourToTargets().toStdString());
		}

		String writeColourToTargets()
		{
			const String colour = selector.getCurrentColour().toString();

			if (auto *label = dynamic_cast<Label *> (targetLabel.getComponent()))
				label->setText (colour, dontSendNotification);
			else if (targetLabel != nullptr)
				targetLabel->setName (colour);

			if (repaintTarget != nullptr)
				repaintTarget->repaint();

			return colour;
		}

		ColourSelector selector;
		Component::SafePointer<Component> targetLabel;
		Component::SafePointer<Component> repaintTarget;
		const bool liveUpdateOnDrag;
		CtrlrLuaCallback callback;
};
}

void CtrlrLuaUtils::colourPicker (Component *anchorComp, Component *targetLabelComp, Component *repaintTargetComp,
								  const Colour &initialColour, bool liveUpdate, luabind::object const &callback)
{
	const CtrlrLuaCallback luaCallback (callback, "utils.colourPicker");
	auto content = std::make_unique<ColourPickerContent> (targetLabelComp, repaintTargetComp, initialColour, liveUpdate, luaCallback);

	// With a parent, CallOutBox takes the area in the parent's coordinates (John's version gave it
	// screen coordinates, so in a plugin window the box opened away from the anchor).
	Component *parent = anchorComp != nullptr ? anchorComp->getTopLevelComponent() : nullptr;
	const Rectangle<int> area = anchorComp != nullptr ? parent->getLocalArea (anchorComp, anchorComp->getLocalBounds())
													  : Rectangle<int> (0, 0, 1, 1);
	CallOutBox::launchAsynchronously (std::move (content), area, parent);
}

StringArray CtrlrLuaUtils::getMidiInputDevices() // Update v5.6.35. For JUCE 8
{
    StringArray devices;
    for (auto& d : MidiInput::getAvailableDevices())
        devices.add (d.name);
    
    return devices;
}

StringArray CtrlrLuaUtils::getMidiOutputDevices() // Update v5.6.35. For JUCE 8
{
    StringArray devices;
    for (auto& d : MidiOutput::getAvailableDevices())
        devices.add (d.name);
    
    return devices;
}

juce::String CtrlrLuaUtils::base64_encode(const juce::String& stringToEncode) // Added v5.6.34. Thanks to @dnaldoog
{
	return juce::Base64::toBase64(stringToEncode);
}


juce::String CtrlrLuaUtils::base64_decode(const juce::String& base64String) // Added v5.6.34. Thanks to @dnaldoog
{
	juce::MemoryOutputStream decodedStream;
	if (juce::Base64::convertFromBase64(decodedStream, base64String))
	{
		const void* data = decodedStream.getData();
		const size_t size = decodedStream.getDataSize();
		if (size > 0)
			return juce::String::fromUTF8(static_cast<const char*>(data), (int)size);
	}
	return juce::String();
}

void CtrlrLuaUtils::wrapForLua (lua_State *L)
{
	using namespace luabind;

	module(L)
    [
		class_<CtrlrLuaUtils>("CtrlrLuaUtils")
			.def("unpackDsiData", &CtrlrLuaUtils::unpackDsiData, adopt(result))
			.def("packDsiData", &CtrlrLuaUtils::packDsiData, adopt(result))
			.def("warnWindow", &CtrlrLuaUtils::warnWindow)
			.def("infoWindow", &CtrlrLuaUtils::infoWindow)
			.def("questionWindow", &CtrlrLuaUtils::questionWindow)
			.def("questionWindowAsync", &CtrlrLuaUtils::questionWindowAsync)
			.def("openFileWindow", &CtrlrLuaUtils::openFileWindow)
			.def("openMultipleFilesWindow", &CtrlrLuaUtils::openMultipleFilesWindow)
			.def("saveFileWindow", &CtrlrLuaUtils::saveFileWindow)
			.def("getDirectoryWindow", &CtrlrLuaUtils::getDirectoryWindow)
			.def("askForTextInputWindow", &CtrlrLuaUtils::askForTextInputWindow)
			.def("askForTextInputWindowAsync", &CtrlrLuaUtils::askForTextInputWindowAsync)
			.def("getMidiInputDevices", &CtrlrLuaUtils::getMidiInputDevices)
			.def("getMidiOutputDevices", &CtrlrLuaUtils::getMidiOutputDevices)
			.def("getVersionMajor", &CtrlrLuaUtils::getVersionMajor)
			.def("getVersionMinor", &CtrlrLuaUtils::getVersionMinor)
			.def("getVersionRevision", &CtrlrLuaUtils::getVersionRevision)
			.def("getVersionString", &CtrlrLuaUtils::getVersionString)
			.def("getPi", &CtrlrLuaUtils::getPi)
	 		.def("get16bitSigned", &CtrlrLuaUtils::get16bitSigned) // Added v5.6.34. Thanks to @dnaldoog
			.def("get8bitSigned", &CtrlrLuaUtils::get8bitSigned) // Added v5.6.34. Thanks to @dnaldoog
			.def("base64_encode", &CtrlrLuaUtils::base64_encode) // Added v5.6.34. Thanks to @dnaldoog
			.def("base64_decode", &CtrlrLuaUtils::base64_decode) // Added v5.6.34. Thanks to @dnaldoog
			.def("colourPicker", &CtrlrLuaUtils::colourPicker)
			.def("colorPicker", &CtrlrLuaUtils::colourPicker)
			.def("colourSelector", &CtrlrLuaUtils::colourPicker)
			.def("colorSelector", &CtrlrLuaUtils::colourPicker)
			.scope
			[
				def("colourPicker", &CtrlrLuaUtils::colourPicker),
				def("colorPicker", &CtrlrLuaUtils::colourPicker),
				def("colourSelector", &CtrlrLuaUtils::colourPicker),
				def("colorSelector", &CtrlrLuaUtils::colourPicker)
			]
	];
}
