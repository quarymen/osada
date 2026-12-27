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

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ze
