// ze::LuaHost — единственная точка контакта игры с Lua (sol2).
// Мост «мир C++ <-> Lua»: world-API для уровней и плагинов.
// Реализация (sol::state) скрыта в .cpp через pimpl: ни один игровой
// заголовок не инклюдит sol.hpp. Все вызовы скриптов — безопасные:
// ошибки Lua возвращаются как строка, движок не падает.
#include <sol/sol.hpp>
#include "lua_host.hpp"
#include "lua_host_impl.hpp"
#include "lua_host_bind.inl"
#include "engine.hpp"
#include "house.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ze {

// ---------------------------------------------------------------------------
// Vec3 <-> Lua. В Lua точка — таблица {x=, y=, z=}.
static Vec3 toVec3(const sol::table& t, const Vec3& dflt = Vec3{0, 0, 0}) {
    Vec3 v = dflt;
    v.x = t.get_or("x", v.x);
    v.y = t.get_or("y", v.y);
    v.z = t.get_or("z", v.z);
    return v;
}

static sol::table toTable(sol::state& s, const Vec3& v) {
    sol::table t = s.create_table();
    t["x"] = v.x; t["y"] = v.y; t["z"] = v.z;
    return t;
}

// ---------------------------------------------------------------------------
// Детерминированный ГПСЧ уровня. Та же формула, что у frand() в main.cpp
// (LCG 1664525/1013904223, сид 12345), чтобы перенос карты в Lua не менял
// раскладку деревьев/мусора. Сбрасывается в loadLevel перед runFile.
static unsigned g_levelRng = 12345;
static float levelRand(float a, float b) {
    g_levelRng = g_levelRng * 1664525u + 1013904223u;
    return a + (b - a) * (float)(g_levelRng >> 8) / 16777216.0f;
}

// Регистрирует таблицу `world` в данном Lua-стейте. Вызывается и для
// основного скрипта уровня, и для каждого плагина (sandbox).
void registerWorldApi(sol::state& lua, Engine& e) {
    sol::table world = lua.create_table();

    // --- чтение мира ---
    world["groundY"] = [&](float x, float z) { return e.groundY(x, z); };
    world["selftest"] = [] { return std::getenv("ZE_SELFTEST") != nullptr; };
    // Тот же ГПСЧ, что использовала C++-раскладка: мировые генераторы
    // (деревья, сор) вызывают его в том же порядке — байт-в-байт тот же мир.
    world["rand"] = [](float a, float b) { return levelRand(a, b); };

    // --- построение сцены ---
    world["box"] = [&](sol::table p) {
        e.addBox(toVec3(p["center"]), toVec3(p["size"]), p.get<std::string>("skin"),
                 p.get_or("collides", true));
    };
    world["collider"] = [&](sol::table p) {
        e.addCollider(toVec3(p["center"]), toVec3(p["size"]));
    };
    world["quad"] = [&](sol::table p) {
        e.addQuad(toVec3(p["a"]), toVec3(p["b"]), toVec3(p["c"]), toVec3(p["d"]),
                  p.get<std::string>("skin"));
    };
    world["triangle"] = [&](sol::table p) {
        e.addTriangle(toVec3(p["a"]), toVec3(p["b"]), toVec3(p["c"]),
                      p.get<std::string>("skin"));
    };
    world["cylinderX"] = [&](sol::table p) {
        e.addCylinderX(toVec3(p["center"]), p.get<float>("radius"), p.get<float>("width"),
                       p.get<int>("sides"), p.get<std::string>("skinA").c_str(),
                       p.get<std::string>("skinB").c_str());
    };
    world["groundShadow"] = [&](float x, float z, float rx, float rz) {
        e.addGroundShadow(x, z, rx, rz);
    };
    world["terrain"] = [&](sol::table p) {
        e.addTerrain(p.get<float>("halfSize"), p.get<int>("cells"),
                     p.get<std::string>("skin"), (unsigned)p.get_or("seed", 7));
    };
    world["roads"] = [&] { e.addRoads(); };

    // --- объекты ---
    world["house"] = [&](sol::table p) {
        buildHouse(e, p.get<float>("x"), p.get<float>("z"), p.get<float>("w"),
                   p.get<float>("d"), p.get<float>("h"), p.get<int>("variant"));
    };
    world["spawn"] = [&](sol::table p) {
        float x = p.get<float>("x"), z = p.get<float>("z");
        e.setSpawn({x, e.groundY(x, z) + p.get_or("height", 0.95f), z},
                   p.get<float>("yaw"));
    };
    world["soldier"] = [&](sol::table p) {
        Soldier::Role role = Soldier::Role::Assault;
        std::string r = p.get_or<std::string>("role", "assault");
        if (r == "grenadier") role = Soldier::Role::Grenadier;
        else if (r == "general") role = Soldier::Role::General;
        e.addSoldier(p.get<float>("x"), p.get<float>("z"),
                     p.get<float>("patrolX"), p.get<float>("patrolZ"), role);
    };
    world["reinforcements"] = [&] { e.enableReinforcements(); };
    world["tank"] = [&](sol::table p) {
        e.placeTank(p.get<float>("x"), p.get<float>("z"), p.get<float>("yawDeg"));
    };
    world["equipment"] = [&] { e.placeEquipment(); };
    world["fieldGuns"] = [&] { e.placeFieldGuns(); };
    world["launcher"] = [&](sol::table p) {
        e.placeLauncher(p.get<float>("x"), p.get<float>("z"));
    };

    // --- скины/небо из файлов (fallback — процедурные, в C++) ---
    world["skinFile"] = [&](const std::string& name, const std::string& path, float uv,
                            bool alphaTest) {
        e.addSkinFromFile(name, path, uv, alphaTest);
    };
    world["sky"] = [&](const std::string& skin, float radius) { e.setSky(skin, radius); };

    lua["world"] = world;
}

// Загружает скрипт уровня: регистрирует world-API, сбрасывает ГПСЧ, выполняет.
bool loadLevel(Engine& e, const char* path, std::string* err) {
    g_levelRng = 12345; // как g_rng=12345 в gameInit до раскладки карты
    e.luaHost().bind([&](sol::state& s) { registerWorldApi(s, e); });
    return e.luaHost().runFile(path, err);
}

} // namespace ze
