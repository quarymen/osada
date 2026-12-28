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
#include <filesystem>
#include <algorithm>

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

// ---------------------------------------------------------------------------
// Мировые генераторы (Шаг 3). Перенесены из main.cpp без изменений алгоритмов:
// тот же ГПСЧ levelRand в том же порядке вызовов — раскладка мира
// побайтово идентична старой C++-карте. Декларативные части (дома, КПП,
// спавны) живут в levels/*.lua, эти процедурные разбросы — библиотека C++.

// Участки застройки: rect'ы, которые объекты уровня (world.house/bus/tower)
// регистрируют при постановке. Генераторы деревьев/сорняков/мусора не сажают
// ничего внутри них (+запас 4.5 м под крону). Список живёт в Lua-уровне,
// а не в C++: двинул дом в скрипте — фильтр переехал сам.
namespace {
struct Plot { float x, z, w, d; };
std::vector<Plot> g_plots;
} // namespace

static void reservePlot(float x, float z, float w, float d) {
    g_plots.push_back({x, z, w, d});
}

static bool inPlot(float x, float z) {
    for (const auto& p : g_plots)
        if (std::fabs(x - p.x) < p.w / 2 + 4.5f && std::fabs(z - p.z) < p.d / 2 + 4.5f)
            return true;
    return false;
}

static void genFenceRun(Engine& e, float x0, float z0, float x1, float z1) {
    float len = std::sqrt((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0));
    int n = (int)(len / 0.52f);
    bool alongX = std::fabs(x1 - x0) > std::fabs(z1 - z0);
    for (int i = 0; i <= n; i++) {
        float t = (float)i / n;
        float x = x0 + (x1 - x0) * t, z = z0 + (z1 - z0) * t;
        bool missing = i % 19 == 7 || i % 23 == 11;
        float ph = missing ? 0.f : levelRand(1.05f, 1.62f);
        e.addFenceSection({x, e.groundY(x, z), z}, alongX, len / n, ph,
                          i % 9 == 0 ? "dark" : "wood");
    }
}

static void genBus(Engine& e, float x, float z) {
    float y = e.groundY(x, z);
    e.addCollider({x, y + 1.63f, z}, {2.84f, 3.26f, 7.18f});
    e.addBox({x, y + 1.32f, z}, {2.65f, 1.64f, 6.8f}, "buspaint", false);
    e.addBox({x, y + 2.55f, z}, {2.42f, 0.88f, 6.53f}, "dark", false);
    e.addBox({x, y + 3.08f, z}, {2.37f, 0.21f, 6.42f}, "buspaint", false);
    e.addQuad({x - 1.18f, y + 3.19f, z - 3.18f}, {x + 1.18f, y + 3.19f, z - 3.18f},
              {x + 0.98f, y + 3.32f, z + 3.1f}, {x - 0.98f, y + 3.32f, z + 3.1f}, "buspaint");
    e.addBox({x, y + 0.5f, z}, {2.1f, 0.38f, 6.2f}, "dark", false);
    for (int side : {-1, 1}) {
        float sx = x + side * 1.35f;
        for (int k = 0; k < 4; k++) {
            float zz = z - 2.25f + k * 1.46f;
            e.addBox({sx, y + 2.54f, zz}, {0.035f, 0.68f, 1.18f}, "dark", false);
            e.addBox({sx + side * 0.035f, y + 2.54f, zz}, {0.045f, 0.038f, 1.15f}, "metal", false);
            e.addBox({sx, y + 2.55f, zz + 0.67f}, {0.12f, 0.93f, 0.12f}, "buspaint", false);
        }
        e.addBox({sx + side * 0.035f, y + 1.1f, z}, {0.06f, 0.16f, 6.4f}, "concrete", false);
        for (float wz : {-2.15f, 2.13f}) {
            e.addCylinderX({x + side * 1.2f, y + 0.61f, z + wz}, 0.58f, 0.34f, 14, "dark", "dark");
            e.addCylinderX({x + side * 1.39f, y + 0.61f, z + wz}, 0.28f, 0.03f, 12, "metal", "metal");
        }
    }
    e.addBox({x, y + 2.55f, z + 3.43f}, {2.22f, 0.83f, 0.055f}, "dark", false);
    e.addBox({x, y + 0.96f, z + 3.52f}, {2.45f, 0.18f, 0.18f}, "metal", false);
    e.addBox({x, y + 0.96f, z - 3.52f}, {2.45f, 0.18f, 0.18f}, "metal", false);
    for (int side : {-1, 1})
        e.addBox({x + side * 0.89f, y + 1.31f, z + 3.54f}, {0.4f, 0.25f, 0.07f}, "concrete", false);
    e.addGroundShadow(x + 0.4f, z + 0.5f, 2.3f, 4.2f);
}

