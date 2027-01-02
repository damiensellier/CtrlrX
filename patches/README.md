# Local changes to vendored JUCE

CtrlrX vendors JUCE in `JUCE/`. A local change is made in place in `JUCE/` and is also saved
here as a `.patch` file, so it is easy to see and to carry to the next JUCE version.

**The files here are documentation only. CMake does not apply them.** Each one must equal
`git diff <pristine JUCE> HEAD -- <file>`. To check one from the repo root:

```bash
git apply -R --check patches/<name>.patch
```

**Re-check every patch at each JUCE upgrade.** Keep a patch only if the new pristine JUCE still
has the defect. Rebase it if the file changed.

## Current patches (JUCE 8.0.12)

| Patch | JUCE file | Reason | Origin |
|---|---|---|---|
| `juce8_xml_parser_perf.patch` | `modules/juce_core/xml/juce_XmlDocument.cpp` | `readQuotedString()` is O(n²) in the attribute length. Large panels (base64 images, MB of escaped Lua) load very slowly. JUCE 8.0.12 still has the same function. | CtrlrX #341 (5.6.37, `juce6_xml_parser_perf.patch`), Francois Rossi. Also in John Goodland's JUCE 8 fork as `juce_xml_parser_perf.patch`. |
| `juce8_codeeditor_setfont.patch` | `modules/juce_gui_extra/code_editor/juce_CodeEditorComponent.cpp` | `setFont()` with a font of size 0 gives a zero char width and line height, and the editor divides by them: crash when a user sets the Lua editor font size to 0. JUCE 8.0.12 has the same code. | CtrlrX v5.6.34 (#140), Damien Sellier and John Goodland. |
| `juce8_alsa_sysex_input.patch` | `modules/juce_audio_devices/native/juce_Midi_linux.cpp` | A legacy (non-UMP) ALSA client gets a long SysEx as events of at most 256 bytes. JUCE 6 joined them; JUCE 8.0.12 converts each one as a whole message, so a SysEx over 256 bytes from a device arrives cut off. The patch joins them with JUCE's own `BytestreamSysexExtractor`. Hits alsa-lib < 1.2.10 or a kernel < 6.5, and the test mock. JUCE develop (2026-11) has the same code. | CtrlrX 8.0.85, long SysEx on JUCE 8, Hedde Bosman. |
| `juce8_midioutput_send_message_at.patch` | `modules/juce_audio_devices/midi_io/juce_MidiDevices.h` | Adds `MidiOutput::sendMessageAt()`: queue one message of any size on the background thread. A `MidiBuffer` event holds at most 65529 bytes of data, so a longer SysEx was sent with `sendMessageNow()` on another thread: out of order, and on JUCE 8 broken by the other thread's packets on every OS. JUCE has no other way to queue it. | CtrlrX 5.6.37 `juce6_midioutput_send_message_at.patch` (long SysEx device output order), Hedde Bosman; carried to JUCE 8.0.12. |
| `juce8_scheduled_event_thread.patch` | `modules/juce_audio_devices/midi_io/juce_ScheduledEventThread.h` | `MidiOutput`'s background thread (1) lost every event queued more than 20 ms ahead, so with `panelMidiGlobalDelay` over 20 ms (or a burst at a smaller delay) most device MIDI never left, (2) held its queue lock while it waited for and sent the next event, so every device send, also from the message thread, waited for the message before it (a burst froze the GUI), and (3) dropped every event more than 200 ms late, which loses the tail of a burst on a slow output once (2) is fixed. The patch keeps an event queued until it is due, waits and sends without the lock (as JUCE 6), and sends late events too (as JUCE 9). | (1) is JUCE's own fix from 8.0.13 (`82859cc2b`); (2) and (3) JUCE fixed only in JUCE 9 (`953420db1`). CtrlrX 8.0.85, Hedde Bosman. |
| `juce8_vst3_component_handler_runloop.patch` | `modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp` | (1) JUCE 8.0.12 queries `Steinberg::Linux::IRunLoop` from the factory host context (`setHostContext`) and the editor's `IPlugFrame`. Linux hosts such as Ardour < 8.8 (e.g. Ardour 8.4 on Ubuntu 24.04) expose `IRunLoop` only on `IComponentHandler` and `IPlugFrame`, not on `IHostApplication`. Opening the editor stops `detail::MessageThread`; closing the editor then detaches `viewRunLoop` and leaves `hostRunLoops` empty, so timers and async callbacks never fire while the editor is closed. The patch attaches a `ScopedRunLoop` from `IComponentHandler` in `JuceVST3EditController::setComponentHandler()` and resets it on `terminate()`. (2) Before any host `IRunLoop` attaches (for example in `ardour-vst3-scanner`, `pluginval`, or during plugin construction/state restore before `setComponentHandler` / `attached`), JUCE services messages on its background `detail::MessageThread` while the host thread concurrently runs `createInstance`, `connect`, `getState`, `setState`, `setComponentState`, and `terminate`/`~JuceVST3EditController()`, racing with `ValueTree` listeners and Lua state. `callOnPluginMessageThread()` dispatches those entry points onto `detail::MessageThread` via `MessageManager::callSync()` whenever `detail::MessageThread` is running and the current thread does not already hold the `MessageManager` lock, avoiding both the race and any `Component::runModalLoop()` / embedded-licence modal-loop deadlock. | (1) CtrlrX #373 / #377, Holger Dehnhardt; adapted to JUCE 8 `ScopedRunLoop`. (2) CtrlrX #382, Holger Dehnhardt & Hedde Bosman. |

`juce8_xml_parser_perf.patch` replaces 5.6.37's `juce6_xml_parser_perf.patch`: the code change is
the same, rebased on JUCE 8.0.12.

## Earlier local changes, not carried to JUCE 8

| JUCE file | JUCE 6 change | State on JUCE 8.0.12 |
|---|---|---|
| `extras/Build/juceaide/CMakeLists.txt` | Pass `CMAKE_OSX_DEPLOYMENT_TARGET` to the juceaide build (#338). | **Dropped.** JUCE 8.0.12 forwards it itself (`PASSTHROUGH_ARGS`). |
| `modules/juce_gui_basics/native/juce_XWindowSystem_linux.cpp` | Keypad minus: report keycode 82 as 20, so the zoom-out shortcut works (#283, v5.6.36). | **On hold.** The bug depends on the X11/Wayland setup. It is re-tested on JUCE 8 first. If it still fails, a CtrlrX key binding (`KeyPress::numberPadSubtract`) is preferred over a JUCE change. |
| `modules/juce_gui_basics/lookandfeel/juce_LookAndFeel.cpp` | `jassertfalse` in `LookAndFeel::findColour()` commented out (v5.6.34), so Debug builds don't stop on panel load. | **Replaced** by a CtrlrX change: `gui::initLookAndFeelDefaults()` defines the missing colour IDs as black, the colour JUCE returned for them. |
| `modules/juce_audio_plugin_client/AAX/juce_AAX_Wrapper.cpp` | `AAX_eStemFormat_Reserved_1`–`3` cases removed (v5.6.34), for AAX SDK 2.8+. | **Dropped.** JUCE 8.0.12's AAX wrapper doesn't use them. |

## Notes for the next JUCE upgrade

- `juce8_scheduled_event_thread.patch`: 8.0.13+ has part (1) (event kept until due); parts (2)
  (wait and send without the lock) and (3) (never drop late events) are still needed on 8.0.17.
  Rebase it to those two.
- JUCE 8.0.17 adds entity-expansion and nesting limits to `juce_XmlDocument.cpp`, but
  `readQuotedString()` is unchanged. The XML patch is still needed there and must be rebased.
