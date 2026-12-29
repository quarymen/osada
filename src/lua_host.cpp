#include "lua_host.hpp"
#include <sol/sol.hpp>
#include <vector>
#include <cstdio>
#include "lua_host_impl.hpp"

namespace ze {

// Открыть безопасное подмножество библиотек в плагинном стейте (sandbox).
static void openSandboxLibs(sol::state& s) {
    s.open_libraries(sol::lib::base, sol::lib::math,
                     sol::lib::string, sol::lib::table);
}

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

size_t LuaHost::addPluginState() {
    auto s = std::unique_ptr<sol::state>(new sol::state());
    openSandboxLibs(*s);
    impl_->plugins.push_back(std::move(s));
    impl_->pluginDisabled.push_back(false);
    return impl_->plugins.size() - 1;
}

int LuaHost::pluginCount() const { return (int)impl_->plugins.size(); }

void LuaHost::setPluginPath(size_t index, const std::string& path) {
    if (index >= impl_->pluginPaths.size()) impl_->pluginPaths.resize(index + 1);
    impl_->pluginPaths[index] = path;
}

const std::string& LuaHost::pluginPath(size_t index) const {
    static const std::string empty;
    return index < impl_->pluginPaths.size() ? impl_->pluginPaths[index] : empty;
}

void LuaHost::resetPluginState(size_t index) {
    if (index >= impl_->plugins.size()) return;
    impl_->plugins[index].reset(new sol::state());
    openSandboxLibs(*impl_->plugins[index]);
    impl_->pluginDisabled[index] = false;
}

void LuaHost::storeSet(const char* key, double value) {
    impl_->storeNum[key] = value;
    impl_->storeStr.erase(key);
}

void LuaHost::storeSet(const char* key, const char* value) {
    impl_->storeStr[key] = value;
    impl_->storeNum.erase(key);
}

bool LuaHost::storeGet(const char* key, double* value) const {
    auto it = impl_->storeNum.find(key);
    if (it == impl_->storeNum.end()) return false;
    *value = it->second;
    return true;
}

bool LuaHost::storeGet(const char* key, std::string* value) const {
    auto it = impl_->storeStr.find(key);
    if (it == impl_->storeStr.end()) return false;
    *value = it->second;
    return true;
}

void LuaHost::pluginCall(const char* fnName) {
    for (size_t i = 0; i < impl_->plugins.size(); ++i) {
        if (impl_->pluginDisabled[i]) continue;
        sol::state& s = *impl_->plugins[i];
        // protected: ошибка Lua -> невалидный результат, а не throw sol::error.
        sol::protected_function fn = s[fnName];
        if (fn.get_type() != sol::type::function) continue;
        sol::object world = s["world"];
        sol::protected_function_result r =
            world.valid() ? fn(world) : fn();
        if (!r.valid()) {
            sol::error e = r;
            std::fprintf(stderr, "lua plugin %zu '%s' error: %s (plugin disabled)\n",
                         i, fnName, e.what());
            impl_->pluginDisabled[i] = true;
        }
    }
}

void LuaHost::pluginCallOne(size_t index, const char* fnName) {
    if (index >= impl_->plugins.size() || impl_->pluginDisabled[index]) return;
    sol::state& s = *impl_->plugins[index];
    sol::protected_function fn = s[fnName];
    if (fn.get_type() != sol::type::function) return;
    sol::object world = s["world"];
    sol::protected_function_result r =
        world.valid() ? fn(world) : fn();
    if (!r.valid()) {
        sol::error e = r;
        std::fprintf(stderr, "lua plugin %zu '%s' error: %s (plugin disabled)\n",
                     index, fnName, e.what());
        impl_->pluginDisabled[index] = true;
    }
}

void LuaHost::pluginUpdate(float dt) {
    for (size_t i = 0; i < impl_->plugins.size(); ++i) {
        if (impl_->pluginDisabled[i]) continue;
        sol::state& s = *impl_->plugins[i];
        sol::protected_function fn = s["update"];
        if (fn.get_type() != sol::type::function) continue;
        sol::protected_function_result r = fn(dt);
        if (!r.valid()) {
            sol::error e = r;
            std::fprintf(stderr, "lua plugin %zu 'update' error: %s (plugin disabled)\n",
                         i, e.what());
            impl_->pluginDisabled[i] = true;
        }
    }
}

void LuaHost::pluginEntityThink(int entityId, float dt) {
    for (size_t i = 0; i < impl_->plugins.size(); ++i) {
        if (impl_->pluginDisabled[i]) continue;
        sol::state& s = *impl_->plugins[i];
        sol::protected_function fn = s["on_entity_think"];
        if (fn.get_type() != sol::type::function) continue;
        sol::protected_function_result r = fn(entityId, dt);
        if (!r.valid()) {
            sol::error e = r;
            std::fprintf(stderr, "lua plugin %zu 'on_entity_think' error: %s (plugin disabled)\n",
                         i, e.what());
            impl_->pluginDisabled[i] = true;
        }
    }
}

} // namespace ze
