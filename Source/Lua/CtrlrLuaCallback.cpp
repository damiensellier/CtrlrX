#include "stdafx.h"
#include "CtrlrLuaCallback.h"
#include "CtrlrLog.h"
#include "CtrlrInlineUtilitiesGUI.h"

#include <algorithm>

namespace
{
// The registry key under which a Lua state finds its CtrlrLuaPendingCallbacks.
char pendingCallbacksKey;
}

CtrlrLuaCallback::CtrlrLuaCallback(const luabind::object &function, const juce::String &name,
                                   const luabind::object &keepAlive)
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());

    lua_State *L = function.is_valid() ? function.interpreter() : keepAlive.interpreter();
    CtrlrLuaPendingCallbacks *list = L != nullptr ? CtrlrLuaPendingCallbacks::forState(L) : nullptr;
    if (list == nullptr)
        return;

    // The values may come from a coroutine, which can end before the callback runs: hold them in
    // the panel's main state.
    lua_State *main = list->getLuaState();
    const auto anchor = [main](const luabind::object &value) {
        if (!value.is_valid())
            return luabind::object();
        value.push(main);
        luabind::object anchored(luabind::from_stack(main, -1));
        lua_pop(main, 1);
        return anchored;
    };

    auto e = std::make_shared<Entry>();
    e->function = anchor(function);
    e->keepAlive = anchor(keepAlive);
    e->name = name;
    e->list = list;
    entry = e;
    list->add(std::move(e));
}

void CtrlrLuaCallback::release() const
{
    if (const std::shared_ptr<Entry> e = entry.lock())
        e->list->remove(e.get());
}

juce::String CtrlrLuaCallback::errorMessage(lua_State *L, const char *what)
{
    // luabind leaves Lua's error message on the stack.
    if (L != nullptr && lua_gettop(L) > 0 && lua_isstring(L, -1))
    {
        const juce::String message(juce::CharPointer_UTF8(lua_tostring(L, -1)));
        lua_pop(L, 1);
        return message;
    }
    return juce::String(what);
}

void CtrlrLuaCallback::reportError(const Entry &e, const juce::String &message)
{
    _LERR("Callback error: [" + e.name + "] " + message + "\nCallback disabled");
    AW::showMessageBox(juce::MessageBoxIconType::WarningIcon, "Callback error: " + e.name,
                       message + "\n\nCallback disabled");
}

CtrlrLuaPendingCallbacks::CtrlrLuaPendingCallbacks(lua_State *L) : luaState(L)
{
    lua_pushlightuserdata(L, &pendingCallbacksKey);
    lua_pushlightuserdata(L, this);
    lua_rawset(L, LUA_REGISTRYINDEX);
}

CtrlrLuaPendingCallbacks::~CtrlrLuaPendingCallbacks()
{
    // The Lua values are released here, while the state is still open.
    entries.clear();

    lua_pushlightuserdata(luaState, &pendingCallbacksKey);
    lua_pushnil(luaState);
    lua_rawset(luaState, LUA_REGISTRYINDEX);
}

CtrlrLuaPendingCallbacks *CtrlrLuaPendingCallbacks::forState(lua_State *L)
{
    lua_pushlightuserdata(L, &pendingCallbacksKey);
    lua_rawget(L, LUA_REGISTRYINDEX);
    auto *list = static_cast<CtrlrLuaPendingCallbacks *>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return list;
}

void CtrlrLuaPendingCallbacks::add(std::shared_ptr<CtrlrLuaCallback::Entry> entry)
{
    entries.push_back(std::move(entry));
}

void CtrlrLuaPendingCallbacks::remove(const CtrlrLuaCallback::Entry *entry)
{
    // A callback may release itself while its function runs: call() holds its own reference.
    entries.erase(std::remove_if(entries.begin(), entries.end(), [entry](const auto &e) { return e.get() == entry; }),
                  entries.end());
}
