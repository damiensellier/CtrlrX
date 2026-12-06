#include "test_ProcessorLuaFixture.h"

#include "stdafx_luabind.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaApiLookup.h"

#include <cstdlib>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

/**
 * The Lua editor's autocomplete and API inspector read CtrlrLuaApiLookup. Its table,
 * CtrlrLuaApiLookupTable.cpp, is written from luabind's class registry by
 * LuaApiLookup.DISABLED_write_table below, and LuaApiLookup.table_matches_the_bindings fails
 * when a binding is added, changed or removed without writing the table again.
 *
 * Both walk the registry of a loaded panel's Lua state: every C++ class luabind knows, with the
 * members it has itself. luabind copies a base class's members into the derived class's table;
 * a member that is the same Lua value as the base's is the base's, and is listed only there.
 */
namespace
{
const char* const writeTableCommand =
    "cd build/Tests && ./TestsProcessor --gtest_also_run_disabled_tests "
    "--gtest_filter=LuaApiLookup.DISABLED_write_table";

struct Overload
{
    std::string args;    // "(float, float)"
    std::string returns; // "Colour", or empty
};

struct BoundClass
{
    std::set<std::string> bases;
    std::map<std::string, std::vector<Overload>> constructors; // one key: the class name
    std::map<std::string, std::vector<Overload>> methods;      // object:name()
    std::map<std::string, std::vector<Overload>> statics;      // Name.name()
    std::map<std::string, std::vector<Overload>> properties;   // object.name
};

// luabind's own types; not part of the panel API.
const std::set<std::string> internalClasses = { "class_info_data" };

luabind::detail::function_object* functionObjectAt (lua_State* L, int index)
{
    if (lua_type (L, index) != LUA_TFUNCTION || ! luabind::detail::is_luabind_function (L, index))
        return nullptr;

    lua_getupvalue (L, index, 1);
    auto* fn = *static_cast<luabind::detail::function_object**> (lua_touserdata (L, -1));
    lua_pop (L, 1);
    return fn;
}

std::string trim (const std::string& s)
{
    const auto b = s.find_first_not_of (' ');
    const auto e = s.find_last_not_of (' ');
    return b == std::string::npos ? std::string() : s.substr (b, e - b + 1);
}

// A C++ type as luabind prints it, as a Lua user reads it: "custom [juce::Point<int>] const&"
// -> "Point<int>", "String const&" -> "String", "char const*" -> "string".
std::string luaTypeName (std::string t)
{
    const bool cString = t.find ("char") != std::string::npos && t.find ('*') != std::string::npos;
    t = std::regex_replace (t, std::regex (R"(custom \[(.*)\])"), "$1");
    t = std::regex_replace (t, std::regex (", *juce::DummyCriticalSection, *0>"), ">");
    for (const char* noise : { "juce::", "luabind::adl::", "luabind::", "std::", "const", "&", "*" })
        for (auto pos = t.find (noise); pos != std::string::npos; pos = t.find (noise))
            t.erase (pos, std::strlen (noise));
    t = trim (std::regex_replace (t, std::regex (" +"), " "));
    if (cString)
        return "string";
    if (t == "void")
        return "";
    return t;
}

// Splits luabind's "Colour withAlpha(Colour const&,custom [float])" into the result and the
// arguments a Lua caller passes: without a constructor's luabind::argument, and without self.
// The first argument is self only when its type is the class or a base (selfTypes). A static
// function bound with .def, such as utils.warnWindow (String, String), keeps its first argument.
Overload parseSignature (const std::string& sig, const std::string& name, bool constructor,
                         const std::set<std::string>& selfTypes)
{
    Overload o;
    auto at = sig.find (name + "(");
    while (at != std::string::npos && at > 0 && sig[at - 1] != ' ')
        at = sig.find (name + "(", at + 1);
    if (at == std::string::npos)
        at = 0;
    const auto argsStart = sig.find ('(', at);
    o.returns = luaTypeName (sig.substr (0, at));

    std::vector<std::string> args;
    int depth = 0;
    std::string current;
    for (size_t i = argsStart + 1; i < sig.size(); ++i)
    {
        const char c = sig[i];
        if (depth == 0 && (c == ',' || c == ')'))
        {
            // luabind passes the lua_State itself; a Lua caller doesn't
            if (! trim (current).empty() && luaTypeName (current) != "lua_State")
                args.push_back (luaTypeName (current));
            current.clear();
            if (c == ')')
                break;
            continue;
        }
        if (c == '<' || c == '[' || c == '(')
            ++depth;
        if (c == '>' || c == ']' || c == ')')
            --depth;
        current += c;
    }
    if (! args.empty() && (constructor || selfTypes.count (args.front()) > 0))
        args.erase (args.begin());

    o.args = "(";
    for (size_t i = 0; i < args.size(); ++i)
        o.args += (i > 0 ? ", " : "") + args[i];
    o.args += ")";
    return o;
}

std::vector<Overload> overloadsOf (lua_State* L, luabind::detail::function_object* fn,
                                   const std::string& name, bool constructor,
                                   const std::set<std::string>& selfTypes)
{
    std::vector<Overload> result;
    for (; fn != nullptr; fn = fn->next)
    {
        fn->format_signature (L, name.c_str());
        result.push_back (parseSignature (lua_tostring (L, -1), name, constructor, selfTypes));
        lua_pop (L, 1);
    }
    std::sort (result.begin(), result.end(),
               [] (const Overload& a, const Overload& b) { return a.args < b.args; });
    return result;
}

// True if the value at the top of the stack, stored under the key just below it, is the same
// Lua value a base class has under that key (luabind copied it from there).
bool isInherited (lua_State* L, luabind::detail::class_rep* crep, bool defaultTable)
{
    for (auto* base : crep->bases())
    {
        if (base == nullptr)
            continue;
        if (defaultTable)
            base->get_default_table (L);
        else
            base->get_table (L);
        lua_pushvalue (L, -3); // key
        lua_rawget (L, -2);
        const bool same = lua_rawequal (L, -1, -3) != 0;
        lua_pop (L, 2);
        if (same)
            return true;
    }
    return false;
}

// Classes bound with a wrapper type, class_<T, Wrapper>: self in a member of the wrapper is the
// wrapper. luabind knows a wrapper by its class id only, not by name, so the names are listed
// here; LuaApiLookup.wrapper_types_are_listed fails when a class is missing.
const std::map<std::string, std::string> wrapperTypes = {
    { "Component", "LComponent" },
    { "Timer", "LTimer" },
};

// The class, its wrapper and all its bases, by name: the types self can have in a signature.
void addSelfTypes (luabind::detail::class_rep* crep, std::set<std::string>& names)
{
    if (crep == nullptr || crep->name() == nullptr || ! names.insert (crep->name()).second)
        return;
    const auto wrapper = wrapperTypes.find (crep->name());
    if (wrapper != wrapperTypes.end())
        names.insert (wrapper->second);
    for (auto* base : crep->bases())
        addSelfTypes (base, names);
}

// The classes luabind knows under a second class id: those bound with a wrapper type.
std::set<std::string> classesWithWrapper (lua_State* L)
{
    using namespace luabind::detail;
    struct NotBound
    {
    };
    const class_id end = allocate_class_id (typeid (NotBound)); // above every id given out before

    lua_rawgetp (L, LUA_REGISTRYINDEX, &class_map_tag);
    const auto& classes = *static_cast<class_map*> (lua_touserdata (L, -1));
    lua_pop (L, 1);

    std::set<std::string> result;
    for (class_id id = 0; id < end; ++id)
        if (class_rep* crep = classes.get (id))
            if (crep->name() != nullptr && crep->classes().get (crep->type()) != id)
                result.insert (crep->name());
    return result;
}

std::map<std::string, BoundClass> collectBoundClasses (lua_State* L)
{
    using namespace luabind::detail;
    std::map<std::string, BoundClass> result;
    const std::set<std::string> noSelf;

    for (const auto& entry : class_registry::get_registry (L)->get_classes())
    {
        class_rep* crep = entry.second;
        if (crep == nullptr || crep->get_class_type() != class_rep::cpp_class || crep->name() == nullptr
            || internalClasses.count (crep->name()) > 0)
            continue;

        const std::string className = crep->name();
        BoundClass& bc = result[className];
        for (auto* base : crep->bases())
            if (base != nullptr && base->name() != nullptr)
                bc.bases.insert (base->name());
        std::set<std::string> selfTypes;
        addSelfTypes (crep, selfTypes);

        // Instance members, properties and constructors
        crep->get_table (L);
        lua_pushnil (L);
        while (lua_next (L, -2) != 0)
        {
            if (lua_type (L, -2) == LUA_TSTRING && ! isInherited (L, crep, false))
            {
                const std::string key = lua_tostring (L, -2);
                if (lua_tocfunction (L, -1) == &property_tag)
                    bc.properties[key].push_back ({ "", "" });
                else if (auto* fn = functionObjectAt (L, -1))
                {
                    if (key == "__init")
                        bc.constructors[className] = overloadsOf (L, fn, key, true, noSelf);
                    else if (key.rfind ("__", 0) != 0) // operators: __eq, __tostring, ...
                        bc.methods[key] = overloadsOf (L, fn, key, false, selfTypes);
                }
            }
            lua_pop (L, 1);
        }
        lua_pop (L, 1);

        // Static functions: .scope [ def (...) ]
        crep->get_default_table (L);
        lua_pushnil (L);
        while (lua_next (L, -2) != 0)
        {
            if (lua_type (L, -2) == LUA_TSTRING && ! isInherited (L, crep, true))
            {
                const std::string key = lua_tostring (L, -2);
                if (auto* fn = functionObjectAt (L, -1))
                    if (key.rfind ("__", 0) != 0)
                        bc.statics[key] = overloadsOf (L, fn, key, false, noSelf);
            }
            lua_pop (L, 1);
        }
        lua_pop (L, 1);
    }
    return result;
}

// The lookup table in the same form, for the comparison.
std::map<std::string, BoundClass> collectLookup()
{
    std::map<std::string, BoundClass> result;
    auto& db = CtrlrLuaApiLookup::getInstance();
    for (const auto& name : db.getAllClassNames())
    {
        const ApiClass* cls = db.getClassInfo (name);
        BoundClass& bc = result[name.toStdString()];
        for (const auto& b : cls->bases)
            bc.bases.insert (b.toStdString());
        auto add = [] (std::map<std::string, std::vector<Overload>>& to, const std::vector<ApiMethod>& from)
        {
            for (const auto& m : from)
                to[m.name.toStdString()].push_back ({ m.args.toStdString(), m.returns.toStdString() });
        };
        add (bc.constructors, cls->constructor);
        add (bc.methods, cls->methods);
        add (bc.statics, cls->staticMethods);
        add (bc.properties, cls->properties);
    }
    return result;
}

// What differs, one line per member: "Colour: method withAlpha: bound 1, in the table 0".
std::vector<std::string> differences (const std::map<std::string, BoundClass>& bound,
                                      const std::map<std::string, BoundClass>& table)
{
    std::vector<std::string> out;
    std::set<std::string> names;
    for (const auto& b : bound)
        names.insert (b.first);
    for (const auto& t : table)
        names.insert (t.first);

    const BoundClass none;
    for (const auto& name : names)
    {
        const auto bi = bound.find (name);
        const auto ti = table.find (name);
        if (bi == bound.end() || ti == table.end())
        {
            out.push_back (name + ": " + (bi == bound.end() ? "in the table, not bound" : "bound, not in the table"));
            continue;
        }
        const BoundClass& b = bi->second;
        const BoundClass& t = ti->second;
        if (b.bases != t.bases)
            out.push_back (name + ": base classes differ");

        auto compare = [&] (const char* what, const std::map<std::string, std::vector<Overload>>& bm,
                            const std::map<std::string, std::vector<Overload>>& tm)
        {
            std::set<std::string> members;
            for (const auto& m : bm)
                members.insert (m.first);
            for (const auto& m : tm)
                members.insert (m.first);
            for (const auto& m : members)
            {
                const size_t nb = bm.count (m) ? bm.at (m).size() : 0;
                const size_t nt = tm.count (m) ? tm.at (m).size() : 0;
                if (nb != nt)
                    out.push_back (name + ": " + what + " " + m + ": bound " + std::to_string (nb)
                                   + ", in the table " + std::to_string (nt));
            }
        };
        compare ("constructor", b.constructors, t.constructors);
        compare ("method", b.methods, t.methods);
        compare ("static", b.statics, t.statics);
        compare ("property", b.properties, t.properties);
    }
    return out;
}

std::string cppString (const std::string& s)
{
    std::string out = "\"";
    for (char c : s)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + "\"";
}
} // namespace

