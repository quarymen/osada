-- Демо Пути В: обобщённые скриптовые сущности.
-- Три патрульных дрона летают по окружности над деревней. Убей дрона —
-- через 10 с появится новый. Всё поведение — здесь, без пересборки.

local DRONES = 3
local ALT = 12        -- высота полёта, м
local RADIUS = 28     -- радиус патрульной окружности, м
local SPEED = 6       -- м/с
local RESPAWN = 10    -- сек до респавна
local WAYPOINTS = 8   -- точек на окружности

local clock = 0.0
local world = nil
local respawn_at = {}  -- очередь респавна: {время, ...}
local slot_seq = 0

local function spawn_one(slot)
    local ang = slot * (math.pi * 2 / DRONES)
    local id = world.spawnEntity{
        name = "drone",
        x = math.cos(ang) * RADIUS, z = math.sin(ang) * RADIUS,
        y = ALT, hp = 30, hitRadius = 0.5, hitHeight = 0.4,
    }
    world.store.set("drone_wp_" .. id, math.floor(slot * (WAYPOINTS / DRONES)))
end

function init(world_api)
    world = world_api
    for i = 1, DRONES do spawn_one(i) end
    print("drone_patrol: loaded (" .. DRONES .. " drones)")
end

function update(dt)
    clock = clock + dt
    while #respawn_at > 0 and clock >= respawn_at[1] do
        table.remove(respawn_at, 1)
        slot_seq = slot_seq + 1
        spawn_one(1 + (slot_seq % DRONES))
        print("drone_patrol: respawn")
    end
end

-- Движение: рулим к текущей точке окружности, достигли — берём следующую.
function on_entity_think(id, dt)
    local x, y, z = world.entityPos(id)
    if not x then return end
    local wp = world.store.get("drone_wp_" .. id) or 0
    local ang = wp * (math.pi * 2 / WAYPOINTS)
    local tx, tz = math.cos(ang) * RADIUS, math.sin(ang) * RADIUS
    local dx, dz = tx - x, tz - z
    local d = math.sqrt(dx * dx + dz * dz)
    if d < 2 then
        world.store.set("drone_wp_" .. id, (wp + 1) % WAYPOINTS)
        world.setEntityVel(id, 0, 0, 0)
    else
        world.setEntityVel(id, dx / d * SPEED, 0, dz / d * SPEED)
    end
end

function on_event(ev)
    if ev.type == "entity_down" and ev.name == "drone" then
        respawn_at[#respawn_at + 1] = clock + RESPAWN
        print("drone_patrol: drone down, respawn in " .. RESPAWN .. "s")
    end
end
