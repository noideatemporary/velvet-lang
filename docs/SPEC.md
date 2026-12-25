# Velvet (`.vlv`) — Language Specification (as implemented by `build/velvetc`)

**Status:** Rewritten 2026-12-20 against the compiler in this repository (`build/velvetc`, updated 2026-12-22 for Stage 28).
The previous "Draft v0.1" of this file described a planned language (`def`, `type … where`, `if … then … else`,
`u1..u512`, `forbid`/`perf`/`budget`, `map`/`reduce`, `profile`/`target`, `use` + VelvetDB remixing) that the
compiler does not accept. What survived as a design goal is listed in [§12](#12-not-implemented-v01-draft-features); nothing in §1–§11
describes a feature that the compiler rejects.

**How this file is tested:** every ` ```vlv ` block below is a complete program. It was compiled with
`velvetc --check` (plus `--allow-cap` when the block contains `cap(io)`). A block whose first line is
`// expect: <text>` must produce `<text>`. Every other block must pass Wall 1 with no `disproved`/`unknown`
result. The ` ```text ` blocks are grammar summaries and are not compiled.

---

## 1. What Velvet Is

Velvet is a small, self-hosted systems language. The compiler (`velvetc/*.vlv`), its SMT-style prover
(`prover/*.vlv` → `build/prove-cli`), and the machine-code verifiers (`build/velvet-cert`: `verify` and `tv`) are written
in Velvet. No LLVM, libc, C, or Rust is involved. Programs are checked by three "walls" before a binary is emitted:

| Wall | What is checked | Failure output |
|---|---|---|
| **Wall 1 — proofs** | integer overflow/underflow, division by zero, shift range, array/slice bounds (reads only), call-site `requires`, `ensures`, `law`, loop `invariant`, `decreases` (all for **pure** functions) | `REJECTED [wall1:proof_failed]` + concrete counterexample, or `REJECTED [wall1:...]` / `ERROR [wall1:unsupported_pure_construct]` |
| **Wall 2 — capabilities & constant time** | syscalls, raw pointers, unbounded `loop`, and calls into effectful code need `cap(io)`; `.secret` taint rules; `opaque` sealing | `REJECTED [wall2:capability_denied]`, `REJECTED [wall2:constant_time_violation]`, `ERROR [compile:opaque_seal_violation]` |
| **Wall 3 — binary certification** (`--cert`) | Wall 1 + Wall 2 + ELF64 emission + `velvet-cert verify` (W^X, 16-byte stack alignment) + `velvet-cert tv` (x86-64 translation validation, syscall allowlist) | non-zero exit with the failing stage |

There is no Wall-3 *performance* budget (`max_ops`, GPU op budgets, frame budgets). Termination is proved only
for `for` loops (bounded by construction) and recursion with `decreases`.

## 2. Toolchain

```text
velvetc [OPTIONS] [INPUT.vlv|-] [-o OUTPUT]
  --target <target>            linux-x64 (default), wasm, win64, linux-arm64, macos-arm64
  --check                      run Wall 1/2 only; print one prover JSON line per obligation
  --cert                       4-layer certification + .vcert sidecar (linux-x64 only)
  --superopt                   enable RUP-certified x86-64 peephole superoptimization (linux-x64 only; warns on wasm)
  --verify-ct <file|->         constant-time check via `prove-cli ct -` (input format: `w=<bits> <sexpr>`)
  --verify-reversible <file|-> bijectivity/reversibility check via `prove-cli reversible -` (input format: `w=<bits> <sexpr>`)
  --wasm                       emit WebAssembly instead of x86-64 ELF64 (alias for --target wasm)
  --allow-cap                  admit cap(io) functions (needed by any program with an effectful main)
  --bounds-check               emit runtime bounds checks on state/let array indexing (exit 134 on trap)
  --crash-trace                embed PC->fn symbol table + SIGSEGV/SIGBUS/SIGILL stack-trace handler
  --allow-syscalls <list>      syscall allowlist for --cert (e.g. 0,1,231)
  --no-cache                   disable the incremental proof cache
  --axioms                     emit the trust-boundary / axiom receipt
  --export-smt2                export obligations as SMT-LIB2   (e.g. | z3 -in; deduplicates identical clauses)
  --export-lean                export obligations as Lean 4 (Std.Tactic.BVDecide; deduplicates identical clauses)
  -o <file>  -I <dir>  -h/--help  --version
```

Compile-time synthesis holes use `const K: u64 = ??(width[, hole, ninp], "<sexpr>")`.

`--verify-ct` and `--verify-reversible` expect a directive header of the form `w=<bits> <sexpr>` (not a `.vlv` source file). Passing a `.vlv` file produces `missing_width` with a format hint on stderr.

`--export-lean` and `--export-smt2` deduplicate structurally identical `requires`/`ensures` conjuncts (for example when both a `modifier` and the target `fn` declare the same `ensures` clause). In `--cert`, when a program has zero Wall-1 obligations, the receipt reports `wall1=NO_OBLIGATIONS x86_tv=SKIPPED(0_fns)` rather than `wall1=PROVED`.

Pipeline: `velvetc` → `vlv_frontend` (lexer, parser, Wall 2, `VIR4` IR with abstract `OP_PARAM_BIND`/`OP_ARG_BIND`,
dense `BI_*` / `BT_ARITY[89]`) → `prove-cli` (Wall 1) → `velvet-be` (`x86 | wasm | win64 | arm64 | macho | spirv | ptx`),
with `velvet-cert` (`verify | tv`) for Wall 3 and `velvet-interop` (`export-cabi | cert-import | import-c-header | lift-wasm`).
`velvetc` finds these sibling binaries next to its own executable and resolves `include "std/..."` from `<exe_dir>/std`
or `<exe_dir>/../std`. (Stages 57–64 removed `VIR3`, `buf`, legacy SIMD names, and `import`/`as`/`pub`; made `..` half-open
`[lo, hi)` everywhere; added `Vec[T, N]` and `()` unit return; compacted `BT_ARITY` from `195` to `89` named `BI_*`
constants; and consolidated 16 toolchain binaries into 6: `velvetc`, `vlv_frontend`, `velvet-be`, `prove-cli`,
`velvet-cert`, `velvet-interop`.)

Exit codes observed: `0` = admitted, `2` = syntax/compile error or Wall-2 rejection, `3` = a Wall-1 obligation was
`disproved`/`unknown`. A plain compile (no `--check`) runs the same Wall 1/2 checks and refuses to emit a binary
on failure.

## 3. Lexical Structure

- `//` line comments. No block comments.
- Statements are separated by newlines; `;` separates several statements on one line.
- Identifiers: `[A-Za-z_][A-Za-z0-9_]*` (max 64 bytes). `_` alone discards a value: `_ = simd_end()`.
- Integer literals: decimal `42`, hex `0xff`, `_` separators `1_000_000` / `0xff_ff`. Float literals: `3.25`, `-1.5`.
- String literals `"..."` (escapes such as `\n`); they initialise `[u8; N]` consts and coerce to `slice[u8]`.
- **31 keywords:** `fn if in or cap let for max and not law else loop true with bool state const break false
  match return ensures requires invariant modifier enum struct opaque trust continue`.
  Contextual words: `include`, `decreases`, `proceed`, `witness`, `result`, `Inline`, `Summary`.
- Operators: `+ - * / %`, `& | ^ << >>`, `== != < <= > >=`, `and or not`, unary `-`, and `=>` (for `match` arms).
  There is **no** `!`, `&&`, `||`, or unary `~` (removed in Stage 56; write `^ mask`).

## 4. Types

| Type | Notes |
|---|---|
| `u1`..`u64`, `i1`..`i64` | any width 1..64 (`u5`, `i12`, `u48`, …). `u65`+ / `u128` / `u512` are `ERROR [compile:unknown_type]`. |
| `bool` | `true` / `false`; comparisons yield `bool`. |
| `f32`, `f64` | native SSE/SSE2 arithmetic and comparisons; `f32_sqrt`, `f64_sqrt`, `finite`, `is_nan`. Wall 1 and `vlv_x86_tv` certify pure and mixed `f64` and `f32` code (NaN/±Inf included; cross-width `f32`/`f64` mixing and `f32_from_i64`/`f64_from_i64` in Wall 1 remain fail-closed). |
| `T.wrap` | modular (wrapping) arithmetic on that local/param, e.g. `let h: u64.wrap = h * 31 + b`. Default arithmetic is checked. |
| `T.secret` | constant-time taint (see §9). |
| `[T; N]` | fixed arrays for `const`, `state` (global `.bss`), and stack `let x: [T; N]` (<= 48 KiB/fn; recursion-safe; larger arrays use `state`). `.len`, `.fill(off, n, v)`, `.copy_from(doff, src, soff, n)`. Same bounds rule as slices. |
| `slice[T]` | `(ptr, len)` fat value: `slice(arr)`, `slice(s, lo, hi)`, `slice_raw(ptr, len)`, `"str"` coercion, `s.len`, `s[i]`. Bounds are **proved by Wall 1 for reads in pure functions only**. There is no runtime bounds check (see §11.7). |
| `struct S { f: T, … }` | With 1..4 scalar fields it is a **value** type (passed in registers): literal `S { x: 1, y: 2 }`, access `p.x`, assignment `p.x = v`. Any field count can be used as an **arena record layout**: `S.get(handle, i, field)` / `S.set(handle, i, field, v)` on an `std/arena.vlv` handle. A 5+-field struct used as a value type is `ERROR [compile:unknown_type]`. |
| `enum E { A, B(T) }` | tagged sum type, each variant has an optional single payload; constructed as `E.A`, `E.B(v)`; consumed by exhaustive `match`. |
| `opaque N = T` | nominal wrapper; only functions declared `trust(N)` may call `N.seal(x)`; anyone may call `N.raw(n)`. |
| `fn(T0, …) -> R` | first-class function value (direct function name as argument, indirect call). |
| `(T0, T1, …)` | tuple **return** types only (max arity **4**: `rax, rdx, r8, r9`): `-> (u64, u64)`, `return (a, b)`, `let (a: u64, b: u64) = f()`. A 5-tuple fails with `expected tuple(4), got tuple(5)`. |
| `Vec[T, N]` | Generic 256-bit AVX2 vector handle (e.g. `Vec[f32, 8]`, `Vec[u8, 32]`, `Vec[i64, 4]`) for `simd_*` intrinsics (`let v: Vec[u8, 32] = 0`). Legacy aliases (`u8x32`..`f64x4`) were removed in Stage 61. |
| `()` | Unit/void return type (`fn f() -> () { return }`). Cannot be bound as a value; `_ = f()` and statement position are allowed. |

**Parameter domains.** `x: T in lo..hi` is **half-open** (`lo <= x < hi`), matching `for i in lo..hi`; `x: T in lo..=hi` is **inclusive** (`lo <= x <= hi`). Empty half-open ranges such as `0..0` are rejected (`invalid_range`). Domains are assumed inside the function and checked as preconditions at every call site.

**Casts** are written `T(x)`. They are not uniform; this table was measured with `build/velvetc`:

| Expression | Behaviour |
|---|---|
| `u64(f64)`, `i64(f64)`, `f64(u64)`, `f64(i64)` | **bit reinterpretation** (no numeric conversion) |
| `u32(f32)`, `u64(f32)` | **bit reinterpretation** of the 32-bit pattern |
| `f32(u32)`, `f32(i32)`, `f32(i64)` | **numeric** conversion (`f32(u32(25)) == 25.0`) |
| `i32(f32)`, `i64(f32)` | **numeric** truncation (`i64(f32(-42.0)) == -42`) |
| `f32(f64)`, `f64(f32)` | numeric widen/narrow |
| `f64_from_i64(x)`, `f64_to_i64(x)` | numeric i64 ↔ f64 conversion |
| `f32_to_bits(x)`, `bits_to_f32(x)` | **bit reinterpretation** between `f32` and 32-bit IEEE-754 integer pattern |
| integer → integer | truncation / extension to the target width |

Use `bits_to_f32(x)` / `f32_to_bits(x)` to reinterpret between `u32` bits and `f32` without a memory round-trip.

## 5. Program Structure

```text
program   := { include | const | state | struct | enum | opaque | modifier | fn | law }
include   := 'include' STRING                                  // textual splice; "std/linux.vlv", "../x.vlv"
const     := 'const' NAME ':' (T | '[' T ';' N ']') '=' (expr | '??(' ... ')' | STRING | '[' lit, ... ']')
state     := 'state' NAME ':' '[' T ';' N ']'                  // zero-initialised global array
struct    := 'struct' NAME '{' field ':' T { ',' field ':' T } '}'   // value type if 1..4 fields; any count as arena record
enum      := 'enum' NAME '{' Variant [ '(' T ')' ] { ',' Variant [ '(' T ')' ] } '}'
opaque    := 'opaque' NAME '=' T
fn        := 'fn' NAME '(' params ')' { clause } '=' body
clause    := 'cap' '(' cap_name { ',' cap_name } ')' | 'with' Mod [ '(' args ')' ] { ',' Mod [ '(' args ')' ] }
           | 'trust' '(' NAME ')' | '->' T | '->' '(' T, ... ')'
           | 'requires' expr | 'ensures' expr | 'decreases' expr        // any order, repeatable
law       := 'law' NAME '(' params ')' { 'requires' expr } (':' | '=') expr   // ONE expression, no let
modifier  := 'modifier' NAME '(' params [ ';' params ] ')' [ 'cap' '(' 'io' ')' ] '->' T '=' body
           | 'modifier' NAME '(' params ')' '{' { 'ensures' expr
                                                 | 'law' NAME '(' params ')' { 'requires' expr } ':' expr
                                                 | 'witness' NAME '(' params ')' ':' expr } '}'
param     := NAME ':' T [ 'in' lo ('..' | '..=') hi ]
```

Scalar constants (e.g. `const K: u64 = 5` and compile-time hole synthesis `const K: u64 = ??(width[, hole, ninp], "<sexpr>")`) and array constants (`const A: [u8; 3] = "ok\n"`) are both accepted.

### 5.1 Functions and bodies

A body is a sequence of statements; the value of the last expression is the result. Statements:
`let x: T = e`, `x = e`, `a[i] = e`, `p.f = e`, `if c { … } else if c2 { … } else { … }`, `for`, `loop`,
`break`, `continue`, `return e` (or bare `return` in `-> ()`), `match`, `let name: [T; N]`, `_ = e`. `if` is an expression too
(`let m: u32 = if a > b { a } else { b }`); there is no `then`.

```vlv
fn clamp(x: u32 in 0..1000, hi: u32 in 0..1000) -> u32
    ensures result <= hi
=
    if x > hi { hi } else { x }

fn divmod(a: u64, b: u64 in 1..100) -> (u64, u64) =
    return (a / b, a % b)

law clamp_is_idempotent(x: u32 in 0..1000, hi: u32 in 0..1000):
    clamp(clamp(x, hi), hi) == clamp(x, hi)

fn main() cap(io) -> i64 =
    let (q, r) = divmod(17, 5)
    i64(clamp(u32(q * 10 + r), 100))
```

### 5.2 Loops

- `for i in lo..hi [max N] [with (v: T = init, …)] [invariant P] { … }` — half-open, bounded, allowed in pure
  functions. Loop-carried state for Wall-1 proofs is declared in `with (…)`; `invariant` is proved inductively.
- `loop { … }` with `break`/`continue` — unbounded, therefore only inside `cap(io)` functions
  (`REJECTED [wall2:capability_denied]` otherwise).

```vlv
fn triple_count(n: u32 in 0..1000) -> u32
    ensures result == n * 3
=
    for i in 0..n max 1000
        with (acc: u32 = 0)
        invariant acc == i * 3
    {
        acc = acc + 3
    }
    acc
```

```vlv
// expect: REJECTED [wall2:capability_denied]
fn count(n: u32) -> u32 =
    let i: u32 = 0
    loop {
        if i >= n { break }
        i = i + 1
    }
    i
```

### 5.3 Structs, enums, match, function values

```vlv
struct Point {
    x: u32,
    y: u32
}

enum OptionU32 {
    None,
    Some(u32)
}

fn shift(p: Point, dx: u32) -> Point
    requires p.x <= 1000 and dx <= 1000
    ensures result.x == p.x + dx and result.y == p.y
=
    Point { x: p.x + dx, y: p.y }

fn unwrap_or(o: OptionU32, d: u32 in 0..500) -> u32
    ensures result <= 500
=
    match o {
        OptionU32.None => d
        OptionU32.Some(v) => if v <= 500 { v } else { 500 }
    }

fn twice(x: u32) -> u32 =
    let r: u32.wrap = x + x
    r

fn apply(f: fn(u32) -> u32, x: u32) -> u32 = f(x)

fn main() cap(io) -> i64 =
    let p: Point = shift(Point { x: 1, y: 2 }, 3)
    i64(apply(twice, p.x) + unwrap_or(OptionU32.Some(7), 0))
```

A `match` that misses a variant is `ERROR [compile:non_exhaustive_match]`.

### 5.4 Slices, arrays, `state`, `include`

```vlv
include "std/linux.vlv"

const MSG: [u8; 3] = "ok\n"
state counter: [u64; 4]

fn first_or_zero(s: slice[u8]) -> u8 =
    if s.len > 0 { s[0] } else { 0 }

fn main() cap(io) -> i64 =
    let tmp: [u8; 16]
    tmp[0] = 7
    counter[0] = counter[0] + u64(tmp[0])
    let _w: i64 = sys_write_buf(1, MSG, 0, MSG.len)
    assert(counter[0] == 7)
    i64(first_or_zero("hi"))
```

`std/linux.vlv` provides the syscall wrappers (`sys_write_buf`, `sys_mmap_anon_rw`, `sys_fork`, `assert`, …),
`std/arena.vlv` the bounds-checked mmap arena accessors (`mmap_load_u8`, `mmap_store_u64`, `mmap_copy`, …; a
handle is a `state h: [u64; 2+]` holding `[base, len]`), and `std/simd.vlv` AVX2 helpers built on `simd_*`.

## 6. Expressions and Precedence

Operator precedence, loosest to tightest (from `binop_prec` in `vlv_frontend.vlv`, confirmed by running
compiled code): `or` < `and` < comparisons (`== != < <= > >=`) < `|` < `^` < `&` < `<< >>` < `+ -` < `* / %`,
with unary `not` and `-` binding tightest. So `x & 3 == 2` is `(x & 3) == 2` and `x << 1 + 1` is `x << 2`.

Comparisons do **not** chain. `0 <= x <= 100` is rejected at parse time with
`ERROR [syntax:chained_comparison]` (`ERR_CHAIN_CMP`, exit 2):

```vlv
// expect: ERROR [syntax:chained_comparison]
fn bad_bound(x: u32) -> u32
    requires 0 <= x <= 100
    ensures result <= 100
=
    x
```

Write `0 <= x and x <= 100`, or use a parameter domain `x: u32 in 0..100`.

Built-in calls (**87** non-`main` builtins in `BTA`/`BT0`/`BT1`/`BT2` + **40** `gpu_*` intrinsics in `match_gpu_bi`; plus casts and `slice`/`slice_raw`):

- **`BTA` (6 non-`main`):** `finite`, `is_nan`, `ptr_of`, `clz_u64`, `ctz_u64`, `simd_or`
- **`BT0` (22):** `f32_sqrt`, `f64_sqrt`, `simd_and`, `simd_end`, `simd_xor`, `sys_envp`, `sys_trap`, `bswap_u32`, `bswap_u64`, `cpu_pause`, `ffi_dlsym`, `fn_cb_ptr`, `simd_andn`, `simd_load`, `sys_rdtsc`, `crc32c_u64`, `f64_to_i64`, `ffi_dlopen`, `ffi_invoke`, `mul_hi_u64`, `popcnt_u64`, `simd_store`
- **`BT1` (30):** `imul_hi_i64`, `ptr_read_u8` (`-> u8`), `simd_add_u8`, `simd_sub_u8`, `sys_syscall`, `udiv128_u64`, `urem128_u64`, `cpu_has_simd`, `f64_from_i64`, `ptr_read_u16` (`-> u16`), `ptr_read_u32` (`-> u32`), `ptr_read_u64` (`-> u64`), `ptr_write_u8`, `simd_maddubs`, `simd_shl_u16`, `simd_shl_u32`, `simd_shr_u16`, `simd_shr_u32`, `f32_to_bits`, `bits_to_f32`, `simd_dpbusd`, `simd_add_f32`, `simd_sub_f32`, `simd_mul_f32`, `simd_max_f32`, `simd_fma_f32`, `simd_div_f32`, `simd_sign_i8`, `simd_add_i32`, `simd_sub_i32`
- **`BT2` (29):** `ptr_write_u16`, `ptr_write_u32`, `ptr_write_u64`, `simd_cmpeq_u8`, `simd_cmpgt_i8`, `simd_movemask`, `simd_splat_u8`, `simd_store_nt`, `sys_argv_copy`, `simd_splat_u64`, `simd_zext_u8x4`, `atomic_xadd_u64`, `simd_shuffle_u8`, `simd_zext_u8x16`, `aes128_enc_block`, `sys_clone_thread`, `atomic_cmpxchg_u64`, `simd_hsum_f32`, `simd_hsum_i32`, `simd_madd_i16`, `simd_load_128`, `simd_sqrt_f32`, `simd_splat_f32`, `simd_splat_i32`, `simd_bcast_f32`, `simd_merge_128`, `simd_load_f16x8`, `simd_cvt_i32_f32`, `simd_cvt_f32_i32`
- **GPU intrinsics (40 names in `match_gpu_bi`):** `gpu_tid_x/y/z`, `gpu_ctaid_x/y/z`, `gpu_ntid_x/y/z`,
  `gpu_nctaid_x/y/z`, `gpu_global_id`, `gpu_global_id_x/y/z`, `gpu_lane_id`, `gpu_warp_id`, `gpu_bar_sync`,
  `gpu_barrier`, `gpu_shfl_bfly_f32`, `gpu_shfl_bfly_u32`, `gpu_fma_f32`, `gpu_max_f32`, `gpu_min_f32`,
  `gpu_ex2_f32`, `gpu_rsqrt_f32`, `gpu_i32_to_f32`, `gpu_f32_to_i32`, `gpu_dp4a_s32`, `gpu_f16_to_f32`,
  `gpu_load_f32`, `gpu_store_f32`, `gpu_smem_ptr`, `gpu_smem_load_f32`, `gpu_smem_store_f32`,
  `gpu_smem_load_u32`, `gpu_smem_store_u32`, `gpu_atomic_add_f32`, `gpu_atomic_add_u32`.

There are no `min`, `max`, `abs`, `sqrt`, `sin`, `cos`, `exp`, `log`, `ceil`, `floor`, `trunc`, `nearest`, `popcnt`, `clz`, `ctz`, `rotl`, `rotr` builtins.

## 7. Wall 1: Contracts, Laws, Termination

Every **pure** function (no `cap(io)`) is lowered to Math-IR and every obligation is sent to `prove-cli`:
checked arithmetic, division by zero, shift amount, bounds, call-site `requires` and parameter domains,
`ensures` (`result` names the return value), loop `invariant`, and `decreases` for recursion. A failure prints the
obligation and a concrete witness:

```vlv
// expect: "disproved","witness":{"values":{"x":4294967295}}
fn inc(x: u32) -> u32 = x + 1
```

**`law`** states a universally quantified property over its parameters (restricted by their domains and by
`requires` clauses written **before** the `:`). The body is a single expression; `let` and a `requires` after
the colon are syntax errors.

```vlv
fn double(x: u32 in 0..1000) -> u32 = x * 2

law double_monotone(a: u32 in 0..1000, b: u32 in 0..1000)
    requires a <= b
    : double(a) <= double(b)

law double_of_zero():
    double(0) == 0
```

```vlv
// expect: ERROR [syntax:unexpected_token]
fn double(x: u32 in 0..1000) -> u32 = x * 2

law not_allowed(x: u32 in 0..1000):
    let y: u32 = double(x)
    y >= x
```

There is no `forbid`; write `law name(...): not (<bad state>)`.

**Termination.** Recursive functions need `decreases <expr>`; every recursive call is checked to decrease it.

```vlv
fn count_down(n: u64 in 0..1000) -> u64
    ensures result == n
    decreases n
=
    if n == 0 { 0 } else { 1 + count_down(n - 1) }
```

The `ensures` is what makes `1 + count_down(n - 1)` provably overflow-free: the recursive call's result is known
only through the callee's contract. Without it the addition is `disproved`.

```vlv
// expect: "disproved","witness":{"values":{"n":1}}
fn spin(n: u64 in 0..1000) -> u64
    ensures result == 0
    decreases n
=
    if n == 0 { 0 } else { spin(n) }
```

### 7.1 Modifiers (`with`)

A modifier either wraps the body (`proceed(...)` calls the wrapped function) or attaches proof obligations
(`ensures`, `law`, `witness`) without emitting code. Built-in modifiers: `with Inline`, `with Summary`.

```vlv
modifier Clamp100(x: u32) -> u32 =
    let v: u32 = proceed(x)
    if v > 100 { 100 } else { v }

modifier Idempotent() {
    law idem(a: u64): proceed(a, a) == a
}

fn score(x: u32 in 0..1000) with Clamp100 -> u32
    ensures result <= 100
=
    x * 2

fn max_u64(a: u64, b: u64) with Idempotent -> u64 =
    if a > b { a } else { b }
```

A `witness name(params): P` inside a modifier is an existential check: the prover must find an input where `P`
holds (emitted with `"status":"witness_found"` and witness values; this is the expected outcome for witnesses).

### 7.2 Scoped / Overlay Modifiers and `std/observe.vlv`

Any built-in (`Inline`, `Summary`, `Checked`) or user-defined `modifier` can be applied
at top level (or from a separate zero-edit overlay file that `include`s the root source) using `with <Mod> on <scope>`:

- `on project` (default when `on` is omitted) — every matching non-internal function in the program
- `on file` — only functions defined in the same source file (uses `//#file` markers emitted by `velvetc`)
- `on callees_of(<fn>)` — functions transitively reachable from `<fn>` via direct calls
- `on where <pred>` — boolean predicate over `pure`, `secret`, `cap(io)`, `cap(thermo)`, `name_prefix("...")`, `not`, `and`, `or`, `(...)`

Ordinary user-defined modifiers forward all wrapped arguments automatically when written with `proceed()`:
pure modifiers stay pure (and are proved by Wall 1), while stateful modifiers declare `cap(io)` explicitly
(no hidden side-effect escape hatch inside pure functions).

```vlv
state io_calls: [u64; 1]

modifier CountCalls() cap(io) =
    io_calls[0] = io_calls[0] + 1
    proceed()

with CountCalls on where cap(io) and not secret
```

Declarative telemetry, cycle timing, and ring-buffer flight recording live in `std/observe.vlv` using regular
`modifier` + `with` + `proceed` (`ObserveCount1U64`, `ObserveTime1U64`, `ObserveRing2U64`, `obs_dump_json`).
The legacy compiler-intrinsic `with Observe(...)` hook and `OBSV` emitter were removed in Stage 56.

## 8. Wall 2: Capabilities

Functions are pure by default. Capabilities are tracked as a **named bitmask** (e.g. `cap(io)`, `cap(thermo)`): empty `cap()` and unknown capability names are rejected, and a caller must hold a superset of every callee's capability mask. Syscalls (`sys_syscall`), `ptr_read_*`/`ptr_write_*`, `loop`, atomics, writes to `state`, and calls to `cap(io)` functions require `cap(io)` on the caller. A program with an effectful `main` must be compiled with `--allow-cap`.

`cap` is a reserved keyword and cannot be used as a parameter, variable, or struct field name (use e.g. `capacity`).

## 9. Wall 2: Constant Time (`.secret`) and `opaque`

`.secret` values may not influence branches, `/`, `%`, shift amounts, calls to non-secret functions, or public
`state` stores:

```vlv
fn ct_xor(a: u64.secret, b: u64.secret) -> u64.secret = a ^ b
```

```vlv
// expect: REJECTED [wall2:constant_time_violation]
fn leaky_max(a: u64.secret, b: u64.secret) -> u64.secret =
    if a > b { a } else { b }
```

```vlv
opaque Token = u64

fn mint(x: u64) trust(Token) -> Token = Token.seal(x)

fn peek(t: Token) -> u64 = Token.raw(t)
```

```vlv
// expect: ERROR [compile:opaque_seal_violation]
opaque Token = u64

fn forge(x: u64) -> Token = Token.seal(x)
```

## 10. Backends

- **x86-64 (`linux-x64`, default):** static ELF64, no libc, `_start` → `main`; `main`'s `i64` result is the process exit code. Supports `--cert` and `--superopt`.
- **WebAssembly (`--wasm` / `--target wasm`):** `velvetc --wasm prog.vlv -o prog.wasm`. `--superopt` is ignored with a stderr warning on `wasm`.
- **Other native targets:** `--target win64`, `--target linux-arm64`, `--target macos-arm64` (without `--cert`).
- **SPIR-V:** `gpu/backends/vlv_spirv_backend.vlv` is a library used by `velvet_term` (Vulkan), not a `velvetc` flag.

## 11. Known Pitfalls (verified 2026-12-20)

These are current compiler behaviours. They are documented here so that nobody relies on a "proved" that does
not mean what it seems to mean.

1. **Chained comparisons are now rejected** with `ERROR [syntax:chained_comparison]` (`ERR_CHAIN_CMP`, exit 2).
   (Earlier builds parsed `0 <= x <= 100` as `(0 <= x) <= 100`; write `0 <= x and x <= 100` or `x: u32 in 0..100`.)
2. **Asymmetric float casts** (see §4).
3. **`--allow-cap` skips unlowerable pure contracts silently.** Example: `fn narrow(x: u64) -> u32 ensures
   result == 5 = u32(x & 7)` is `ERROR [wall1:unsupported_pure_construct]` without `--allow-cap` but admitted
   with rc 0 and no obligation with it. Validate contracts in a file that does not need `--allow-cap`.
4. **`ensures` on a `cap(io)` function is never checked** (no obligation is emitted).
5. **`continue` inside a `loop` that is the first label-allocating construct of its function** is rejected
   with `ERROR [syntax:continue_outside_loop]`. A preceding `if` or `for` in the same function makes the same
   code compile and run correctly (label id 0 is used as the "no enclosing loop" sentinel).
6. **Untyped negative literals in a `u32` context:** `law l(x: u32 in 0..10): -1 < 0` is `disproved`; write
   `i32(-1) < 0`.
7. **No runtime bounds checks; Wall 1 proves only pure reads.** In a pure function `s[i]` / `a[i]` *reads*
   are proved in-bounds (`fn get(s: slice[u64], i: u64) -> u64 = s[i]` is `disproved` with `s_len = 0`).
   Element *stores* in pure code (e.g. into a `buf`) are `ERROR [wall1:unsupported_pure_construct]`, and
   `--allow-cap` admits them silently (item 3). In `cap(io)` code neither reads nor stores are checked: storing
   index 7 into a 5-element `state` array overwrote the next `state` array, and reading index 9 of a 5-element
   slice returned the neighbour's value (measured 2026-12-20). Guard indices yourself in effectful code.
8. Bit-twiddling equalities (`(x & 1) == 1 or (x & 1) == 0`, `x << 2 == x * 4`) often come back `unknown`. The
   pure-Velvet prover is incomplete there, and Wall 1 rejects `unknown` like `disproved`.

### 11.1 Language / ABI Limits & Ergonomics

Summary of practical limits and syntax rules (cross-referencing §3, §4, §8, and items above):

| Rule | Detail |
|---|---|
| **Max tuple return arity = 4** | Returned in `rax, rdx, r8, r9`. A 5-tuple fails with `ERROR [compile:type_mismatch] (expected tuple(4), got tuple(5))`. |
| **Reserved keyword `cap`** | Cannot be used as a parameter, variable, or struct field name (`ERROR [syntax:reserved_keyword]`; use e.g. `capacity`). |
| **No unary `~`** | Removed in Stage 56; use `^ mask` (e.g., `0xFF ^ 0x40`). |
| **No `&&`, `||`, `!`** | Use `and`, `or`, `not` (§3). |
| **Typed tuple destructuring** | Write explicit types: `let (a: u64, b: u64) = f()`. Note that `tuple_let` is not lowered in pure Wall-1 functions (`ERROR [wall1:unsupported_pure_construct]`). |
| **No bare-array → `slice[T]`** | Wrap arrays explicitly with `slice(arr)` (or `slice(arr, off, n)`). |
| **Unified `let` stack arrays** | `buf` and `ERR_BUF_REC` were removed in Stage 61. Local `let x: [T; N]` arrays live on the stack (recursion-safe, capped at 48 KiB/fn; use `state` for larger static `.bss` arrays). |
| **Avoid `continue` first in a loop** | See pitfall #5 above (`ERROR [syntax:continue_outside_loop]`). |
| **`--export-lean` witnesses** | Modifier `witness` obligations are emitted as `-- witness obligation witness_...` comments only; validity theorems are checked by Lean via `bv_decide`. |
| **`prove-cli` S-expr input syntax** | `superopt`/`egraph`/`reversible`/`verify-inverse`/`ct`/`synth` require `w=<8|16|32|64>` (not `width=32`, which returns `unknown_directive`) and S-expr ops `add sub mul and or xor not neg shl lshr ashr eq ne ult ule slt sle ite` (not SMT-LIB2 `bvxor`, which returns `unknown_op`). Current `prove-cli` accepts both decimal and `0x`/`0X` hex literals (pre-Stage 36 builds accepted decimal only; see `prove-cli --help`). |

## 12. Not Implemented (v0.1 Draft Features)

None of the following is accepted by `build/velvetc` (each was tried; the error is shown):

| v0.1 draft feature | Current status |
|---|---|
| `def f(...) = ...` | `ERROR [syntax:unexpected_token]`. Use `fn`. |
| `type Norm = u64 where …`, `Span.where(...)` | syntax error. Use parameter domains, `requires`/`ensures`, `struct`, `opaque`. |
| `if c then a else b` | syntax error. Use `if c { a } else { b }`. |
| `u65`..`u512`, `i65`..`i512`, `u128` | `ERROR [compile:unknown_type]`. Widths are 1..64. Wide arithmetic: `mul_hi_u64`, `udiv128_u64`, `urem128_u64`. |
| `.sat`, `.finite`, `.in(lo..hi)`, `.soa` | `.sat` is `ERROR [syntax:unknown_type_qualifier]`, the others are syntax errors. Only `.wrap` and `.secret` exist. |
| `=>` (implies), chained comparisons | `=>` is lexed for `match` arms (not logical implication; write `not a or b`). Chained comparisons are rejected with `ERROR [syntax:chained_comparison]` (`ERR_CHAIN_CMP`). |
| `min max abs sqrt ceil floor trunc nearest sin cos exp log sin.exact sin.fast popcnt clz ctz rotl rotr` | `ERROR [compile:undefined_function]` (`max` is a keyword). Use `f32_sqrt`/`f64_sqrt`, `popcnt_u64`, `clz_u64`, `ctz_u64`, or write them in Velvet. |
| `enum E = \| A { … } \| B` | syntax error. Use `enum E { A, B(T) }` (one payload per variant). |
| `forbid`, `security`, `perf`, `budget` | `ERROR [syntax:unexpected_token]` (`budget`: `ERROR [compile:undefined_identifier]`). Use `law … : not (…)`. There are no op/IR/GPU budgets. |
| `map`, `reduce` (WGSL kernels) | not implemented (the declarations make the file fail to compile). GPU work in this repo is hand-written SPIR-V/Vulkan (`velvet_term`). |
| `profile`, `target`, `table`, `Seq<T, max N>`, `Bytes<max N>` | `ERROR [syntax:unexpected_token]`. |
| `use <lemma>`, VelvetDB hash pinning, `VELVET29` certificates, O(1) remixing | not implemented in `velvetc`. Code reuse is textual `include`. `--axioms`, `--export-smt2` and `--export-lean` are the existing proof-export paths. |
| Transcendental functions and proofs (`sin`, `exp`, …) | not implemented. Both **`f64` and `f32`** arithmetic and mixed float + integer/`bool` signatures pass Wall-1 (`TyKind.F64 = 7`, `TyKind.F32 = 8`), `vlv_x86_tv` (scalar SSE/SSE2 `movq`/`movd`/`addsd`/`subsd`/`mulsd`/`divsd`/`sqrtsd`/`ucomisd`/`addss`/`subss`/`mulss`/`divss`/`sqrtss`/`ucomiss`/`jp`/`jnp` + NaN-reflexive `bor`/`band` equivalence), and `velvetc --cert` + `--emit-so` (`.so`/`.dll`/`.dylib`); `eq(a, a)` alone stays honestly `disproved` at `a = NaN`. Cross-width `f32`/`f64` mixing and `f32_from_i64`/`f64_from_i64` in Wall-1 remain fail-closed (pitfall §11.3). |
| Superoptimizer, `< 1 ms` Wasm compile, `1M LOC` speed targets | `--superopt` is implemented for `linux-x64` (`vlv_x86_backend`); `< 1 ms` Wasm compile and `1M LOC` targets are not measured in this repo. |

## 13. Unified Certified Interop (`velvetc` Stage 46–49)

All four verified polyglot interop modes ship as first-class `velvetc` flags backed by sibling tools resolved via `/proc/self/exe` (zero C/Python/gcc/ld required):

| Flag | Sibling Tool | Output Bundle |
|---|---|---|
| `velvetc --emit-so <in.vlv> -o <lib.{so,dll,dylib}>` | `velvet-interop export-cabi` | Auto-selected by suffix: Linux x86-64 ELF64 `ET_DYN` `.so` (SysV args 7–8 stack forwarding + narrow-int/bool ext thunks), Windows x86-64 `PE32+` `.dll` (sorted `.edata`, 0 imports, `NX_COMPAT`, narrow-int/bool ext thunks incl. stack args 5–8), or macOS arm64 `MH_DYLIB` `.dylib` (AAPCS64 scalar `x0..x7 / s0..s7 / d0..d7 -> x0 / s0 / d0` + narrow-int/bool ext thunks in `__TEXT,__vlv_aapcs`, ad-hoc SHA-256 `LC_CODE_SIGNATURE`); plus `.h`, `.py` (`ctypes`), `.rs` (`extern "C"`, 0-warning clean), `.d.ts` (WASM), `.vcert`, `.lean`, zero-import `.wasm`, and `.manifest.json`. |
| `velvetc --cert-import <foreign.elf> --spec <spec.vlv> -o <prefix>` | `velvet-interop cert-import` | Fail-closed 5-gate verification (`velvet-cert verify 1` + `vlv_frontend 2` + `velvet-cert tv` + `prove-cli` + `--export-lean`) → `<prefix>.vimp`, `<prefix>_import.vlv`, `<prefix>.lean`. Normalizes foreign ELF64 (`ET_EXEC`, `ET_DYN` incl. stripped `.so` via `SHT_DYNSYM`, `ET_REL` `.o` with unresolved-`SHT_RELA` rejection) from real `gcc -O2`, `rustc -O`, and `zig 0.17.0` compilers (supporting `endbr64`, `66 90`, `cmovcc`, frame-pointerless pure leaves, and `pop rbp; ret`). |
| `velvetc --lift-wasm <in.wasm> -o <out.vlv>` | `velvet-interop lift-wasm` | Wall-2 zero-import gate + structured stack / Velvet CFG-dispatch lifter → `<out.vlv>` + `<out>.vwasm.json` |
| `velvetc --import-c-header <in.h> -o <out.vlv>` | `velvet-interop import-c-header` | Pure-Velvet C header parser → typed `ffi_invoke` Velvet stubs + `trust` boundary notes + `.chdr.json` |

Linux runtime dynamic linking (`PT_INTERP` `/lib64/ld-linux-x86-64.so.2` + `PT_DYNAMIC` `DT_NEEDED: [libc.so.6]`, `BIND_NOW`, `SYMTAB`, `STRTAB`, `HASH`, `RELA`) is emitted automatically by `pack_elf64_dyn_v4` whenever a program uses `ffi_dlopen`, `ffi_dlsym`, `ffi_invoke`, or `fn_cb_ptr` (e.g., loading `libc.so.6` or exported Velvet `.so` libraries at runtime).

Shared pure-Velvet cryptographic hashing lives in `std/sha256.vlv` (single FIPS 180-4 implementation with KAT self-test).
Declarative telemetry/timing/ring-buffer observation lives in `std/observe.vlv` via regular `modifier` + `with` + `proceed` (`ObserveCount1U64`, `ObserveTime1U64`, `ObserveRing2U64`, no bespoke compiler primitive).
Pure-Velvet wide/checked arithmetic lives in `std/wide.vlv` (`i128_*`, `i64_{add,sub,mul}_chk`, `I64_MAX`/`I64_MIN`).
NUL-terminated C-string helpers live in `std/fmt.vlv` (`fmt_cstr`/`fmt_cstr_max`) and `std/bytes.vlv` (`cstr_len`/`cstr_eq`).
Stage 54 ergonomics: labeled `break 'lbl` / `continue 'lbl` (`'lbl: loop` / `'lbl: for`), tuple spread/forwarding on `return` (`return (tag, ..helper(x))`), and opt-in `--warn-unused` (`WARNING [unused:state_never_read]`, `WARNING [unused:discarded_return]`).
Runtime-body modifier wrappers (`with ClampMaxU32(50)`) export cleanly to both `--export-lean` and `--export-smt2` (Stage 45) using topological `_vlv_f__int_<id>` definitions.