class LuaApiLookup : public LuaPanel
{
protected:
    std::map<std::string, BoundClass> bound()
    {
        EXPECT_NE (loadLuaPanel ("fixture_lua_values.panel"), nullptr);
        return panel != nullptr ? collectBoundClasses (panel->getCtrlrLuaManager().getLuaState())
                                : std::map<std::string, BoundClass>();
    }
};

/**
 * Every class, constructor, method, static function and property luabind registers is in the
 * lookup table with the same number of overloads, and the table has nothing else. Argument
 * texts are not compared: luabind prints some types differently per compiler.
 */
TEST_F (LuaApiLookup, table_matches_the_bindings)
{
    const auto registry = bound();
    ASSERT_GT (registry.size(), 100u) << "the registry walk found almost nothing";

    const auto diff = differences (registry, collectLookup());
    std::ostringstream message;
    for (size_t i = 0; i < diff.size() && i < 60; ++i)
        message << "  " << diff[i] << "\n";
    if (diff.size() > 60)
        message << "  ... and " << diff.size() - 60 << " more\n";

    EXPECT_TRUE (diff.empty()) << diff.size() << " differences between luabind and CtrlrLuaApiLookupTable.cpp:\n"
                               << message.str() << "Write the table again: " << writeTableCommand;
}

