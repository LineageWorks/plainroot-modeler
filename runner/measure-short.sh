#!/usr/bin/env bash
# Offline branch of the reviewed short runner. Input files are already captured.
set -euo pipefail
runner=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
case "${1:-}" in
  --self-test)
    test "$#" -eq 1
    exec python3 "$runner/a01-timed-attribution-audit.py" --self-test
    ;;
  --saved)
    test "$#" -eq 5
    trace=$2 drm=$3 crtc=$4 run=$5
    test -f "$trace" && test -f "$drm"
    exec python3 "$runner/a01-timed-attribution-audit.py" --trace "$trace" --drm "$drm" --crtc "$crtc" --run "$run"
    ;;
  *)
    echo 'Usage: measure-short.sh --self-test | --saved TRACE DRM CRTC RUN' >&2
    exit 2
    ;;
esac
