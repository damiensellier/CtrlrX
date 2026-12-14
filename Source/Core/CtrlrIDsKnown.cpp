#include "stdafx.h"
#include "CtrlrIDsKnown.h"
#include "CtrlrMacros.h"

#ifdef __CTRLR_IDS__
#error "CtrlrIDs.h must not be included before DECLARE_ID is defined below"
#endif

namespace
{
    // Only pointers are stored while the program starts; the set is built at the first question
    struct DeclaredId
    {
        explicit DeclaredId (const char *name) { getNames().push_back (name); }

        static std::vector<const char *> &getNames()
        {
            static std::vector<const char *> names;
            return names;
        }
    };
}

// In this file each DECLARE_ID line of CtrlrIDs.h adds its name to the list
#define DECLARE_ID(name)      static const DeclaredId name (#name)
#include "CtrlrIDs.h"

bool Ids::isDeclaredId (const juce::String &name)
{
    static const std::set<juce::String> names (DeclaredId::getNames().begin(), DeclaredId::getNames().end());
    return names.count (name) > 0;
}

int Ids::getNumDeclaredIds()
{
    return (int) DeclaredId::getNames().size();
}