static void genTower(Engine& e, float tx, float tz) {
    float gh = e.groundY(tx, tz);
    for (float sx = -1; sx <= 1; sx += 2)
        for (float sz = -1; sz <= 1; sz += 2)
            e.addBox({tx + sx * 1.1f, gh + 2.2f, tz + sz * 1.1f}, {0.28f, 4.4f, 0.28f}, "wood");
    e.addBox({tx, gh + 4.5f, tz}, {3.2f, 0.25f, 3.2f}, "wood");
    e.addBox({tx, gh + 5.3f, tz}, {2.6f, 1.4f, 2.6f}, "wood");
    e.addBox({tx, gh + 6.2f, tz}, {3.4f, 0.2f, 3.4f}, "rust");
}

static void genPoles(Engine& e) {
    for (int side : {-1, 1}) {
        for (int k = -2; k <= 2; k++) {
            float x = side * 8.3f, z = k * 23.0f + 5.0f, y = e.groundY(x, z);
            e.addBox({x, y + 3.1f, z}, {0.22f, 6.2f, 0.22f}, "wood", false);
            e.addBox({x, y + 5.6f, z}, {1.8f, 0.11f, 0.13f}, "wood", false);
            if (k == 2) continue;
            for (int j = 0; j < 5; j++) {
                float za = z + 23.0f * j / 5, zb = z + 23.0f * (j + 1) / 5;
                float sagA = 0.55f * std::sin(3.14159f * j / 5);
                float sagB = 0.55f * std::sin(3.14159f * (j + 1) / 5);
                e.addQuad({x - 0.65f, y + 5.5f - sagA, za}, {x - 0.62f, y + 5.5f - sagA, za},
                          {x - 0.62f, y + 5.5f - sagB, zb}, {x - 0.65f, y + 5.5f - sagB, zb}, "dark");
            }
        }
    }
}

static void genTrees(Engine& e) {
    e.addSkinFromFile("barkt", "assets/models/tree/bark.tga", 0.5f);
    e.addSkinFromFile("leaf", "assets/models/tree/leaf.tga", 1.0f, true);
    const int trunks[3] = {
        e.loadModel("assets/models/tree/trunk_a.obj", 4.6f),
        e.loadModel("assets/models/tree/trunk_b.obj", 4.6f),
        e.loadModel("assets/models/tree/trunk_c.obj", 4.6f),
    };
    const int canopies[3] = {
        e.loadModel("assets/models/tree/canopy_a.obj", 5.6f, 0.0f, true),
        e.loadModel("assets/models/tree/canopy_b.obj", 5.6f, 0.0f, true),
        e.loadModel("assets/models/tree/canopy_c.obj", 5.6f, 0.0f, true),
    };
    auto tree = [&](int variant, float x, float z) {
        if (std::fabs(x) < 16 && std::fabs(z) < 16) return; // площадь и дороги чистые
        float gy = e.groundY(x, z) - 0.05f;
        float s = levelRand(0.85f, 1.3f), yaw = levelRand(0, 360);
        e.placeTree(trunks[variant], canopies[variant], {x, gy, z}, s, yaw);
    };
    for (int i = 0; i < 170; i++) { // лесное кольцо
        float ang = levelRand(0, 6.2832f);
        float r = levelRand(135, 192);
        tree((int)levelRand(0, 3), std::cos(ang) * r, std::sin(ang) * r);
    }
    const float groves[3][2] = {{95, 70}, {-90, -85}, {-105, 75}}; // рощи
    for (auto& g : groves)
        for (int i = 0; i < 22; i++)
            tree((int)levelRand(0, 3), g[0] + levelRand(-22, 22), g[1] + levelRand(-22, 22));
    for (int i = 0; i < 80; i++) { // одиночные деревья среди полей
        float ang = levelRand(0, 6.2832f), r = levelRand(55, 130);
        float x = std::cos(ang) * r, z = std::sin(ang) * r;
        if (std::fabs(x) < 10 || std::fabs(z) < 10) continue; // дороги
        tree((int)levelRand(0, 3), x, z);
    }
    for (int i = 0; i < 90; i++) { // деревья и кусты вокруг домов
        float x = levelRand(-58, 58), z = levelRand(-64, 65);
        if (std::fabs(x) < 10 || (std::fabs(x) < 18 && std::fabs(z) < 10)) continue;
        if (inPlot(x, z)) continue; // не сквозь крыши (fix найденного бага)
        tree((int)levelRand(0, 3), x, z);
    }
}

