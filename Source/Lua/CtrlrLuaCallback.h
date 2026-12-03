#ifndef CTRLR_LUA_CALLBACK
#define CTRLR_LUA_CALLBACK

#include "JuceHeader.h"
#include "stdafx_luabind.h"

#include <memory>
#include <vector>

// Added v8.0.100. A Lua function that runs later, from the message loop: the answer of an
// asynchronous dialog, menu or colour picker that a panel script opened. The dialog holds this
// handle, not the Lua function. The panel's Lua state keeps the function (CtrlrLuaPendingCallbacks)
// and drops it before the state closes, so a dialog that answers after its panel closed calls
// nothing, and no Lua value is freed on a closed state.
class CtrlrLuaCallback
{
  public:
    CtrlrLuaCallback() = default;

    // Keeps `function` for the panel whose Lua state it comes from. `name` names the callback in
    // the error alert. `keepAlive` is any Lua value that must live as long as the callback (the
    // window that will call it). Outside a panel's Lua state the handle stays empty.
    CtrlrLuaCallback(const luabind::object &function, const juce::String &name,
                     const luabind::object &keepAlive = luabind::object());

    // True until release(), or until the panel's Lua state closes.
    bool isPending() const { return !entry.expired(); }

    // Calls the function, if it is one. A Lua error is logged and shown in a "Callback error"
    // alert, and the callback is released, as a failing timer callback is disabled.
    template <typename... Args> void call(const Args &...args) const
    {
        const std::shared_ptr<Entry> e = entry.lock();
        if (e == nullptr || luabind::type(e->function) != LUA_TFUNCTION)
            return;

        try
        {
            luabind::call_function<void>(e->function, args...);
        }
        catch (const luabind::error &error)
        {
            reportError(*e, errorMessage(error.state(), error.what()));
            release();
        }
        catch (const std::exception &error)
        {
            reportError(*e, error.what());
            release();
        }
    }

    // Drops the function and what it keeps alive. This handle and its copies call nothing after.
    void release() const;

    struct Entry
    {
        luabind::object function;
        luabind::object keepAlive;
        juce::String name;
        class CtrlrLuaPendingCallbacks *list = nullptr; // owns this entry
    };

  private:
    std::weak_ptr<Entry> entry;

    static juce::String errorMessage(lua_State *L, const char *what);
    static void reportError(const Entry &e, const juce::String &message);
};

// The pending callbacks of one Lua state. CtrlrLuaManager owns one for the panel's state and
// deletes it before lua_close(): that drops every function the dialogs still wait to call.
class CtrlrLuaPendingCallbacks
{
  public:
    explicit CtrlrLuaPendingCallbacks(lua_State *L);
    ~CtrlrLuaPendingCallbacks();

    // The list of the Lua state `L` belongs to (also a coroutine of it), or nullptr.
    static CtrlrLuaPendingCallbacks *forState(lua_State *L);

    lua_State *getLuaState() const { return luaState; }
    void add(std::shared_ptr<CtrlrLuaCallback::Entry> entry);
    void remove(const CtrlrLuaCallback::Entry *entry);
    int size() const { return (int)entries.size(); }

  private:
    lua_State *luaState;
    std::vector<std::shared_ptr<CtrlrLuaCallback::Entry>> entries;

    JUCE_DECLARE_NON_COPYABLE(CtrlrLuaPendingCallbacks)
};

#endif
