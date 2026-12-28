-- Самотест ze::LuaHost (ZE_LUA_TEST=1). Горит при любой поломке bindings/хоста.
assert(_VERSION == "Lua 5.4", "ожидался Lua 5.4, получен " .. tostring(_VERSION))
assert(1 + 1 == 2)
assert(math.floor(3.7) == 3)
assert(string.format("%d-%s", 7, "zone") == "7-zone")
local t = { 1, 2, 3 }
assert(#t == 3 and t[1] + t[2] + t[3] == 6)
print("lua selftest: " .. _VERSION .. " ok")
