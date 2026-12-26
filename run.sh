#!/bin/sh
# Сборка и запуск ZoneEngine
cd "$(dirname "$0")"
make && ./zone-engine
