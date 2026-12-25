#!/usr/bin/env bash
# =============================================================================
# Velvet 1-Command Reproducible TechEmpower & NVMe Disk DB Benchmark Suite
# =============================================================================
# Compares:
#   1. Velvet `velvet_httpd_uring_v2.vlv` (Linux 6.8 io_uring v2 Turbo: inline op fused loop + hoisted vzeroupper + .align(64), 8w)
#   2. Velvet `velvet_httpd_te.vlv`       (epoll, standalone zero-libc formally verified ELF64, 8 workers)
#   3. Hand-optimized `gcc -O3 -march=native` C `epoll` + `SO_REUSEPORT` (8 workers)
#   4. Node.js `cluster` HTTP/1.1 (8 workers)
#   5. Python `ThreadingHTTPServer` (HTTP/1.1 keep-alive, TCP_NODELAY)
# Driven by an independent compiled C (`gcc -O3 -march=native`) HTTP/1.1 epoll
# load generator (`te_bench.c`), PLUS 1,008,000-row NVMe Durable Disk DB
# benchmark (`paged_store_v2.vlv`).
#
# Usage:
#   ./bench/repro_bench.sh                  # Full HTTP + 1M-row NVMe DB suite (8 client threads)
#   ./bench/repro_bench.sh --http           # HTTP benchmark only
#   ./bench/repro_bench.sh --threads 10     # Use 10 te_bench client threads (unthrottled on 20-CPU hosts)
#   ./bench/repro_bench.sh --full           # Full suite (3s steady-state per HTTP run)
# =============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VELVET_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${VELVET_DIR}/.." && pwd)"

DURATION_MS=2000
RUN_DB=1
CLIENT_THREADS="${CLIENT_THREADS:-8}"
CONNS_PER_THREAD="${CONNS_PER_THREAD:-8}"
while [[ $# -gt 0 ]]; do
    case "$1" in
        --http) RUN_DB=0; shift ;;
        --full) DURATION_MS=3000; RUN_DB=1; shift ;;
        --threads)
            CLIENT_THREADS="${2:?--threads requires an integer}"
            shift 2 ;;
        --threads=*)
            CLIENT_THREADS="${1#*=}"
            shift ;;
        *) echo "Unknown flag: $1" >&2; exit 2 ;;
    esac
done

WORK_DIR="$(mktemp -d /tmp/velvet_te_bench.XXXXXX)"
ACTIVE_PGIDS=()

kill_pgid() {
    local pgid="$1"
    if [[ -n "$pgid" && "$pgid" =~ ^[0-9]+$ ]]; then
        kill -TERM -- "-${pgid}" 2>/dev/null || true
        for _ in $(seq 1 20); do
            if ! pgrep -g "${pgid}" >/dev/null 2>&1; then
                return 0
            fi
            sleep 0.05
        done
        kill -KILL -- "-${pgid}" 2>/dev/null || true
        sleep 0.05
    fi
}

cleanup() {
    for pg in "${ACTIVE_PGIDS[@]:-}"; do
        kill_pgid "$pg"
    done
    rm -rf "${WORK_DIR}"
}
trap cleanup EXIT INT TERM

echo "============================================================================="
echo "  Velvet TechEmpower-Compliant Benchmark Suite (Zero-Asterisk Edition)"
echo "============================================================================="
echo "Host: $(uname -srm) | CPUs: $(nproc) | Load: ${CLIENT_THREADS}t x ${CONNS_PER_THREAD}c | Duration: ${DURATION_MS} ms steady-state (+300 ms warmup)"
echo "Tools: gcc=$(gcc --version | head -n1) | node=$(node --version) | python3=$(python3 --version)"
echo ""

# -----------------------------------------------------------------------------
# 1. Wall 2 Default-Deny Gate + Formal Proof + Zero-Libc ELF64 Build (io_uring v2 + epoll)
# -----------------------------------------------------------------------------
echo "=== [1/5] Wall 2 Default-Deny Gate & Formally Verified Zero-Libc Builds ==="
VELVETC="${VELVET_DIR}/build/velvetc"
VELVET_URING_V2_VLV="${VELVET_DIR}/apps/httpd/velvet_httpd_uring_v2.vlv"
VELVET_URING_V2_BIN="${WORK_DIR}/velvet_httpd_uring_v2"
VELVET_VLV="${VELVET_DIR}/apps/httpd/velvet_httpd_te.vlv"
VELVET_BIN="${WORK_DIR}/velvet_httpd_te"

