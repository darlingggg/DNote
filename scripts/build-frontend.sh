#!/usr/bin/env bash
# Builds the React frontend into frontend/dist for CMake embedding.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root/frontend"

if [[ ! -d node_modules ]]; then
    npm ci
fi
npm run typecheck
npm test
npm run build
