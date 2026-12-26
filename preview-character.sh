#!/bin/sh
set -eu
cd "$(dirname "$0")"
make
exec ./zone-engine --character-preview "$@"
