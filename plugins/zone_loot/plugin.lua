-- zone_loot — демо-плагин: «Зона снабжает».
-- Каждый KILLS_PER_DROP-й убитый враг роняет трофейные патроны рядом с телом.
-- Счётчик живёт в world.store и ПЕРЕЖИВАЕТ hot-reload: сохрани файл —
-- плагин перезагрузится через ~1 сек, а убитые не сбросятся.
-- Попробуй: поменяй KILLS_PER_DROP на 1 и продолжи играть.

local KILLS_PER_DROP = 3
local TROPHY = { kind = "rifle", rounds = 15, reserve = 15 }

local function on_kill(ev)
  local kills = (world.store.get("zone_loot.kills") or 0) + 1
  world.store.set("zone_loot.kills", kills)
  if kills % KILLS_PER_DROP == 0 then
    world.dropItem{ kind = TROPHY.kind, rounds = TROPHY.rounds,
                    reserve = TROPHY.reserve, x = ev.x, z = ev.z }
    print(string.format("zone_loot: трофейные патроны убиты(%d)", kills))
  end
end

function init(world)
  local kills = world.store.get("zone_loot.kills") or 0
  print(string.format("zone_loot: loaded (уже убито: %d, дроп каждые %d)",
        kills, KILLS_PER_DROP))
end

function on_event(ev)
  if ev.type == "kill" then
    on_kill(ev)
  elseif ev.type == "victory" then
    print("zone_loot: победа! итого убито " ..
          tostring(world.store.get("zone_loot.kills") or 0))
  end
end
