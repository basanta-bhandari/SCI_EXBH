#!/usr/bin/env bash
# start.sh — run Tutor at http://localhost:3000
# First run installs + builds (needs internet, a few minutes). Later runs start in seconds.
#   ./start.sh            start (install/build only if missing)
#   ./start.sh --rebuild  rebuild after pulling new code
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"

command -v node >/dev/null || { echo "Node.js missing:  sudo pacman -S nodejs npm"; exit 1; }
(( $(node -p 'process.versions.node.split(".")[0]') >= 22 )) || { echo "Node 22+ required"; exit 1; }
if ss -ltn 'sport = :3000' | grep -q LISTEN; then
  echo "Port 3000 is busy — Tutor may already be running: http://localhost:3000"; exit 1
fi

# Check build inputs before discarding the working exhibition build.
if [[ "${1:-}" == "--rebuild" || ! -f .next/BUILD_ID ]]; then
  if [[ ! -f LICENSE || ! -f plugins/flashcards/FSRS-LICENSE.txt ]]; then
    echo "Restore the project notices before rebuilding. Any existing build is unchanged." >&2
    exit 1
  fi
fi
[[ "${1:-}" == "--rebuild" ]] && rm -rf .next
[[ -d node_modules ]] || npm ci
for p in plugins/*/; do
  [[ -d "${p}node_modules" ]] || { npm run plugins:setup; break; }
done
[[ -f .next/BUILD_ID ]] || npm run build

( sleep 3; xdg-open http://localhost:3000 >/dev/null 2>&1 || true ) &
echo "Tutor → http://localhost:3000   (Ctrl+C to stop)"
exec node_modules/.bin/next start -H localhost -p 3000
