// ze::LuaHost — единственная точка контакта игры с Lua (sol2).
// Реализация (sol::state) скрыта в .cpp через pimpl: ни один игровой
// заголовок не инклюдит sol.hpp. Все вызовы скриптов — безопасные:
// ошибки Lua возвращаются как строка, движок не падает.
#pragma once
#include <memory>
#include <string>

namespace ze {

class LuaHost {
public:
    LuaHost();
    ~LuaHost(); // noexcept: разрушение sol::_state не бросает
    LuaHost(LuaHost&&) noexcept;
    LuaHost& operator=(LuaHost&&) noexcept;
    LuaHost(const LuaHost&) = delete;
    LuaHost& operator=(const LuaHost&) = delete;

    // Выполнить файл/строку. false + текст ошибки в *error при сбое.
    bool runFile(const char* path, std::string* error = nullptr);
    bool runString(const char* code, std::string* error = nullptr);

    // Версия интерпретатора, например "Lua 5.4".
    std::string version() const;

    // --- Плагины (Шаг 4): каждый — отдельный sol::state ---
    size_t addPluginState();              // вернуть индекс нового изолированного стейта
    int pluginCount() const;
    void setPluginPath(size_t index, const std::string& path); // manifest для авто-reload
    const std::string& pluginPath(size_t index) const;
    // Пересоздать sandbox-стейт плагина (для hot-reload). API и скрипт
    // загружает заново вызывающий код через bindPlugin + pluginCallOne.
    void resetPluginState(size_t index);
    // Вызвать fn(init/update/on_event) во всех плагинах, где она есть.
    // Ошибки пишутся в stderr, плагин отключается (markPluginDisabled), игра живёт.
    void pluginCall(const char* fnName);
    void pluginCallOne(size_t index, const char* fnName); // init одного плагина
    void pluginUpdate(float dt);
    // Путь В: on_entity_think(id, dt) каждому плагину, где она есть.
    // Ошибка изолируется (плагин отключается), игра живёт.
    void pluginEntityThink(int entityId, float dt);

    // Шаблонные методы — реализация в lua_host_bind.inl (нужен sol/sol.hpp).
    // bind: вызвать f(sol::state&) главного стейта (регистрация world-API).
    // bindPlugin: то же для плагина index.
    template <class F> void bind(F&& f);
    template <class F> void bindPlugin(size_t index, F&& f);

    // --- Хранилище world.store (Шаг 7): переживает reload плагинов ---
    void storeSet(const char* key, double value);
    void storeSet(const char* key, const char* value);
    bool storeGet(const char* key, double* value) const;
    bool storeGet(const char* key, std::string* value) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ze
