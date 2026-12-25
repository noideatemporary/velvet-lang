#!/usr/bin/env bash
set -euo pipefail
ROOT="/home/jan/velvet-lang"
VELVETC="$ROOT/build/velvetc"
OUT="$ROOT/build/browser_wasm"
mkdir -p "$OUT"

build_one() {
    local src="$1"
    local dst="$2"
    echo "Building $(basename "$dst")..."
    "$VELVETC" --allow-cap --target=wasm --no-cache -I "$ROOT" "$ROOT/$src" -o "$OUT/$dst"
}

build_one "velvetc/browser/browser_wasm_backend.vlv" "vlv_wasm_backend.wasm"
build_one "velvetc/browser/browser_x86_verify.vlv"   "vlv_x86_verify.wasm"
build_one "velvetc/browser/browser_prove_cli.vlv"    "prove_cli.wasm"
build_one "velvetc/browser/browser_x86_tv.vlv"       "vlv_x86_tv.wasm"
build_one "velvetc/browser/browser_x86_backend.vlv"  "vlv_x86_backend.wasm"
build_one "velvetc/browser/browser_frontend.vlv"     "vlv_frontend.wasm"

ls -lh "$OUT"/*.wasm
