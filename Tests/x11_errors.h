#pragma once

#include "JuceHeader.h"

#if JUCE_LINUX

// Added v8.0.100. Keep a window that another process closed from ending this one.
//
// JUCE asks the X server for the window with the keyboard focus and then for the parents of that
// window (XWindowSystem::isFocused). With `ctest -j` all test processes share one X server, so it
// can be a window of another test, closed between the two requests: BadWindow. JUCE ignores X
// errors only in a standalone app; here Xlib's default handler would print the error and exit.
// Only this error of this request is ignored, any other one goes to the handler that was set.
//
// `xLib` is the open libX11; it must stay open until the process exits.
inline void ignoreClosedFocusWindows(juce::DynamicLibrary &xLib)
{
    // XErrorEvent of Xlib.h: libX11 is loaded at run time, as JUCE does, without the X headers.
    struct ErrorEvent
    {
            int type;
            void *display;
            unsigned long resourceId, serial;
            unsigned char errorCode, requestCode, minorCode;
    };
    using Handler = int (*)(void *, ErrorEvent *);
    using SetHandlerFn = Handler (*)(Handler);

    static Handler previous = nullptr;
    const Handler handler = [](void *display, ErrorEvent *error) -> int {
        constexpr int badWindow = 3, queryTree = 15; // X.h, Xproto.h
        if (error->errorCode == badWindow && error->requestCode == queryTree)
            return 0;
        return previous != nullptr ? previous(display, error) : 0;
    };

    if (auto setHandler = (SetHandlerFn)xLib.getFunction("XSetErrorHandler"))
        previous = setHandler(handler);
}

#endif
