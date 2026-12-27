// ze::IScene — интерфейс геометрии/сцены (Шаг 5).
// Здесь живут только "строительные" операции мира. Дома, уровни и плагины
// общаются с движком через этот интерфейс и не зависят от Engine.
// Engine реализует его напрямую (методы уже существуют).
#pragma once
#include <string>
#include "math.hpp"

namespace ze {

class IScene {
public:
    virtual ~IScene() = default;

    // Геометрия
    virtual void addBox(const Vec3& center, const Vec3& size, const std::string& skin,
                        bool collides = true) = 0;
    virtual void addCollider(const Vec3& center, const Vec3& size) = 0;
    virtual void addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                         const std::string& skin) = 0;
    virtual void addTriangle(const Vec3& a, const Vec3& b, const Vec3& c,
                             const std::string& skin) = 0;
    virtual void addCylinderX(const Vec3& center, float radius, float width, int sides,
                              const std::string& sideSkin, const std::string& capSkin) = 0;
    virtual void addGroundShadow(float x, float z, float rx, float rz) = 0;
    virtual void addGlassPane(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) = 0;

    // Дома (сквозной контекст одного строения)
    virtual void beginHouse(Vec3 base, float width, float depth, float height) = 0;
    virtual void addFoundation(Vec3 center, Vec3 size) = 0;
    virtual void addStep(Vec3 center, Vec3 size) = 0;
    virtual void addRoofSheet(Vec3 eave, Vec3 ridge, float width, int panel) = 0;
    virtual void endHouse() = 0;
    virtual void setRoofSide(int side) = 0;

    // Запросы
    virtual float groundY(float x, float z) const = 0;
    virtual float traceScene(Vec3 origin, Vec3 direction, float range,
                             Vec3* surface = nullptr) const = 0;
    virtual int skinId(const std::string& name) const = 0;
};

} // namespace ze
