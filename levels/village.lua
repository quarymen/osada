-- Уровень «Деревня» (Шаг 3): бывшая раскладка из main.cpp, перенесённая 1:1.
-- Порядок вызовов = порядку старого C++-кода (важно для детерминизма ГПСЧ):
-- террейн → дороги → КПП → дома → автобус → вышка → столбы → заборы →
-- деревья → сор → мусор → техника → солдаты → спавн.
-- Процедурные разбросы (заборы/деревья/сор/мусор) — библиотека C++ world.*.

world.terrain{ halfSize = 200, cells = 128, skin = "grass", seed = 7 }
world.roads()

-- --- КПП на въезде (бетонный барьер — маркер автотеста) ---
world.box{ center = {x = 3, y = 0.7, z = 12}, size = {x = 10, y = 1.4, z = 1.5}, skin = "concrete" }
world.box{ center = {x = -4.5, y = 1.75, z = 13.2}, size = {x = 0.35, y = 3.5, z = 0.35}, skin = "metal" }
world.box{ center = {x = 10.5, y = 1.75, z = 13.2}, size = {x = 0.35, y = 3.5, z = 0.35}, skin = "metal" }

-- Дома (авторы — src/house.hpp, вариант = облик)
world.house{ x = 26,  z = -20, w = 11, d = 8,  h = 3.2, variant = 0 }
world.house{ x = -28, z = -24, w = 9,  d = 10, h = 2.8, variant = 1 }
world.house{ x = 24,  z = 32,  w = 12, d = 7,  h = 3.0, variant = 2 }
world.house{ x = -25, z = 36,  w = 10, d = 9,  h = 2.6, variant = 3 }
world.house{ x = 46,  z = 8,   w = 8,  d = 8,  h = 3.4, variant = 4 }
world.house{ x = -46, z = -6,  w = 9,  d = 7,  h = 2.4, variant = 5 }
world.house{ x = 8,   z = -48, w = 10, d = 8,  h = 3.0, variant = 6 }
world.house{ x = -13, z = -38, w = 9,  d = 8,  h = 2.7, variant = 7 }
world.house{ x = 13,  z = -6,  w = 9,  d = 9,  h = 3.0, variant = 8 }
world.house{ x = -13, z = 3,   w = 8,  d = 8,  h = 2.8, variant = 9 }

-- Брошенный автобус у дороги, вышка, столбы с провисшими проводами
world.bus(-8.0, -29.3)
world.tower(14, -38)
world.poles()

-- Деревянные заборы вдоль участков
world.fenceRun(-36, 20, -14, 20)
world.fenceRun(-14, 20, -14, 48)
world.fenceRun(36, -6, 36, -34)
world.fenceRun(36, -34, 14, -34)
world.fenceRun(-18, -45, -18, -10)
world.fenceRun(17, -55, 17, -20)
world.fenceRun(-18, 10, -18, 53)
world.fenceRun(17, 17, 17, 50)

-- Лесное кольцо, рощи, поля, сорняки, хлам Зоны
world.trees()
world.weeds()
world.junk()

-- Техника и снаряжение
world.tank{ x = 0, z = -31, yawDeg = 180 }
world.equipment()
world.fieldGuns()
world.launcher{ x = 0, z = -82 }

-- Гарнизон (в самотесте солдат нет — как в старом C++)
if not world.selftest() then
    world.soldier{ x = -3,  z = -23, patrolX = -1,  patrolZ = -18 }
    world.soldier{ x = 1,   z = -14, patrolX = 1,   patrolZ = -8,  role = "grenadier" }
    world.soldier{ x = -8,  z = -8,  patrolX = -4,  patrolZ = -7 }
    world.soldier{ x = -22, z = -2,  patrolX = -14, patrolZ = -5 }
    world.soldier{ x = 4,   z = 10,  patrolX = 14,  patrolZ = 8,   role = "general" }
    world.soldier{ x = -29, z = 24,  patrolX = -22, patrolZ = 28 }
    world.soldier{ x = 14,  z = 34,  patrolX = 14,  patrolZ = 24,  role = "grenadier" }
    world.soldier{ x = 39,  z = 2,   patrolX = 46,  patrolZ = -1 }
    world.reinforcements()
end

-- Спавн игрока
if world.selftest() then
    world.spawn{ x = 0, z = 0, yaw = 180 }
else
    world.spawn{ x = 0, z = -42, yaw = 180 }
end
