#pragma once

#include "lua_compat.h"
#include <lua.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

// 描画命令だけをホストに渡す。Lua のエラーで描画中の ImGui の状態を壊さない。
class LuaRuntime
{
public:
    struct Button { bool down = false, pressed = false; };
    struct Input
    {
        // a-z, 0-9, then the named keys below
        static constexpr std::array<std::string_view, 6> names{
            "left", "right", "up", "down", "space", "enter"};
        std::array<Button, 36 + names.size()> keys{};
        std::array<Button, 3> mouse{};
        float x = -1, y = -1;
    };

    enum Shape { Clear, Circle, Rect, Line };
    struct Command
    {
        Shape shape;
        float x, y, a, b;
        int r, g, blue;
    };
    std::array<Command, 1024> commands;
    size_t count = 0;

    LuaRuntime() = default;
    LuaRuntime(const LuaRuntime&) = delete;
    LuaRuntime& operator=(const LuaRuntime&) = delete;
    ~LuaRuntime() { Stop(); }
    bool Running() const { return state != nullptr; }

    void Stop()
    {
        if (state) lua_close(state);
        state = nullptr;
        count = 0;
    }

    std::string Start(const std::string& source)
    {
        Stop();
        input = {};
        state = lua_newstate(Allocate, this);
        if (!state) return "Lua を初期化できません。";
        lua_sethook(state, Limit, LUA_MASKCOUNT, 200000);
        lua_pushcfunction(state, Init);
        // Init が返す tick と load は作品から見えないスタック上に保持する。
        if (lua_pcall(state, 0, 2, 0) != LUA_OK ||
            luaL_loadbufferx(state, source.data(), source.size(), "script", "t") != LUA_OK ||
            lua_pcall(state, 0, 0, 0) != LUA_OK ||
            lua_pcall(state, 0, 0, 0) != LUA_OK)
            return Failure();
        return {};
    }

    std::string Frame(float dt) { return Frame(dt, Input{}); }

    std::string Frame(float dt, const Input& controls)
    {
        input = controls;
        count = 0;
        lua_sethook(state, Limit, LUA_MASKCOUNT, 200000);
        lua_pushvalue(state, 1);
        lua_pushnumber(state, dt);
        if (lua_pcall(state, 1, 0, 0) != LUA_OK) return Failure();
        return {};
    }

private:
    lua_State* state = nullptr;
    size_t used = 0;
    Input input;

    static LuaRuntime& Self(lua_State* L)
    {
        void* data;
        lua_getallocf(L, &data);
        return *static_cast<LuaRuntime*>(data);
    }

    template<bool Mouse, bool Pressed> static int ReadButton(lua_State* L)
    {
        const auto& controls = Self(L).input;
        size_t length;
        const char* str = luaL_optlstring(L, 1, Mouse ? "left" : "", &length);
        std::string_view name(str, length);
        Button button;
        if constexpr (Mouse)
        {
            if (name == "left") button = controls.mouse[0];
            else if (name == "right") button = controls.mouse[1];
            else if (name == "middle") button = controls.mouse[2];
        }
        else if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'z')
            button = controls.keys[name[0] - 'a'];
        else if (name.size() == 1 && name[0] >= '0' && name[0] <= '9')
            button = controls.keys[26 + name[0] - '0'];
        else
            for (size_t i = 0; i < Input::names.size(); ++i)
                if (name == Input::names[i]) button = controls.keys[36 + i];
        lua_pushboolean(L, Pressed ? button.pressed : button.down);
        return 1;
    }

    static void SetMouse(lua_State* L)
    {
        const auto& controls = Self(L).input;
        lua_pushnumber(L, controls.x);
        lua_setglobal(L, "mouseX");
        lua_pushnumber(L, controls.y);
        lua_setglobal(L, "mouseY");
    }

    std::string Failure()
    {
        std::string error = lua_type(state, -1) == LUA_TSTRING
            ? lua_tostring(state, -1) : "Lua 実行エラー";
        Stop();
        return error;
    }

    static void* Allocate(void* data, void* ptr, size_t oldSize, size_t size)
    {
        auto& bytes = static_cast<LuaRuntime*>(data)->used;
        const size_t remaining = bytes - (ptr ? oldSize : 0);
        if (!size)
        {
            std::free(ptr);
            bytes = remaining;
            return nullptr;
        }
        if (size > 8 * 1024 * 1024 - remaining) return nullptr;
        void* result = std::realloc(ptr, size);
        if (result) bytes = remaining + size;
        return result;
    }

    static void Limit(lua_State* L, lua_Debug*)
    {
        luaL_error(L, "命令数の上限を超えました");
    }

    static int Tick(lua_State* L)
    {
        SetMouse(L);
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_pushvalue(L, 1);
        lua_call(L, 1, 0);
        return 0;
    }

    static float Number(lua_State* L, int i)
    {
        double n = luaL_checknumber(L, i);
        if (!std::isfinite(n)) luaL_error(L, "invalid coordinate or color");
        return static_cast<float>(std::clamp(n, -10000.0, 10000.0));
    }

    template<Shape S> static int Record(lua_State* L)
    {
        auto& self = Self(L);
        if (self.count >= self.commands.size()) return luaL_error(L, "描画は1024件までです");
        Command c{S, 0, 0, 0, 0, 0, 0, 0};
        int i = 1;
        if constexpr (S != Clear)
        {
            c.x = Number(L, i++);
            c.y = Number(L, i++);
            c.a = Number(L, i++);
            if constexpr (S != Circle) c.b = Number(L, i++);
        }
        auto channel = [&](int index) { return std::clamp(int(Number(L, index)), 0, 255); };
        c.r = channel(i);
        c.g = channel(i + 1);
        c.blue = channel(i + 2);
        self.commands[self.count++] = c;
        return 0;
    }

    static int Init(lua_State* L)
    {
        // 基本ライブラリから許可した関数だけを新しいグローバル環境に移す。
        luaopen_base(L);
        lua_newtable(L);
        for (auto name : {"ipairs", "pairs", "next", "type", "tonumber", "tostring", "select"})
        {
            lua_getfield(L, -2, name);
            lua_setfield(L, -2, name);
        }
        lua_rawseti(L, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
        luaopen_math(L);
        lua_setglobal(L, "math");
        lua_pushinteger(L, 640);
        lua_setglobal(L, "width");
        lua_pushinteger(L, 360);
        lua_setglobal(L, "height");
        SetMouse(L);
        lua_register(L, "key", (ReadButton<false, false>));
        lua_register(L, "keyPressed", (ReadButton<false, true>));
        lua_register(L, "mouse", (ReadButton<true, false>));
        lua_register(L, "mousePressed", (ReadButton<true, true>));
        lua_register(L, "clear", Record<Clear>);
        lua_register(L, "circle", Record<Circle>);
        lua_register(L, "rect", Record<Rect>);
        lua_register(L, "line", Record<Line>);

        if (luaL_loadbufferx(L, LuaCompatibility, sizeof(LuaCompatibility)-1, "compat", "t") != LUA_OK)
            return lua_error(L);
        lua_getfield(L, 1, "error");
        lua_call(L, 1, 2);
        lua_insert(L, -2); // load, tick
        lua_pushcclosure(L, Tick, 1);
        lua_insert(L, -2); // Tick, load
        return 2;
    }
};