static void genJunk(Engine& e) {
    for (int i = 0; i < 45; i++) {
        float x = levelRand(-130, 130), z = levelRand(-130, 130);
        if (std::fabs(x) < 12 && std::fabs(z) < 12) continue;
        if (std::fabs(x) < 4 || std::fabs(z) < 4) continue; // дороги
        if (inPlot(x, z)) continue; // хлам — на улицу, не в дома
        float roll = levelRand(0, 1);
        if (roll < 0.3f) { // бочка на боку
            e.addCylinderX({x, e.groundY(x, z) + 0.56f, z}, 0.55f, 1.2f, 12, "rust", "metal");
            e.addGroundShadow(x, z, 0.9f, 0.75f);
        } else { // ящик / плита
            float s = levelRand(1.0f, 2.2f);
            e.addBox({x, e.groundY(x, z) + s / 2, z}, {s, s, s},
                     roll < 0.65f ? "crate" : "concrete");
        }
    }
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
        float hx = p.get<float>("x"), hz = p.get<float>("z");
        float hw = p.get<float>("w"), hd = p.get<float>("d");
        buildHouse(e, hx, hz, hw, hd, p.get<float>("h"), p.get<int>("variant"));
        reservePlot(hx, hz, hw, hd); // не сажать деревья сквозь крышу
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

    // --- дроп предметов во время игры (плагины) ---
    world["dropItem"] = [&](sol::table p) {
        Item kind = Item::Rifle;
        std::string k = p.get_or<std::string>("kind", "rifle");
        if (k == "pistol") kind = Item::Pistol;
        else if (k == "shotgun") kind = Item::Shotgun;
        else if (k == "launcher") kind = Item::GrenadeLauncher;
        float x = p.get<float>("x"), z = p.get<float>("z");
        e.addPickup({kind, p.get_or("rounds", 10), p.get_or("reserve", 10)},
                    {x, 0, z}, p.get_or("yaw", 0.6f));
    };

    // --- Скриптовые сущности (Путь В) ---
    // world.spawnEntity{ name="drone", x=, z=, y=?, yaw=?, hp=?, hitRadius=?,
    //                    hitHeight=?, gravity=? } -> id (>=1). Поля с ? —
    // необязательны; значения клампятся, так что id всегда валиден.
    world["spawnEntity"] = [&](sol::table p) {
        Entity en;
        en.name = p.get_or<std::string>("name", "entity");
        en.pos.x = p.get_or("x", 0.f);
        en.pos.z = p.get_or("z", 0.f);
        en.pos.y = p.get_or("y", e.groundY(en.pos.x, en.pos.z) + 3.f);
        en.yaw = p.get_or("yaw", 0.f);
        en.hp = std::max(1.f, p.get_or("hp", 30.f));
        en.hitRadius = std::clamp(p.get_or("hitRadius", 0.5f), 0.05f, 5.f);
        en.hitHeight = std::clamp(p.get_or("hitHeight", 0.4f), 0.05f, 5.f);
        en.gravity = p.get_or("gravity", false);
        return e.entities().spawn(en);
    };
    world["removeEntity"] = [&](int id) { return e.entities().remove(id); };
    world["entityCount"] = [&] { return e.entities().count(); };
    world["entityPos"] = [&](int id) -> sol::variadic_results {
        sol::variadic_results r;
        const Entity* en = e.entities().get(id);
        if (!en) { r.push_back(sol::make_object(lua, sol::lua_nil)); return r; }
        r.push_back(sol::make_object(lua, en->pos.x));
        r.push_back(sol::make_object(lua, en->pos.y));
        r.push_back(sol::make_object(lua, en->pos.z));
        return r;
    };
    world["setEntityPos"] = [&](int id, float x, float y, float z) {
        Entity* en = e.entities().get(id);
        if (!en) return false;
        en->pos = {x, y, z};
        return true;
    };
    world["entityVel"] = [&](int id) -> sol::variadic_results {
        sol::variadic_results r;
        const Entity* en = e.entities().get(id);
        if (!en) { r.push_back(sol::make_object(lua, sol::lua_nil)); return r; }
        r.push_back(sol::make_object(lua, en->vel.x));
        r.push_back(sol::make_object(lua, en->vel.y));
        r.push_back(sol::make_object(lua, en->vel.z));
        return r;
    };
    world["setEntityVel"] = [&](int id, float x, float y, float z) {
        Entity* en = e.entities().get(id);
        if (!en) return false;
        en->vel = {x, y, z};
        return true;
    };
    world["entityHp"] = [&](int id) -> sol::object {
        const Entity* en = e.entities().get(id);
        if (!en) return sol::make_object(lua, sol::lua_nil);
        return sol::make_object(lua, en->hp);
    };

    // --- world.store: key-value, переживает reload плагинов ---
    sol::table store = lua.create_table();
    store["set"] = [&](const std::string& key, sol::object v) {
        if (v.get_type() == sol::type::number)
            e.luaHost().storeSet(key.c_str(), v.as<double>());
        else if (v.get_type() == sol::type::string)
            e.luaHost().storeSet(key.c_str(), v.as<std::string>().c_str());
        else throw sol::error("store.set: только number|string");
    };
    store["get"] = [&](const std::string& key) -> sol::object {
        double num;
        if (e.luaHost().storeGet(key.c_str(), &num)) return sol::make_object(lua, num);
        std::string str;
        if (e.luaHost().storeGet(key.c_str(), &str)) return sol::make_object(lua, str);
        return sol::nil;
    };
    world["store"] = store;

    // --- скины/небо из файлов (fallback — процедурные, в C++) ---
    world["skinFile"] = [&](const std::string& name, const std::string& path, float uv,
                            bool alphaTest) {
        e.addSkinFromFile(name, path, uv, alphaTest);
    };
    world["sky"] = [&](const std::string& skin, float radius) { e.setSky(skin, radius); };

    // --- мировые генераторы (уровни дергают их в том же порядке, что был в C++) ---
    world["fenceRun"] = [&](float x0, float z0, float x1, float z1) {
        genFenceRun(e, x0, z0, x1, z1);
    };
    world["bus"] = [&](float x, float z) { genBus(e, x, z); reservePlot(x, z, 4, 9); };
    world["tower"] = [&](float x, float z) { genTower(e, x, z); reservePlot(x, z, 4, 4); };
    world["poles"] = [&] { genPoles(e); };
    world["trees"] = [&] { genTrees(e); };
    world["weeds"] = [&] { e.addGroundCover(); };
    world["junk"] = [&] { genJunk(e); };

    lua["world"] = world;
}

