-- Интеграционный тест world-API: грузится через --level, ассерты в скрипте.
-- Запуск: tests/lua/run_tests.sh
world.terrain{ halfSize = 200, cells = 128, skin = "grass", seed = 7 }
world.box{ center = {x = 3, y = 0.7, z = 12}, size = {x = 10, y = 1.4, z = 1.5}, skin = "concrete" }
world.house{ x = 26, z = -20, w = 11, d = 8, h = 3.2, variant = 0 }
world.spawn{ x = 0, z = -42, yaw = 180 }

assert(world.groundY(0, 0) == world.groundY(0, 0), "groundY недетерминирован")
assert(world.selftest() == false or world.selftest() == true) -- функция доступна
local r1, r2 = world.rand(0, 1), world.rand(0, 1)
assert(r1 >= 0 and r1 < 1 and r2 >= 0 and r2 < 1 and r1 ~= r2, "rand подозрительный")

-- плагинный механизм доступен из того же API? нет — он в C++; тут только мир.

-- Путь В: скриптовые сущности (без GL, проверяем API и инварианты).
local eid = world.spawnEntity{ name = "test", x = 5, z = 7, y = 3 }
assert(eid >= 1, "spawnEntity вернул id")
assert(world.entityCount() == 1)
local ex, ey, ez = world.entityPos(eid)
assert(ex == 5 and ey == 3 and ez == 7, "entityPos")
assert(world.entityPos(999) == nil, "entityPos мимо -> nil")
assert(world.setEntityVel(eid, 1, 0, 0))
local vx, vy, vz = world.entityVel(eid)
assert(vx == 1 and vy == 0 and vz == 0, "entityVel")
assert(world.entityHp(eid) == 30, "entityHp default")
assert(world.removeEntity(eid) and world.entityCount() == 0)
assert(not world.removeEntity(eid), "removeEntity повторно -> false")

print("tests/lua/level.lua: ok")