/** Every class bound with a wrapper type is in wrapperTypes, so the writer knows its self. */
TEST_F (LuaApiLookup, wrapper_types_are_listed)
{
    ASSERT_NE (loadLuaPanel ("fixture_lua_values.panel"), nullptr);
    std::set<std::string> listed;
    for (const auto& w : wrapperTypes)
        listed.insert (w.first);
    EXPECT_EQ (classesWithWrapper (panel->getCtrlrLuaManager().getLuaState()), listed)
        << "add the class and its wrapper type to wrapperTypes, then write the table again: "
        << writeTableCommand;
}

/**
 * The table shows the arguments a Lua caller passes. A method's self is not one of them; the
 * first argument of a static function bound with .def is (utils.warnWindow (title, message)).
 */
TEST (LuaApiLookupTable, first_argument_is_dropped_only_for_self)
{
    auto argsOf = [] (const char* className, const char* member)
    {
        juce::StringArray found;
        if (const ApiClass* cls = CtrlrLuaApiLookup::getInstance().getClassInfo (className))
            for (const auto& m : cls->methods)
                if (m.name == member)
                    found.add (m.args);
        return found.joinIntoString (" | ").toStdString();
    };

    // static C++ functions, bound with .def
    EXPECT_EQ (argsOf ("CtrlrLuaUtils", "warnWindow"), "(String, String)");
    EXPECT_EQ (argsOf ("CtrlrLuaUtils", "base64_encode"), "(String)");
    EXPECT_EQ (argsOf ("CtrlrLuaUtils", "getDirectoryWindow"), "(String, File)");
    EXPECT_EQ (argsOf ("CtrlrLuaUtils", "colourPicker"), "(Component, Component, Component, Colour, bool, object)");
    // a member function of CtrlrLuaUtils: self is dropped
    EXPECT_EQ (argsOf ("CtrlrLuaUtils", "openMultipleFilesWindow"), "(String, File, String, bool, object)");
    // LFile's static helpers take the File first: that is self
    EXPECT_EQ (argsOf ("File", "getSize"), "()");
    EXPECT_EQ (argsOf ("File", "isValid"), "()");
    EXPECT_EQ (argsOf ("File", "exists"), "()");
    // a member of the base JMemoryBlock (juce::MemoryBlock), bound on MemoryBlock: self is the base
    EXPECT_EQ (argsOf ("MemoryBlock", "fillWith"), "(unsigned char)");
    // a member of the wrapper type LTimer, bound on Timer: self is the wrapper
    EXPECT_EQ (argsOf ("Timer", "setCallback"), "(object)");
    // other static C++ functions bound with .def
    EXPECT_EQ (argsOf ("Rectangle", "fromString"), "(StringRef)");
    EXPECT_EQ (argsOf ("URL", "removeEscapeChars"), "(String)");
}

