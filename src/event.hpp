// ze::GameEvent — событие геймплея для плагинов (Шаг 4, расширено Путём В).
// Отдельный заголовок без GL-зависимостей: юнит-тесты могут собирать его
// без контекста OpenGL. Мост в Lua строит lua_world.cpp.
#pragma once
#include "math.hpp"
#include <string>

namespace ze {

struct GameEvent {
    enum Type { Kill, Pickup, Victory, Defeat, EntityDown };
    Type type;
    Vec3 pos{0, 0, 0};
    int value = 0;      // урон/очки/слот предмета/hp — по смыслу события
    int kind = 0;       // подтип (Item::Kind для Pickup)
    std::string name;   // EntityDown: тип сущности ("drone" и т.п.)
};

} // namespace ze
