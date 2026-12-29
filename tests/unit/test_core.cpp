// Юнит-тесты (Шаг 6): math, LuaHost, IScene (дом строится через интерфейс).
#include <catch_amalgamated.hpp>
#include <vector>
#include <string>
#include "../../src/math.hpp"
#include "../../src/lua_host.hpp"
#include "../../src/scene.hpp"
#include "../../src/house.hpp"
#include "../../src/entity.hpp"
#include "../../src/event.hpp"

using namespace ze;

TEST_CASE("vec3 arithmetic", "[math]") {
    Vec3 a{1, 2, 3}, b{4, -2, 1};
    auto c = a + b;
    REQUIRE(c.x == 5); REQUIRE(c.y == 0); REQUIRE(c.z == 4);
    REQUIRE(dot(a, b) == 1*4 + 2*-2 + 3*1);
    auto n = normalize(Vec3{3, 0, 4});
    REQUIRE(dot(n, n) == Catch::Approx(1.0f));
}

TEST_CASE("lua host runs scripts and reports errors", "[lua]") {
    LuaHost host;
    REQUIRE(host.version() == "Lua 5.4");
    std::string err;
    REQUIRE(host.runString("x = 41 + 1"));
    REQUIRE_FALSE(host.runString("error('boom')", &err));
    REQUIRE(err.find("boom") != std::string::npos);
    REQUIRE_FALSE(host.runFile("no_such_file.lua", &err));
}

namespace {
// Фейковая сцена: записывает вызовы. Дом обязан строиться только через IScene.
struct FakeScene : IScene {
    struct Rec { std::string fn; Vec3 a, b; };
    std::vector<Rec> log;
    float ground = 1.25f;
    void addBox(const Vec3& c, const Vec3& s, const std::string&, bool) override {
        log.push_back({"box", c, s});
    }
    void addCollider(const Vec3& c, const Vec3& s) override { log.push_back({"collider", c, s}); }
    void addQuad(const Vec3& a, const Vec3& b, const Vec3&, const Vec3& d,
                 const std::string&) override { log.push_back({"quad", a, d}); }
    void addTriangle(const Vec3& a, const Vec3&, const Vec3& c,
                     const std::string&) override { log.push_back({"tri", a, c}); }
    void addCylinderX(const Vec3&, float, float, int, const std::string&,
                      const std::string&) override {}
    void addGroundShadow(float, float, float, float) override {}
    void addGlassPane(const Vec3&, const Vec3&, const Vec3&, const Vec3&) override {}
    void beginHouse(Vec3, float, float, float) override { log.push_back({"begin", {}, {}}); }
    void addFoundation(Vec3 c, Vec3 s) override { log.push_back({"found", c, s}); }
    void addStep(Vec3 c, Vec3 s) override { log.push_back({"step", c, s}); }
    void addRoofSheet(Vec3 a, Vec3 b, float, int) override { log.push_back({"roof", a, b}); }
    void endHouse() override { log.push_back({"end", {}, {}}); }
    void setRoofSide(int) override {}
    float groundY(float, float) const override { return ground; }
    float traceScene(Vec3, Vec3, float, Vec3*) const override { return 1000.f; }
    int skinId(const std::string&) const override { return 0; }
};
} // namespace

TEST_CASE("house builds through IScene only", "[scene]") {
    FakeScene scene;
    buildHouse(scene, 10, 20, 8, 6, 3.0f, 0);
    REQUIRE_FALSE(scene.log.empty());
    REQUIRE(scene.log.front().fn == "begin");
    REQUIRE(scene.log.back().fn == "end");
    REQUIRE(std::count_if(scene.log.begin(), scene.log.end(),
        [](const FakeScene::Rec& r) { return r.fn == "step"; }) == 2);
    REQUIRE(std::count_if(scene.log.begin(), scene.log.end(),
        [](const FakeScene::Rec& r) { return r.fn == "roof"; }) == 12);
    auto boxes = std::count_if(scene.log.begin(), scene.log.end(),
                               [](const FakeScene::Rec& r) { return r.fn == "box"; });
    REQUIRE(boxes > 10); // стены, окна, крыша — дом из многих деталей
    // Первая стена начинается ровно от отметки земли (низ = ground).
    auto firstBox = std::find_if(scene.log.begin(), scene.log.end(),
                                 [](const FakeScene::Rec& r) { return r.fn == "box"; });
    REQUIRE(firstBox != scene.log.end());
    REQUIRE(firstBox->a.y - firstBox->b.y / 2 == Catch::Approx(scene.ground));
}

TEST_CASE("entity store: spawn, integrate, ray hit", "[entity]") {
    ze::EntityStore store;
    ze::Entity proto;
    proto.name = "drone";
    proto.pos = {0, 10, 0};
    proto.hitRadius = 0.5f;
    proto.hitHeight = 0.4f;
    int id = store.spawn(proto);
    REQUIRE(id >= 1);
    REQUIRE(store.count() == 1);
    REQUIRE(store.get(id) != nullptr);
    REQUIRE(store.get(999) == nullptr);

    // Интеграция: постоянная скорость.
    store.get(id)->vel = {3, 0, 4};
    store.integrate(1.0f, [](float, float) { return 0.f; });
    REQUIRE(store.get(id)->pos.x == Catch::Approx(3));
    REQUIRE(store.get(id)->pos.z == Catch::Approx(4));
    store.get(id)->vel = {0, 0, 0}; // чтобы не улетел в гравитационном цикле ниже

    // Гравитация + упор в землю.
    ze::Entity rock = proto;
    rock.gravity = true;
    rock.pos = {100, 5, 100};
    rock.vel = {0, -1, 0};
    int rid = store.spawn(rock);
    for (int i = 0; i < 60; ++i) store.integrate(0.1f, [](float, float) { return 2.f; });
    REQUIRE(store.get(rid)->pos.y == Catch::Approx(2.2f).margin(0.01f)); // floor+hitH/2

    // Луч попадает в цилиндр сбоку (дрон после интеграции в (3,10,4)).
    float d = 0;
    Vec3 toDrone = normalize(Vec3{13, 0, 4});
    REQUIRE(store.rayHit({-10, 10, 0}, toDrone, 250, &d) == id);
    REQUIRE(d == Catch::Approx(std::sqrt(185.f) - 0.5f).margin(0.01f));
    // ...и мимо, если выше цилиндра.
    REQUIRE(store.rayHit({-10, 12, 0}, normalize(Vec3{1, 0, 0}), 250, nullptr) == 0);

    // Смерть и уборка.
    store.get(id)->alive = false;
    store.reapDead();
    REQUIRE(store.count() == 1); // живая гиря осталась
    REQUIRE(store.aliveCount() == 1);
    REQUIRE(store.remove(rid));
    REQUIRE(store.count() == 0);
}

TEST_CASE("entity down event carries name and id", "[entity]") {
    ze::GameEvent ev{ze::GameEvent::EntityDown, {1, 2, 3}, 30, 7, "drone"};
    REQUIRE(ev.type == ze::GameEvent::EntityDown);
    REQUIRE(ev.name == "drone");
    REQUIRE(ev.kind == 7);   // id сущности
    REQUIRE(ev.value == 30); // нанесённый урон
}