/**
 * Not a check: writes CtrlrLuaApiLookupTable.cpp from the registry. Run it after a binding
 * changed (command above); CTRLRX_LUA_API_TABLE=<file> writes somewhere else.
 */
TEST_F (LuaApiLookup, DISABLED_write_table)
{
    const auto registry = bound();
    ASSERT_GT (registry.size(), 100u);

    std::string path = CTRLRX_REPO_DIR "/Source/UIComponents/CtrlrLua/MethodEditor/CtrlrLuaApiLookupTable.cpp";
    if (const char* e = std::getenv ("CTRLRX_LUA_API_TABLE"))
        path = e;

    std::ofstream f (path, std::ios::binary);
    ASSERT_TRUE (f.good()) << "can't write " << path;

    f << "// The Lua API as luabind registers it: the data of CtrlrLuaApiLookup.\n"
         "// Written by the test LuaApiLookup.DISABLED_write_table (Tests/test_ProcessorLuaApiLookup.cpp)\n"
         "// from a panel's Lua state. Don't edit it: change the binding, then run\n"
         "//   " << writeTableCommand << "\n"
         "// LuaApiLookup.table_matches_the_bindings fails until the table matches the bindings again.\n"
         "\n"
         "#include \"stdafx.h\"\n"
         "#include \"CtrlrLuaApiLookup.h\"\n"
         "\n"
         "// clang-format off\n"
         "const CtrlrLuaApiLookup::Entry CtrlrLuaApiLookup::entries[] = {\n"
         "    // class, kind ('k' class, 'b' base, 'c' constructor, 'p' property, 's' static, 'm' method), name, arguments, result\n";

    int rows = 0;
    for (const auto& [className, bc] : registry)
    {
        f << "\n";
        const std::string name = className; // C++17 lambdas can't capture a structured binding
        auto row = [&] (char kind, const std::string& member, const Overload& o)
        {
            f << "    { " << cppString (name) << ", '" << kind << "', " << cppString (member) << ", "
              << cppString (o.args) << ", " << cppString (o.returns) << " },\n";
            ++rows;
        };
        row ('k', "", {});
        for (const auto& b : bc.bases)
            row ('b', b, {});
        for (const auto& [m, overloads] : bc.constructors)
            for (const auto& o : overloads)
                row ('c', "", o);
        for (const auto& [m, overloads] : bc.properties)
            for (const auto& o : overloads)
                row ('p', m, o);
        for (const auto& [m, overloads] : bc.statics)
            for (const auto& o : overloads)
                row ('s', m, o);
        for (const auto& [m, overloads] : bc.methods)
            for (const auto& o : overloads)
                row ('m', m, o);
    }

    f << "};\n"
         "// clang-format on\n"
         "\n"
         "const int CtrlrLuaApiLookup::numEntries = (int) (sizeof (entries) / sizeof (entries[0]));\n";
    ASSERT_TRUE (f.good());
    std::cout << "wrote " << rows << " rows for " << registry.size() << " classes to " << path << "\n";
}

