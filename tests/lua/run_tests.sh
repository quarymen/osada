#!/bin/sh
# Интеграционные Lua-тесты: скриптовые ассерты внутри движка (headless).
# Запускать из корня репозитория: sh tests/lua/run_tests.sh [путь к бинарнику]
set -e
BIN="${1:-build/native/zone-engine}"
OUT=$("$BIN" --level tests/lua/level.lua --frames 300 2>&1)
echo "$OUT" | grep -q "tests/lua/level.lua: ok" || { echo "LUA TEST FAILED:"; echo "$OUT"; exit 1; }
echo "lua integration: ok"