// Загружает скрипт уровня: регистрирует world-API, сбрасывает ГПСЧ, выполняет.
bool loadLevel(Engine& e, const char* path, std::string* err) {
    g_levelRng = 12345; // как g_rng=12345 в gameInit до раскладки карты
    g_plots.clear();    // участки накапливает скрипт уровня заново
    e.luaHost().bind([&](sol::state& s) { registerWorldApi(s, e); });
    return e.luaHost().runFile(path, err);
}

// ---------------------------------------------------------------------------
// Плагины (Шаг 4): plugins/<name>/plugin.lua — отдельный sandbox-стейт на плагин.
int loadPlugins(Engine& e, LuaHost& host, const char* dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return 0; // папки нет — плагинов нет
    int loaded = 0;
    std::vector<fs::path> manifests;
    for (auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_directory(ec)) continue;
        fs::path manifest = entry.path() / "plugin.lua";
        if (fs::exists(manifest, ec)) manifests.push_back(manifest);
    }
    std::sort(manifests.begin(), manifests.end()); // стабильный порядок загрузки
    for (const auto& manifest : manifests) {
        const size_t idx = host.addPluginState();
        host.bindPlugin(idx, [&](sol::state& s) { registerWorldApi(s, e); });
        std::string err;
        host.bindPlugin(idx, [&](sol::state& s) {
            sol::load_result f = s.load_file(manifest.string());
            if (!f.valid()) { err = std::string("load: ") + sol::error(f).what(); return; }
            sol::protected_function_result r = f();
            if (!r.valid()) err = std::string("run: ") + sol::error(r).what();
        });
        if (!err.empty()) {
            std::fprintf(stderr, "plugin %s FAILED: %s (skipped)\n",
                         manifest.parent_path().filename().string().c_str(), err.c_str());
            continue;
        }
        host.setPluginPath(idx, manifest.string());
        host.bindPlugin(idx, [](sol::state& s) { // sandbox: убрать io/os, если пробрались
            sol::object os = s["os"], io = s["io"], pkg = s["package"];
            if (os.valid()) s["os"] = sol::nil;
            if (io.valid()) s["io"] = sol::nil;
            if (pkg.valid()) s["package"] = sol::nil;
        });
        host.pluginCallOne(idx, "init"); // init(world) — только что загруженного
        ++loaded;
        std::fprintf(stderr, "plugin loaded: %s\n",
                     manifest.parent_path().filename().string().c_str());
    }
    return loaded;
}