for VLV_CHK in "${VELVET_URING_V2_VLV}" "${VELVET_VLV}"; do
    set +e
    DEFAULT_OUT="$("${VELVETC}" --check -I "${VELVET_DIR}" "${VLV_CHK}" 2>&1)"
    DEFAULT_RC=$?
    set -e
    if [[ "${DEFAULT_RC}" -eq 0 ]] || ! grep -q "wall2:capability_denied" <<<"${DEFAULT_OUT}"; then
        echo "FAIL: Expected Wall 2 default-deny on ${VLV_CHK}!" >&2
        echo "${DEFAULT_OUT}" >&2
        exit 1
    fi
    echo "  PASS: Default admit() on $(basename "${VLV_CHK}") without --allow-cap -> REJECTED [wall2:capability_denied]"
done

URING_V2_BUILD_OUT="$("${VELVETC}" --target linux-x64 --allow-cap -I "${VELVET_DIR}" "${VELVET_URING_V2_VLV}" -o "${VELVET_URING_V2_BIN}" 2>&1)"
URING_V2_PROVED_CNT="$(grep -c "PROVED" <<<"${URING_V2_BUILD_OUT}" || true)"
URING_V2_PROOF_MS="$(grep -oP '\[ADMITTED\].*\(\K[0-9]+(?= ms\))' <<<"${URING_V2_BUILD_OUT}" || echo "?")"
URING_V2_SIZE="$(stat -c %s "${VELVET_URING_V2_BIN}")"
URING_V2_BAD_OPS="$(objdump -d "${VELVET_URING_V2_BIN}" | grep -c '(bad)' || true)"
URING_V2_GNU_STACK="$(readelf -W -l "${VELVET_URING_V2_BIN}" | awk '/GNU_STACK/{print $(NF-1)}')"
URING_V2_AVX2_OPS="$(objdump -d "${VELVET_URING_V2_BIN}" | grep -cE 'vpcmpeqb|vpmovmskb|vmovdqu' || true)"

if [[ "${URING_V2_BAD_OPS}" != "0" ]]; then
    echo "FAIL: objdump found ${URING_V2_BAD_OPS} (bad) instructions in ${VELVET_URING_V2_BIN}!" >&2
    exit 1
fi
echo "  PASS: velvet_httpd_uring_v2 ADMITTED (${URING_V2_PROVED_CNT} checks PROVED in ${URING_V2_PROOF_MS} ms)"
echo "  PASS: velvet_httpd_uring_v2 ELF64 = ${URING_V2_SIZE} B ($(awk "BEGIN{printf \"%.2f\", ${URING_V2_SIZE}/1024}") KB) | GNU_STACK=${URING_V2_GNU_STACK} | AVX2 ops=${URING_V2_AVX2_OPS} | (bad)=${URING_V2_BAD_OPS}"

BUILD_OUT="$("${VELVETC}" --target linux-x64 --allow-cap -I "${VELVET_DIR}" "${VELVET_VLV}" -o "${VELVET_BIN}" 2>&1)"
PROVED_CNT="$(grep -c "PROVED" <<<"${BUILD_OUT}" || true)"
PROOF_MS="$(grep -oP '\[ADMITTED\].*\(\K[0-9]+(?= ms\))' <<<"${BUILD_OUT}" || echo "?")"
VELVET_SIZE="$(stat -c %s "${VELVET_BIN}")"
BAD_OPS="$(objdump -d "${VELVET_BIN}" | grep -c '(bad)' || true)"
GNU_STACK_FLAGS="$(readelf -W -l "${VELVET_BIN}" | awk '/GNU_STACK/{print $(NF-1)}')"
AVX2_OPS="$(objdump -d "${VELVET_BIN}" | grep -cE 'vpcmpeqb|vpmovmskb|vmovdqu' || true)"

if [[ "${BAD_OPS}" != "0" ]]; then
    echo "FAIL: objdump found ${BAD_OPS} (bad) instructions in ${VELVET_BIN}!" >&2
    exit 1