// ----------------------------------------------------------------------------------------------
// The autocomplete reads the lookup
// ----------------------------------------------------------------------------------------------

#include "CtrlrLua/MethodEditor/CtrlrLuaMethodAutoCompleteManager.h"

namespace
{
// The names in a suggestion list ("getSize ()" -> "getSize").
std::set<std::string> suggestionNames (const std::vector<SuggestionItem>& items)
{
    std::set<std::string> names;
    for (const auto& item : items)
        names.insert (item.text.upToFirstOccurrenceOf (" ", false, false).toStdString());
    return names;
}
} // namespace

/** Every class of the lookup is a class of the autocomplete. */
TEST (LuaAutoComplete, knows_every_class_of_the_lookup)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    const auto known = manager.getClassNames();
    for (const auto& name : CtrlrLuaApiLookup::getInstance().getAllClassNames())
        EXPECT_TRUE (known.contains (name)) << name;
}

/** panel: lists CtrlrPanel's own methods and those of its base CtrlrLuaObject, not Component's. */
TEST (LuaAutoComplete, panel_colon_lists_own_and_inherited_methods)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    const auto names = suggestionNames (manager.getMethodSuggestionsForClass ("CtrlrPanel", "", true, false, false));

    for (const char* m : { "isWaylandSession", "getModulatorByName", "sendMidiMessageNow", "getProperty", "setProperty" })
        EXPECT_EQ (names.count (m), 1u) << m;
    EXPECT_EQ (names.count ("setBounds"), 0u) << "a panel is no Component in Lua";
}

/** A class with two bases gets the methods of both (CtrlrSlider: CtrlrComponent, CtrlrLuaObject). */
TEST (LuaAutoComplete, both_bases_are_followed)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    const auto names = suggestionNames (manager.getMethodSuggestionsForClass ("CtrlrSlider", "", true, false, false));

    EXPECT_EQ (names.count ("getOwner"), 1u) << "from CtrlrComponent";
    EXPECT_EQ (names.count ("setBounds"), 1u) << "from Component, through CtrlrComponent";
    EXPECT_EQ (names.count ("getProperty"), 1u) << "from CtrlrLuaObject";
}

/** The bindings of the async dialogs, the colour picker and the SVG resources are listed. */
TEST (LuaAutoComplete, lists_recent_bindings)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    const auto utils = suggestionNames (manager.getMethodSuggestionsForClass ("CtrlrLuaUtils", "", false, true, true));
    for (const char* m : { "questionWindowAsync", "askForTextInputWindowAsync", "colourPicker" })
        EXPECT_EQ (utils.count (m), 1u) << "utils." << m;

    const auto menu = suggestionNames (manager.getMethodSuggestionsForClass ("PopupMenu", "show", true, false, false));
    EXPECT_EQ (menu.count ("showAsync"), 1u);
    EXPECT_EQ (menu.count ("showAtAsync"), 1u);

    EXPECT_EQ (manager.getMethodParams ("CtrlrPanelResourceManager", "getResourceAsImage").isNotEmpty(), true);
}

/** What the lookup can't know stays: Justification's constants and Lua's own libraries. */
TEST (LuaAutoComplete, keeps_the_hand_written_additions)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    const auto j = suggestionNames (manager.getMethodSuggestionsForClass ("Justification", "", false, true, true));
    EXPECT_EQ (j.count ("centred"), 1u);

    EXPECT_EQ (suggestionNames (manager.getMethodSuggestionsForClass ("string", "", false, true, true)).count ("format"), 1u);
    EXPECT_EQ (suggestionNames (manager.getMethodSuggestionsForClass ("math", "", false, true, true)).count ("floor"), 1u);
    EXPECT_EQ (suggestionNames (manager.getMethodSuggestionsForClass ("table", "", false, true, true)).count ("insert"), 1u);
}

