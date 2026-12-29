// ze::EntityStore — обобщённые скриптовые сущности (Путь В).
// Чистая логика без OpenGL: спавн, интеграция движения, цилиндрический
// хитбокс для traceShot. Хранится в Engine, управляется из Lua через
// world.spawnEntity/setEntityVel/... и коллбэк плагинов on_entity_think.
#pragma once
#include "math.hpp"
#include <string>
#include <vector>

namespace ze {

struct Entity {
    int id = 0;
    std::string name;        // тип/ярлык: "drone", любая строка для плагинов
    Vec3 pos{0, 0, 0};       // центр хитбокса
    Vec3 vel{0, 0, 0};       // м/с, интегрируется движком
    float yaw = 0;           // для логики/плагинов (рендер v1 симметричен)
    float hp = 30;
    float hitRadius = 0.5f;  // цилиндр в XZ
    float hitHeight = 0.4f;  // высота цилиндра, центр — pos.y
    bool gravity = false;    // гравитация + упор в землю
    bool alive = true;
    int owner = -1;          // индекс плагина-создателя (-1 — уровень/общие)
    float age = 0;
};

class EntityStore {
public:
    // Вернёт id (>=1) или 0 при отказе.
    int spawn(const Entity& proto) {
        Entity e = proto;
        e.id = nextId_++;
        ents_.push_back(std::move(e));
        return ents_.back().id;
    }

    bool remove(int id) {
        for (size_t i = 0; i < ents_.size(); ++i)
            if (ents_[i].id == id) { ents_.erase(ents_.begin() + (long)i); return true; }
        return false;
    }

    Entity* get(int id) {
        for (auto& e : ents_)
            if (e.id == id) return &e;
        return nullptr;
    }
    const Entity* get(int id) const {
        for (const auto& e : ents_)
            if (e.id == id) return &e;
        return nullptr;
    }

    std::vector<Entity>& all() { return ents_; }
    const std::vector<Entity>& all() const { return ents_; }
    int count() const { return (int)ents_.size(); }
    int aliveCount() const {
        int n = 0;
        for (const auto& e : ents_) n += e.alive ? 1 : 0;
        return n;
    }

    // Убрать из списка мёртвые (после рассылки событий).
    void reapDead() {
        for (size_t i = ents_.size(); i-- > 0;)
            if (!ents_[i].alive) ents_.erase(ents_.begin() + (long)i);
    }

    // Интеграция на кадр. groundY — float(float x, float z), поверхность мира.
    template <class GroundFn> void integrate(float dt, GroundFn groundY) {
        for (auto& e : ents_) {
            if (!e.alive) continue;
            e.age += dt;
            if (e.gravity) e.vel.y -= 22.f * dt;
            e.pos = e.pos + e.vel * dt;
            if (e.gravity) {
                const float floor = groundY(e.pos.x, e.pos.z) + e.hitHeight / 2;
                if (e.pos.y < floor) { e.pos.y = floor; if (e.vel.y < 0) e.vel.y = 0; }
            }
        }
    }

    // Пересечение луча с цилиндром сущности. Вернёт id (0 — промах) и
    // дистанцию в *outDist (только при попадании).
    int rayHit(Vec3 origin, Vec3 dir, float maxDist, float* outDist) const {
        int bestId = 0;
        float best = maxDist;
        for (const auto& e : ents_) {
            if (!e.alive) continue;
            // Двумерная квадратика в XZ: |o.xz + t·d.xz|² = r²
            const float ox = origin.x - e.pos.x, oz = origin.z - e.pos.z;
            const float dx = dir.x, dz = dir.z;
            const float a = dx * dx + dz * dz;
            float t;
            if (a < 1e-8f) {
                // Луч вертикален: проверяем попадание в проекцию круга.
                if (ox * ox + oz * oz > e.hitRadius * e.hitRadius) continue;
                t = 0;
            } else {
                const float b = 2 * (ox * dx + oz * dz);
                const float c = ox * ox + oz * oz - e.hitRadius * e.hitRadius;
                const float disc = b * b - 4 * a * c;
                if (disc < 0) continue;
                const float sq = std::sqrt(disc);
                t = (-b - sq) / (2 * a);
                if (t < 0) t = (-b + sq) / (2 * a); // луч изнутри
                if (t < 0) continue;
            }
            const float y = origin.y + dir.y * t;
            if (y < e.pos.y - e.hitHeight / 2 || y > e.pos.y + e.hitHeight / 2) continue;
            if (t >= best) continue;
            best = t;
            bestId = e.id;
        }
        if (bestId && outDist) *outDist = best;
        return bestId;
    }

private:
    std::vector<Entity> ents_;
    int nextId_ = 1;
};

} // namespace ze
