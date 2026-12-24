#!/bin/bash
# Builds the Decky panel into DuoShine-decky.zip.
set -euo pipefail
cd "$(dirname "$0")"
npm ci --no-audit --no-fund --silent
npx tsc --noEmit
npm run build --silent
mkdir -p package/DuoShine/dist
cp dist/index.js package/DuoShine/dist/; cp plugin.json package.json main.py package/DuoShine/; cp ../LICENSE package/DuoShine/
(cd package && zip -qr ../DuoShine-decky.zip DuoShine)
ls -la DuoShine-decky.zip