/** MemoryBlock and CtrlrMidiMessage keep all their methods (hand-written lists replaced them before). */
TEST (LuaAutoComplete, real_classes_are_not_replaced)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    const auto mb = suggestionNames (manager.getMethodSuggestionsForClass ("MemoryBlock", "", true, false, false));
    for (const char* m : { "init", "getSize", "toHexString", "append", "getByte" })
        EXPECT_EQ (mb.count (m), 1u) << "MemoryBlock:" << m;

    const auto mid = suggestionNames (manager.getMethodSuggestionsForClass ("CtrlrMidiMessage", "", true, false, false));
    for (const char* m : { "getSize", "getValue", "setValue", "toString" })
        EXPECT_EQ (mid.count (m), 1u) << "CtrlrMidiMessage:" << m;
}

// ----------------------------------------------------------------------------------------------
// When the popup opens: Light (the default) after ':' '.' and '=', Full everywhere
// ----------------------------------------------------------------------------------------------

#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditor.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodCodeEditor.h"

class LuaAutoCompleteTrigger : public LuaPanel
{
protected:
    std::unique_ptr<CtrlrLuaMethodEditor> editor;
    CtrlrLuaMethodCodeEditor* code = nullptr;

    void TearDown() override
    {
        code = nullptr;
        editor.reset();
        LuaPanel::TearDown();
    }

    // Opens a method in the Lua editor, caret on a new last line. full: the "Autocomplete Full"
    // checkbox on; otherwise the property is not set at all, as for a new user.
    void openEditor (bool full)
    {
        ASSERT_NE (loadLuaPanel ("fixture_lua_values.panel"), nullptr);
        editor = std::make_unique<CtrlrLuaMethodEditor> (*panel);
        if (full)
            editor->getComponentTree().setProperty (Ids::luaMethodEditorAutoCompleteOpt, true, nullptr);

        CtrlrLuaMethod* method = panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("onTargetChange");
        ASSERT_NE (method, nullptr);
        editor->createNewTab (method);
        code = editor->getCurrentEditor();
        ASSERT_NE (code, nullptr);
        code->getCodeComponent()->moveCaretToEnd (false);
        code->getCodeComponent()->insertTextAtCaret ("\n");
    }

    // Types one character at a time, as the keyboard does.
    void type (const juce::String& text)
    {
        for (auto c : text)
            code->getCodeComponent()->insertTextAtCaret (juce::String::charToString (c));
    }

    // Rows in the suggestion popup; 0 if it is hidden. The popup is the code editor's child
    // that holds a ListBox.
    int shownRows()
    {
        for (auto* child : code->getChildren())
            for (auto* inner : child->getChildren())
                if (auto* list = dynamic_cast<juce::ListBox*> (inner))
                    return child->isVisible() && list->getListBoxModel() != nullptr ? list->getListBoxModel()->getNumRows() : 0;
        ADD_FAILURE() << "no suggestion popup";
        return -1;
    }
};

TEST_F (LuaAutoCompleteTrigger, light_lists_members_after_a_colon)
{
    openEditor (false);
    type ("panel:");
    EXPECT_GT (shownRows(), 50);
    type ("isWay");
    EXPECT_EQ (shownRows(), 1) << "isWaylandSession";
}

TEST_F (LuaAutoCompleteTrigger, light_lists_the_classes_after_an_equals_sign)
{
    openEditor (false);
    CtrlrLuaMethodAutoCompleteManager manager;

    type ("local c = ");
    EXPECT_EQ (shownRows(), (int) manager.getClassSuggestions ("").size());
    type ("Colour");
    EXPECT_EQ (shownRows(), (int) manager.getClassSuggestions ("Colour").size());
    EXPECT_GT (shownRows(), 0);
}

TEST_F (LuaAutoCompleteTrigger, light_shows_nothing_elsewhere)
{
    openEditor (false);
    type ("pan");
    EXPECT_EQ (shownRows(), 0) << "start of a statement";
    type ("\nif x == ");
    EXPECT_EQ (shownRows(), 0) << "a comparison is no assignment";
    type ("\nfoo(Col");
    EXPECT_EQ (shownRows(), 0) << "an argument";
}

TEST_F (LuaAutoCompleteTrigger, full_lists_globals_everywhere)
{
    openEditor (true);
    type ("pan");
    EXPECT_GT (shownRows(), 0);
    type ("\nfoo(Col");
    EXPECT_GT (shownRows(), 0);
}

// ----------------------------------------------------------------------------------------------
// Which class a variable has: the look-back at its assignment (bugs in 5.6.37 too)
// ----------------------------------------------------------------------------------------------

/** a = b, b = a: the look-back used to recurse until the stack overflowed (Lua editor crash). */
TEST (LuaAutoComplete, alias_cycle_resolves_to_nothing)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    EXPECT_EQ (manager.getClassNameForVariable ("a", "a = b\nb = a\n"), juce::String());
}

