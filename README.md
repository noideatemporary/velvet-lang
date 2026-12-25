# Velvet — Self-Hosted, Formally Verified Systems & GPU Language (Stage 25)

**Velvet** is an Apache-2.0 (with LLVM-exception) licensed, self-hosted systems and GPU programming language with **zero LLVM, zero C/C++, zero Rust, and zero runtime dependencies**.

The entire self-hosted toolchain (`velvetc`, frontend, x86-64/Wasm/SPIR-V/PTX backends, binary verifier, and x86-64 symbolic translation validator) bootstraps to a **3-stage bit-identical fixed point (`Stage 2 == Stage 3`)** in ~2 seconds, emits static zero-libc Linux ELF64 binaries at **`1.00× gcc -O3`**, and formally certifies critical code down to the emitted machine bytes in milliseconds.

- **License:** `Apache-2.0 WITH LLVM-exception` (free to download, use, modify, and redistribute, with zero license restrictions on binaries compiled with Velvet — see [LICENSE](LICENSE))
- **Prebuilt Binaries (Linux x86-64):** [Releases (`stage25`)](https://github.com/noideatemporary/velvet-lang/releases/latest)
- **Live Website & Docs:** https://velvetlang.com (`/docs`)
- **Flagship LLM Engine (`velvet-llm`):** https://github.com/noideatemporary/velvet-llm *(beats native `llama.cpp` and `vLLM 0.35.0` CPU across `Qwen2.5-1.5B` and frontier `Qwen4-35B-A3B` 32 GB MoE)*
- **Flagship GPU Terminal (`VelvetTerm`):** https://github.com/noideatemporary/velvet-term

---

## 30-Second Download & Quickstart (Free, Zero Dependencies)

Download the latest static Linux x86-64 release tarball (no LLVM, GCC, glibc, or Python needed):

```bash
mkdir -p velvet && cd velvet
curl -L -o velvet-stage25.tar.gz \
  https://github.com/noideatemporary/velvet-lang/releases/latest/download/velvet-lang-stage25-linux-x86_64.tar.gz
tar -xzf velvet-stage25.tar.gz

# Check version & flags
./velvetc --version
./velvetc --help
```

Write a formally certified pure program (`hello_proof.vlv`):

```velvet
fn clamp_add(a: u64 in 0..1000, b: u64 in 0..1000) -> u64
    ensures result <= 2000
= a + b

fn main() -> i64 = i64(clamp_add(40, 2))
```

Certify end-to-end (**Wall-1 SMT + Wall-2 Capabilities + ELF64 + `W^X` + Wall-3 x86-64 Translation Validation**):

```bash
./velvetc --cert hello_proof.vlv -o hello_proof
./hello_proof; echo "exit=$?"   # -> exit=42
```

---

## What's New in Stage 25 (Complete Highlights)

| Area | Capabilities |
|---|---|
| **Three-Wall Formal Verification** | **Wall-1 (SMT):** Automated proofs for overflow-freedom, div-by-zero, shifts, `requires`/`ensures`/`law`, inductive `for ... invariant`, `decreases` termination, plus **Z3 (`--export-smt2`)** and **Lean 4 (`--export-lean`)** proof export.<br>**Wall-2 (Capabilities & Constant-Time):** Pure by default (`cap(io)` required for syscalls/pointers/unbounded loops) + `.secret` taint types.<br>**Wall-3 (`--cert`):** Chains Wall-1 + Wall-2 + ELF64 + `velvet-cert verify` (`W^X`, exact decode, 16B stack frames) + `velvet-cert tv` (symbolic x86-64 binary equivalence). |
| **Native CPU Codegen (`1.00× gcc -O3`)** | Direct x86-64 ELF64 (zero libc), AVX2/FMA/F16C/AVX-VNNI (`Vec[f32, 8]`, `Vec[i8, 32]`, `Vec[u8, 32]`, `Vec[i32, 8]`, `vpdpbusd`, `vcvtph2ps`), auto-reserved `ymm0`/`ymm1` when scalar FP or `simd_hsum` is present, loop-depth-weighted GPR promotion (zero inner-loop spills), and 4×-unrolled AVX2+FMA elementwise `f32` loop auto-vectorization (`27×–34×` over scalar). |
| **Single-Source GPU Modifiers** | Write standard Velvet kernels with **`with GPU(spirv)`** (Vulkan SPIR-V 1.3) or **`with GPU(ptx, sm_90a)`** (`sm_75`–`sm_90a`, PTX 8.0/8.4) and access the compiler-emitted `.rodata` blobs via `@gpu_blob(fn)` and `@gpu_blob_len(fn)` — zero `glslang`, zero `nvcc`, zero CUDA SDK. |
| **Includes & Comptime Specialization** | Unified `include "path.vlv"` (with `(st_dev, st_ino)` include-once dedup) and `fn f[const MODE: u64](...)` + `comptime if` zero-branch monomorphization (lazy `.bss`, works in both `cap(io)` and `--cert` pure code). |
| **Systems Safety & Debugging** | Strict `error[E0425]` undeclared-identifier rejection, zero-cost typed struct pointer views (`@sizeof`, `@offset`, `ptr_get_field`, `ptr_set_field`), opt-in `--bounds-check` / `with Checked` (`VELVET_OOB_TRAP` exit 134), ELF `.symtab`/`.strtab` (`nm`/`objdump`/`gdb`/`perf`), `--crash-trace` Velvet call-stack backtraces, and `16 MB` / `2M`-VIR / `32k`-fn dynamic `mmap` compiler arenas. |
| **Additional Targets** | WebAssembly (`--wasm`), Windows x64 PE (`vlv_win64_backend`), ARM64 ELF (`vlv_arm64_backend`), Apple Silicon Mach-O (`vlv_macho_arm64`). |

---

## Language Syntax Cheat Sheet (Stage 25)

See the full language specification in [docs/SPEC.md](docs/SPEC.md).

### 1. Functions, Types, Contracts & Pure-by-Default
```velvet
// Pure function with range-refined params and SMT-proved postcondition
fn safe_div(a: u64, b: u64 in 1..=1000000) -> u64
    ensures result <= a
= a / b

// Value struct + tagged enum + exhaustive match
struct Point { x: u64, y: u64 }
enum OptU64 { None, Some(u64) }

fn unwrap_or(o: OptU64, fallback: u64) -> u64 =
    match o {
        OptU64.Some(v) => v,
        OptU64.None    => fallback,
    }
```

### 2. Includes (`include` with include-once dedup)
```velvet
include "math_mod.vlv"
fn main() -> i64 = i64(compute(3) + SCALE)
```

### 3. Comptime Specialization (`fn f[const ...]` + `comptime if`)
```velvet
fn transform[const MODE: u64, const K: u64](x: u64 in 0..10000) -> u64 =
    comptime if MODE == 0 { x + K }
    else if MODE == 1     { x * K }
    else                  { x ^ K }

// Monomorphizes to branchless `transform__c1_8` (zero cmp/jne instructions)
fn main() -> i64 = i64(transform[1, 8](5))
```

### 4. Systems `cap(io)`, Typed Struct Pointer Views & Bounds Checking
```velvet
struct Header { magic: u32, flags: u32, payload_len: u64 }

fn read_len(hdr_ptr: u64) cap(io) -> u64 =
    let sz: u64 = @sizeof(Header)             // compile-time constant 16
    let off: u64 = @offset(Header, payload_len) // compile-time constant 8
    ptr_get_field(hdr_ptr, Header, payload_len) // single [reg + 8] load

// Opt-in runtime bounds trap (or pass --bounds-check globally)
fn safe_write(idx: u64, val: u64) with Checked cap(io) -> u64 =
    let tmp: [u64; 4]
    tmp[idx] = val   // if idx >= 4 -> prints VELVET_OOB_TRAP & exits 134
    tmp[0]
```

### 5. Composable Modifiers (`modifier` + `with`) — One Concept for Proofs, Guards & GPU Targets
One unified `with ...` mechanism replaces separate macro systems, sanitizers, contract frameworks, and GPU toolchains:
```velvet
// 1) Behavioral interceptor modifier — Wall-1 SMT proves RIGHT THROUGH `proceed`!
modifier GuardNonZero(x: u32) -> u32 =
    if x == 0 { return 0 }
    proceed(x)

modifier Clamp100(x: u32) -> u32 =
    let v: u32 = proceed(x)
    if v > 100 { 100 } else { v }

// GuardNonZero makes `1000 / x` provably div-by-zero-free at compile time:
fn safe_div(x: u32 in 0..1000) with GuardNonZero -> u32
    ensures result <= 1000
= 1000 / x

// 2) Reusable formal proof modifier (`law` over ALL inputs + anti-vacuity `witness`!)
modifier SoundTenantIsolation() {
    ensures result <= 1
    law cross_tenant_never_matches(req_t: u64, node_t: u64, req_h: u64, node_h: u64, valid: u64)
        requires req_t != node_t
        : proceed(req_t, node_t, req_h, node_h, valid) == 0
    witness allows_same_tenant(req_t: u64, node_t: u64, req_h: u64, node_h: u64, valid: u64):
        proceed(req_t, node_t, req_h, node_h, valid) == 1
}

// 3) Hardware target modifiers (`with GPU(spirv)` & `with GPU(ptx, sm_90a)`)
fn vec_add_spv(out_p: u64, a_p: u64, b_p: u64, n: u32) with GPU(spirv) -> u32 =
    let gid: u32 = gpu_global_id_x()
    if gid < n { _ = gpu_store_f32(out_p, gid, gpu_load_f32(a_p, gid) + gpu_load_f32(b_p, gid)) }
    0

fn saxpy_ptx(y_p: u64, x_p: u64, alpha: f32, n: u32) with GPU(ptx, sm_90a) -> u32 =
    let gid: u32 = gpu_global_id_x()
    if gid < n {
        let v: f32 = gpu_fma_f32(alpha, gpu_load_f32(x_p, gid), gpu_load_f32(y_p, gid))
        _ = gpu_store_f32(y_p, gid, v)
    }
    0
// Host reads compiled .rodata blobs via @gpu_blob(fn) & @gpu_blob_len(fn)
```

---

## The Velvet Testing Pyramid (Prove Once, Certify the Binary, Guard the Shell)

Instead of guessing 100 unit-test inputs and hoping edge cases don't slip through, Velvet structures testing into **4 layers**:
1. **Exhaustive Proofs (`law`) + Anti-Vacuity (`witness`):** Wall-1 SMT checks every possible bitvector input simultaneously (with exact counterexamples on failure), while `witness` proves your contracts aren't vacuously passing via dead code or `return 0`.
2. **Binary-Level Certification (`velvetc --cert`):** Lifts the actual emitted ELF64 `.text` bytes back into SMT (`velvet-cert tv`) and fails closed on `unknown` — catching compiler bugs or 1-bit flips.
3. **External Proof Audit (`--export-smt2` / `--export-lean`):** Independently re-check proofs in Z3 or Lean 4 (`bv_decide`).
4. **Guarded Systems Testing (`--bounds-check --crash-trace`):** Compile the thin `cap(io)` I/O shell with deterministic `VELVET_OOB_TRAP` bounds traps and `VELVET_CRASH` call-stack traces (plus ELF `.symtab` for `nm`/`gdb`/`perf`).

### 1. Run Feature & Regression Tests
```bash
# Stage 20: Vec[f32, 8] / F16C / AVX-VNNI SIMD
./build/velvetc --allow-cap -I . tests/test_stage20_simd_llm.vlv -o /tmp/t20 && ./build/velvet-cert verify 0 /tmp/t20 && /tmp/t20

# Stage 21: Diamond include deduplication
./build/velvetc --allow-cap -I . tests/test_stage21_diamond_a.vlv -o /tmp/t21 && ./build/velvet-cert verify 0 /tmp/t21 && /tmp/t21

# Stage 22: VEX scalar FP + auto vzeroupper
./build/velvetc --allow-cap -I . tests/test_stage22_vex_scalar_fp.vlv -o /tmp/t22 && ./build/velvet-cert verify 0 /tmp/t22 && /tmp/t22

# Stage 23: Typed struct views, --bounds-check OOB traps & --crash-trace backtraces
./build/velvetc --allow-cap --bounds-check --crash-trace -I . tests/test_stage23_safety_debug.vlv -o /tmp/t23
./build/velvet-cert verify 0 /tmp/t23
/tmp/t23 0    # positive checks -> exit 0
/tmp/t23 1    # with Checked OOB trap -> VELVET_OOB_TRAP (exit 134)
/tmp/t23 3    # null deref -> VELVET_CRASH Velvet call stack (exit 139)

# Stage 23: PTX 8.0 / 8.4 kernels source (pure-Velvet): tests/test_stage23_ptx_backend.vlv

# Stage 24: Auto-reserved ymm0/ymm1, loop-weighted GPR promotion & f32 auto-vectorization
./build/velvetc --allow-cap -I . tests/test_stage24_simd_ergonomics.vlv -o /tmp/t24 && ./build/velvet-cert verify 0 /tmp/t24 && /tmp/t24

# Stage 25: Includes + comptime specialization + live Vulkan GPU + PTX 8.4
./build/velvetc --allow-cap -I . tests/test_stage25_modules_comptime_gpu.vlv -o /tmp/t25 && ./build/velvet-cert verify 0 /tmp/t25 && /tmp/t25

# 4-Layer Formal Certification (Wall-1 SMT + Wall-2 + ELF64 W^X + Wall-3 x86-64 TV)
./build/velvetc --cert tests/test_phase2d_proved_facts.vlv -o /tmp/cert_ok
```

### 2. Verify 3-Stage Bit-Identical Self-Hosting Bootstrap
Every compiler binary rebuilds itself to a bit-identical fixed point (`sha256(Stage 2) == sha256(Stage 3)`):

```bash
mkdir -p /tmp/vlv_s1 /tmp/vlv_s2 /tmp/vlv_s3
for spec in velvetc/velvetc velvetc/vlv_frontend velvetc/velvet_be velvetc/velvet_cert velvetc/velvet_interop prover/prover_main; do
  bin="$(basename "$spec" | tr '_' '-')"
  [ "$spec" = "velvetc/vlv_frontend" ] && bin=vlv_frontend
  [ "$spec" = "prover/prover_main" ] && bin=prove-cli
  ./build/velvetc --allow-cap -I . "${spec}.vlv" -o "/tmp/vlv_s1/${bin}"
done
```

---

## Repository Layout
- `velvetc/` — Self-hosted compiler driver (`velvetc.vlv`), frontend (`vlv_frontend.vlv`), unified 7-target backend (`velvet_be.vlv` over `vlv_x86_backend_core.vlv`, `vlv_wasm_backend_core.vlv`, `vlv_win64_backend.vlv`, `vlv_arm64_backend.vlv`, `vlv_macho_arm64.vlv`, plus `gpu/backends/`), Wall-3 verifier (`velvet_cert.vlv`), and interop suite (`velvet_interop.vlv`)
- `gpu/backends/` — Pure-Velvet GPU backends (`vlv_spirv_backend.vlv`, `vlv_ptx_backend.vlv`)
- `tests/` — Standard library, compiler, and Stage 5–25 regression test suites
- `prover/` — Pure-Velvet multi-core SMT solver (`prove-cli`, all 128 bitwidths `u1..u64` and `i1..i64`)
- `std/` — Pure-Velvet standard libraries (`arena.vlv`, `bytes.vlv`, `fmt.vlv`, `ieee754.vlv`, `json.vlv`, `linux.vlv`, `linux_arm64.vlv`, `map.vlv`, `mods.vlv`, `observe.vlv`, `proc.vlv`, `sha256.vlv`, `simd.vlv`, `vec.vlv`, `wide.vlv`)
- `docs/` — Language specification (`docs/SPEC.md`), core architecture (`docs/VELVET_CORE.md`), and prover design notes
- `velvet_term/` — 217 KB Vulkan 1.3 GPU terminal emulator
