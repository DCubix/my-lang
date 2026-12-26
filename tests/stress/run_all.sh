#!/usr/bin/env bash
set -u

KODA="${KODA_BIN:-./build/linux/x86_64/release/koda}"
STRESS_DIR="tests/stress"

mkdir -p "$STRESS_DIR/edge_cases/mods/empty_dir.koda"

echo "=========================================="
echo "Koda Stress Test Suite"
echo "Binary: $KODA"
echo "=========================================="

run_with_timeout() {
    local label="$1"
    shift
    echo ""
    echo "--- $label ---"
    timeout 5s "$@"
    local rc=$?
    if [ "$rc" -eq 0 ]; then
        echo "[EXIT 0] $label"
    elif [ "$rc" -eq 124 ]; then
        echo "[TIMEOUT] $label"
    elif [ "$rc" -gt 128 ]; then
        local sig=$((rc - 128))
        echo "[CRASH SIG=$sig RC=$rc] $label"
    else
        echo "[EXIT $rc] $label"
    fi
}

echo ""
echo "##########################################"
echo "PART 1: Real-World Applications"
echo "##########################################"
run_with_timeout "app: mini_lisp" "$KODA" "$STRESS_DIR/apps/mini_lisp/main.koda"
run_with_timeout "app: kv_db" "$KODA" "$STRESS_DIR/apps/kv_db/main.koda"
run_with_timeout "app: tcp_protocol_server" "$KODA" "$STRESS_DIR/apps/tcp_protocol_server.koda"
run_with_timeout "app: graph_pathfinder" "$KODA" "$STRESS_DIR/apps/graph_pathfinder.koda"
run_with_timeout "app: csv_query_and_ffi" "$KODA" "$STRESS_DIR/apps/csv_query_and_ffi.koda"

echo ""
echo "##########################################"
echo "PART 2: Adversarial Edge-Case Suites"
echo "##########################################"
for f in "$STRESS_DIR"/edge_cases/[0-9]*.koda; do
    run_with_timeout "suite: $(basename "$f")" "$KODA" "$f"
done

echo ""
echo "##########################################"
echo "PART 3: Isolated Crash / UB / Compiler / CLI Repros"
echo "##########################################"
for f in "$STRESS_DIR"/crashes/crash_*.koda; do
    base="$(basename "$f")"
    case "$base" in
        crash_24_disasm_loop_target.koda)
            run_with_timeout "repro: $base (--disasm)" "$KODA" --disasm "$f"
            ;;
        crash_25_trace_closure.koda)
            run_with_timeout "repro: $base (--trace)" "$KODA" --trace "$f"
            ;;
        crash_26_cli_script_args.koda)
            run_with_timeout "repro: $base (extra arg foo)" "$KODA" "$f" foo
            ;;
        *)
            run_with_timeout "repro: $base" "$KODA" "$f"
            ;;
    esac
done

echo ""
echo "##########################################"
echo "PART 4: Dynamic 65,540-Constant Pool Overflow Test"
echo "##########################################"
CONST_FILE="/tmp/koda_stress_const_overflow.koda"
python3 -c '
with open("/tmp/koda_stress_const_overflow.koda", "w") as f:
    f.write("let s = 0\n")
    for i in range(65540):
        f.write(f"s = \"c_{i}\"\n")
    f.write("print(\"last:\", s)\n")
'
run_with_timeout "repro: const_pool_u16_overflow (65,540 constants)" "$KODA" "$CONST_FILE"
rm -f "$CONST_FILE"

echo ""
echo "=========================================="
echo "Done."
echo "=========================================="
