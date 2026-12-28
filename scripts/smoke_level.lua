-- Смоук-тест world-API (Шаг 2): запуск
--   ./zone-engine --level scripts/smoke_level.lua --frames 300
-- Строит минимальный мир и проверяет, что bindings работают (assert внутри).
world.terrain{ halfSize = 200, cells = 128, skin = "grass", seed = 7 }
world.roads()

-- барьер, как на КПП деревни (маркер автотеста движка)
world.box{ center = {x = 3, y = 0.7, z = 12}, size = {x = 10, y = 1.4, z = 1.5}, skin = "concrete" }
world.box{ center = {-4.5, 1.75, 13.2}, size = {0.35, 3.5, 0.35}, skin = "metal" }

world.house{ x = 26, z = -20, w = 11, d = 8, h = 3.2, variant = 0 }

-- sanity: groundY возвращает землю около нуля и ниже у горизонта
local g0 = world.groundY(0, 0)
assert(g0 > -2 and g0 < 6, "groundY(0,0) подозрительно: " .. g0)
local gr = world.rand(0, 1)
assert(gr >= 0 and gr < 1, "rand вне диапазона: " .. gr)

world.spawn{ x = 0, z = -42, yaw = 180 }
print("smoke_level: ok")
