#include "lua_host.hpp"
#include <sol/sol.hpp>

namespace ze {

struct LuaHost::Impl {
    sol::state lua;
    Impl() {
        // Только безопасные стандартные библиотеки. io/os/package
        // не открываем: скрипты уровней и плагины не должны ходить
        // в файловую систему и грузить нативный код.
        lua.open_libraries(sol::lib::base, sol::lib::math,
                           sol::lib::string, sol::lib::table);
    }
};

LuaHost::LuaHost() : impl_(new Impl()) {}
LuaHost::~LuaHost() = default;
LuaHost::LuaHost(LuaHost&&) noexcept = default;
LuaHost& LuaHost::operator=(LuaHost&&) noexcept = default;

bool LuaHost::runFile(const char* path, std::string* error) {
    sol::load_result loaded = impl_->lua.load_file(path);
    if (!loaded.valid()) {
        sol::error e = loaded;
        if (error) *error = std::string("load ") + path + ": " + e.what();
        return false;
    }
    sol::protected_function_result r = loaded();
    if (!r.valid()) {
        sol::error e = r;
        if (error) *error = std::string("run ") + path + ": " + e.what();
        return false;
    }
    return true;
}

bool LuaHost::runString(const char* code, std::string* error) {
    sol::protected_function_result r = impl_->lua.safe_script(code, sol::script_pass_on_error);
    if (!r.valid()) {
        sol::error e = r;
        if (error) *error = e.what();
        return false;
    }
    return true;
}

std::string LuaHost::version() const {
    return impl_->lua["_VERSION"].get<std::string>();
}

} // namespace ze
