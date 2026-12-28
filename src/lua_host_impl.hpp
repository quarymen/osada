// Внутренний заголовок скриптового слоя: определяет ze::LuaHost::Impl.
// Инклюдить только в .cpp-файлах слоя Lua (lua_host.cpp, lua_world.cpp)
// ПОСЛЕ <sol/sol.hpp> — не использовать в игровом коде.
#pragma once
#include <memory>
#include <vector>

struct ze::LuaHost::Impl {
    sol::state lua;
    std::vector<std::unique_ptr<sol::state>> plugins;
    std::vector<bool> pluginDisabled;
    Impl() {
        // Только безопасные стандартные библиотеки. io/os/package
        // не открываем: скрипты уровней и плагины не должны ходить
        // в файловую систему и грузить нативный код.
        lua.open_libraries(sol::lib::base, sol::lib::math,
                           sol::lib::string, sol::lib::table);
    }
};
