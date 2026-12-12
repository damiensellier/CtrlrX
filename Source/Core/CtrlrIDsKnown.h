#pragma once

#include "JuceHeader.h"

// Added v8.0.100. The names of all the DECLARE_ID lines of CtrlrIDs.h. Tools > Remove property...
// uses them: a property with such a name belongs to this version of CtrlrX, also when
// CtrlrIDs.xml (the properties that the property panel can show) doesn't list it.
namespace Ids
{
    bool isDeclaredId (const juce::String &name);
    int getNumDeclaredIds();
}