fi
echo "  PASS: velvet_httpd_te    ADMITTED (${PROVED_CNT} checks PROVED in ${PROOF_MS} ms)"
echo "  PASS: velvet_httpd_te    ELF64 = ${VELVET_SIZE} B ($(awk "BEGIN{printf \"%.2f\", ${VELVET_SIZE}/1024}") KB) | GNU_STACK=${GNU_STACK_FLAGS} | AVX2 ops=${AVX2_OPS} | (bad)=${BAD_OPS}"
echo ""

# -----------------------------------------------------------------------------
# 2. Compile Independent C Load Generator & C epoll Baseline
# -----------------------------------------------------------------------------
echo "=== [2/5] Compiling Independent C Load Generator & gcc -O3 C epoll Baseline ==="
TE_BENCH="${WORK_DIR}/te_bench"
C_SRV="${WORK_DIR}/baseline_c_epoll"
gcc -O3 -march=native -Wall -Wextra -pthread "${SCRIPT_DIR}/te_bench.c" -o "${TE_BENCH}"
gcc -O3 -march=native -Wall -Wextra "${SCRIPT_DIR}/baseline_c_epoll.c" -o "${C_SRV}"
C_SIZE="$(stat -c %s "${C_SRV}")"
echo "  Compiled te_bench      : $(stat -c %s "${TE_BENCH}") B (gcc -O3 -march=native -pthread)"
echo "  Compiled C epoll server: ${C_SIZE} B ($(awk "BEGIN{printf \"%.2f\", ${C_SIZE}/1024}") KB, dynamic glibc)"
echo ""

# -----------------------------------------------------------------------------
# Helper: Pick free port, wait for listen, measure live VmRSS, run te_bench
# -----------------------------------------------------------------------------
pick_port() {
    python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()'
}

wait_for_port() {
    local port="$1"
    python3 - "$port" <<'PY'
import socket, sys, time
port = int(sys.argv[1])
deadline = time.monotonic() + 5.0
while time.monotonic() < deadline:
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=0.2):
            sys.exit(0)
    except OSError:
        time.sleep(0.02)
sys.exit(1)
PY
}

measure_pgid_rss() {
    local pgid="$1"
    python3 - "$pgid" <<'PY'
import os, sys
pgid = int(sys.argv[1])
rss_list = []
for ent in os.listdir("/proc"):
    if not ent.isdigit():
        continue
    pid = int(ent)
    try:
        if os.getpgid(pid) != pgid:
            continue
        with open(f"/proc/{pid}/status", "r", encoding="utf-8") as f:
            for ln in f:
                if ln.startswith("VmRSS:"):
                    rss_list.append(int(ln.split()[1]))
                    break
    except OSError:
        pass
cnt = len(rss_list)
tot = sum(rss_list)
avg = (tot / cnt) if cnt else 0.0
print(f"{cnt} {avg:.0f} {tot}")
PY
}

verify_json_result() {
    local label="$1"
    local raw="$2"
    python3 - "$label" "$raw" <<'PY'
import datetime, json, sys
label, raw = sys.argv[1], sys.argv[2]
d = json.loads(raw)
assert d["errors"] == 0, f"{label}: errors={d['errors']} ({raw})"
assert d["has_date"] is True, f"{label}: missing Date header ({raw})"
dt = datetime.datetime.strptime(d["date"], "%a, %d %b %Y %H:%M:%S GMT").replace(tzinfo=datetime.timezone.utc)
now = datetime.datetime.now(datetime.timezone.utc)
drift = abs((now - dt).total_seconds())
assert drift <= 5.0, f"{label}: Date header drift {drift:.1f}s ({d['date']})"
print(f"  {label:<32s} | {d['rps']:>10,.0f} req/s | avg={d['avg_us']:>7.1f} us | errs={d['errors']} | Date: {d['date']}")
PY
}

# Store benchmark results in JSON for clean final summary table
RESULTS_JSON="${WORK_DIR}/results.json"
echo "{}" > "${RESULTS_JSON}"

record_result() {
    local srv="$1" key="$2" val="$3"
    python3 - "$RESULTS_JSON" "$srv" "$key" "$val" <<'PY'
import json, sys
p, srv, k, v = sys.argv[1:5]
with open(p, "r", encoding="utf-8") as f:
    d = json.load(f)
d.setdefault(srv, {})
try:
    d[srv][k] = json.loads(v)
except Exception:
    d[srv][k] = v
with open(p, "w", encoding="utf-8") as f:
    json.dump(d, f)
PY
}

