#!/bin/sh
# Сборка и запуск ZoneEngine
set -eu
cd "$(dirname "$0")"
make
exec ./zone-engine "$@"