/** Only an assignment to the whole name counts: "dev = Colour()" says nothing about v. */
TEST (LuaAutoComplete, assignment_to_a_longer_name_does_not_count)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    EXPECT_EQ (manager.getClassNameForVariable ("v", "dev = Colour()\n"), juce::String());
    EXPECT_EQ (manager.getClassNameForVariable ("v", "obj.v = Colour()\n"), juce::String());
}

/** Any spacing around '=' and 'local' are an assignment; '==' is not. */
TEST (LuaAutoComplete, assignment_with_any_spacing)
{
    CtrlrLuaMethodAutoCompleteManager manager;
    EXPECT_EQ (manager.getClassNameForVariable ("v", "local v  =  Colour()\n"), "Colour");
    EXPECT_EQ (manager.getClassNameForVariable ("v", "v=Colour()\n"), "Colour");
    EXPECT_EQ (manager.getClassNameForVariable ("v", "v = Colour()\nif v == Path() then end\n"), "Colour");
    EXPECT_EQ (manager.getClassNameForVariable ("v", "v = MemoryBlock()\n"), "MemoryBlock") << "the lookup's name";
}

/** x: above "x = Colour()" doesn't know x yet: only the code before the caret counts. */
TEST_F (LuaAutoCompleteTrigger, only_assignments_before_the_caret_count)
{
    openEditor (false);
    type ("\n\nlocal x = Colour()");
    auto* cc = code->getCodeComponent();
    const int blankLine = code->getCodeDocument().getNumLines() - 2;
    cc->moveCaretTo (juce::CodeDocument::Position (code->getCodeDocument(), blankLine, 0), false);

    type ("x:");
    EXPECT_EQ (shownRows(), 0) << "x is assigned below the caret";

    cc->moveCaretToEnd (false);
    type ("\nx:");
    EXPECT_GT (shownRows(), 0) << "x is a Colour here";
}

// ----------------------------------------------------------------------------------------------
// Lua editor shortcuts on Linux (a bug in 5.6.37 too)
// ----------------------------------------------------------------------------------------------

#include "CtrlrApplicationWindow/CtrlrEditor.h"

class LuaEditorShortcuts : public LuaPanel
{
protected:
    std::unique_ptr<CtrlrEditor> appEditor;

    void TearDown() override
    {
        appEditor.reset();
        LuaPanel::TearDown();
    }
};

/**
 * Ctrl+D duplicates the line. Windows and macOS report the letter key in upper case, X11 in
 * lower case: the Lua editor compared with 'D' only, so on Linux none of its Ctrl shortcuts
 * (Save, Find, Replace, Go to line ...) did anything.
 */
TEST_F (LuaEditorShortcuts, ctrl_letter_works_with_the_lower_case_key_code_of_x11)
{
    appEditor.reset (dynamic_cast<CtrlrEditor*> (processor->createEditor()));
    ASSERT_NE (appEditor, nullptr);
    ASSERT_NE (loadLuaPanel ("fixture_lua_values.panel"), nullptr);
    ASSERT_EQ (appEditor->getActivePanel(), panel) << "the editor's commands go to the active panel";

    // getContent() creates the editor's window without showing it
    auto* lua = dynamic_cast<CtrlrLuaMethodEditor*> (panel->getWindowManager().getContent (CtrlrPanelWindowManager::LuaMethodEditor));
    ASSERT_NE (lua, nullptr);
    lua->createNewTab (panel->getCtrlrLuaManager().getMethodManager().getMethodByName ("onTargetChange"));
    CtrlrLuaMethodCodeEditor* code = lua->getCurrentEditor();
    ASSERT_NE (code, nullptr);
    code->getCodeComponent()->moveCaretToTop (false); // a line with its newline
    const int lines = code->getCodeDocument().getNumLines();

    for (const juce::juce_wchar key : { 'D', 'd' })
    {
        juce::Thread::sleep (25); // CtrlrEditor::perform() drops a command within 20 ms of the one before
        EXPECT_TRUE (lua->keyPressed (juce::KeyPress (key, juce::ModifierKeys::commandModifier, 0), code->getCodeComponent()))
            << "key code '" << (char) key << "'";
    }
    EXPECT_EQ (code->getCodeDocument().getNumLines(), lines + 2);
}

// ----------------------------------------------------------------------------------------------
// The Lua editor's API Inspector tab
// ----------------------------------------------------------------------------------------------

#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditArea.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaApiInspector.h"

class LuaApiInspector : public LuaPanel
{
protected:
    std::unique_ptr<CtrlrLuaMethodEditor> editor;

    void TearDown() override
    {
        editor.reset();
        LuaPanel::TearDown();
    }

