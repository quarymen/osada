// Шаблонные методы ze::LuaHost, которым нужен полный тип sol::state.
// Инклюдить ПОСЛЕ <sol/sol.hpp> и "lua_host.hpp" — только в .cpp-файлах
// скриптового слоя (lua_world.cpp), не в игровых заголовках.

template <class F>
void ze::LuaHost::bind(F&& f) {
    f(impl_->lua);
}

template <class F>
void ze::LuaHost::bindPlugin(size_t index, F&& f) {
    if (index < impl_->plugins.size()) f(*impl_->plugins[index]);
}