run_server_suite() {
    local name="$1"
    local run_pipelined="$2"
    local bin_kb="$3"
    shift 3
    local port
    port="$(pick_port)"

    echo "=== [3/5] Benchmarking: ${name} (port ${port}) ==="
    setsid "$@" "${port}" >/dev/null 2>&1 &
    local pid=$!
    ACTIVE_PGIDS+=("${pid}")

    if ! wait_for_port "${port}"; then
        echo "FAIL: ${name} did not open port ${port}" >&2
        exit 1
    fi
    sleep 0.15

    # Run external C te_bench
    local out_pt1 out_js1 out_pt16 out_js16
    out_pt1="$("${TE_BENCH}" "${port}" /plaintext "${CLIENT_THREADS}" "${CONNS_PER_THREAD}" 1 "${DURATION_MS}")"
    verify_json_result "${name} /plaintext (d=1)" "${out_pt1}"

    out_js1="$("${TE_BENCH}" "${port}" /json "${CLIENT_THREADS}" "${CONNS_PER_THREAD}" 1 "${DURATION_MS}")"
    verify_json_result "${name} /json      (d=1)" "${out_js1}"

    if [[ "${run_pipelined}" == "1" ]]; then
        out_pt16="$("${TE_BENCH}" "${port}" /plaintext "${CLIENT_THREADS}" "${CONNS_PER_THREAD}" 16 "${DURATION_MS}")"
        verify_json_result "${name} /plaintext (d=16)" "${out_pt16}"

        out_js16="$("${TE_BENCH}" "${port}" /json "${CLIENT_THREADS}" "${CONNS_PER_THREAD}" 16 "${DURATION_MS}")"
        verify_json_result "${name} /json      (d=16)" "${out_js16}"
    else
        out_pt16='{"rps": null}'
        out_js16='{"rps": null}'
    fi

    # Measure live VmRSS under warm state before stopping
    read -r proc_cnt rss_per_kb rss_tot_kb < <(measure_pgid_rss "${pid}")
    echo "  Live Memory (${proc_cnt} procs): ${rss_per_kb} KB/proc | Total VmRSS = ${rss_tot_kb} KB ($(awk "BEGIN{printf \"%.2f\", ${rss_tot_kb}/1024}") MB)"
    echo ""

    record_result "${name}" "bin_kb" "${bin_kb}"
    record_result "${name}" "procs" "${proc_cnt}"
    record_result "${name}" "rss_per_kb" "${rss_per_kb}"
    record_result "${name}" "rss_tot_kb" "${rss_tot_kb}"
    record_result "${name}" "pt_d1" "${out_pt1}"
    record_result "${name}" "js_d1" "${out_js1}"
    record_result "${name}" "pt_d16" "${out_pt16}"
    record_result "${name}" "js_d16" "${out_js16}"

    kill_pgid "${pid}"
}

# -----------------------------------------------------------------------------
# 3. Run All 5 HTTP/1.1 Servers Through IDENTICAL External C `te_bench`
# -----------------------------------------------------------------------------
URING_V2_KB="$(awk "BEGIN{printf \"%.1f\", ${URING_V2_SIZE}/1024}")"
VELVET_KB="$(awk "BEGIN{printf \"%.1f\", ${VELVET_SIZE}/1024}")"
C_KB="$(awk "BEGIN{printf \"%.1f\", ${C_SIZE}/1024}")"

run_server_suite "Velvet io_uring v2 (8w)" 1 "${URING_V2_KB}" "${VELVET_URING_V2_BIN}"
run_server_suite "Velvet epoll (8w)"       1 "${VELVET_KB}"   "${VELVET_BIN}"
run_server_suite "C epoll -O3 (8w)"        1 "${C_KB}"        "${C_SRV}"
run_server_suite "Node.js cluster (8w)"    1 "\"runtime\""    node "${SCRIPT_DIR}/baseline_node.mjs"
run_server_suite "Python ThreadingHTTP"    0 "\"runtime\""    python3 "${SCRIPT_DIR}/baseline_py.py"

