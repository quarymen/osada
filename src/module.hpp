// ze::IModule — точка расширения геймплея (Шаг 5).
// Модули регистрируются в Engine и получают тик каждый кадр после логики
// движка. Новая подсистема = новый класс + addModule, без правок Engine.
#pragma once

namespace ze {

class IModule {
public:
    virtual ~IModule() = default;
    virtual const char* name() const = 0;
    virtual void update(float dt) {}
};

} // namespace ze
