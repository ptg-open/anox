#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

mkdir -p .work
python3 native/prepare.py ../vendor/noxcore .work/engine
