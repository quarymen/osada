-- Подсчёт убийств: проверяем доставку событий (печать в stderr на каждом kill).
local kills = 0
function init(world) print("score_board: loaded") end
function on_event(ev)
  if ev.type == "kill" then
    kills = kills + 1
    print(string.format("score_board: kill #%d at %.1f,%.1f,%.1f", kills, ev.x, ev.y, ev.z))
  end
end