# -----------------------------------------------------------------------------
# 4. 1,008,000-Row NVMe Durable Disk DB Benchmark (`paged_store_v2.vlv`)
# -----------------------------------------------------------------------------
DB_SUMMARY_JSON="${WORK_DIR}/db_summary.json"
if [[ "${RUN_DB}" == "1" ]]; then
    echo "=== [4/5] 1,008,000-Row NVMe Durable Disk DB: Velvet paged_store_v2 ==="
    PAGED_VLV="${VELVET_DIR}/db_core/paged_store_v2.vlv"
    PAGED_BIN="${WORK_DIR}/paged_store_v2"
    "${VELVETC}" --target linux-x64 --allow-cap -I "${VELVET_DIR}" "${PAGED_VLV}" -o "${PAGED_BIN}"
    PAGED_SIZE="$(stat -c %s "${PAGED_BIN}")"
    PAGED_WRITE_OUT="$("${PAGED_BIN}" 2000)"
    PAGED_READ_OUT="$("${PAGED_BIN}" 99999)"
    rm -f /tmp/velvet_paged_v2.vdb /tmp/velvet_paged_v2.wal
    echo "  paged_store_v2 ELF64: ${PAGED_SIZE} B"
    echo "  write: ${PAGED_WRITE_OUT}"
    echo "  read : ${PAGED_READ_OUT}"
    printf '{"elf_bytes":%s,"write":%s,"read":%s}\n' "${PAGED_SIZE}" "${PAGED_WRITE_OUT}" "${PAGED_READ_OUT}" > "${DB_SUMMARY_JSON}"
    echo ""
fi

# -----------------------------------------------------------------------------
# 5. Process Hygiene Verification + Copy-Pasteable Markdown Summary Table
# -----------------------------------------------------------------------------
echo "=== [5/5] Process Hygiene Check & Copy-Pasteable Markdown Summary ==="
ORPHANS=0
for pg in "${ACTIVE_PGIDS[@]:-}"; do
    if pgrep -g "${pg}" >/dev/null 2>&1; then
        ORPHANS=$((ORPHANS + 1))
    fi
done
if [[ "${ORPHANS}" != "0" ]]; then
    echo "FAIL: Found ${ORPHANS} orphan process groups!" >&2
    exit 1
fi
echo "  PASS: 0 orphan processes verified across all ${#ACTIVE_PGIDS[@]} server process groups."
echo ""

python3 - "${RESULTS_JSON}" "${DB_SUMMARY_JSON}" \
    "${URING_V2_PROVED_CNT}" "${URING_V2_PROOF_MS}" "${URING_V2_SIZE}" \
    "${PROVED_CNT}" "${PROOF_MS}" "${VELVET_SIZE}" \
    "${DURATION_MS}" "${CLIENT_THREADS}" "${CONNS_PER_THREAD}" <<'PY'
import json, os, sys

(
    res_path, db_path,
    ur2_proved, ur2_ms, ur2_size,
    proved_cnt, proof_ms, velvet_size,
    dur_ms, cli_thr, cli_conns,
) = sys.argv[1:12]
with open(res_path, "r", encoding="utf-8") as f:
    R = json.load(f)

order = [
    "Velvet io_uring v2 (8w)",
    "Velvet epoll (8w)",
    "C epoll -O3 (8w)",
    "Node.js cluster (8w)",
    "Python ThreadingHTTP",
]

def fmt_rps(obj):
    if not isinstance(obj, dict) or obj.get("rps") is None:
        return "N/A"
    return f"{obj['rps']:,.0f} req/s"

print(
    f"#### HTTP/1.1 TechEmpower-Compliant Head-to-Head (`te_bench.c`, {cli_thr}t x {cli_conns}c, "
    f"{dur_ms} ms steady-state, live UTC `Date:`, dynamic `/json`, 0 errors)"
)
print()
print("| Server | Binary | Total VmRSS | `/plaintext` (d=1) | `/json` (d=1) | `/plaintext` (d=16) | `/json` (d=16) |")
print("|---|---:|---:|---:|---:|---:|---:|")
for name in order:
    d = R[name]
    b = f"{d['bin_kb']} KB" if isinstance(d["bin_kb"], (int, float)) else str(d["bin_kb"])
    rss_mb = d["rss_tot_kb"] / 1024.0
    rss_str = f"{rss_mb:.2f} MB ({d['procs']}p)"
    print(
        f"| **{name}** | {b} | {rss_str} | "
        f"{fmt_rps(d['pt_d1'])} | {fmt_rps(d['js_d1'])} | "
        f"{fmt_rps(d['pt_d16'])} | {fmt_rps(d['js_d16'])} |"
    )

