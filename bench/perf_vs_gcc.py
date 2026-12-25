#!/usr/bin/env python3
"""Velvet vs GCC -O3 performance benchmark suite (runtime + compile time + bootstrap)."""
import argparse, os, subprocess, sys, time

ROOT = "/home/jan/velvet-lang"

RUNTIME_BENCHES = [
    ("1. sum_mix (100M 2-var)",
"""
fn sum_mix(n: u64 in 0..=100000000) -> u64 =
    for i in 0..n max 100000000
        with (a: u64.wrap = 1, b: u64.wrap = 3)
    {
        let t: u64.wrap = (a * 6364136223846793005) + b
        a = t ^ (t >> 17)
        b = b + i
    }
    a ^ b

fn main() cap(io) -> u64 = sum_mix(100000000) & 127
""",
"""
#include <stdint.h>
__attribute__((noinline))
uint64_t sum_mix(uint64_t n) {
    uint64_t a = 1, b = 3;
    for (uint64_t i = 0; i < n; i++) {
        uint64_t t = a * 6364136223846793005ULL + b;
        a = t ^ (t >> 17);
        b = b + i;
    }
    return a ^ b;
}
int main(void) { return (int)(sum_mix(100000000ULL) & 127ULL); }
"""),
    ("2. array_sum (100M u64 reads)",
"""
state arr: [u64; 1000000]
fn main() cap(io) -> u64 =
    let i: u64 = 0
    loop {
        if i >= 1000000 { break }
        arr[i] = (i * 3 + 7) & 0xFFFF
        i = i + 1
    }
    let s: u64.wrap = 0
    let r: u64 = 0
    loop {
        if r >= 100 { break }
        let j: u64 = 0
        loop {
            if j >= 1000000 { break }
            s = s + arr[j]
            j = j + 1
        }
        r = r + 1
    }
    s & 127
""",
"""
#include <stdint.h>
static uint64_t arr[1000000];
int main(void) {
    for (uint64_t i = 0; i < 1000000; i++) arr[i] = (i * 3 + 7) & 0xFFFF;
    uint64_t s = 0;
    for (int r = 0; r < 100; r++) {
        for (uint64_t j = 0; j < 1000000; j++) s += arr[j];
        __asm__ volatile("" : "+r"(s));
    }
    return (int)(s & 127);
}
"""),
    ("3. inline_branch (50M helper)",
"""
fn in_bounds(x: u64, n: u64) with Inline -> u64 =
    if x < n { 1 } else { 0 }

fn main() cap(io) -> u64 =
    let s: u64.wrap = 0
    let i: u64 = 0
    loop {
        if i >= 50000000 { break }
        if in_bounds(i, 50000000) == 1 {
            s = s + (i ^ 0x55)
        }
        i = i + 1
    }
    s & 127
""",
"""
#include <stdint.h>
static inline uint64_t in_bounds(uint64_t x, uint64_t n) { return x < n ? 1 : 0; }
int main(void) {
    uint64_t s = 0;
    for (uint64_t i = 0; i < 50000000; i++) {
        if (in_bounds(i, 50000000) == 1) s += (i ^ 0x55);
        __asm__ volatile("" : "+r"(s));
    }
    return (int)(s & 127);
}
"""),
    ("4. chacha_rotl32 (20M 8-var)",
"""
fn main() cap(io) -> u64 =
    let a: u32.wrap = 1; let b: u32.wrap = 2; let c: u32.wrap = 3; let d: u32.wrap = 4
    let e: u32.wrap = 5; let f: u32.wrap = 6; let g: u32.wrap = 7; let h: u32.wrap = 8
    let i: u64 = 0
    loop {
        if i >= 20000000 { break }
        a = a + b; d = d ^ a; d = (d << 16) | (d >> 16)
        c = c + d; b = b ^ c; b = (b << 12) | (b >> 20)
        e = e + f; h = h ^ e; h = (h << 8) | (h >> 24)
        g = g + h; f = f ^ g; f = (f << 7) | (f >> 25)
        a = a + e; b = b + f; c = c + g; d = d + h
        i = i + 1
    }
    u64((a ^ b ^ c ^ d ^ e ^ f ^ g ^ h) & 127)
""",
"""
#include <stdint.h>
static inline uint32_t rotl32(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
int main(void) {
    uint32_t a=1,b=2,c=3,d=4,e=5,f=6,g=7,h=8;
    for (uint64_t i = 0; i < 20000000; i++) {
        a += b; d ^= a; d = rotl32(d, 16);
        c += d; b ^= c; b = rotl32(b, 12);
        e += f; h ^= e; h = rotl32(h, 8);
        g += h; f ^= g; f = rotl32(f, 7);
        a += e; b += f; c += g; d += h;
        __asm__ volatile("" : "+r"(a));
    }
    return (int)((a ^ b ^ c ^ d ^ e ^ f ^ g ^ h) & 127);
}
"""),
    ("5. fib(38) (recursive)",
"""
fn fib(n: u64) cap(io) -> u64 =
    if n <= 1 { n } else { fib(n - 1) + fib(n - 2) }
fn main() cap(io) -> u64 = fib(38) & 127
""",
"""
#include <stdint.h>
__attribute__((noinline))
uint64_t fib(uint64_t n) { return n <= 1 ? n : fib(n - 1) + fib(n - 2); }
int main(void) { return (int)(fib(38) & 127); }
"""),
    ("6. tail_sum (100M tail-rec)",
"""
fn tsum(n: u64, acc: u64.wrap) cap(io) -> u64 =
    if n == 0 { acc } else { tsum(n - 1, acc + (n ^ 0x9e3779b9)) }
fn main() cap(io) -> u64 = tsum(50000000, 0) & 127
""",
"""
#include <stdint.h>
__attribute__((noinline))
uint64_t tsum(uint64_t n, uint64_t acc) {
    return n == 0 ? acc : tsum(n - 1, acc + (n ^ 0x9e3779b9ULL));
}
int main(void) { return (int)(tsum(50000000ULL, 0) & 127ULL); }
"""),
]