// ---------------------------------------------------------------------------
// Авто-reload (Шаг 7): раз в `period` сек сравнивает mtime manifest'а каждого
// плагина; изменённые пересоздаются (sandbox, world-API, скрипт, init).
// Состояние world.store переживает reload.
int reloadChangedPlugins(Engine& e, LuaHost& host, float dt, float period) {
    namespace fs = std::filesystem;
    static float accum = 0;
    static std::vector<fs::file_time_type> mtimes;
    accum += dt;
    if (accum < period) return 0;
    accum = 0;
    int reloaded = 0;
    if (std::getenv("ZE_RELOAD_DEBUG"))
        std::fprintf(stderr, "reload check: %d plugins\n", host.pluginCount());
    if (mtimes.size() != (size_t)host.pluginCount())
        mtimes.resize((size_t)host.pluginCount());
    for (int i = 0; i < host.pluginCount(); ++i) {
        const std::string& path = host.pluginPath((size_t)i);
        if (path.empty()) continue;
        std::error_code ec;
        const auto mtime = fs::last_write_time(path, ec);
        if (ec) continue;
        if (mtimes[(size_t)i].time_since_epoch().count() == 0) {
            mtimes[(size_t)i] = mtime; // первичная фиксация, не перезагружаем
            continue;
        }
        if (mtime == mtimes[(size_t)i]) continue;
        mtimes[(size_t)i] = mtime;
        host.resetPluginState((size_t)i);
        host.bindPlugin((size_t)i, [&](sol::state& s) { registerWorldApi(s, e); });
        std::string err;
        host.bindPlugin((size_t)i, [&](sol::state& s) {
            sol::protected_function_result r = s.safe_script_file(path, sol::script_pass_on_error);
            if (!r.valid()) err = sol::error(r).what();
        });
        if (!err.empty()) {
            std::fprintf(stderr, "plugin reload FAILED: %s (plugin disabled)\n", err.c_str());
            continue;
        }
        host.pluginCallOne((size_t)i, "init");
        ++reloaded;
        std::fprintf(stderr, "plugin reloaded: %s\n", path.c_str());
    }
    return reloaded;
}

// Доставить событие всем живым плагинам (таблица собирается в каждом стейте).
void pushEventToPlugins(LuaHost& host, const GameEvent& ev) {
    static const char* names[] = {"kill", "pickup", "victory", "defeat", "entity_down"};
    for (int i = 0; i < host.pluginCount(); ++i) {
        host.bindPlugin((size_t)i, [&](sol::state& s) {
            sol::protected_function fn = s["on_event"];
            if (fn.get_type() != sol::type::function) return;
            sol::table t = s.create_table();
            t["type"] = names[ev.type];
            t["x"] = ev.pos.x; t["y"] = ev.pos.y; t["z"] = ev.pos.z;
            t["value"] = ev.value; t["kind"] = ev.kind;
            if (ev.type == GameEvent::EntityDown) t["name"] = ev.name;
            sol::protected_function_result r = fn(t);
            if (!r.valid()) std::fprintf(stderr, "plugin on_event error: %s\n",
                                         sol::error(r).what());
        });
    }
}

} // namespace ze