    juce::TabbedComponent* lowerTabs()
    {
        if (editor == nullptr)
        {
            EXPECT_NE (loadLuaPanel ("fixture_lua_values.panel"), nullptr);
            if (panel == nullptr)
                return nullptr;
            editor = std::make_unique<CtrlrLuaMethodEditor> (*panel);
        }
        return editor->getMethodEditArea()->getLowerTabs();
    }

    CtrlrLuaApiInspector* inspector()
    {
        auto* tabs = lowerTabs();
        const int index = tabs != nullptr ? tabs->getTabNames().indexOf ("API Inspector") : -1;
        return index >= 0 ? dynamic_cast<CtrlrLuaApiInspector*> (tabs->getTabContentComponent (index)) : nullptr;
    }
};

TEST_F (LuaApiInspector, shows_a_class_with_its_bases_and_result_types)
{
    auto* inspector = this->inspector();
    ASSERT_NE (inspector, nullptr) << "no API Inspector tab";

    inspector->inspectClass ("CtrlrPanel");
    const juce::String out = inspector->getOutputText();
    EXPECT_TRUE (out.contains ("Object type [CtrlrPanel]")) << out;
    EXPECT_TRUE (out.contains ("Inherits from: CtrlrLuaObject"));
    EXPECT_TRUE (out.contains ("[Instance] isWaylandSession() -> bool"));
    EXPECT_TRUE (out.contains ("Inherited from CtrlrLuaObject:"));
    EXPECT_TRUE (out.contains ("[Instance] getPropertyString(String) -> String"));
}

TEST_F (LuaApiInspector, a_global_shows_the_class_of_its_object)
{
    auto* inspector = this->inspector();
    ASSERT_NE (inspector, nullptr);

    inspector->inspectClass ("panel");
    const juce::String out = inspector->getOutputText();
    EXPECT_TRUE (out.startsWith ("panel is an object of class CtrlrPanel")) << out;
    EXPECT_TRUE (out.contains ("isWaylandSession"));
}

TEST_F (LuaApiInspector, filter_keeps_the_titles_and_the_matching_entries)
{
    auto* inspector = this->inspector();
    ASSERT_NE (inspector, nullptr);

    inspector->inspectClass ("CtrlrPanel");
    inspector->setFilterText ("wayland");
    const juce::String out = inspector->getOutputText();
    EXPECT_TRUE (out.contains ("Object type [CtrlrPanel]")) << out;
    EXPECT_TRUE (out.contains ("isWaylandSession"));
    EXPECT_FALSE (out.contains ("getModulator"));
}

/** A text that is not a Lua name is never run as Lua code. */
TEST_F (LuaApiInspector, other_text_is_not_run)
{
    auto* inspector = this->inspector();
    ASSERT_NE (inspector, nullptr);

    inspector->inspectClass ("no_such_global");
    EXPECT_TRUE (inspector->getOutputText().contains ("[no_such_global] is nil")) << inspector->getOutputText();

    inspector->inspectClass ("error('ran')");
    EXPECT_TRUE (inspector->getOutputText().contains ("not a class or a Lua name")) << inspector->getOutputText();
}

TEST_F (LuaApiInspector, suggestions_put_the_exact_name_first)
{
    auto* inspector = this->inspector();
    ASSERT_NE (inspector, nullptr);

    EXPECT_EQ (inspector->getSuggestions ("Colour")[0], "Colour");
    EXPECT_TRUE (inspector->getSuggestions ("ColourSel").contains ("ColourSelector"));
    EXPECT_TRUE (inspector->getSuggestions ("C").isEmpty()) << "two characters at least";
}

/** A global that holds an object comes first, so Enter inspects it and not a class like it. */
TEST_F (LuaApiInspector, suggestions_offer_a_global_first)
{
    auto* inspector = this->inspector();
    ASSERT_NE (inspector, nullptr);

    EXPECT_EQ (inspector->getSuggestions ("panel")[0], "panel");
    EXPECT_EQ (inspector->getSuggestions ("utils")[0], "utils");
    EXPECT_FALSE (inspector->getSuggestions ("pane").contains ("pane")) << "no such global";
}

/** The new tab sits before the debugger and console tabs; their menu commands still find them. */
TEST_F (LuaApiInspector, debugger_and_console_commands_still_open_their_tabs)
{
    auto* tabs = lowerTabs();
    ASSERT_NE (tabs, nullptr);
    auto* area = editor->getMethodEditArea();

    area->showConsoleTab();
    EXPECT_EQ (tabs->getCurrentTabName(), "Console");
    area->showDebuggerTab();
    EXPECT_EQ (tabs->getCurrentTabName(), "Debugger output");
    area->showConsoleTab();
    area->getLuaDebuggerPrompt (true);
    EXPECT_EQ (tabs->getCurrentTabName(), "Debugger output");
}
