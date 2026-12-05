/*
  ==============================================================================

    CtrlrLuaApiLookup.h
    Created: 19 Sep 2026
    Author:  zan64

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <unordered_map>
#include <vector>

// Added v8.0.100 The Lua classes, as luabind registers them, for the Lua editor's autocomplete
// and API inspector. Replaces LuaAPI.xml and luabind_parser.py. The table itself is
// CtrlrLuaApiLookupTable.cpp, written from a panel's Lua state by a test, see there.

struct ApiMethod
{
    juce::String name;
    juce::String type;    // "constructor", "instance", "static" or "property"
    juce::String args;    // e.g. "(float, float)"
    int overload = 1;     // 1..n among the entries of one name and type
    juce::String returns; // e.g. "Colour"; empty for nothing
};

struct ApiClass
{
    juce::String name;
    juce::StringArray bases;               // registered base classes; their members are not repeated here
    std::vector<ApiMethod> constructor;    // Name(args)
    std::vector<ApiMethod> methods;        // object:name(args)
    std::vector<ApiMethod> staticMethods;  // Name.name(args)
    std::vector<ApiMethod> properties;     // object.name
};

class CtrlrLuaApiLookup
{
public:
    static CtrlrLuaApiLookup& getInstance()
    {
        static CtrlrLuaApiLookup instance;
        return instance;
    }

    const ApiClass* getClassInfo (const juce::String& className) const
    {
        auto it = classMap.find (className);
        return (it != classMap.end()) ? &it->second : nullptr;
    }

    bool hasClass (const juce::String& className) const
    {
        return classMap.find (className) != classMap.end();
    }

    juce::StringArray getAllClassNames() const
    {
        juce::StringArray names;
        for (const auto& pair : classMap)
            names.add (pair.first);
        names.sort (true);
        return names;
    }

    /** One row of the generated table. kind: 'k' the class itself, 'b' base class,
        'c' constructor, 'm' instance method, 's' static function, 'p' property. */
    struct Entry
    {
        const char* className;
        char kind;
        const char* name;
        const char* args;
        const char* returns;
    };

    static const Entry entries[];
    static const int numEntries;

private:
    CtrlrLuaApiLookup();

    std::unordered_map<juce::String, ApiClass> classMap;
};
