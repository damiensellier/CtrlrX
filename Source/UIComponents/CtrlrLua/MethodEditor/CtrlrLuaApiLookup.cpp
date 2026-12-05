#include "stdafx.h"
#include "CtrlrLuaApiLookup.h"

CtrlrLuaApiLookup::CtrlrLuaApiLookup()
{
    for (int i = 0; i < numEntries; ++i)
    {
        const Entry& e = entries[i];
        ApiClass& cls = classMap[e.className];
        cls.name = e.className;

        if (e.kind == 'k')
            continue;

        if (e.kind == 'b')
        {
            cls.bases.add (e.name);
            continue;
        }

        std::vector<ApiMethod>* list = nullptr;
        const char* type = "";
        switch (e.kind)
        {
            case 'c': list = &cls.constructor;   type = "constructor"; break;
            case 'm': list = &cls.methods;       type = "instance";    break;
            case 's': list = &cls.staticMethods; type = "static";      break;
            case 'p': list = &cls.properties;    type = "property";    break;
            default: jassertfalse; continue;
        }

        ApiMethod m;
        m.name = e.kind == 'c' ? cls.name : juce::String (e.name);
        m.type = type;
        m.args = e.args;
        m.returns = e.returns;
        for (const auto& other : *list)
            if (other.name == m.name)
                m.overload = juce::jmax (m.overload, other.overload + 1);
        list->push_back (m);
    }
}