def run_best(cmd, n=3):
    best = 1e9; rc = -1
    for _ in range(n):
        t0 = time.perf_counter()
        r = subprocess.run(cmd, timeout=20)
        dt = (time.perf_counter() - t0) * 1000
        if dt < best: best = dt
        rc = r.returncode
    return best, rc

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--velvetc", default=f"{ROOT}/build/velvetc")
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--skip-compile", action="store_true")
    args = ap.parse_args()
    V = args.velvetc
    os.chdir(ROOT)
    ver = subprocess.run([V, "--version"], capture_output=True, text=True).stdout.strip()
    print(f"Benchmarking: {ver} ({V})\n")

    print(f"{'Runtime Benchmark':32s} | {'Velvet':>8s} | {'GCC -O3':>8s} | {'Ratio':>6s} | Status")
    print("-" * 76)
    for name, vsrc, csrc in RUNTIME_BENCHES:
        open("/tmp/vpb.vlv", "w").write(vsrc)
        open("/tmp/vpb.c", "w").write(csrc)
        r1 = subprocess.run([V, "--no-cache", "--allow-cap", "/tmp/vpb.vlv", "-o", "/tmp/vpb_v"], capture_output=True, text=True, timeout=20)
        r2 = subprocess.run(["gcc", "-O3", "-march=native", "/tmp/vpb.c", "-o", "/tmp/vpb_c"], capture_output=True, text=True, timeout=20)
        if r1.returncode != 0:
            print(f"{name:32s} | COMPILE_ERR: {r1.stderr.strip()[:60]}")
            continue
        try:
            tv, rv = run_best(["/tmp/vpb_v"], args.runs)
        except Exception as e:
            print(f"{name:32s} | RUN_ERR: {e}")
            continue
        tc, rc = run_best(["/tmp/vpb_c"], args.runs)
        ok = "OK" if rv == rc else f"MISMATCH({rv}!={rc})"
        print(f"{name:32s} | {tv:6.1f}ms | {tc:6.1f}ms | {tv/tc:5.2f}x | {ok}")

    if not args.skip_compile:
        print("\n=== Compile Speed ===")
        for label, flag, src in [
            ("vlv_frontend (--no-cache)", "--no-cache --allow-cap", "velvetc/vlv_frontend.vlv"),
            ("vlv_frontend (cached)", "--allow-cap", "velvetc/vlv_frontend.vlv"),
            ("vlv_x86_backend (--no-cache)", "--no-cache --allow-cap", "velvetc/vlv_x86_backend.vlv"),
            ("prover_main (--no-cache)", "--no-cache --allow-cap", "prover/prover_main.vlv"),
            ("velvet_term (--no-cache)", "--no-cache --allow-cap", "velvet_term/velvet_term.vlv"),
            ("ct_chacha_qr (--cert --no-cache)", "--no-cache --cert", "/home/jan/velvet-examples/ct_chacha_qr.vlv"),
            ("fe_kernels X25519 (--cert)", "--no-cache --cert", "/home/jan/velvet-torture/t9_curve25519/fe_kernels.vlv"),
        ]:
            cmd = [V] + flag.split() + [src, "-o", "/tmp/vpb_out"]
            # Warm once if cached
            if "cached" in label:
                subprocess.run(cmd, capture_output=True, timeout=30)
            t0 = time.perf_counter()
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
            dt = (time.perf_counter() - t0) * 1000
            print(f"  {label:36s}: {dt:6.1f} ms (rc={r.returncode})")

    for f in ["/tmp/vpb.vlv", "/tmp/vpb.c", "/tmp/vpb_v", "/tmp/vpb_c", "/tmp/vpb_out"]:
        if os.path.exists(f): os.remove(f)

if __name__ == "__main__":
    main()