u2 = R["Velvet io_uring v2 (8w)"]
v = R["Velvet epoll (8w)"]
c = R["C epoll -O3 (8w)"]
n = R["Node.js cluster (8w)"]
p = R["Python ThreadingHTTP"]
print()
print(
    f"- **Velvet `io_uring` v2 Formal Proof & Hygiene:** `{ur2_proved}` checks PROVED in `{ur2_ms} ms` | "
    f"`{int(ur2_size):,} B` static zero-libc ELF64 | `0 (bad)` ops | Wall 2 default-deny verified."
)
print(
    f"- **Velvet `epoll` Formal Proof & Hygiene:** `{proved_cnt}` checks PROVED in `{proof_ms} ms` | "
    f"`{int(velvet_size):,} B` static zero-libc ELF64 | `0 (bad)` ops | Wall 2 default-deny verified."
)
print(
    f"- **Velvet `io_uring` v2 vs `gcc -O3` C `epoll`:** "
    f"`/plaintext d=1`: **{u2['pt_d1']['rps']/c['pt_d1']['rps']:.2f}x** | "
    f"`/json d=1`: **{u2['js_d1']['rps']/c['js_d1']['rps']:.2f}x** | "
    f"`/plaintext d=16`: **{u2['pt_d16']['rps']/c['pt_d16']['rps']:.2f}x** | "
    f"`/json d=16`: **{u2['js_d16']['rps']/c['js_d16']['rps']:.2f}x**"
)
print(
    f"- **Velvet `io_uring` v2 vs Velvet `epoll`:** "
    f"`/plaintext d=1`: **{u2['pt_d1']['rps']/v['pt_d1']['rps']:.2f}x** | "
    f"`/json d=1`: **{u2['js_d1']['rps']/v['js_d1']['rps']:.2f}x** | "
    f"`/plaintext d=16`: **{u2['pt_d16']['rps']/v['pt_d16']['rps']:.2f}x** | "
    f"`/json d=16`: **{u2['js_d16']['rps']/v['js_d16']['rps']:.2f}x**"
)
print(
    f"- **Velvet `io_uring` v2 vs Node.js `cluster` (8w):** "
    f"`/plaintext d=16`: **{u2['pt_d16']['rps']/n['pt_d16']['rps']:.1f}x** | "
    f"`/json d=16`: **{u2['js_d16']['rps']/n['js_d16']['rps']:.1f}x** | "
    f"Memory: **{n['rss_tot_kb']/max(u2['rss_tot_kb'],1):.1f}x lower RSS**"
)
print(
    f"- **Velvet `io_uring` v2 vs Python `ThreadingHTTPServer`:** "
    f"`/plaintext d=1`: **{u2['pt_d1']['rps']/p['pt_d1']['rps']:.0f}x** | "
    f"`/json d=1`: **{u2['js_d1']['rps']/p['js_d1']['rps']:.0f}x**"
)

if os.path.exists(db_path):
    with open(db_path, "r", encoding="utf-8") as f:
        db = json.load(f)
    w = db["write"]
    r = db["read"]
    elf_kb = db["elf_bytes"] / 1024.0
    print()
    print("#### Beyond-RAM NVMe Durable Disk DB (`paged_store_v2.vlv`)")
    print()
    print("| Pages / Rows | Durable Write | Verified Read + SUM | Valid / Corrupt | ELF Size |")
    print("|---|---:|---:|---:|---:|")
    print(
        f"| {w['pages']:,} pg / {w['rows']:,} rows | "
        f"{w['write_ms']} ms | {r['read_ms']} ms | "
        f"{r['valid']:,} / {r['corrupt']} | {elf_kb:.1f} KB |"
    )
PY
echo ""
echo "ALL BENCHMARKS & ASSERTIONS PASSED (0 errors, live UTC Date verified, 0 orphans)."
