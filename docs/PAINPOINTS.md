# Velvet Language & Toolchain Pain Points

Running log of concrete compiler, prover, stdlib, and diagnostic pain points discovered while building real pure-Velvet applications (`apps/vgit/`, `apps/vgitdb/`). Every item includes an observed repro against `velvetc stage70` (`512c944`), updated 2026-12-25 with fixes and 6/6 bit-identical bootstrap results.

> **How to use this doc:** Each entry tracks status (`open` / `fixed`), severity, exact minimal repro, observed error/output, impact, and current workaround.

---

## Summary Table

| ID | Status | Severity | Area | Summary |
|---|---|---|---|---|
| PP-01 | `fixed` | **High** | Wall 1 / `vlv_frontend` | `witness` now enters typed scalar mode (`fn_is_forbid == 2 or 3`) and runs `check_contract_idents`; mixed `u32`/`u64` repros pass (`RC=0`) |
| PP-02 | `fixed` | **Medium** | Prover (`prove-cli`) | Bitmask `(n+63)&~63`, div/mul `((n+63)/64)*64`, `let r=n&63; if r==0 {n} else {n+(64-r)}`, inline `(b&63)`, and caller `64+pack_align64(body_len)` all prove (`RC=0`) |
| PP-03 | `not-a-bug` (edge fixed) | **Low** | Diagnostics (`vlv_frontend`) | False alarm (`vgitdb.vlv` is 1,630 lines; `let payload` is at line 1470); also bumped `emit_err_loc` basename cap `256` → `2048` B to match `emit_file_marker` |
| PP-04 | `fixed` | **Low** | Syntax / Codegen | Dynamic per-array stack alignment `.align(N)` (power of 2 in `1..=64`) implemented via padded frame allocation + runtime alignment into a hidden local handle slot (zero verifier/TV changes; `PP04_RC=0`, `velvet-cert verify 0: VERIFIED [x86_64:ok]`); invalid `N` emits `ERROR [syntax:invalid_stack_align]` |
| PP-05 | `fixed` | **Low** | Builtin typing | `ptr_read_u8`/`u16`/`u32` now return `u8`/`u16`/`u32` in `chk_infer_expr_ty` (implicit widening keeps existing `u64` callers compiling cleanly) |
| PP-06 | `by-design` | **Low** | ABI / Ergonomics | Max tuple return arity is 4 (`rax, rdx, r8, r9`, hardcoded in `fn_ret_tys`, parser, checker, `lts_flatten_tuple`) |
| PP-07 | `fixed` | **Low** | Wall 1 / Tooling | `prove-cli verify-cert` now emits `"reason":"text_bound_requires_elf"` + `"hint":"pass <elf>..."` for `reject_code: 14` |
| PP-08 | `partial` | **Low** | Tooling / `std` | Upgraded `db_core/merkle.vlv` to FIPS 180-4 SHA-256 (`std/sha256.vlv`, domain-separated `0x00`/`0x01`, 32-byte `tree_sha` + LE `u64` prefix `tree`; 9 proved) and `db_core/wal.vlv` to `VWA5` hardware SSE4.2 CRC32C with legacy `VWA4` read compatibility (14 proved); fixed Phase-1 `.bss` sizing (`mmap` backing) remains |
| PP-09 | `by-design` | **Info** | Wall 1 / Spec (§11.3) | `--allow-cap` already fails closed for explicit contracts on non-state-touching pure fns; only contract-free or state-touching fns are skipped |
| PP-10 | `fixed` | **Info** | Spec (§12) | Optional hash-pinned `include "path.vlv" sha256 "<64-hex>"` implemented in `velvetc/velvetc.vlv` using built-in FIPS 180-4 SHA-256 (fails closed with `include_hash_mismatch` / `bad_include_hash`, verified even on duplicate includes; backward-compatible with plain `include`) |
| PP-33 | `fixed` | **High** | Wall 1 / `vlv_frontend` | Global `state` array name no longer shadows pure `fn` parameter during Wall-1 lowering (`lookup_math_var_ty_meta(cfid, vt)` checked before `lookup_state`/`lookup_const`) — hit independently in `adoptuj`, `faktury`, and `achtruhlarstvi` |
| PP-34 | `fixed` | **Medium** | Wall 1 / `vlv_frontend` | Early `return (e0, ...)` inside `if` in tuple-returning pure `fn` (with explicit `return` or bare trailing tuple literal) now lowers element-wise in `stmts_to_pure_expr` and proves (`clamp_rng`: `PP34_BARE_RC=11`) |
| PP-35 | `fixed` | **Medium** | Prover (`prove-cli`) | Fixed constant-divisor ceiling-coeff bounds (`vat21`, `gross121`, `club90`, incl. `let result = ...`), nonlinear `let` in `bulk_ml - used <= bulk_ml` (`sub_let`), ceiling div `r == 0 ? q : q + 1` (`ceil18`), unsigned Euclidean identity `(bulk / unit) * unit + (bulk % unit) == bulk` (`euclid`), callee `ensures` reuse (`filomenka`), and 4-var injectivity (`RC=0`) |
| PP-36 | `fixed` | **Medium** | Wall 1 / `vlv_frontend` | Bumped recursion depth caps `32 → 128` in `slice_expr_len_ast_rec` & `jx_infer_d` and `sp` cap `500 → 4000` in `expr_is_math_ok` `nk == 6`; 33-branch `if/else if -> slice[u8]` proves (`paths: 41`, `PP36_RC=3`) |
| PP-37 | `fixed` | **Low** | Syntax / `vlv_frontend` | Added `op = 125` tuple destructuring `let (a, b, ...)[: (T0, T1, ...)] = rhs` inside `if/else` expression arms + `nk == 50` scope propagation in `op_check_expr`, `lt_check_expr`, `lt_check_tuple_ret`, and `warn_walk_expr` (`PP37_RC=7`) |
| PP-38 | `fixed` | **Low** | Syntax / `vlv_frontend` | Local `let lb: [u8; 9] = "127.0.0.1"` now initializes the stack `[u8; N]` array with decoded string bytes (rewinding `.rodata`, failing closed if `len > N` or `> 256`; verified in `test_painpoints_regression.vlv` 33/33) |
| PP-39 | `mitigated` | **Low** | Syntax / `vlv_frontend` | Scalar `state inv_count: u64 = 0` now emits explicit `ERROR [syntax:scalar_state_unsupported] \`state\` variables must be arrays; use \`state x: [T; 1]\`` at the exact line |
| PP-40 | `fixed` | **Low** | Syntax / `vlv_frontend` | Postfix `.len` / `.field` on call returns (`pick(1).len`, `get_pos(10).y`, pure `pick(1).len + 1`) lowered via `synth_alloc_tok_hi` (`PP40A_RC=11`, `PP40B_RC=17`, `PP40C_RC=12`) |
| PP-41 | `fixed` | **Low** | Wall 1 / `vlv_frontend` | Bumped `jw_kind`/`jw_a`/`jw_fid` `[_; 512] → [_; 4096]`, `steps` `512 → 4096`, and `sp` caps `500/496/490 → 4000` in `expr_is_math_ok` |
| PP-42 | `mitigated` | **High** | Typechecker / `vlv_frontend` | Tuple return containing `slice[T]` now fails closed at parse time with `ERROR [compile:unsupported_tuple_slice]` (tuple ABI is 1 reg/elem); fat-tuple ABI remains future work |
| PP-43 | `fixed` | **High** | Const / `.rodata` / `vlv_frontend` | `const X: slice[u8] = "..."` is now a real `(ptr, len)` slice (`cn_scalar == 4` + `cn_str_tok`, rewritten to `ast_kind = 35` string literal; `PP_GREET.len == 12` and `take_slice_len(PP_GREET) == 12` verified); non-`u8` `const : slice[T]` still fails closed with `syntax:unsupported_const_slice` |
| PP-44 | `fixed` | **Low** | Wall 1 / Ergonomics | Under `--allow-cap`, unrefined non-abstract `with Inline` helpers with no explicit contract/refinement skip standalone Wall-1 obligation (still inlined & verified in pure callers, still rejected without `--allow-cap`, refined `with Inline` still checked) |
| PP-45 | `fixed` | **Low** | Tooling / `std` | Added `sys_accept_peer(fd, addr_ptr, addrlen_ptr)` and `sys_file_mode(fd)` (`st_mode`) in `std/linux.vlv`, and documented `synth -` header syntax (`w= hole= ninp= (eq ...)`) in `prove-cli --help` |
| PP-102 | `fixed` | **CRITICAL** | Codegen / AVX2 (`vlv_frontend`, `velvet-be`) | Fixed `BI_SIMD_SUB_I32` vs `BI_SIMD_STORE_128` collision on VIR4 op `179` `sub == 44` (`BI_SIMD_STORE_128` moved to `sub == 45`; `simd_sub_i32` now emits `vpsubd`, fixing `test_stage20_simd_llm` SIGSEGV) |
| PP-103 | `fixed` | **CRITICAL** | `--cert` / `x86_tv` (`velvet-cert`, `prove-cli`) | Routed pure `__tv_*` DAG-sharing lets into `jlet_expr`, added topological CFG diamond merging + `sete`/`imul` lifting + cross-width/guarded-sub equivalences (`vtime_hlc_core`, `vpic_core`, `vdns_core`, `vft_core`, `vobs_pure`, `vgit_dag_pure` all `CERTIFIED`, 0 false `disproved`) |
| PP-104 | `fixed` | **High** | Backend / SIMD / Atomics / `std` / Lean | CFG live-web regalloc (`-20,887` spills `-22.0%` on toolchain, `1.20x` `vsearch_hnsw_int8`), 16-bit YMM pin masks + scalar-FP YMM0/1 saves, `simd_mullo_i32`/`i16` + `simd_hmax_f32`, Linux x64 fences + acquire/release/ptr atomics, `sys_mprotect`/`sys_lseek`/`std/math64`/`fmt_f64`/`std/sha1`/`std/base64`, Lean 4.16 `_vlv_bv_solve` (`26/26`, `2,460` thms, 0 timeouts) |
| PP-105 | `fixed` | **High** | Prover (`prover_solver.vlv`) | Fixed `eq_frame[0]` leak into `abs_check_pred_nosplit_impl` causing mutual recursion / `split_budget_exhausted` on `vos_sched_core` (`406/406` `apps/**/*.vlv` entry points compile `rc=0`) |
| PP-106 | `fixed` | **Low** | `apps/` / `std/linux.vlv` | Deduplicated `DT_*`/`S_IF*` and `PROT_*`/`SEEK_*`/`sys_mprotect`/`sys_lseek` across `apps/vbench/{vdev_diag,velvet_build}.vlv` and `apps/vlang/vexpr_jit_vm.vlv` after `std/linux.vlv` promotion |
| PP-107 | `fixed` | **Low-Medium** | Wall 1 / `--cert` (`vlv_frontend`, `velvet-cert`) | Float-field `struct`s (`f32`/`f64`, 1..4 fields) now work in pure Wall-1 functions, `--cert` (`x86_tv` NaN-aware + summary-call args), and `--export-lean` (fail-closed in `--export-smt2`) |

---

## Detailed Entries

### PP-01 — `witness` rejects calls to pure functions with mixed `u32`/`u64` widths
- **Status:** `fixed` (2026-12-25)
- **Severity:** High (breaks idiomatic anti-vacuity witnesses on mixed-width pure code)
- **Area:** Wall 1 lowering (`vlv_frontend`)
- **Found in:** `apps/vgitdb/vgitdb_core.vlv` (`sb_pick_slot`, `idx_needs_grow`, `ref_cas_ok`)
- **Command:** `build/velvetc --check --no-cache -`
- **Minimal failing repro:**
  ```vlv
  fn f4(a: u32 in 0..=1, b: u64, c: u32 in 0..=1, d: u64) -> u32 =
      if a == 1 and c == 1 { if d > b { 1 } else { 0 } } else { 2 }
  modifier M() {
      witness w(x: u64, y: u64): f4(1, x, 1, y) == 1
  }
  fn g(x: u64, y: u64) with M -> u32 = f4(1, x, 1, y)
  ```
- **Observed:**
  ```text
  ERROR [wall1:unsupported_pure_construct] at line 4:32 (ast_kind=7: call)
    |     witness w(x: u64, y: u64): f4(1, x, 1, y) == 1
    |                                ^
  RC=2
  ```
  Also reproduced with `fn idx_needs_grow(count: u64 in 0..=..., cap_pow2: u64 in 8..=...) -> u32` inside `witness can_trigger_grow(cnt: u64 in 0..=1024): proceed(cnt) == 1`.
- **Minimal passing variant:** changing `b`/`d` to `u32` (uniform `u32` params & return) passes with `RC=0` and `{"status":"disproved","witness":{"values":{"x":0,"y":1}}}`.
- **Expected:** `witness` lowering should handle mixed `u32`/`u64` parameter and return widths just as `law` and `ensures` do (or report a specific width-mismatch diagnostic instead of generic `unsupported_pure_construct`).
- **Root cause (investigated 2026-12-25):**
  - `velvetc/vlv_frontend_core.vlv:8903` assigns `fn_is_forbid[fid] = 2` for `law` and `3` for `witness`.
  - `fn_mixed_scalar` (`vlv_frontend_core.vlv:21456-21457`) only allows `fn_is_forbid[fid] == 2` and returns `0` for `witness` (`3`).
  - With `fn_typed_mode(g[33]) == 0`, `expr_is_math_ok` (`vlv_frontend_core.vlv:21910`) rejects calls whose return type differs from `ety` (`f4 -> u32` inside `witness(x: u64, y: u64)`), and `fn_is_math_ok_ex` (`vlv_frontend_core.vlv:22019-22026`) rejects mixed-width `witness` params.
  - Verified: changing only `f4`'s return type to `u64` (keeping mixed `a: u32, b: u64, c: u32, d: u64`) passes with `EXIT=0` and `{"status":"disproved","witness":{"values":{"x":0,"y":1}}}`.
- **Workaround:** Force uniform `u64` (or uniform `u32`) across params + return of any pure function referenced by a `witness`.
- **Fix (2026-12-25):** Enabled `fn_is_forbid[fid] == 3` (`witness`) alongside `2` (`law`) in `fn_mixed_scalar` and `check_contract_idents` (`velvetc/vlv_frontend_core.vlv`). Both the original repro and mixed-width `witness` params now pass with `RC=0` and exact counterexamples.

---

### PP-02 — Prover abstains (`unknown`) on standard 64-byte alignment expressions
- **Status:** `fixed` (2026-12-25)
- **Severity:** Medium (forces awkward workarounds on the most common systems-programming idiom)
- **Area:** Prover (`prover/` / `prove-cli`)
- **Found in:** `apps/vgitdb/vgitdb_core.vlv` (`pack_align64`, `pack_rec_size`)
- **Failing forms (both returned `{"status":"unknown","abstention":{"code":"unproved","msg":"3"}}`):**
  1. Bitmask form:
     ```vlv
     fn pack_align64(n: u64 in 0..=0x0000_0100_0000_0000) -> u64
         ensures result >= n
         ensures (result & 63) == 0
         ensures result <= 0x0000_0100_0000_0040
     =
         (n + 63) & 0xFFFF_FFFF_FFFF_FFC0
     ```
  2. Div/mul form:
     ```vlv
     fn pack_align64(n: u64 in 0..=0x0000_0100_0000_0000) -> u64
         ensures result >= n
         ensures result <= n + 63
     =
         ((n + 63) / 64) * 64
     ```
  3. Caller summary form: `pack_rec_size` calling `64 + pack_align64(body_len)` also abstained even after `pack_align64` proved.
- **Passing workaround:**
  ```vlv
  let r: u64 = n & 63
  if r == 0 { n } else { n + (64 - r) }
  ```
  (and inlined directly into `pack_rec_size`).
- **Expected:** Solver should recognize power-of-2 alignment mask `(x & ~63)` clearing low 6 bits and `(x + 63) & ~63` bounding `x <= r <= x + 63`, plus propagate `pack_align64`'s `ensures` cleanly to callers.
- **Root cause (investigated 2026-12-25):** Individual assertions isolated cleanly:
  1. `(n + 63) & ~63`: `(result & 63) == 0`, `result <= n + 63`, `result <= 0x...40` all **prove**; only `result >= n` abstains (missing `(x & ~k) >= x - k` lower bound).
  2. `((n + 63) / 64) * 64`: `(result & 63) == 0` **proves**; `result >= n` and `result <= n + 63` both abstain (solver has `a - (a / d) * d in [0, d - 1]` at `prover/prover_solver.vlv:2150-2180` and `eq_rem_sub_div_mul_match` at line `3131`, but lacks `x - (d - 1) <= (x / d) * d <= x` in the linearizer/interval solver).
  3. Workaround `let r = n & 63; if r == 0 { n } else { n + (64 - r) }`: `result >= n` and `result <= n + 63` **prove**; `(result & 63) == 0` abstains (congruence `r ≡ n (mod 64)` not tracked through `let r = n & 63`).
  4. Caller `pack_rec_size` calling `64 + pack_align64(body_len)`: frontend inlines `pack_align64` **without** `let`-sharing, duplicating `(body_len & 63)` twice in the `else` branch. Confirmed directly: with `let r = b & 63` it **proves** (`paths: 3`); without `let` (even with no `64 +`) it abstains (`unknown`, `msg: "3"`).
- **Fix (2026-12-25):** In `prover/prover_solver.vlv`:
  1. Added `e - lo_m <= (e & ~lo_m) <= e` for high alignment masks (`expr_to_lin_dir_locked`, `OpKind.BitAnd`).
  2. Added directional constant bounds `[lo, hi]` for low masks `e & mask_v` using `abs_eval_expr(f, nd)` (picking up branch facts like `(b & 63) != 0 => lo >= 1`).
  3. Added sound unsigned Euclidean bounds `x - (d - 1) <= (x / d) * d <= x` for constant `1 <= d <= 1048576` (`expr_to_lin_dir_locked`, `OpKind.Mul`).
  4. Added `kb_align_add_zero_mask` in unsigned `OpKind.Add` (`(x + (c - (x & M))) & M == 0`), `abs_lookup_const_ne_zero` tightening in unsigned `OpKind.BitAnd`, and `((x + c) & M) == (x & M)` modular invariance with decided-`if` and `let` unwrapping.
  All 4 forms (bitmask, div/mul, `let`-if, inline `(b & 63)`) and all 3 caller `pack_rec_size` variants now prove with `RC=0`.

---

### PP-03 — Error line numbers count spliced `include` lines
- **Status:** `not-a-bug` (false alarm — verified 2026-12-25)
- **Severity:** Low (only minor edge case found)
- **Area:** Diagnostics (`vlv_frontend`)
- **Found in:** `apps/vgitdb/vgitdb.vlv`
- **Investigation:**
  - `apps/vgitdb/vgitdb.vlv` is actually **1,630 lines** long, and `let payload: [u8; 64]` is literally on line **1470** (lines `304`, `497`, `558` from PP-05/PP-06 are exact local lines too).
  - `velvetc/velvetc.vlv:695-735` (`emit_file_marker`) emits `//#file <fname> <line>`, and `velvetc/vlv_frontend_core.vlv:2145-2185` (`emit_err_loc`) and `30979-31032` (`warn_push_loc`) both parse it.
  - **Minor real edge case (fixed 2026-12-25):** `emit_file_marker` allows basenames up to 2,048 B (`velvetc.vlv:697`), while `emit_err_loc` silently skipped `//#file` updates if `fe - fs > 256` (`vlv_frontend_core.vlv:2180`); bumped `256` → `2048`.

---

### PP-04 — `.align(64)` rejected on stack `let` arrays
- **Status:** `fixed` (2026-12-25, `f0cc1ef`; dynamic per-array `.align(N)` for pow2 `1..=64` via `lbuf_al_slot` + `ERR_STK_ALIGN`)
- **Severity:** Low (AVX2/cache-line local buffers cannot request alignment directly)
- **Area:** Syntax / Codegen (`vlv_frontend`, `velvet-be`)
- **Found in:** `apps/vgitdb/vgitdb.vlv` (`cmd_bench`)
- **Observed:**
  ```text
  ERROR [syntax:unexpected_token] at vgitdb.vlv:1470:26
    |     let payload: [u8; 64].align(64)
    |                          ^
  ```
- **Workaround:** Put aligned scratch buffers in global `state` arrays (`.align(64)` works there) or drop `.align(64)` on stack `let` arrays.
- **Expected:** Either support `.align(N)` on stack `let` arrays or emit a clear error message explaining that `.align` is only valid on `state`.
- **Root cause (investigated 2026-12-25):** `vlv_frontend_core.vlv:6465-6490` parses `let name: [T; N]` and only checks `cur_tk() == 61` (`=`), never `.align(N)` (unlike `state` at lines `7188-7209`). Stack array sizes round to 8 bytes (`(b_bytes_l + 7) & 0xFFFFFFF8`).
- **Fix (2026-12-25):** Added `ERR_STK_ALIGN` (`ERROR [syntax:unsupported_stack_align] \`.align(N)\` is currently only supported on \`state\` arrays`, `g[42] = 56` / `err_kind = 57`). Full dynamic stack realignment (`and rsp, -N`) across all backends and `vlv_x86_verify_core.vlv` remains deferred to its own stage.

---

### PP-05 — `ptr_read_u8` / `ptr_read_u32` return `u64` instead of their named width
- **Status:** `fixed` (2026-12-25)
- **Severity:** Low (verbose `u8(...)` / `u32(...)` casts across systems code)
- **Area:** Builtin typing (`vlv_frontend`)
- **Found in:** `apps/vgitdb/vgitdb.vlv`
- **Observed:**
  ```text
  ERROR [compile:type_mismatch] at vgitdb.vlv:304:34 (expected u8, got u64)
    |         let (ok1: u32, hi: u8) = hex_nibble(ptr_read_u8(p + i * 2))
  ERROR [compile:type_mismatch] at vgitdb.vlv:558:28 (expected u32, got u64)
    |             let _ir: u32 = idx_insert_raw(..., ptr_read_u32(sp + 52), ...)
  ```
- **Note:** `let k: u32 = ptr_read_u32(...)` works via implicit narrowing on `let`? No, we had to cast those too when passed directly to `u32`/`u8` function parameters or `==` against `u32`.
- **Expected:** Either make `ptr_read_u8`/`u16`/`u32` return `u8`/`u16`/`u32`, or document the `u64` return convention prominently in `SPEC.md` §6.
- **Root cause (investigated 2026-12-25):** In `chk_infer_expr_ty` (`vlv_frontend_core.vlv:11544-11552`), `BI_PTR_READ_U8`/`U16`/`U32` have no explicit branch and fall through to `if bi7 != 0 { return 0 }` (`u64`), even though codegen emits width-specific reads (`vlv_frontend_core.vlv:15945`) and `expr_is_u32_zext` tracks them (`line 15070`). Changing their return types would be a breaking change for existing code expecting `u64`.
- **Fix (2026-12-25):** `BI_PTR_READ_U8` now returns `u8` (`3`), `BI_PTR_READ_U16` returns `u16` (`6`), and `BI_PTR_READ_U32` returns `u32` (`1`). Because Velvet already supports implicit unsigned widening (`u8 → u16 → u32 → u64`) and had zero untyped `let x = ptr_read_u*(...)` bindings across the repo, all 6 toolchain binaries, `velvet_term`, `vgit`, `vgitdb`, and tests compiled and passed cleanly with zero breakage.

---

### PP-06 — Max tuple return arity is 4
- **Status:** `by-design` (4-reg ABI cap `rax, rdx, r8, r9` in `fn_ret_tys`)
- **Severity:** Low (already documented in `SPEC.md` §11.1; hit immediately in index lookups)
- **Area:** ABI (`velvet-be` / `vlv_frontend`)
- **Found in:** `apps/vgitdb/vgitdb.vlv` (`idx_lookup_rw`)
- **Observed:**
  ```text
  ERROR [compile:type_mismatch] at vgitdb.vlv:497:4 (expected tuple(4), got tuple(6))
    | fn idx_lookup_rw(sha32: u64) cap(io) -> (u32, u64, u64, u32, u32, u64) =
  ```
- **Workaround:** Trim return tuple to 4 values (`(found, pack_off, kind, fact_id)`) or write extra fields to an out-pointer / `struct`.

---

### PP-07 — `prove-cli verify-cert` error lacks hint when ELF arg is omitted
- **Status:** `fixed` (2026-12-25)
- **Severity:** Low (UX / discoverability)
- **Area:** `prover/prover_s26_cli.vlv`
- **Found in:** `apps/vgit/` first pass of `vgit verify`
- **Observed:** Running `prove-cli verify-cert <file.vcert>` (without `<elf>`) returned:
  `{"verdict":"rejected","format":"VCRT1","sections_ok":0,"text_bound":false,"reject_code":14,"bytes":896}`
- **Expected:** Security behavior (rejecting an unbound cert) is **correct** — adding a `"hint":"pass <elf> to verify text_bound VCRT1 cert"` field (or documenting `reject_code: 14`) would make debugging instant.
- **Root cause (investigated 2026-12-25):** `reject_code: 14` is `VCRT_REJ_TEXT_REQUIRED` (`prover/prover_cert.vlv:191`). `s26_cmd_verify_cert` (`prover/prover_s26_cli.vlv:1330-1342`) prints only the integer code without a `"reason"` or `"hint"` field.
- **Fix (2026-12-25):** `s26_cmd_verify_cert` now emits `"reason":"text_bound_requires_elf","hint":"pass <elf> as second argument: prove-cli verify-cert <vcert> <elf>"` when `vrc == VCRT_REJ_TEXT_REQUIRED`.

---

### PP-08 — `db_core/` modules still use FNV-1a and fixed Phase-1 `.bss` sizes
- **Status:** `partial` (2026-12-25, `f0cc1ef`: SHA-256 `merkle.vlv` & `VWA5` CRC32C `wal.vlv` landed; fixed Phase-1 `.bss` arrays remain)
- **Severity:** Low (architectural follow-up, not a compiler bug)
- **Area:** `db_core/merkle.vlv`, `db_core/wal.vlv`, `db_core/slot_table.vlv`
- **Notes:**
  - `merkle.vlv` (16 pages) and `wal.vlv` use 64-bit FNV-1a (fine for demo/checksums alongside CRC32C, not collision-resistant for content addressing).
  - Real VCS/DB reuse requires `std/sha256.vlv` (for cryptographic identity) + `mmap_alloc_pages` backing (like `paged_store_v2.vlv` already does).

---

### PP-09 — `--allow-cap` silently skips unlowerable pure contracts
- **Status:** `by-design` (already documented in `SPEC.md` §11.3; verified 2026-12-25)
- **Severity:** Info / High trust impact
- **Area:** Wall 1 / CLI (`velvetc`)
- **Investigation:** `fn_has_explicit_contract` (`vlv_frontend_core.vlv:25504-25507`) and `emit_math_json` (`25592-25645`) already refuse to skip non-state-touching pure functions with explicit `requires`/`ensures`/`decreases`/`law`/`forbid`/`witness` under `--allow-cap`; only contract-free helpers outside Wall 1 (or functions transitively touching global state/raw memory) are skipped.
- **Workaround used in `vgit` & `vgitdb`:** Split pure logic into `*_core.vlv` and verify it in a separate `velvetc --check --no-cache` step strictly **without `--allow-cap`**.

---

### PP-10 — No content-addressed / hash-pinned module imports yet
- **Status:** `fixed` (2026-12-25, `f0cc1ef`; optional hash-pinned `include "path" sha256 "<64-hex>"` in `velvetc/velvetc.vlv`)
- **Severity:** Info (needed for deep VCS integration)
- **Area:** Compiler frontend
- **Notes:** `velvetc` currently uses textual `include "..."`. Hash-addressed function/modifier imports would let `velvetc` consume `vgitdb` objects directly without materializing temp `.vlv` files.

---

## Things That Worked Notably Well (Stage 70)
- Zero-libc static binaries are tiny and fast: `build/vgit` = **58 KB**, `build/vgitdb` = **65 KB**, `build/vblocks-demo` = **57 KB**, and all 8 full Blocks-v4-enabled apps are **130–172 KB** each.
- `vgitdb` benchmark (`N=20,000`, full SHA-256 + SSE4.2 CRC32C + auto-growing AVX2 `objects.vidx` + 64 B `facts.vgrf` + `fdatasync`): **54 ms ingest**, **7 ns hot-cache O(1) AVX2 lookup**, **250M rows/sec semantic fact scan**.
- Wall 1 caught a real integer-overflow bug in `apps/vgitdb/vgitdb_core.vlv` (`idx_next_slot` at `slot = u64::MAX`) with an exact counterexample on the first compile.
- `std/sha256.vlv`, `std/proc.vlv`, `std/fmt.vlv`, `std/bytes.vlv`, `std/arena.vlv`, and `std/simd.vlv` (`simd_eq_mask_u8x32`) all composed cleanly with zero C/Python/Zig/Bash.

---

## VEngine 20-Module Stress Test Pain Points (2026-12-25)

Discovered while building **VEngine** (`apps/vengine/`, **40,034 LOC** total: 31,414 LOC engine + 8,620 LOC tests, compiled cleanly into a single **971 KB** `build/vengine` binary, **20/20** modules passing, live Vulkan 1.3 SPIR-V compute on Intel RPL-S). Deduplicated across all 20 parallel module reports.

### Summary Table (`PP-11`–`PP-32`)

| ID | Status | Severity | Area | Hit By | Summary |
|---|---|---|---|---|---|
| PP-11 | `fixed` | **CRITICAL** | SPIR-V backend (`vlv_spirv_backend.vlv`) | M11 | Fixed off-by-one bitwise opcodes (`XOR=198`, `AND=199`, `OR=197`, `NOT=200`); verified live on Intel RPL-S (`15` → `181`) |
| PP-12 | `fixed` | **CRITICAL** | SPIR-V backend | M11 | Fixed shared `OpSelectionMerge`/`OpLoopMerge` merge block (loop-break `if` reverted to in-loop continuation) and single `sc_lbl_cont` block emission (with `sc_lbl_cont_done`); verified live on Intel RPL-S (`SPV_LOOP_RC=18`, `SPV_LOOPC_RC=18`, Stage 25 `256/256`) |
| PP-13 | `fixed` | **CRITICAL** | SPIR-V backend | M11 | Fixed `opc == 73` (in-place `NEG dst`), `opc == 72` (`OpSDiv`/`OpSRem` using `dst`/`src`/`imm8`), and `opc == 13` (`OpUDiv`/`OpURem`) |
| PP-14 | `fixed` | **CRITICAL** | SPIR-V backend | M11 | Skipped `SHL 32` / `SAR 32` on 32-bit SPIR-V registers (was masked `& 31` → `0`, UB in SPIR-V) |
| PP-15 | `by-design` | **CRITICAL** | Type system (`f64(int)`) | M17 | `f64(u64)` is intentionally a raw 64-bit bitcast (relied on by `prover/prover_f64.vlv` — flipping it broke `fuzz_stage67` `a3_f64`!); use `f64_from_i64(s)` for numeric conversion (`f32(f64_from_i64(7904) / 64.0) == 123.5` verified) |
| PP-16 | `fixed` | **HIGH** | `--export-smt2` (soundness) | M14 | `nk == 18` cast now wraps `src_ty -> cty -> ety` in order (`((_ extract 31 0) (bvlshr (bvadd ...) (_ bv1 64)))`) |
| PP-17 | `could-not-repro` | **HIGH** | Prover (`prove-cli`, soundness) | M17 | Unmasked `vnt_shl32(1, behind - 1)` inside `if behind >= 1 and behind <= 32` now proves (`67` paths, `RC=0`) on latest `build/velvetc` |
| PP-18 | `fixed` | **HIGH** | Compiler exit code | M11 | `inject_gpu_blobs` now returns `0xFFFFFFFF` when `last_child_status[0] != 0` (`velvetc` exits `2` on `undefined_function` inside `with GPU(spirv)`) |
| PP-19 | `fixed` | **HIGH** | Type system (footgun) | M12, M18 | `--warn-unused` now emits `WARNING [style:implicit_float_bitcast]` on `u32(f32)`/`u64(f32)` recommending `f32_to_bits(x)` |
| PP-20 | `fixed` | **HIGH** | SPIR-V backend | M11 | Bumped `spv_words` `8192 → 32768` & `spv_seen_id` `4096 → 16384`; rejections print `kernel=<name> opc=<N>`; added `F32_CMP` (`156`), variable shifts (`182`), `gpu_smem_load_u32`/`store_u32` (`234`/`235`), `gpu_atomic_add_u32` (`237`, `OpAtomicIAdd`, live-verified `U32_ATOM_LIVE_RC=0`), and conditional `gpu_atomic_add_f32` (`236`, `OpCapability AtomicFloat32AddEXT` + `OpExtension "SPV_EXT_shader_atomic_float"` + `OpAtomicFAddEXT`, SPIR-V stream verified `PP20_SPIRV_RC=0`; note `gpu/vk_compute.vlv` does not yet enable `VK_EXT_shader_atomic_float` on `VkDeviceCreateInfo`) |
| PP-21 | `fixed` | **HIGH** | Codegen / SIMD | M19 | `BI_SIMD_END` now reclaims YMM registers (`ymm_cnt[0] = ymm_cnt[1]`); verified with 2 sequential 9-register `Vec[f32, 8]` blocks (`PP21_RC=0`) |
| PP-22 | `partial` | **HIGH** | Wall 1 (`vlv_frontend`) | M01, M02, M05, M06, M08, M10, M11, M12, M13, M14, M16, M17, M19, M20 | Fixed pure struct-field access on call returns (`get_pos(n).y`, `PP22B_RC=17`), `let_expr` inside `if`, `=>` / `implies` in `requires`/`ensures`, early tuple `return` (PP-34), and 33-branch `slice[u8]` `if/else` (PP-36); remaining: `f32_to_bits`/`bits_to_f32` in pure Math-IR and general `tuple_lit` expressions |
| PP-23 | `fixed` | **HIGH** | Prover (`prove-cli`) | M01–M09, M11–M17, M19 | Fixed `0xFFFF... ^ mask`, `node >> 1 < node`, `xor1`, `ring`, `align_idem`, `cap_pow2`, bitfield pack/unpack (`bf_lo`, `bf_hi`, `bf_let`), `cap_sub`, `mod64_stride`, `nonpow2_div3`/`21`, `hibits_sub`, `wrap_xor`, exact Euclidean `Div`-by-const `midpoint` (`(lo + hi) / 2 >= lo and < hi`, incl. `let` chains), `bilin_zero` (`(x*y) - (y*x) == 0` in both Checked & Wrap), and `Bool == Bool` (`eq1_cond`). All probed cases now prove! |
| PP-24 | `mitigated` | **HIGH** | Prover / Scale | M01, M05, M12, M17, M20 | Modular callee `ensures` reuse verified via opt-in `with Summary` (`big` 127 paths → `caller` **1 path**, `PP24_RC=0`); `path_budget_exceeded` now prints a hint pointing to `with Summary`. (Auto-abstracting without `with Summary` broke `law unsigned_jcc_uses_signed_cond` in `vlv_arm64_backend.vlv`, which relies on the callee body.) |
| PP-25 | `fixed` | **MEDIUM** | Syntax | M01, M09, M12, M14, M15, M19 | Scalar `const PI: f32 = 3.14159265` and `const NEG_TWO: f64 = -2.5` now parse and inline exact IEEE-754 bits (`PP25_IO_RC=33`, `f32_to_bits(PI) == 0x40490FDB`); scientific notation (`1.5e2`) verified working (`RC=0`) |
| PP-26 | `fixed` | **MEDIUM** | Syntax / Diagnostics | M05, M08, M10, M15, M16 | `parse_one_state()` now requires `[` immediately and reports scalar `state a: u32` at the exact offending line (`line 1:10`) instead of the next line |
| PP-27 | `partial` | **MEDIUM** | Syntax / Ergonomics | M02, M06, M07, M13, M14, M15, M18, M19 | Fixed return-type refinement `-> u64 in lo..=hi`, field/len access on call return `get_pos().y` / `pick(1).len`, `=>` / `implies` in contracts, and local `let nm: [u8] = "..."`; remaining: standalone top-level `witness` / `with Mod on fn`, `let` inside `law`, tuple `.0`/`.1` in `law`/`witness` |
| PP-28 | `fixed` | **MEDIUM** | Runtime / Concurrency | M03 | `SYS_CLONE_THREAD_TPL` (88B) now passes `CLONE_PARENT_SETTID \| CLONE_CHILD_CLEARTID` (`0x00310F00`) using stack `base+0` as `ctid` futex word (backward-compatible with existing `stack_meta: [u64; 2]` callers); added `sys_thread_join(stack_meta_ptr)` in `std/linux.vlv` using shared `FUTEX_WAIT` (`0`, matching kernel `mm_release`). Verified live with 8 slow + 160 fast threads and immediate `munmap` (0 sleep). Raw-pointer `atomic_load`/`store` remain optional since `atomic_xadd_u64`/`atomic_cmpxchg_u64` cover `mmap`/state handles. |
| PP-29 | `fixed` | **MEDIUM** | Diagnostics | M12, M08, M10, M03, M16, Integration | Fixed `got slice[u8]` (was `got slice[u64]`) in `lt_check_arg`, `--allow-cap io` phrasing (`ERROR [velvetc:bad_flag]`), and `too_many_params` message (`max 16 ABI scalar slots; structs flatten to fields`) |
| PP-30 | `fixed` | **LOW** | Diagnostics | M02, M04, M05, M06, M07, M08, M10, M13, M14, M16 | `--warn-unused` no longer warns on explicit `_ = fn()` / `(_, _) = fn()` (still warns on silent discards); duplicate/truncation audit remains minor follow-up |
| PP-31 | `fixed` | **LOW** | Diagnostics | Nearly all | Prover abstentions emit descriptive `"msg":"parse_failed"` / `"split_budget_exhausted"` / `"abstract_domain_inconclusive"`, and proved lines now include `"name":"<fn>"` (`{"status":"proved","paths":1,"name":"def_f"}`) |
| PP-32 | `fixed` | **LOW** | `std` / Docs | Many | Added `std/math.vlv`, `fmt_f32` & stack-buf `fmt_u64_dec` in `std/fmt.vlv`, `sys_clock_gettime_ns`, `ptr_read_f32`, `ptr_write_f32`, and `slice_ptr` in `std/linux.vlv`, `BI_SIMD_STORE_128` (`VMOVDQU`, `SIMD128_RC=0`), and fixed `docs/SPEC.md:116-119` |

### Top Fixes Ranked by Leverage
1. **Correctness / Soundness first:** PP-11–PP-14 (SPIR-V opcodes, loops, `/`/`%`/`-`, `i32` shift), PP-15 (`f32(f64)` → `0.0`), PP-16 (`--export-smt2` `extract` order), PP-17 (spurious `disproved`), PP-18 (`velvetc` exit `0` on `undefined_function`).
2. **Biggest DX win:** PP-19 (make `u32(f32)`/`u64(f32)` honest or warn/require `f32_to_bits`), PP-25 (`const : f32` + sci notation), PP-26 (error line on scalar `state`), PP-29/PP-30/PP-31 (`--warn-unused` honoring `_ =`, `msg` reason strings, `got slice[u8]`), PP-21 (reclaim YMM regs after `simd_end()`).
3. **Biggest verification win:** PP-23 (constant-fold `0xFFFF... ^ mask`, `result < cap_pow2`, bitfield pack/unpack round-trips, `node >> 1 < node`, `node ^ 1 != node`, `(lo+hi)/2` midpoint, `u64.wrap` taint propagation) + PP-22 (Wall-1 `tuple_lit`/`let_expr`/`if_stmt`/`field_access`/`bits_to_f32`).
4. **Biggest stdlib win:** PP-32 (promote `apps/vengine/ve_math.vlv`'s 0–2 ULP transcendentals into `std/math.vlv`, add `sys_clock_gettime_ns`, `ptr_read_f32`/`ptr_write_f32`, `fmt_f32`, `slice_ptr`, `CLONE_CHILD_CLEARTID` + `atomic_load`/`store` from PP-28).

- **All 8 apps + `vblocks`** passed Wall-1 pure core checks strictly **without `--allow-cap`** (`0 unknown` across every single core — 56 to 109 `proved` obligations + 4 to 13 anti-vacuity `witness`es each!).

---

## Pain Points Discovered During 8-App + Blocks v4 Parallel Port (renumbered `PP-33`–`PP-45`)

### PP-33 — Global `state` array name shadows/collides with pure `fn` parameter in Wall 1
- **Status:** `fixed` (2026-12-25) | **Severity:** High (hit independently in `adoptuj`, `faktury`, `achtruhlarstvi`)
- **Minimal repro** (`build/velvetc --allow-cap --no-cache -`):
  ```vlv
  state foo: [u64; 4]
  fn bar(foo: u64 in 0..=2) -> u64 ensures result <= 2 =
      if foo != 0 { 1 } else { 0 }
  fn main() cap(io) -> i64 = i64(bar(foo[0]))
  ```
- **Observed (before fix):** `ERROR [wall1:unsupported_pure_construct] at line 3:8 (ast_kind=2: var)`
- **Fix (2026-12-25):** In `expr_is_math_ok` (`nk == 2`, `velvetc/vlv_frontend_core.vlv`), only reject `lookup_state(vt) < 4096 or lookup_const(vt) < 2048` when `lookup_math_var_ty_meta(cfid, vt)` returns `255` (not shadowed by a local/parameter). Verified `PP11_RC=0`.

### PP-34 — Early `return` inside `if` in tuple-returning pure `fn` fails Wall 1
- **Status:** `fixed` (2026-12-25, `345e2ca`) | **Severity:** Medium (hit in `apps/vblocks/vblocks_core.vlv`)
- **Observed:** `if req_start >= file_len { return (0, 0, 0) }` inside `fn vb_clamp_range(...) -> (u64, u64, u64)` failed with `ERROR [wall1:unsupported_pure_construct] (ast_kind=13: if_stmt)`.
- **Workaround:** Rewrite as a single `if ... else ...` expression or split into scalar pure functions (`vb_range_ok` + `vb_range_end`).

### PP-35 — Prover abstentions (`unknown`, `code: unproved`) across arithmetic & call summaries
- **Status:** `partial` (2026-12-25, `543f3b9`, `73fad76`; `vat21`, `gross121`, `club90`, `sub_let`, `ceil18`, `euclid` fixed) | **Severity:** Medium (hit in `filomenka`, `vsmarsovice`, `kmspraha`, `faktury`, `nms`)
- **Concrete repros:**
  1. **Callee `ensures` not used (`filomenka`):** `calc_order_total_czk` calling `calc_discount_czk` (`ensures result <= subtotal`) + `calc_shipping_czk` (`ensures result <= 149`) abstained; inlining both proved (`paths: 9`).
  2. **Nonlinear `let` in `a - x <= a` (`vsmarsovice`):** `let used: u64 = unit_ml * count; if used >= 0 and used <= bulk_ml { bulk_ml - used } else { bulk_ml }` abstained (whereas parameter `used` proved).
  3. **Constant-divisor bounds (`vsmarsovice`, `faktury`):** `(gross_h * 100 + 60) / 121 <= gross_h` and `(net * 21 + 50) / 100 <= net` both abstained.
  4. **Ceiling div (`vsmarsovice`):** `q = u / 18; r = u % 18; if r == 0 { q } else { q + 1 }` abstained for `<= 1000` (`u in 0..=18000`); `(u - 1) / 18 + 1` (guarded by `u == 0`) proved.
  5. **Euclidean identity (`vsmarsovice`):** `(bulk / unit) * unit + (bulk % unit) == bulk` abstained.
  6. **Two `let`-bound `if`s with `p * s` (`kmspraha`):** `let tf = if free == 1 { 0 } else { p * s }; let dn = if ad == 1 { d } else { 0 }; tf + dn` abstained on `ad == 1 or free == 1 or result == p * s`; equivalent nested `if` proved (`paths: 7`).
  7. **4-variable injectivity law (`nms`):** `law slot_index_injective(d1, h1, d2, h2) requires nms_slot_index(d1,h1) == nms_slot_index(d2,h2): d1 == d2 and h1 == h2` abstained; splitting into two strict lexicographic monotonicity laws proved (`paths: 1` each).

### PP-36 — Long chained `if / else if -> slice[u8]` fails with misleading error
- **Status:** `fixed` (2026-12-25, `345e2ca`) | **Severity:** Medium (hit in `achtruhlarstvi`)
- **Observed:** 3-branch `if/else if -> slice[u8]` passed (`paths: 5`); 33-branch failed with `ERROR [wall1:unsupported_pure_construct] at line 2:8 (ast_kind=6: if_expr)` instead of a depth-limit diagnostic.
- **Workaround:** Mark lookup helper `cap(io)`.

### PP-37 — Tuple destructuring `let (a, b) = ...` rejected inside `if/else` expression block
- **Status:** `fixed` (2026-12-25, `345e2ca`) | **Severity:** Low (hit in `filomenka`)
- **Observed:** `ERROR [syntax:unexpected_token]` pointing at `ok` inside `if ... else { let (ok: u64, val: u64) = ... }`.
- **Workaround:** Hoist binding and use statement-form `if`.

### PP-38 — Local `let` string-literal array rejected
- **Status:** `fixed` (2026-12-25, `2e0df18`) | **Severity:** Low (hit in `filomenka`)
- **Observed:** `let lb: [u8; 9] = "127.0.0.1"` → `ERROR [compile:type_mismatch] (expected [u8], got unknown)`.
- **Workaround:** Hoist to top-level `const`.

### PP-39 — Scalar `state` initializers unsupported
- **Status:** `partial` (2026-12-25, `2e0df18`; explicit `ERR_SCALAR_STATE` diagnostic, scalar `state` itself deferred) | **Severity:** Low (hit in `faktury`)
- **Observed:** `state inv_count: u64 = 0` → `ERROR [syntax:unexpected_token]` at `=`.
- **Workaround:** Use zero-initialized `.bss` array slots (`state g_meta: [u64; 5]`).

### PP-40 — `.len` rejected on function call returning `slice[u8]`
- **Status:** `fixed` (2026-12-25, `56928a8`) | **Severity:** Low (hit in `achtruhlarstvi`)
- **Observed:** `f(1).len` fails with `syntax:unexpected_token`.
- **Workaround:** Bind `let s: slice[u8] = f(1)` first.

### PP-41 — Wall-1 `steps_limit_exceeded` reported under `unsupported_pure_construct`
- **Status:** `fixed` (2026-12-25, `56928a8`, `13b6e22`) | **Severity:** Low (hit in `apps/vblocks/vblocks_core.vlv`)
- **Observed:** Chained `if/else if` inside `vb_can` failed with `ERROR [wall1:unsupported_pure_construct] (steps_limit_exceeded)`.
- **Workaround:** Flatten into early-return `if` statements.

---

## Additional Pain Points From Full-Parity Wave (`kmspraha`, `konvokace`, `vsmarsovice`, `nms`, `faktury`, `achtruhlarstvi`, `adoptuj`, `vgitdb`)

### PP-33 (3rd confirmation in `achtruhlarstvi` — now `fixed`)
- Global `state rel_count: [u32; 1]` shadowed pure `fn rollback_target_ok(rel_count: u32 in 0..=5, ...)` parameter: `ERROR [wall1:unsupported_pure_construct] at achtruhlarstvi_core.vlv:231:40 (ast_kind=2: var)`.

### PP-35 (additional prover abstention cases)
- **Bottling mul guard (`vsmarsovice`):** `ensures unit_ml * count <= avail_ml or result == 0` -> `unknown (msg: "abstract_domain_inconclusive")`. Workaround: pass precomputed `used_ml`.
- **90/100 club price clamp (`vsmarsovice`):** `if is_club == 1 { (unit_price_h * 90) / 100 } else { unit_price_h }` with `ensures result <= unit_price_h` -> `unknown`. Workaround: explicit `if raw <= unit_price_h { raw } else { unit_price_h }`.
- **Chained div `(x / 100) / 10 <= x` (`vsmarsovice`):** abstained; fold to `/ 1000` with explicit clamp.
- **Symbolic `% 7` in `law`/`witness` (`nms`):** `nms_series_conflict(sd, w1, sd + 1, w2) == 0` with symbolic `sd` -> `unknown`. Workaround: instantiate concrete start days (`100` vs `101`, `100` vs `107`).
- **Bitwise-OR combined mask decomposition (`konvokace`):** `ensures (actor_role & 12) != 0 or result == 0` when body checks `(actor_role & 8) != 0` and `(actor_role & 4) != 0` -> `unknown`. Workaround: write `(actor_role & 8) != 0 or (actor_role & 4) != 0 or result == 0`.

### PP-42 — Tuple return containing `slice[u8]` mis-types element as `slice[u64]`
- **Status:** `partial` (2026-12-25, `543f3b9`; fails closed via `ERR_TUPLE_SLICE`, fat-tuple ABI deferred) | **Severity:** High (hit in `kmspraha`)
- **Minimal repro** (`./build/velvetc --allow-cap --no-cache -`):
  ```vlv
  fn f(x: u64) -> (slice[u8], u64) = if x == 1 { ("ok", 1) } else { ("no", 0) }
  fn use_s(s: slice[u8]) -> u64 = s.len
  fn main() -> i64 =
      let (s: slice[u8], _ok: u64) = f(1)
      i64(use_s(s))
  ```
- **Observed:** `ERROR [compile:type_mismatch] at line 5:15 (expected slice[u8], got slice[u64])`
- **Root cause (2026-12-25):** Tuple returns (`nk == 30`/`31`) allocate 1 register per element (`rax, rdx, r8, r9`) and `fn_ret_elem_ty` stores only 1 byte per function (not per element). A fat `slice[T]` requires 2 registers `(ptr, len)`, so fixing only `meta` would silently drop `len` at runtime. Needs either fat-tuple ABI support or an explicit fail-closed diagnostic on `slice[T]` in tuple return signatures.
- **Workaround:** Split into separate scalar-returning functions.

### PP-43 — `const X: slice[u8] = "..."` degrades to non-NUL-terminated `[u8]`
- **Status:** `fixed` (2026-12-25, `73fad76`) | **Severity:** High (silent `.rodata` overrun into adjacent string literals! Hit in `konvokace`)
- **Observed:**
  - Passing `KVB_INITIAL_PATH` to a `slice[u8]` param: `ERROR [compile:type_mismatch] (expected slice[u8], got [u8])`.
  - Passing `ptr_of(KVB_INITIAL_PATH)` to `sys_open_file` read straight into adjacent `.rodata`: `openat(AT_FDCWD, "/home/jan/konvokace/blocks-product/content/initial-page.jsoncontent-length:", O_RDONLY) = -1 ENOENT`.
- **Workaround:** Bind `let p: slice[u8] = "..."` locally, copy into a stack buffer, and write explicit NUL `0` before syscalls.

### PP-44 — Unrefined `with Inline` arithmetic helper flagged by Wall 1 in `cap(io)` callers
- **Status:** `fixed` (2026-12-25, `16d93ec`) | **Severity:** Low (ergonomics; hit in `faktury`)
- **Minimal repro:** `fn set_slot_idx(co_slot: u64, fidx: u64) with Inline -> u64 = co_slot * 12 + fidx` -> `FAIL def_set_slot_idx` (`co_slot=MAX, fidx=MAX`).
- **Workaround:** Add refinement bounds (`in 0..=15`, `in 0..=11`) on parameters.

### PP-45 — Stdlib / CLI doc gaps (`std/linux.vlv`, `prove-cli --help`)
- **Status:** `fixed` (2026-12-25, `543f3b9`) | **Severity:** Low (noted by `adoptuj`, `vgitdb`)
- **Notes:**
  - `std/linux.vlv` wraps `sys_accept(fd)` without `sockaddr_in` peer output (needed for authoritative per-IP rate limiting) and `sys_file_size(fd)` without returning `st_mode` (needed for TOCTOU `fstat` regular-file checks).
  - `prove-cli --help` does not document the constant-hole token syntax expected by `synth` (`(hole 0)` returned `{"verdict":"error","reason":"missing_hole"}`).
  - `vgitdb eq u64 "x * 4" "x << 2"` rejects at `x = u64::MAX` because Velvet uses checked arithmetic whereas `prove-cli egraph` uses wrapping BV64 semantics (worth documenting clearly).

---

## Stage 67 Wave 2D Prover Notes (collected from `0de9b564-cc02-4e51-a569-f2ea9c0aaaad`)
- **`bug_pure_struct_inline_field.vlv`** (`ast_kind=44: field_access`): Already addressed via `jw_fid` parallel stack in `expr_is_math_ok`.
- **`bug_tuple_cert_lift_failed.vlv`** (`result_` vs `result__` in tuple Math IR JSON): Already fixed (`vlv_frontend_core.vlv:23074-23075` emits `result__` and uses `fn_ret_tys[(fid * 4) + tk]`).
- **`bug_tuple_spread_pure.vlv`** (`ast_kind=31: tuple_let` in pure fn): Open (medium; requires `nk == 31` across `fn_body_is_simple_lets`, `emit_fn_math_json`, `collect_sum_calls`).
- **`seed_67090_a5_p2bool.vlv`**: Confirmed genuine `u64` overflow (`a = 0x7FFFFFFFFFFFFFAA, b = 0, f = true => ma = 0xFFFFFFFFFFFFFF54, v = ma ^ 0xAB = 0xFFFFFFFFFFFFFFFF => v + 1 overflows`); prover abstains (`abstract_domain_inconclusive`) instead of producing a counterexample.
- **Superopt / `--cert` e-graph gap (`a0_u` / `a4_8p` / `a5_p2bool` / `a6_se`):** `prover/prover_solver.vlv` `expr_eq_rec` lacks `Mul(x, 2^k) == Shl(x, k)` and `Mul(x, 3/5/9) == x + (x << 1/2/3)`.
- **`seed_67001_a0_u.vlv`:** `env_assume_pred` lacks `OpKind.Var` unwrapping of `let_expr_r` for boolean `let` bindings.


---

## Pure-Velvet End-to-End Stack Sprint (2026-12-25, 20 parallel agents on Stage 70 `08:32`)

All 20 agents wrote **24,774 LOC** of new pure-Velvet code across `apps/{vfuse,vdb,vgit,vhttp,vweb,vengine}/` (`17/20` passed immediately; `3/20` blocked by **PP-46** below). Note: **1,024 proved + 59 witnesses + 0 unknown** across the 8 new pure cores alone (plus `214 unsat` Z3 checks on `vdb_wire_core.vlv`).

### PP-46 — Wall-2 `.secret` has no `declassify` primitive and no `.secret` array/memory store (blocks TLS 1.3 & HttpArena v7)
- **Status:** `fixed` (2026-12-25, Wave 17 `052dc9c`) | **Severity:** High (blocks `crypto/velvet_tls13_ktls.vlv`, `crypto/velvet_tls13_client_lib.vlv`, `apps/httpd/velvet_httparena_v7.vlv`)
- **Fix:** Added pure audited `declassify_ct(x)` intrinsic (`BI_DECLASSIFY_CT = 90`), `.secret` `state` arrays (`st_is_secret`, either order with `.align(N)`), and specific CT diagnostic reasons (`set_ct_err` / `out_push_ct_reason`).
- **Root cause:** `velvetc/vlv_frontend_core.vlv:11014-11019` (`nk == 17`) rejects returning any `.secret` expression from a non-`.secret` function, `nk == 12` (`:10917-10929`) rejects storing `.secret` into `state` arrays, and `nk == 13` / `wk == 2` reject branching/comparing `.secret` values. With no explicit `declassify(...)` / `trust(declassify)` primitive, real crypto cannot exit a 1-bit CT MAC/tag/Finished verdict or write CT key-schedule bytes into `aes_rk` without stripping `.secret`.
- **Additional diagnostics pain:** `check_secret_module()` stops at the first violation (`g[39] == 0`) and prints only `REJECTED [wall2:constant_time_violation]` with no reason (return mismatch vs branch vs memory store vs non-secret call arg).
- **Minimal repro:**
  ```vlv
  state a: [u8; 32]
  state b: [u8; 32]
  fn ct_eq() -> u64 =
      let diff: u64.wrap.secret = 0
      for i in 0..32 max 32 {
          diff = diff | (u64.secret(a[i]) ^ u64.secret(b[i]))
      }
      let nz: u64.wrap.secret = (diff | (0 - diff)) >> 63
      1 - nz // REJECTED [wall2:constant_time_violation]
  ```
- **Recommended fix:** Add explicit audited `declassify_ct_bool` (or `trust(declassify)`) for protocol verdicts and/or `.secret` `state` buffers; report all CT violations per module with specific reason codes.

### PP-47 — Prover bridge emits `{"status":"error","msg":"malformed_json"}` on compound `requires` or >= 4-7 `call_requires` in a single `law`
- **Status:** `fixed` (2026-12-25, Wave 16 `4c39327`) | **Severity:** High (hit independently by 4 agents: `vdb_core`, `vdb_query_fuse`, `vdb_sync`, `vhttp_core`)
- **Fix:** Bumped `prover/prover_json.vlv` AST stacks/tables (`256 -> 1024`) and report `vid >= 32` as `"too_many_vars"` instead of `"malformed_json"`.
- **Minimal repros:**
  - `law ... requires helper(...) == 1 and x >= lo and x <= hi : ...` → `{"status":"error","msg":"malformed_json"}`
  - Single `law` making 4+ calls to the same callee (`vhc_is_hdr_name_byte`, `vhc_ws_close_code_valid`) or >= 7 `call_requires` obligations (`vdbs_wal_accepts_packed_corners`) → `call_requires_* -> malformed_json`.
- **Workaround:** Inline boolean range constraints in `requires`, and split laws so each has ≤ 3 calls to the same callee / < 7 `call_requires`.

### PP-48 — Wall-1 pure-function arity limit (`ac > 8`), `tuple_lit` in pure fns, and `for ... with` 8-accumulator limit give misleading diagnostics
- **Status:** `fixed` (2026-12-25, Wave 16 `4c39327`) | **Severity:** Medium (hit by `vweb_core`, `vhttp_core`, `vgit_merge_core`, `vdb_sync`, `vhttp_server`)
- **Fix:** Bumped `parse_one_modifier` `bsteps` (`64 -> 512`), `for ... with` token scan (`16 -> 64`) with explicit `for_with_accumulators, limit=8`, and `mo_bad` kind `107` (`pure_call_exceeds_8_args`).
- **Observed:**
  - Pure call with 9–10 args (`vlv_frontend_core.vlv:22076`, `ac > 8`): `ERROR [wall1:unsupported_pure_construct] (ast_kind=7: call)` — no arity hint.
  - Pure fn returning tuple literal: `ERROR [wall1:unsupported_pure_construct] (ast_kind=37: tuple_lit)`.
  - `for ... with (...)` with a 9th loop-carried accumulator (`prev_cr` in `vhttp_server.vlv`): misleading `undeclared identifier 'prev_cr'` instead of an accumulator-limit error.
  - Single `modifier` with ~45+ `law`/`witness` members (`vhttp_core.vlv:1177`): `ERROR [syntax:unexpected_token]` on `witness`.
- **Workaround:** Pack booleans into bitmasks, split pure helpers to ≤ 8 params, split large modifiers, pack loop state flags.

### PP-49 — `compile:too_many_params` on scalarized struct arguments / wide triangle attribute lists
- **Status:** `fixed` (2026-12-25, Wave 24 `02ab227`: raised ABI scalar slot cap `16 → 32` with 7B `imm32`/`disp32` stack-arg encoding for `185`/`186` when `imm8 > 127`, widened slice provenance mask `u32 → u64`, raised frontend typecheck/JSON/proof loops to `32`, kept Win64 failing closed on `185` `imm8 > 127`; verified 24-param pure PROVED + 32-param `cap(io)` stack-spill) | **Severity:** Medium (hit by `vfuse_vis`, `vfuse_shade`)
- **Observed:** Passing 4 scalarized structs (18 scalar args) to `vfv_rasterize_quad` or per-vertex `(v0..v2, u0..u2, vv0..vv2, ...)` fails with `compile:too_many_params`.
- **Workaround:** Reduce struct arity or pass attributes through static scratch arrays.

### PP-50 — `ERROR [syntax:scalar_state_unsupported]` & missing array-literal initializer / `const [u8; N]` literal-length check
- **Status:** `partial` (2026-12-25, Wave 20: `const [u8; N] = "..."` literal-overflow check fixed with `ERROR [compile:string_literal_too_long]`; scalar `state` & array-literal initializer remain ergonomics backlog) | **Severity:** Low (ergonomics; hit by `vdb_query_fuse`, `vgit_merge_core`, `vweb_core`, `vdb_sync`, `velvet_json_rfc8259`)
- **Observed:**
  - `state g_fails: u64 = 0` → `scalar_state_unsupported` (workaround: `[u64; 1]`).
  - `let bad_offs: [u32; 5] = [0, 4, 8, 35, 60]` in `cap(io)` → `type_mismatch (expected [u32], got unknown)`.
  - `const H_400: [u8; 105] = "<104-byte literal>"` silently passed declaration and only failed later at `copy_from_oob` (fixed `105 → 104` in `json/velvet_json_rfc8259.vlv`).

### PP-51 — `loop` inside pure read-only helpers rejected as `wall2:capability_denied`
- **Status:** `fixed` (2026-12-25, Wave 24 `02ab227`: pure bounded `loop max N [with (...)] [invariant ...]` desugared to `nk == 14` with `alloc_anon_local()` slot isolation for nested loops; unbounded `loop` remains rejected at Wall-2) | **Severity:** Low (ergonomics; hit by `vfuse_query`, `vfuse_core`, `vfuse_vis`, `vfuse_shade`, `vweb_html`, `ve_fused_demo`, `vhttp_core`)
- **Observed:** Even pure helpers reading only `slice[u8]` or computing popcount with a bounded `loop` require `cap(io)` (only `for ... in lo..hi` is pure-eligible).
- **Workaround:** Use `for` / SWAR popcount or add `cap(io)`.

### PP-52 — Missing 64-bit integer SIMD intrinsics (`i64x4`/`u64x4` add/cmp) & `getenv` in `std/linux.vlv`
- **Status:** `partial` (2026-12-25, Wave 24 `02ab227`: added `sys_getenv_ptr(key: slice[u8]) cap(io) -> (u64, u64)` over `sys_envp()` in `std/linux.vlv`; `i64x4` SIMD intrinsics deferred) | **Severity:** Low (feature gap; hit by `vdb_query_fuse`, `vweb_runtime`)
- **Observed:**
  - Velvet exposes `simd_cmpeq_u8`, `simd_cmpgt_i8`, `simd_add_i32`, `simd_sub_i32`, `simd_hsum_i32`, and `f32x8` ops, but no `simd_cmpeq_i64`/`simd_cmpgt_i64`/`simd_add_i64`.
  - `std/linux.vlv` lacks a `getenv` helper (apps currently parse `/proc/self/environ`).
  - `platform/hw_gpu.vlv` relies on callers including `std/linux.vlv` first (`gpu/vk_compute.vlv` patched to include both).
  - `apps/vengine/ve_input.vlv` uses relative `include "ve_input_core.vlv"` instead of `"apps/vengine/ve_input_core.vlv"` (callers from repo root need `-I apps/vengine`).

### PP-53 — Diagnostic clarity notes (minor)
- **Status:** `partial` (2026-12-25, Wave 16 `4c39327`: zero-arg interactive TTY `velvetc` now prints usage & exits `0`; `witness_` status rename deferred so existing `velvetc.vlv:2546` checks remain compatible) | **Severity:** Low
- **Notes:**
  - `velvetc` invoked with zero args appears to read stdin instead of printing usage.
  - Compiler error line numbers in `ve_fused_demo.vlv` reflected the flattened include line count rather than the individual source file line.
  - `witness_` obligations print `"status":"disproved"` (with witness values) when satisfied; a distinct `"status":"witness_found"` label would prevent confusion when grepping `--check` JSON output.
  - `apps/vblocks/vblocks_runtime.vlv` still uses 128-bit tokens, `SameSite=Lax`, and mode `0644` for `vblocks.wal` (`vweb_runtime.vlv` upgraded to 256-bit, `SameSite=Strict`, mode `0600`).

### PP-54 — Regression in `build/prove-cli` (`08:49` & `08:53:42` rebuilds): `faktury_core.vlv` now fails Wall 1
- **Status:** `fixed` (2026-12-25) | **Severity:** High (regression from `08:32`, which passed `132 proved, 15 witnesses, 0 unknown`)
- **Fix:** Fixed `abs_check_pred_nosplit_impl` to unwrap 1-hop `Var -> let_expr_r` to `OpKind.If` before peeling decided branches (instead of `peel_expr`, which walked past `If` to `Div`), and added structural unsigned Checked `Add(x, y) >= x` / `>= y` in `prover/prover_solver.vlv`. Verified `apps/faktury/faktury_core.vlv`: **`132 proved, 15 witnesses, 0 unknown`** (`exit 0`).


---

## 30-Agent Full-Stack & VelvetOS Wave (2026-12-25 — `30/30` PASS, `3,305 proved`, `173 witnesses`, `0 unknown` across 19 new pure cores)

### PP-55 — Identifier prefixes `ptr_*` and `sys_*` falsely trigger `wall2:capability_denied` in pure mode
- **Status:** `fixed` (2026-12-25, Wave 16 `4c39327`) | **Severity:** Medium (hit by `vdns_core`, `vos_boot_core`)
- **Fix:** Gated `check_wall2_caps` and `find_wall2_cap_pos` to actual calls (excluding `fn`/`law`/`modifier` decl names) and `lookup_func(ft) >= 8192`.
- **Root cause:** `tok_starts_cap_bi` in `velvetc/vlv_frontend_core.vlv:1100` matches the 4-byte prefix `ptr_` / `sys_` on *any* identifier, rejecting pure parameter names (`ptr_off`, `sys_type`) and law names (`ptr_roundtrip`).
- **Workaround:** Rename to `cptr_*` / `desc_type`.

### PP-56 — Prover `abstract_domain_inconclusive` patterns (shifts, bit-packing, `mul`/`div`, `Summary` binding)
- **Status:** `partial` (2026-12-25, Wave 18 `d75a587`: Wrap `Mul(x, 2^k)` / `Mul(x, 3/5/9)` identities, unsigned `Shr`/`Div`/`Shl`/`Mul` constant-RHS monotonicity, typed `law` headers via `fn_req_head`/`fn_ens_head`, and `sub_*` table `2048 -> 4096`) | **Severity:** High (accounts for ~90% of manual proof-engineering friction across 19 pure cores)
- **Recurring patterns:**
  1. Symbolic variable shifts (`1 << x`, `base << attempt`, `w1 <= w2 => w1 >> 2 <= w2 >> 2`) — forced unrolled constant-shift ladders or `q << 2 | r`.
  2. Multi-field shifted bit packing/unpacking (`pml4/pdpt/pd/pt`, `virtio_net_hdr`, `GDT`/`IDT`/`TSS64`, `RowMeta`) — forced `//z3 law` fallbacks (verified `210 unsat` / `214 unsat` in Z3!) or bounded sweeps.
  3. Symbolic `bvmul` / `bvudiv` / cross-multiplied comparisons (even on tightly bounded inputs, e.g. `elapsed * rate < 1e15 << 2^64`) — forced `.wrap` helpers, dead-code ceiling clamps, or constant-tier helpers.
  4. `with Summary` hiding arg constraints (`__call_0 = 256` synthesized in `vos_sched_core`) and `fn_typed_mode == 0` rejecting `u32` helpers called inside all-`u64` `law` `requires` clauses (`vobs_core`, `vcluster_core`, `vos_sched_core`).
  5. `malformed_json` triggered again on nested `call_requires` in `if/else if` (`vos_net_core`), 3× `vclc_log_up_to_date` in one `law` (`vcluster_core`), and `vobc_rollup_valid` inside an 8-param `requires` (`vobs_core`).
  6. `let` inside `law` body (`syntax:unexpected_token`), `ast_kind=7: call` in `requires` when law conclusion has no call (`vos_sched_core`, `vos_nvme_core`), and `table_overflow (sub_env / json_stack)` on nested `Inline` ladders (`vcodec_core`, `vops_core`).

### PP-57 — Additional `std/linux.vlv` & stdlib gaps hit in Tier 1/2/3
- **Status:** `partial` (2026-12-25, Wave 20: added `sys_sendto`, `sys_recvfrom`, `sys_poll`, `sys_getpid`, `sys_kill`, `sys_chmod`, `sys_rt_sigaction`, `sys_open_signalfd` in `std/linux.vlv`, `fmt_hex_byte` in `std/fmt.vlv`, and generic `crc32c_bytes`/`crc32c_bytes_update` in `std/simd.vlv`) | **Severity:** Low
- Missing x86-64 wrappers in `std/linux.vlv`: `sys_sendto`, `sys_recvfrom`, `sys_poll`, `sys_kill`, `sys_getpid`, `sys_chmod`, `sys_rt_sigaction`, `sys_open_signalfd` (`std/linux_arm64.vlv` already has `sys_kill`).
- Missing helpers: `std/json.vlv` reader (writer-only), generic byte-range `crc32c` (`crc32c_u8` tail re-implemented in `vdb`, `vobs_tsdb`, `vsearch_engine`, `vqueue`, `vcluster_node`, `vos_nvme`), `std/fmt.vlv` float formatter & leading-zero `fmt_hex`, and explicit error/assert when `fmt_init` wasn't called (currently drops writes silently with exit 0).
- `crypto/ct_chacha20.vlv` defines `fn main()` (cannot be `include`d as a library module without splitting out its core).

### PP-58 — `ptr_of(...)` rejects scalar locals, call results, and `""`; `--target wasm` requires `--allow-cap` for `state` writes
- **Status:** `partial` (`ptr_of("")` already fixed at `b5c8330`; scalar/call `ptr_of` intentionally rejected as non-addressable; `--target wasm` pure `state` writes require explicit Wall-1 design) | **Severity:** Low (hit by `vidp_server`, `vui_wasm`)
- `ptr_of(z)` / `ptr_of(fn_call())` / `ptr_of("")` rejected (workaround: bind a `slice[u8]` local first).
- `velvetc --target wasm` without `--allow-cap` rejects pure-WASM `state` array mutations with `wall2:capability_denied` even though the emitted `.wasm` has **0 imports** and zero syscalls.

### PP-59 — VelvetOS bare-metal compiler requirements (summary pointer)
- **Status:** `fixed` (2026-12-25, Wave 25: added `--target bare-x64` (`target_id = 5`, stage `13`), freestanding `_start` (`call; cli; hlt; jmp hlt`, zero Linux syscalls), strictly W^X 3-`PT_LOAD` ELF64 (`R E` / `R` / `RW`) at `0xFFFFFFFF80000000` (`e_entry = 0xFFFFFFFF80000100`), and all 27 privileged CPU intrinsics on VIR4 opcodes `238..241` gated to `cap(io)` and `bare-x64` only; verified L1 layout proof on all 27 templates, Wall-2 rejection, `linux-x64` rejection, `--cert` rejection) | **Severity:** Feature (Tier 3)
- Exact minimal spec for `--target bare-x64` (`target_id = 5`, W^X `PT_LOAD` at `0xFFFF_FFFF_8000_0000`, freestanding `_start`) and ~15 privileged CPU intrinsics on free VIR4 opcodes `238..241` is written and byte-verified in `apps/velvetos/COMPILER_NEEDS.md` and `apps/velvetos/ARCH.md`.


---

## 32-Agent Expansion, Protocol & Integration Wave (2026-12-25 — `30/32` full PASS + `2` blocked on `09:08:02` `prove-cli` regressions; `2,045 proved`, `89 witnesses`, `0 unknown` across 13 new pure cores)

*(Note: `PP-54` confirmed **FIXED** by `09:08:02` `e161492` — `canary_faktury.vlv` now passes `--check` exit `0`!)*

### PP-60 — Two new `09:08:02` (`e161492`) `prove-cli` regressions (4-line & 6-line minimal repros!)
- **Status:** `fixed` (2026-12-25, Wave 19 `a00de13`) | **Severity:** High (blocks `apps/filomenka/filomenka_core.vlv`, `apps/filomenka/filomenka.vlv`, `apps/velvetos/vos_nvme_core.vlv`, `apps/velvetos/vos_kernel_sim.vlv` → `build/velvetos-sim`)
- **Fix:** (A) Unwrapped decided 1-hop `Var -> let_expr_r -> OpKind.If` in `abs_eval_expr` `OpKind.Sub` before `lin_check_le`. (B) Evaluated `lin_finish_ub` on DBM-reduced `lin_sv2` *before* `lin_apply_hyps_pass(f, 1)` so weaker hypothesis residuals cannot clobber trichotomy DBM bounds. Verified `filomenka_core.vlv` (`133 proved, 14 witnesses, 0 unknown`), `vos_nvme_core.vlv` (`161 proved, 5 witnesses, 0 unknown`), and `faktury_core.vlv` (`132 proved, 15 witnesses, 0 unknown`).
- **Repro A (`filomenka_core.vlv::def_calc_order_total_czk`):**
  ```vlv
  fn f5(a: u64 in 0..=25000000, b: u64 in 0..=50) -> u64 =
      let r: u64 = (a * b) / 100
      let d: u64 = if r > a { a } else { r }
      a - d // EXIT 3: abstract_domain_inconclusive (moving `a - r` inside `else` passes!)
  ```
- **Repro B (`vos_nvme_core.vlv::def_vonvc_ring_next` & `def_vonvc_ring_law_anchor` — Z3 returns `unsat`):**
  ```vlv
  fn ring_next(idx: u64 in 0..=65535, q_depth: u64 in 2..=65536) -> u64
      requires idx < q_depth
      ensures result < q_depth
      ensures idx + 1 != q_depth or result == 0
      ensures idx + 1 == q_depth or result == idx + 1
  =
      if idx + 1 == q_depth { 0 } else { idx + 1 } // EXIT 3: abstract_domain_inconclusive
  ```

### PP-61 — `call_requires` drops `and`-range guard in subsequent `if` / `else if` arms (even with early `return`!)
- **Status:** `fixed` (2026-12-25, Wave 19 `a00de13`) | **Severity:** High (hit by `vos_console_core`)
- **Fix:** Replaced shared global `vw_a` stack in `emit_assume_expr` with a local `ea_stk: [u32; 64]` so `expr_has_arith` (called inside `json_emit_expr`) can no longer clobber pending conjuncts.
- **Minimal repro:**
  ```vlv
  fn callee(x: u64 in 65..=77) -> u64 = x
  fn caller(u: u64 in 0..=255) -> u64 =
      if u >= 48 and u <= 57 { return 0 }
      if u >= 65 and u <= 77 { return callee(u) } // FAIL call_requires: witness {u: 58}
      1
  ```
- **Workaround:** Monotonic single-comparison cascade (`if u < 48 ... if u <= 57 ... if u < 65 ... if u <= 77 ...`).

### PP-62 — 0-arg `law` mis-handles signed negative literals / `0 - 1` (false `disproved`!)
- **Status:** `fixed` (2026-12-25, Wave 19 `a00de13`) | **Severity:** High (hit by `vc_feed_core`)
- **Fix:** Enabled `fn_mixed_scalar` for 0-arg `law`/`witness` via `fn_body_needs_typed(fid, 4)` and defaulted `ety = 4` for typed 0-arg laws in `emit_one_math_json`.
- **Minimal repro:**
  ```vlv
  fn id_i64(x: i64 in -1..=1) -> i64 ensures result >= -1 and result <= 1 = x
  modifier L() {
      law id_neg(): id_i64(-1) == -1        // FALSE DISPROVED (witness: {})
      law id_neg_plus(): id_i64(-1) + 1 == 0 // FALSE DISPROVED (witness: {})
  }
  fn s(x: i64 in -1..=1) with L -> i64 = id_i64(x)
  ```
- **Workaround:** Give the law typed `i64` range params (`u: i64 in 1..=1, d: i64 in -1..=-1`).

### PP-63 — Pure Wall-1 tuple / nested-`if` / `call`-in-`ensures` / `iff` restrictions
- **Status:** `fixed` (2026-12-25, Waves 23 `ab83d18` & 24 `02ab227`: added `iff`/`implies`, imperative `f(x).k`, parse-time desugaring `let r: (T0, T1[, T2[, T3]]) = f(...)` with block & `if`-expr shadowing + `ERROR [syntax:tuple_var_requires_proj]` (fixed `err_kind == 64` in Wave 25), and pure-mode `f(x).k` projection in `ensures`/`law`/`let`) | **Severity:** Medium (hit by `vdb_ql_core`, `vos_console_core`, `hpack_core`, `vos_sandbox_core`, `vos_alloc_core`)
- **Minimal repros:**
  - Tuple field projection `.0`/`.1`/`.2` on call result: `vhpc_int_step_enc(rem).2` → `syntax:unexpected_token`.
  - Type-annotated tuple `let`: `let r: (u64, u64) = f(...)` → `syntax:unexpected_token`.
  - Nested `if` stmt, bare tail tuple lit `(lo, hi)`, tuple destructure `let (a, b) = f()`, conditional `return (tuple)` in pure fns → `wall1:unsupported_pure_construct`.
  - Calling a pure helper inside `if`/`let` when that same helper appears in `ensures` → `unsupported_pure_construct (ast_kind=7: call / ast_kind=26: let_expr)`.
  - No `iff` keyword in `ensures` (`syntax:unexpected_token`).
  - Side-effecting `if cond { state[i] = ... }` (no `else`) inside a value-returning `let x = if ... { ... } else { ... }` → `syntax:unexpected_token` (`ve_wasm_card`).

### PP-64 — New `abstract_domain_inconclusive` & `malformed_json` patterns (32-agent batch)
- **Status:** `partial` (2026-12-25, Waves 20 & 22 `0394813`: fixed `PP-64.1` OR/XOR, `PP-64.2` multi-branch `If` in `bv_bit_horn_check`, `PP-64.3` 24-bit shift/mul pack roundtrip, `PP-64.4` bitmask KB upper bound, `PP-64.5` ceil/floor div, `PP-64.6` `ver != 6` hole shaving & `(a and b) == false`, `PP-64.8` Howell exact linear eq feeding even when `ro_ov == 1`) | **Severity:** High (exact minimal repros from `vc_community_core`, `vc_feed_core`, `vhttp2_core`, `hpack_core`, `vidp_webauthn_core`, `vos_vblk_core`, `vos_ipv6_core`, `vos_pci_core`, `vos_alloc_core`)
- **Key minimal repros:**
  1. **Bitwise OR monotonicity & XOR distinctness:** `acc | (a ^ b) >= acc` and `a != b => (a ^ b) != 0` both return `unknown` (`vidp_webauthn_core`).
  2. **Bitwise subset across multi-branch `if/else`:** `if a == 0 { m & 15 } else if a == 1 { m & 7 } else { m & 1 }` loses `(result & m) == result` even when every branch helper proves it (`vc_community_core`).
  3. **24-bit pack/unpack roundtrip** (`(b0 << 16) | (b1 << 8) | b2` and `* 65536 + * 256 +`) → `unknown` (`vhttp2_core`, `vos_pci_core`, `vos_console_core`, `vos_ipv6_core`).
  4. **Bitmask disjunction → upper bound:** `if (flags & ~7) != 0 { 0 } else if (flags & 4) != 0 { 0 } else { 1 }` doesn't deduce `flags <= 3` (`vos_vblk_core`).
  5. **Ceiling-div & `low7 * 2^28 > MAX - acc`:** `(total_bits + 7) / 8` fails `result * 8 >= total_bits`; `av > 0x7FFFFFFF - acc` fails for `2^28` (`hpack_core`).
  6. **Non-contiguous `requires ver != 6` hole** & **negated conjunction `(a and b) == false`** → `unknown` (`vos_ipv6_core`, `vdb_ql_core`).
  7. **`malformed_json` on 7-param `else if` after `or` of 2-conjunct helper calls** (`vc_feed_core::gate7`).
  8. **Missing equality substitution** `used_p == total_p - free_p` fails to discharge `total_p - used_p >= sz` (`vos_alloc_core`).
  9. **Exact `Summary` return loss:** `with Summary` causes spurious `__call_0 = 0` counterexamples on equality laws (`vos_alloc_core`).

### PP-65 — Codegen performance wins spotted via `objdump` (`vcrypto_aead`, `vcodec_lz4`)
- **Status:** `fixed` (2026-12-25, Waves 23 `ab83d18` & 24 `02ab227`: fused `imul`+`mul_hi_u64` into single `mul` (Tag 37/38), branchless `setcc+movzx` (Tag 39, TV-proved!), `ptr_read_i64`/`ptr_write_i64`, `ctz64` alias, and pure-Velvet FIPS 180-4 `std/sha512.vlv` passing all 5 official KATs) | **Severity:** Low-Medium (crypto & compression hot paths!)
- **Observed (`aead_poly1305.vlv`):**
  1. `let lo: u64.wrap = h0 * r0; let hi: u64.wrap = mul_hi_u64(h0, r0)` emits **both** `imul` and `mul` (doubling Poly1305 multiplies!). Need `mul_u128(a, b) -> (u64, u64)` or CSE on `%rax` after `mul`.
  2. `let c: u64 = if s < a { 1 } else { 0 }` emits a 5-instruction branch (`cmp/jae/mov/jmp/xor`) instead of branchless `setb`/`adc` (hurts both Poly1305 perf and machine-code CT!).
- **Also missing:** `ptr_read_i64`/`ptr_write_i64` (`vcodec_jpeg`), `ctz64`/`tzcnt` (`vcodec_lz4`), `u128` / `adc` (`ed25519`), `std/sha512.vlv` (`ed25519`), `std/fmt.vlv` `fmt_hex_byte` (`x25519`), and `std/linux.vlv` NUL-terminated path helper (`ve_audio_codec_demo`).

### PP-66 — `witness_` JSON output still lacks `"name"` and emits `"status":"disproved"`
- **Status:** `fixed` (2026-12-25, Wave 23) | **Severity:** Low (hit across 10+ agents; CI/grep scripts cannot distinguish satisfied existential witnesses from failed `law`s without checking exit code).
- **Fix:** `prover/prover_json.vlv` now emits `"name":"..."` on proved/disproved/unknown/witness lines and `"status":"witness_found"` for `witness_` queries (`velvetc/velvetc.vlv` accepts both `"witness_found"` and legacy `"disproved"`). Updated `test_browser_toolchain.mjs` and `docs/SPEC.md`.

### PP-67 — `vweb` / `vweb_html` / `vdb_engine` / `vhttp_server` library-level polish (from 5 canary migrations + `vcuriosity` + `vstack-full`)
- **Status:** `open` | **Severity:** High (security/DX inside `apps/`)
- **1. SECURITY (`vweb_html.vlv`):** `vwh_csv_cell_safe_bytes` misses **leading-space** OWASP formulas (`" =SUM(A1)"` stays unquoted — caught by `canary_adoptuj`!).
- **2. Zero-JS CSRF mismatch (`vweb_html` ↔ `vweb_runtime`):** `vwh_csrf_input()` emits `<input type="hidden" name="_csrf">`, but `vwr_csrf_verify()` only reads `X-CSRF-Token` header — zero-JS HTML `<form method="POST">` always hits `403`!
- **3. Missing helpers across all 5 canaries:** URL percent/`+` decoding in `vwr_kv_find`/`vwr_query_get`; JSON unescaping in `vwr_json_get`; `vwr_send_redirect`; `vwr_extra_hdr` auto-clear after `vwr_send_raw`/`vwr_send_fmt`; `vwh_select_field`/`vwh_hidden_field`/`vwh_table_td_ratio`; `vdbe_open_or_init()` (currently `vdbe_init()` truncates existing data!) + named `vdbe_snapshot_put`/`get` head-pointer helper.
- **4. `vhttp_server.vlv`:** needs `detach_fd(slot)` for long-lived concurrent WebSocket upgrades, plus exposing peer IPv4 & header count for `vshield`.
- **5. `ve_audio.vlv` vs `vcodec_audio.vlv`:** `vau_f32_to_pcm16` truncates while `vcda_f32_to_i16` rounds (1 LSB diff); `ve_audio` lacks `vau_voice_set_freq`; `vcodec_audio` lacks stereo dual-predictor IMA-ADPCM & `0x0011` WAV writer.

### PP-68 — Refined-type runtime trap (`ud2`) gives bare `SIGILL` with no message
- **Status:** `fixed` (2026-12-25, Wave 24 `02ab227`: 14-byte in-place fix in `CRASH_HANDLER_TPL` exits `128 + sig` — `132` for `SIGILL`/`ud2`, `135` for `SIGBUS`, `139` for `SIGSEGV` — while keeping `ud2` pure and printing `VELVET_CRASH sig=4 pc=... fn=...` under `--crash-trace`) | **Severity:** Low (hit by `vos_kernel_sim` — passing swapped `u32` args trapped silently with exit `132` until `--crash-trace` + `objdump`).

### PP-69 — Local `let` array initializer & `16` ABI scalar slot cap diagnostics
- **Status:** `fixed` (2026-12-25, Wave 23: `ERR_TOO_MANY` now notes `slice[T]/payload enums take 2 slots, structs flatten to fields`, and `[0; N]` local zero-init works) | **Severity:** Low (hit again across `ed25519`, `aead_poly1305`, `totp`, `canary_kmspraha`, `vc_server` — note each `slice[u8]` arg consumes 2 of the 16 ABI scalar slots!).

---

## Wave 5 — Final Integration, Security & Real-E2E Expansion (`PP-70`–`PP-77`)

### PP-70 — CRITICAL `SIGSEGV 139`: `ptr_of(name)` resolves to the FIRST local array slot on sibling-block reuse
- **Status:** `fixed` (2026-12-25, Wave 21 `7c84faa`) | **Severity:** CRITICAL (silent stack buffer overflow / return-address smash) | **Found by:** `vgit_v2`
- **Fix:** Switched `lookup_lbuf` to reverse scan and saved/restored `g[25]` across `if`/`for`/`loop`/`match` scopes in both `vir_emit_stmts_ex` and `sl_scan_stmts` (preserving TCO gating via `sbuf_cur[0] == 0`).
- **Root cause:** Declaring local arrays with the same name in sequential/sibling blocks inside one function allocates distinct stack slots (`-0x88(%rbp)`, `-0x168(%rbp)`, `-0x288(%rbp)`), **but `ptr_of(tmp)` emits `lea -0x88(%rbp),%rax` for ALL of them**.
- **Verified 15-line minimal repro** (`velvetc --allow-cap --no-cache -I .` → crashes with `SIGSEGV`, exit `139`):
  ```vlv
  include "std/linux.vlv"
  include "std/bytes.vlv"

  fn boom() cap(io) -> u64 =
      let a: u64 = 0
      if a == 0 {
          let tmp: [u8; 80]
          _ = bytes_fill(ptr_of(tmp), 0x41, 80)
      }
      if a == 0 {
          let tmp: [u8; 224]
          _ = bytes_fill(ptr_of(tmp), 0x42, 224)
      }
      0

  fn main() cap(io) -> i64 =
      _ = boom()
      0
  ```
- **Workaround:** Use distinct names hoisted to function scope (`tmp_br`, `tmp_c`, `tmp_fn`).

### PP-71 — CRITICAL `SIGSEGV`: `u32(ptr_read_u8(src + pos + 1))` truncates 64-bit `mmap` pointer via `mov %eax,%eax`
- **Status:** `fixed` (2026-12-25, Wave 21 `7c84faa`) | **Severity:** CRITICAL (crashes on any `mmap`/high-address pointer!) | **Found by:** `vc_server_v2` calling `vcdd_gzip_encode(fmt_ptr(h), ...)`
- **Fix:** Saved/cleared/restored ambient `vir_wrap_ty[0]` around `nk == 7` call/builtin and `nk == 8` index args via `wk == 62`, fixed `expr_wrap_ty` width check, and completed `expr_is_wide64_d` for `nk == 1/3/7/8/32`.
- **Observed disassembly in `vcdd_deflate_fixed` (`vcdd_lz_hash3`):**
  ```asm
  42d5a6: lea (%r14,%r13,1),%rax   ; src + pos (0x7fff...)
  42d5aa: add $0x1,%rax
  42d5ae: mov %eax,%eax            ; <-- zero-extends 64-bit pointer to 32-bit!
  42d5b3: movzbl (%rdi),%eax       ; <-- SIGSEGV!
  ```
- **Trigger:** `let b1: u32.wrap = u32(ptr_read_u8(src + pos + 1))` — 32-bit cast/wrap leaks back onto the `u64` pointer arithmetic expression in codegen. Low-address static `.bss` pointers survive by coincidence; `mmap`-backed `std/fmt` buffers segfault immediately.
- **Workaround:** Copy input into a low-address static `.bss` buffer before calling `vcdd_gzip_encode`.

### PP-72 — Silent correctness bugs: multi-line string truncation & mismatched `const [u8; N]` length
- **Status:** `fixed` (2026-12-25, Wave 21 `7c84faa`) | **Severity:** High | **Found by:** `vmail_dkim_ed25519`, `vacme_e2e`
- **Fix:** Rejected adjacent `tok_kind == 2` string literals in `ep_step_val`, enforced `rlen == decl_arr_len` for `const [u8; N] = "..."` (`ERR_STR_ARR_LEN` / `ERR_STR_ARR_OVF`), and fixed off-by-ones in `velvetc.vlv:115` and `tests/test_stage5_upgrades.vlv:17-18`.
- **1. Silent adjacent multi-line string literal truncation (`vmail_dkim_ed25519`):**
  `let s: slice[u8] = "hello "\n "world"` compiles with exit `0` and **zero warnings**, returning `s.len == 6` (silently dropping `"world"`!).
- **2. Mismatched `const X: [u8; N] = "..."` length silently accepted (`vacme_e2e`):**
  Declared array length `N` mismatching escaped string literal length (with `\"` escapes) compiles silently instead of rejecting.

### PP-73 — Frontend / diagnostic / syntax rough edges (15-agent wave)
- **Status:** `partial` (2026-12-25, Waves 21 & 23: fixed `pr[0] = 1` type error, `[0; N]` local zero-init, `"a" + "b"` type error, `fmt_is_ready`/uninitialized handle guard in `std/fmt.vlv`, and `--warn-unused` dead-function warnings; `return`/side-effect `if` in value `if` remain backlog) | **Severity:** Medium
- **1. Misleading `E0425` on indexing a `u64` pointer (`vos_full_net_sim`):** `let pr: u64 = ptr_of(arr); pr[0] = 1` reports `error[E0425]: undeclared identifier 'pr'`.
- **2. Unsupported local `[0; N]` array repeat & string `+` concat (`vdns_zonefile`):** `let a: [u8; 4] = [0; 4]` → `type_mismatch`; `"a" + "b"` → `type_mismatch`.
- **3. `return` inside value `if/else` & side-effect `if` inside `let x = if ...` (`vobs_exporter`):** → `syntax:unexpected_token`.
- **4. Silent `fmt_init` failure on uninitialized handle** (`vcluster_raft_net`, `vos_ipv6_tcp_sim` exit `246`, `vidp_passkey_e2e` exit `0` with empty stdout).
- **5. `--warn-unused` precision (`vsearch_cli`, `vcluster_raft_net`, `vshield`):** misses dead local `fn vsc_print`, while flagging intentionally exported library `state` arrays.

### PP-74 — New pure Wall-1 & `law` prover gaps (`vos_elf_core`)
- **Status:** `partial` (2026-12-25, Waves 22 & 23: fixed `PP-74.1` `implies` in `law` body, `PP-74.2` `page_up`, and `PP-74.3` bitmask exclusion) | **Severity:** Medium | **Found by:** `vos_elf_core` (80 proved, 10 witnesses, 0 unknown after workarounds)
- **1. `implies` disallowed directly in `law` body (`syntax:unexpected_token`):** `law bad(c: u32): c != 2 implies f(c) == 0` fails; workaround: `requires c != 2 : f(c) == 0`.
- **2. Bitmask-rounded `page_up` (`base + 4096` and `((vaddr >> 12) + 1) << 12`) abstains:** workaround: `if vaddr > VOEC_PAGE_BASE_MASK { 0 } else { (vaddr + 4095) & VOEC_PAGE_BASE_MASK }`.
- **3. Bitmask exclusion not propagated across `(f & 3) != 3` and `(f & 1) != 0`:** workaround: test `(f & VOEC_PF_W) != 0` directly.
- **4. Passing `p1 - p0` (`bvsub`) into a proven-bounded callee abstains:** workaround: compute `((p_vaddr & 4095) + p_memsz + 4095) >> 12` with `p_memsz <= 0xFFFFDFFF`.
- **5. Cross-callee arithmetic correlation in `law` abstains:** `off(pva, sva) + len(pva, sva, fsz) <= 4096` sums independent postconditions (`4095 + 4096`); workaround: add relational `ensures` and split law by `sva > pva` vs `sva <= pva`.
- **6. Chained `if/else if` with `(result == 0) == (...)` biconditional abstains:** workaround: split into the two `implies` directions.

### PP-75 — Missing `std/linux.vlv` wrappers & constants
- **Status:** `fixed` (2026-12-25, Waves 20 & 21 `7c84faa`: added `O_*` constants, `sys_sendto`, `sys_recvfrom`, `sys_poll`, `sys_getpid`, `sys_kill`, `sys_chmod`, `sys_rt_sigaction`, `sys_rt_sigprocmask`, `sys_open_signalfd`, `sys_getsockopt`, `sys_fcntl`, `sys_clock_gettime_real_ms`) | **Severity:** Low-Medium (forces raw `sys_syscall(nr, ...)` across apps)
- Missing wrappers/modules: `poll`, `kill`, `getpid` (39), `chmod`, `sendto`, `getsockopt`, `fcntl`, `rt_sigaction`, `rt_sigprocmask`, `signalfd4`, `CLOCK_REALTIME` ms helper, `std/dir.vlv`, and `O_*` open-flag constants.

### PP-76 — `apps/` library follow-ups (non-compiler)
- **Status:** `partial` (2026-12-25: tightened `vdb_engine.vlv` to `0700`/`0600` + `<name>.head` cleanup, deferred `out_new_sc_ptr` write in `vidp_webauthn.vlv`, and wired `vb_set_req_origin` in `vweb_runtime.vlv`) | **Severity:** Low-Medium (all safely worked around in integrators)
- **`vdb_engine.vlv`:** opens DB files mode `0644` (should be `0600` / dir `0700`); `vdbe_remove_dir()` omits `<name>.head` files (`vstack_ultra`).
- **`vweb_runtime.vlv`:** `vwr_try_blocks` doesn't call `vb_set_req_origin(...)` (omitted-`Origin` cookie POSTs rely on CSRF token alone; `vc_server_v2` calls it explicitly).
- **`vqueue.vlv`:** `vqq_open` unconditionally reclaims `LEASED` & truncates tails (add `vqq_open_opts`).
- **`vsearch_engine.vlv`:** `VSRE_MAX_DOC_TOKS=4096` truncates 152/315 real `.vlv` files; lacks `doc_id -> path` table.
- **`vcodec_png.vlv` / `vcodec_deflate.vlv`:** `vcdp_inflate` is `16x` slower than `vcdd_deflate_decode` on random (no LUT); `vcodec_deflate` rejects `BTYPE=10`.
- **`vos_tcp.vlv`:** lacks IPv6 / external-checksum mode.
- **`vidp_webauthn.vlv`:** `vwa_verify_passkey_assertion` writes `out_new_sc_ptr` eagerly on failure.
- **`vshield.vlv`:** shares identifier `vsh_ban_ip` for both `state` and `fn`.
- **`vacme.vlv`:** `vacm_parse_http01_path` takes `(out_tok_ptr_ptr, out_tok_len_ptr)` and returns `200`, not `(buf, cap)`.
- **`vgit_branch.vlv`:** does not store commit messages (`vgit_v2` tracks `vg2_c_msg` alongside it).
- **`vc_server_v2.vlv`:** demo `x-user` header drives `@handle` display only (`vc_cur_role`/`vc_cur_actor` derive strictly from `vb_auth_role(...)`).

### PP-77 — Update on previously logged items
- **`PP-54`:** **FIXED** by language session at HEAD `e161492` (`2026-12-25 09:08:02`).
- **`PP-67.1` (OWASP leading-space CSV injection) & `PP-67.2` (zero-JS `_csrf`):** **FIXED** in `apps/vweb/vweb_html.vlv` (99/99) and `apps/vweb/vweb_runtime.vlv` + `apps/vblocks/vblocks_runtime.vlv` (256-bit SHA-256 sessions, `SameSite=Strict`, mode `0600` WAL).
- **`PP-67.3` (`vdbe_open_or_init`, `vdbe_head_put/get`), `PP-67.4` (`vhs_conn_detach`, `vhs_req_peer_ip`), `PP-67.5` (`ve_audio`/`vcodec_audio` rounding & stereo IMA-ADPCM):** **FIXED** in `apps/`.
- **`PP-60`:** worked around in `filomenka_core.vlv` (`133 proved / 0 unknown`) and `vos_nvme_core.vlv` (`161 proved / 0 unknown`); compiler root cause stays open.
- **`PP-46` (no `declassify`/`.secret` array store) & `PP-59` (`--target bare-x64`):** still **OPEN** (external language session).

---

## Wave 6 — Full 32-Agent Computational Stack Expansion on `2eb2cbf` (`PP-78`–`PP-82`)

### PP-78 — Updates on earlier items after Waves 17–20 (`2eb2cbf`)
- **`PP-46`:** **FIXED & VERIFIED 10/10** (`apps/vweb_tls/test_tls13_probe.vlv`: `PP46_PROBE_PASS ok=10/10`, exact CT violation diagnostics). `crypto/velvet_tls13_ktls.vlv`, `crypto/velvet_tls13_client_lib.vlv`, and `apps/httpd/velvet_httparena_v7.vlv` now need only small source updates (`H_404` `[u8; 52]` → `[u8; 54]`, and wrapping `declassify_ct(...)`/`.secret` returns). `platform/main.vlv` passes `223 proved / 0 failed`.
- **`PP-71`:** **FIXED** inside `apps/vcodec/vcodec_deflate.vlv::vcdd_lz_hash3` (read into `u64` locals before `u32.wrap`; `mmap`-backed `fmt_ptr(h)` gzip verified, `mov %eax,%eax` gone in `objdump`). Compiler codegen root cause stays open (also note untouched `u32(ptr_read_u8(p + ...))` lines in `vcodec_png.vlv:122-155,489-491,567-569` and `vcodec_lz4.vlv:168`).
- **`PP-72.2`:** **Caught live** by Wave 20's new literal-length check at `apps/vweb_tls/vacme.vlv:54:42` (`compile:string_literal_too_long`, currently blocks rebuilding `vstack_ultra.vlv`).
- **`PP-76` RESOLVED in `apps/`:** `vdb_engine.vlv` (`fchmod` `0700`/`0600` + `vdbe_remove_dir` `.head`/`.head.tmp`), `vweb_runtime.vlv` (`vb_set_req_origin`), `vqueue.vlv` (`vqq_open_opts`), `vsearch_engine.vlv` (`VSRE_MAX_DOC_TOKS=16384`, `163→15` truncated, + `doc_id->path` table), `vcodec_deflate.vlv` (`BTYPE=10` dynamic Huffman), `vcodec_png.vlv` (LUT inflate `7.6×–13.65×` faster), and `vidp_webauthn.vlv` (sentinel-verified `out_new_sc_ptr` write only on success).
- **Remaining small `apps/` cleanups:** `vdb.vlv` test helpers pass mode `0644`; `vsearch_cli.vlv` prints hardcoded `"4096 toks"` label; `test_vcodec_deflate.vlv:292` expects old `-VCDC_ERR_UNSUPPORTED` on `[0x05]`; `vwr_resp_begin()` clears `vwr_extra_hdr` (so `vwr_fmt_auth_cookies()` must be called *after* it); `vwr_init()` creates `<data_dir>` with `0755` unless pre-created `0700`; `vhs_server_init()` masks `SIGTERM`/`SIGINT` via `signalfd`, inherited across `fork()`.

### PP-79 — New Wave 17 gap: `declassify_ct(...)` not lowered in pure Wall-1 prover
- **Status:** `open` | **Severity:** Medium | **Found by:** `tls13_probe`
- **Minimal repro** (`EXIT=2: wall1:unsupported_pure_construct (ast_kind=7: call)`):
  ```vlv
  fn f(x: u64.secret) -> u64 =
      declassify_ct(x)
  law f_id(x: u64.secret): f(x) == x
  fn main() -> u32 = 0
  ```
- Also: `declassify_ct(x ^ 1)` inside a pure `fn` called by `main()` exited `0` with empty prover JSON (no `def_main` line emitted).

### PP-80 — New frontend / syntax / compile quirks (Wave 6)
- **Status:** `open` | **Severity:** Low-Medium
- **`let` disallowed in `law` bodies** (`syntax:unexpected_token`, hit by `vbackup`, `vsandbox`).
- **Tuple projection `.0` disallowed in `law`/`witness` bodies** (`syntax:unexpected_token`, hit by `vproxy`).
- **Octal literal `0o600` & escape `\b` unsupported** (`syntax:unexpected_token` / `syntax:unknown_string_escape`, hit by `vhook`, `vtui`).
- **`const` rejects `-9223372036854775807 - 1`** (`syntax:unexpected_token`; `-9223372036854775808` works, hit by `vcache`).
- **`if sys_syscall(41, 2, 1, 0) != -1`** triggers `compile:literal_out_of_range` unless bound to `let r: i64 = ...` first (`vsandbox`).
- **Local stack array >49,152 B** triggers `compile:stack_array_too_large` (`vbackup` — good diagnostic, just documents the limit).
- **0-arg `witness` emits empty `{}` counterexample** even when satisfiable (`vblob`); parameterizing yields concrete satisfying models.
- **`table_overflow (sub_env)` / `(json_stack)`** on chained `with Inline` GF(256) `mul`/`pow14` (`vvault`), 4–5-deep nested FSM `witness` calls (`vos_dhcp_ntp`, `vos_fb`).
- **`stdin` compile with `include "apps/..."`** fails with `syntax:unexpected_token` at `1:1` (`fix_vdb_engine`).
- **`too_many_params` (>16 ABI scalar slots)** hit by `vc_studio_card` (`slice[u8]` = 2 slots each).

### PP-81 — New Wall-1 pure-construct & prover abstention patterns (Wave 6)
- **Status:** `open` | **Severity:** Medium (all worked around cleanly to `0 unknown` across 20 new pure cores!)
- **Pure-construct limits (`wall1:unsupported_pure_construct`):**
  - Nested early-return `if` without `else` (`ast_kind=13`, `vblob`).
  - `let` inside `if`/`else` branch & `let` with `u64(u32)` casts (`ast_kind=26`, `vos_pe32`, `vcache`, `vos_fb`).
  - Non-`Inline` helper called inside `if` condition or `with Summary` helper called inside `ensures` (`ast_kind=7`, `vos_dhcp_ntp`, `vos_smp`, `vos_fs`, `vos_fb`).
  - Pure call arity cap >8 args (`pure_call_exceeds_8_args`, `vos_pe32`, `vos_cap`, `vos_fb`, `vsandbox`).
  - `path_budget_exceeded` / `split_budget_exhausted` on 32-step diamond or 40–60 branch `else if` chains (`vhook`, `vsandbox`, `vos_smp`).
- **Abstract-domain abstentions (`abstract_domain_inconclusive`):**
  - Left-shift `>= 21` (`base_ms << 21`, `vhook`); variable shift `1 << (blk & 7)` (`vos_fs`); parity alternation `(gen & 1) != ((gen + 1) & 1)` (`vos_fs`).
  - Bitwise antisymmetry `(a & b) == a and (b & a) == b => a == b` (`vpkg`); bitwise subset + disjointness contrapositive (`vsandbox`); `hash & (sc - 1) < sc` (`vcache`); `((t + 1 + p) & 7) != t` (`vos_smp`); shift/OR bitfield pack/unpack round-trips (`vsandbox`, `vos_cap`, `vos_smp`, `vos_ipc`).
  - Full-64-bit `cur > MAX - delta` / `ttl_ms <= MAX - now_ms` (`vcache`, `vstream`); `u32` cast across `%` (`vstream`); `i64 -> u64` XOR sign-flip (`vdb_sql`); `lo + ((hi - lo) >> 1) < hi` (`vdb_sql`); mixed `div`/`shift` & `>> 2` vs `/ 4` (`vcodec_video`); `diff` of two `/ 4`s (`vcodec_video`); `bvudiv` passed into `MAX / b` (`vdb_sql`); nonlinear `div` after subtraction (`vbackup`, `vtui`, `vbench`, `vos_dhcp_ntp`); `requires a >= b` vs `a > b` (`vhook`); disjunctive `ensures a or b` (`vproxy`).
  - `with Summary` makes callees opaque (`__call_0`) and leaves `{"__call_0":0}` in witnesses (`vos_fs`, `vos_pe32`).

### PP-82 — Note: `apps/vweb/*-vweb` fleet rebuild pending
- Existing binaries `adoptuj-vweb`, `faktury-vweb`, `filomenka-vweb`, `kmspraha-vweb`, `nms-vweb`, `vsmarsovice-vweb` predate the `09:41` `vweb_runtime.vlv` edit (and `vacme.vlv:54:42` blocks rebuilding `vstack-ultra` until fixed).

---

## Wave 7 — Full Certification, Dual-Verifier (Z3 + Lean 4.16), Wave 21–25 & Bare-Metal QEMU Boot (`PP-83`–`PP-89`)

### PP-83 — Verified RESOLVED across Waves 21–25 (`54fb05a`)
- **`PP-46` (CT `.secret`/`declassify_ct`), `PP-49` (32-slot ABI), `PP-51` (pure `loop max`), `PP-52` (`sys_getenv_ptr`), `PP-59` (`--target bare-x64` + 27 `hw_*` opcodes — `VelvetOS` booted live on QEMU+OVMF!), `PP-63` (`implies`/`iff`, tuple desugaring & `.k`), `PP-65` (`std/sha512.vlv` + `mul_hi` Poly1305 fix), `PP-66` (`witness_found` + `"name"`), `PP-68` (`exit 128+sig` on pure traps), `PP-70` (`ptr_of(tmp)`), `PP-71` (`mmap` ptr wrap), `PP-72` (string/const length checks), `PP-75` (`std/linux.vlv` wrappers):** ALL verified live!
- **`apps/` fixed:** `vacme.vlv` HTTP-01 lengths (`103→106`, `42→48`), `vblocks_demo.vlv` `sys_getpid`, `vweb_runtime.vlv` `0700` dir, `vdb.vlv` `0600` test helpers, `vcodec_png.vlv` & `vcodec_lz4.vlv` 32 remaining `u32(ptr_read_u8(...))`, `ed25519`/`ed25519_core`/`aead_poly1305`/`x25519` branchless CT-hardened, `test_vos_elf.vlv`, `test_vcodec_deflate.vlv`, `vcodec_bench_all.vlv`, `vsearch_cli.vlv`.
- **Remaining in `apps/httpd/` & `crypto/` (not edited — isolated):** `apps/httpd/httpd_sys.vlv:44` duplicate `sys_getpid()` breaks 5 legacy apps; `crypto/velvet_tls13_ktls.vlv`, `crypto/velvet_tls13_client_lib.vlv`, and `apps/httpd/velvet_httparena_v7.vlv` need only ~4–6 line `declassify_ct()`/`H_404` updates (verified in `/tmp/vcert_audit/tls13_pp46/`).

### PP-84 — CRITICAL `--cert` / `vlv_x86_tv` blockers (root causes pinpointed!)
- **Status:** `open` | **Severity:** CRITICAL (blocks `--cert` / `.vcert` on real `cap(io)` apps & some pure cores)
- **1. Missing opcodes in `velvetc/vlv_x86_len.vlv:35-150` (`x86_step_len`):** missing **`0x88` (`mov r/m8, r8`)**, **`0xC6` (`mov r/m8, imm8`)**, and **`0x66 0x89` (`mov r/m16, r16`)**. Returning `0` desynchronizes Pass 1 mid-`bytes_copy`, causing EVERY `cap(io)` binary to falsely fail with `REJECTED [x86_tv:unverifiable_syscall_cfg]`!
- **2. Soundness gap (`repro_wu8s.vlv`):** an unbranched `41 88 01` *passes* `--cert` even though `x86_step_len` fails to decode it!
- **3. Missing `48 83 7d <disp8> 01`** (`cmp qword ptr [rbp+disp8], imm8`) in `x86_tv` on spilled frames (`vdb_wal_pure`).
- **4. `x86_tv:stack_frame_mismatch` at `>= 9` scalar ABI slots** (vs Wave 24's 32-slot frontend!) (`vhttp_req_pure`, `vshield_rule_pure`, `vos_pager_pure`).
- **5. `x86_tv:lift_failed reason=sym_dag_err`** on branching predicates (`vgm_classify_fn`, `vgm_branch_name_char_ok`, `vhttp_req_pure::window4_has_injection`) and runtime modifier wrapper `call` (`e8`) (`mvcc_ledger`).
- **6. `x86_tv:unverifiable_syscall_cfg` on 32-iter `for` reading `.secret` `state` array** (`cert_min_secstate.vlv`) and on indirect `cap(io)` syscall helper calls.
- **7. `x86_tv` prover abstentions** (`abstract_domain_inconclusive`) on `vblob_core` (2), `vstream_core` (3), `vcodec_video_core` (9), `vfuse_core` (3), `vdb_merkle_core` (1), `vos_fs` (3).
- **8. `--cert --axioms` rejected** as `invalid_flag_combo` (`velvetc/velvetc.vlv:190`).

### PP-85 — Constant-Time (`--verify-ct` / Wall-2) & Reversibility (`prove-cli reversible`) gaps
- **Status:** `open` | **Severity:** High (security soundness)
- **1. Silent constant truncation > `w` in `prover_rev.vlv:142`:** `w=8 (ite (ult v0 256) v0 0)` silently masks `256 -> 0` and reports `disproved` instead of rejecting out-of-range constant!
- **2. Wall-2 over-taints caller of `.secret -> public` helper calling `declassify_ct(...)`** (`velvetc/vlv_frontend_core.vlv:11131`).
- **3. `velvetc --verify-ct` returns `rc=0` on errors** (`missing_width` / `stdin_read_failed` exceeding `S26_IN_CAP`), and `velvetc --check` without `--allow-cap` returns `rc=0` on `REJECTED [wall2:capability_denied]`.
- **4. `PP-79` still open:** `declassify_ct(...)` rejected by Wall-1 pure prover (`ast_kind=7: call`).
- **5. `prover_s26_cli.vlv` diagnostics:** `"unknown"` lacks `"reason"`; `"collision"`/`"mismatch_x"` omit `pub=` variable values; `velvetc --verify-reversible` rejects `.vlv` files and `--out`.
- **6. Wall-1 `.wrap` subtraction checked by destination type** rather than operand types (`repro_wrap_sub.vlv`).

### PP-86 — `--export-lean` (15/26 PASS, 0 `sorry`!) & `--export-smt2` (0 soundness bugs across 3,686 Z3 queries!) fixes
- **Status:** `open` | **Severity:** Medium
- **4 exporter fixes to take Lean 4.16.0 from `15/26` → `26/26`:**
  1. Emit typed integer literals `(N : BitVec W)` inside compound `HAnd`/`HAdd`/`HShiftLeft` (`vdb_core`, `vdb_wire_core`, `vos_cap_core`, `vos_pe32_core`, `vvault_core`, `vshield_rule_pure`).
  2. Emit `BitVec.truncate 32` on narrowing `ite` branches & returns (`vdb_wire_core`, `vos_fb_core`, `vshield_rule_pure`).
  3. Only include referenced defs in `simp only [...]` (avoid `simp made no progress` on `vcodec_video_core`, `vdb_wire_core`, `vtui_core`).
  4. Emit `BitVec.umod_lt` / `Nat.mul_le_mul` instead of raw SAT bit-blasting (`vfuse_core`, `vproxy_core`, `vstream_core`, `vos_fb_core`).
- **Exporter coverage:** `--export-smt2` rejects value `struct`s, payload `enum`s, and tuples (`smt2_fn_sig_ok`, `velvetc/vlv_frontend_core.vlv:30455-30472`); `--export-lean` drops them with misleading `-- skipped stateful helper/obligation`.

### PP-87 — `??(...)` synthesis / `egraph` / `superopt` / `--lift-wasm` findings
- **Status:** `open` | **Severity:** Low-Medium
- **`PCG_MAX_ROWS=64` cliff** on direct high-popcount 64-bit masks (inverted `(and v0 (not v1))` solves in 2–13 rounds).
- **`velvetc` rejects `ninp=0`** even though `prove-cli synth -` supports `0..8` (`velvetc/velvetc.vlv:4771`).
- **`prove-cli superopt` reports `"kept"` (rc=0) instead of `"unknown"` (rc=2)** on `w=64 (mul v0 7)` timeout; hardcoded constant pool misses `255`; `egraph` misses 6 standard bit-twiddle rules.
- **Backend peephole opportunities:** `xor $0xFFFFFFFFFFFFFFFF` → `not %r10`, `*7` → `shl 3; sub`, and `add rax, 0x0` DCE.
- **`--lift-wasm`:** lifts only `f0`, drops range preconditions (`15 + p0` fails `--check`), and caps recorded exports at `128` (`vlv_wasm_lift_check.vlv:374`).

### PP-88 — Wave 24 frontend / prover ergonomics gaps
- **Status:** `open` | **Severity:** Low-Medium
- **`\uXXXX` string literal escapes** truncate to raw low bytes (`vvid_player_demo`: `\u256d` → `0x6d`).
- **Hard-coded include depth limit (`depth >= 4`)** with opaque `cannot_open_include` error (`velvetc/velvetc.vlv:978`, hit by `test_vcloud_ingress.vlv`).
- **`modifier` parser calls `parse_expr()` instead of `parse_contract_expr()`** (`velvetc/vlv_frontend_core.vlv:9008-9051,9628-9668`), blocking `implies`/`iff` inside `modifier` blocks; parenthesized `implies`/`iff` also rejected in top-level `law`.
- **Enum/struct rough edges:** `vlv_frontend_core.vlv:23073` rejects `u32`-helper calls inside `struct`/`enum` pure fns; non-inlined `enum` calls abstract to `__call_N` (false `disproved` AND spurious `witness_found` on empty interval!); `PP-49` pure call arity inside `law` still capped at 8 args; `too_many_vars` fires below 32-slot ABI; `tuple_lit` bare tail (`ast_kind=37`) & `struct`-param `tuple_return` fail Wall 1; `cap(io)` refined params omit entry `ud2` trap.
- **Wave 22 `page_up` prover rule is 4KB-only** (`2M`/`1G` abstain on range bounds).
- **Test capsules (`test` blocks):** absent from `docs/SPEC.md` and `velvetc/` (all tests use `fn main()` harnesses).

### PP-89 — Minor Wave 25 (`--target bare-x64`) & `apps/` polish
- **Status:** `open` | **Severity:** Low
- **`vos_fs.vlv` emits SSE4.2 `crc32`** unconditionally (needs `-cpu max`/`+sse4.2` on QEMU; add CPUID check or soft fallback for baseline `qemu64`).
- **`pack_elf64_bare_v4`** emits a zero-length `.rodata` `PT_LOAD` when `rodata_len == 0` (valid, slightly noisy).
- **`vstream.vlv` defaults:** creates dirs `0755` / files `0644` (hardened externally by `vcloud_data_node`).
- **`vcuriosity-v3`:** `97 KB` `/api/profiler/svg` exceeds `vc_gz_buf` `60 KB` gzip cap.

---

## Wave 26 — Prover, `bare-x64`, SPIR-V, YMM & Wall-1/2 Fixes (Bootstrapped 6/6 Match)
- **`PP-59` (`bare-x64` polish):** `--bounds-check` lowers `opc 203` to 13B `cli; hlt; jmp -3` and `opc 135` to `BARE_SYS_TRAP_TPL` (skipping `OOB_TRAP_TPL`; `vos_bare_kernel --bounds-check` passes with 0 syscalls); omits empty `.rodata` `PT_LOAD` when `rodata_len == 0` (`PP-89`); rejects `--target bare-x64 --crash-trace` explicitly; adds `hw_cr2()` (`(238, 9)`) and `hw_swapgs()` (`(240, 8)`); formats `ERROR [x86_backend:unsupported_vir] opc=... imm8=... (...) fn=...` once (silencing speculative child stderr).
- **`PP-79` (`declassify_ct` in Wall-1):** Identity-lowered `BI_DECLASSIFY_CT` across all 6 Wall-1 handlers (`jx_infer_d`, `json_emit_expr_raw`, `mx_ty`, `mx_ok`, `expr_is_math_ok`, `proof_infer_ty`); `law f_id(x: u64.secret): declassify_ct(x) == x` proves! (`vcrypto_ct_core.vlv` clears `PP-79` and hits `sub_env` overflow noted in `PP-80`.)
- **Prover abstentions fixed (`prover/prover_solver.vlv`, `prover/prover_refute.vlv`):**
  - `ve_mem_core.vlv:316` (`handle_roundtrip_gen`): widened `match_shift_pack_cancel` for `BitAnd(u32, Shr(u64, ...), 0xFFFFFFFF)` + `ty_edge_preserving` (`test_ve_mem` & `vengine` pass!).
  - `fuzz67 seed_67090_a5_p2bool.vlv`: added sound backward target-inversion refuter `try_refute_invert_targets(f)` gated by `verify_concrete_witness()` (now returns `disproved` with concrete witness!).
  - `nms_inj` 4-var injectivity: added exact `lin_try_eq_euclidean` (`K*Q + R == 0`) + `OpKind.Ne` with `hv == 0`.
  - `ve_anim_core.vlv`: added `Shr` support in `lin_div_const_parts` and O(1) DBM lookup on unsigned `Sub` under `sp_out[1] == 1` (`m1`/`m2`/`m3` all proved!).
- **SPIR-V backend (`gpu/backends/vlv_spirv_backend.vlv`):** replaced dead `opc 13` with real unsigned div/mod `22`/`23`/`85`/`86`, `sc_imm_add`, `reg_p[0] = 255` (incl. `156`), and hardened `sc_lbl_merge[tl]` (`test_ve_vk` live Intel RPL-S GPU PASS!).
- **AVX2 YMM allocator (`vlv_frontend_core.vlv`, `vlv_x86_backend_core.vlv`):** added `ymm_cnt[2]` scope floor + `sk == 10` restore + `BI_SIMD_END` clamp, fixed overflow error `44 → 45` (`too_many_simd_regs`), and added `vd` to `ymm_use_mask` for RMW ops `vfmadd231ps`/`vpdpbusd` (`test_ve_vfx` PASS!).
- **Frontend / robustness / diagnostics:** fixed `std/mods.vlv` silent exit-2 (`last_child_status[0]`); `fn_suf_ord` ordinal suffixes for repeated modifier clauses (`ve_scene_core.vlv`); `stmt_always_returns` (`std/ieee754.vlv`); `PP-51` `fn_flags[fid] |= 128` fails closed under `--allow-cap` on pure `loop max` without `invariant`; `PP-63` `tail0` normalization (`nk 17(37) → nk 30`) + `ERR_TUPLE_OOB` (`err_kind == 65`); `PP-49` `vir_temp_slots, limit=247` (`err_ovf_tbl[0] = 53`); `u64(f64)` `WARN_FLT_BITCAST` warning; `wall2:capability_denied` reason hints; `EINTR` (`-4`) retries in `velvetc.vlv` / `prover_main.vlv`, `mmap` `-errno` check, and `env_gen[0]` bumps on `env_bot`.
- **Apps / crypto (working tree):** fixed `apps/httpd/httpd_sys.vlv:44` duplicate `sys_getpid()` (unblocks `konvokace`, `nms`, `velvet_httpd_te`, `velvet_httpd_v3`), `apps/vgitdb/vgitdb.vlv:147` `crc32c_bytes_seeded` (`crash-test` 4/4), `crypto/velvet_tls13_client.vlv:26` (`88→86`), `crypto/velvet_tls13_ktls.vlv:189` (`52→54` + `declassify_ct`), and `crypto/velvet_tls13_client_lib.vlv:66,77,87` (`declassify_ct`).
- **Remaining fresh backlog:** `PP-84` (`--cert` / `vlv_x86_tv` missing `0x88`/`0xC6`/`0x66 0x89` + `>=9` slot stack frame), `PP-85` (`prover_rev` const mask, `declassify_ct` caller over-taint, `--verify-ct` exit codes), `PP-86` (Lean 4.16 4 fixes `15/26 → 26/26` + SMT2 structs/enums/tuples), `PP-87` (`PCG_MAX_ROWS`, `ninp=0`, `superopt`), `PP-88` (`\uXXXX` escapes, include depth 4, `implies`/`iff` in `modifier`), `apps/httpd/velvet_bench_v3.vlv:280` (`cap(net)` vs `cap(io)`), and `tlsc_aes_sbox_ct` / `aes_sbox_ct` `.secret` propagation.

---

## Wave 8–10 & Wave 26 Live Verification Findings (`PP-90`–`PP-96`, `1fb70ea`)

### PP-90 — Wave 26 (`1fb70ea`) Verified Status Delta & New `vcrypto_ct_core` Overflow
- **Status:** `open` (partial fixes verified) | **Severity:** High
- **Confirmed FIXED on `1fb70ea` (`apps/vbench/wave26_probe.vlv`, 15/15 proved):**
  - `PP-79`: Wall-1 `declassify_ct(x)` proves (`law f_id(x: u64.secret): f(x) == x` proved) and inline `declassify_ct(s ^ 1)` in `main()` passes.
  - `PP-49`: 8-arg pure calls in `law` prove.
  - `PP-51`: imperative `loop max` with `break` (`cap(io)`) passes; pure `loop max` without `invariant` under `--allow-cap` now fails closed (`rc=3`).
  - `PP-63`: unparenthesized `implies`/`iff` in top-level `law` and bare tuple tails after `let` bindings pass.
  - `PP-59`/`PP-89`: zero-length `.rodata` `PT_LOAD` is gone (`2` `PT_LOAD` segments when `.rodata` is empty); `--target bare-x64 --crash-trace` cleanly rejects (`rc=2`).
  - `wall2:capability_denied` now properly exits `rc=2` instead of `0`.
- **NEW blocker & still-open regressions on `1fb70ea`:**
  - `apps/vcrypto/vcrypto_ct_core.vlv` clears `PP-79` then hits **`ERROR [compile:table_overflow] (sub_env) at vcrypto_ct_core.vlv:54:30`** (`rc=2`, with and without `--allow-cap`).
  - `PP-85.2` caller over-taint still rejects (`rc=2`): calling `.secret -> u64` `declassify_ct` helper from `main()` (`secret_compare_or_bool_op`) or pure `outer(x)` (`secret_return_mismatch`).
  - `PP-49` 9-arg pure call in `law` still fails (`pure_call_exceeds_8_args`).
  - `PP-63`/`PP-88`: parenthesized `(a == 0 implies ...)` in `law`, `implies`/`iff` in `modifier`, and tuple OOB `.2` still return `ERROR [syntax:unexpected_token]` (`rc=2`).
  - `PP-89`: `apps/velvetos/vos_fs.vlv:178` still emits unconditional SSE4.2 `crc32 %rcx,%rax` (`23` insns total).
  - `x86_tv` abstentions unchanged across 5 sampled pure cores (`vblob_core`: 2, `vstream_core`: 3, `vdb_merkle_core`: 1, `vfuse_core`: 3, `vos_fs_core`: 3).

### PP-91 — `prove-cli eq -` Absent, `egraph` Constant-Fold Cert Gap & `superopt` Coverage
- **Status:** `open` | **Severity:** Medium-High
- **`build/prove-cli eq -` does not exist** — returns exit `2` `{"verdict":"error","reason":"unknown_subcommand"}`. Hit independently by `vtest_prop_gen`, `vcegis_optimizer`, and `vgit-v4`.
  - Workarounds used in `apps/`: `vcegis_optimizer` reduces equivalence to `prove-cli ct -` via `(ite (eq orig cand) 0 v7)`; `vgit-v4` invokes `prove-cli synth -` with unused dummy `hole=vK` over `(eq expr_a expr_b)` (producing genuine RUP/VCRT1 proofs).
- **`prove-cli egraph -` constant-fold cert bug:** on `(add (add (shl 144 1) 112) (add (shl 24 2) (shl 8 1)))`, correctly extracts `"new_expr":"512"` (cost `6 -> 0`) yet emits `"verdict":"unknown","rup_bytes":30,"vcrt_ok":false` (`rc=2`).
- **`prove-cli superopt -` coverage:** proves `(mul v0 3/5/9)` (`154 KB`/`459 KB`/`751 KB` RUP!) and powers of 2, but leaves `(mul v0 6/7/10/12/60/100)` unchanged.
- **`prove-cli ct -` directive:** requires `sec=` (not `secret=`), and `leak.pub` reports only one public var index (full vector lives inside `test_snippet`).
- **`prove-cli verify-cert` against `.so`:** fails with `reject_code=17` (binds to pre-export `.elf` instead of `.so`).

### PP-92 — `x86_tv` Missing Encodings, Diagnostic Off-By-1 & Wall-1/Frontend Gaps
- **Status:** `open` | **Severity:** Medium-High
- **`x86_tv:lift_failed` gaps:** missing `4c 39 45 b0` (`cmp [rbp-0x50], r8`), `48 83 7d <disp8> <imm8>` (`cmp qword [rbp-disp8], imm8`), `48 81 7d c8 00 01 00 00` (`cmp [rbp-0x38], imm32`), `48 c1 f8 20` (`sar rax, 32`), `and reg, reg; je` (`0f 84`), non-leaf `e8` calls inside `x86_tv`, mixed-width `enum` payload subtraction, 2-hop arithmetic abstention, and `summary_call_abstract`.
- **Struct-return summary abstraction (`velvetc/vlv_frontend_core.vlv:21701`):** any `struct`-returning function with `fn_ens_head[fi] != 0` is abstracted to opaque `__call_k` inside `law`/`witness` even with `with Inline`; duplicate calls create independent `__call_0`/`__call_1` summaries. (`vmod_algebra` worked around via `law` instead of `ensures`.)
- **Modifier / syntax gaps:** no postfix `.field` on `proceed(...)` (`proceed(f).val`), no top-level `witness` (only inside `modifier`), `.wrap` is type-level only (`(x).wrap` rejected), tuple arity capped at `4` (`vhttp2_zero_copy_bench`, `vfuse_fusion_engine`), `align(32)` rejected on local `let` (`vc_semantic_search`), nested `if` statements rejected in pure Wall-1 functions (`vdb_proof_index`, `ast_kind=13`), `include` rejected on `velvetc` stdin (`-`) and absolute paths (`disallowed_include_path`), `cap` is a reserved keyword.
- **Lean 4.16 exporter minor issues:** emits `Float` on mixed unit+payload `enum QuietEvent` (`vcuriosity_pure`), drops `u64(sh)` widening (`vqueue_pure`), `bv_decide` timeout on `vproxy_core_sub` `BitVec.umod` & symbolic `64x64` mul mono.
- **Cert size:** `vcuriosity_pure --cert --superopt` emitted a `157 KB` RUP `.vcert` (`--emit-so` emitted `1,696 B`).

### PP-93 — `--target bare-x64` Hardware & ABI Ergonomics
- **Status:** `open` | **Severity:** Medium
- **Missing intrinsics:** `fn_addr()` (runtime handler addresses for IDT/tasks), `hw_sgdt()`, `hw_sidt()`, and far-jump/`CS` reload.
- **UEFI handoff:** `bare-x64` `_start` calls `main()` with `0` args, hiding Microsoft x64 ABI `rdx = EFI_SYSTEM_TABLE*` (forced `vos_bare_acpi` to scan CMOS-bounded RAM top-down for `RSDP`).
- **Host/bare-x64 split:** `hw_mfence()` rejected on Linux usermode (`unsupported_vir`); `apps/velvetos/vos_ipc.vlv` imports `std/linux.vlv` (`sys_clock_gettime_ns`), preventing direct bare-x64 reuse.
- **No `loop` without `cap(io)` in helper functions** (hit by `vos_bare_vnet` `vn_csum_fold` and `vfuse_fusion_engine` `vfe_popcount64`).

### PP-94 — `apps/` Cross-Module Library Quirks (Non-Compiler)
- **Status:** `open` | **Severity:** Low-Medium
- `apps/velvetos/vos_smp.vlv` hardcodes `vosm_apic_id[c] = c * 2` (`0,2,4,6`), mismatching real QEMU `-smp 4` MADT LAPIC IDs (`0,1,2,3`).
- `apps/velvetos/vos_fb.vlv` bitmap font glyph `'>'` (`62`) is horizontally flipped (looks like `'<'`), and `'1'` (`49`) has a heavy bottom serif; `vfb_surf_draw_text` requires `slice[u8]` rather than `const [u8]`.
- `apps/velvetos/vos_fs.vlv` superblock lacks a UUID field (worked around in `vos_bare_v3` via `/etc/uuid`).
- `apps/vsandbox/vsandbox_core.vlv` BPF verifier is seccomp-specialized (`LD.W` 4B-aligned `k <= 60` only); lacks `LD.B`/`LD.H`/unaligned `LD.W`/`ALU.AND` for classic packet BPF (`vshield_bpf_fusion`).
- `apps/vcodec/vcodec_deflate.vlv`: `vcdd_deflate_fixed` zeroes the full `64 KiB` LZ77 hash table on every call even for 1.3 KB payloads (`vhttp2_zero_copy_bench`).
- `apps/vhttp2/hpack.vlv`: `vhp_encode_header_s` linearly scans all 61 static+dynamic entries per header (~620 comparisons/req for 9 headers), forming the `4.10 µs` warm-epoch floor.
- `apps/vcrypto/ed25519_core.vlv`: `ved_verify` RFC 8032 non-cofactor check accepts small-order `(A=T, R=T, S=0)` (`37/128`).
- `apps/vbackup/vbackup.vlv`: `vbk_repo_close` absent (wipe placed in `vbk_repo_destroy`); `vbk_live_contains` uses `bytes_eq` on public hashes; `vblob` checks `ved_verify` before `exp_sec`; `vpkg` creates files `0644`.
- `std/fmt.vlv` silently discards output and exits `0` if `fmt_init()` is omitted; uses `fmt_dec` (not `fmt_u64`), `slice_raw` (not `slice_from_ptr`); `\b` escape unsupported (`\u0008` works).
- `std/linux.vlv` lacks `sys_fchmod`, `O_DIRECTORY`, `O_NOFOLLOW`, `sys_argc`.
- `apps/vgit/vgit_branch.vlv`: `vgb_dag_add_fn` `proof` field conflates `.vcert` sidecar hash with AST equivalence (`vgit-v4` keeps `.vcert` hash in `vg4_fn_vcert_sha` and passes `""` into `vgb_fn_proof`).

---

## Wave 27 — `PP-84`–`PP-88`, Lean 4.16.0 (`15/26 → 21/26`), Security & Ergonomics (Bootstrapped 6/6 Match)
- **Promoted `build/` SHA-256 (6/6 `S2 == S3` deterministic match):**
  - `vlv_frontend`: `84d5d734a715c464`
  - `velvet-be`: `5702aaea4d6ff869`
  - `velvet-cert`: `461b90cf5a097884`
  - `velvet-interop`: `69f3c8215e258f10`
  - `prove-cli`: `81c36cb1997d382f`
  - `velvetc`: `b815af7af7071ab6`
- **`PP-84` (`--cert`, `vlv_x86_len.vlv`, `vlv_x86_verify_core.vlv`, `vlv_x86_tv_core.vlv`, `velvetc.vlv`):**
  - Added `0x88`, `0x8A`, `0xC6` (`/0`), `0x66 0x89`/`0x8B`, `0x84`, `0x0F 0xA2`, `0x0F 0x01 0xD0` in `vlv_x86_len.vlv` and matching CSR/frame checks in `vlv_x86_verify_core.vlv`.
  - Closed strict-pure fail-open on `x86_step_len == 0` in `fv_check_fn_cfg` (`return 4`) and `scan_region_syscalls` (`return -3`).
  - Added `0x83`/`0x81` memory-operand compare (`cmp [rbp+disp], imm`) in `exec_x86_region`.
  - Added read-only `[rbp + 16 + 8*k]` caller stack-arg lookup for ABI slots `8..15` (`stack_arg_unsupported` for `>= 17`; 9-param pure `sum9` now certifies cleanly: `CERTIFIED [velvet:stage70]`).
  - Memoized `s_subst_memo` with generation-stamped cache to stop exponential DAG blowup on `sym_dag_err`.
  - Enabled `--cert --axioms` (runs full `--cert` pipeline and emits axioms receipt to `stderr` on success).
- **`PP-85` (`prover_rev.vlv`, `prover_s26_cli.vlv`, `vlv_frontend_core.vlv`, `velvetc.vlv`):**
  - Stopped silent constant truncation `> w` in `prover_rev.vlv` (fail closed `PRV_UNKNOWN` + `"reason":"const_out_of_range"`, `rc=2`).
  - Fixed Wall-2 `declassify_ct` caller over-taint (`vlv_frontend_core.vlv:11402`).
  - Replaced bare `wait4` calls with `wait_child_reap` (`EINTR`-safe) in `run_pipe_stage` / `run_frontend_combined`.
  - Added `"reason"` + `"pub"` values to `prover_s26_cli.vlv` (`reversible`/`verify-inverse`) and forwarded `--out` on `--verify-ct`/`--verify-reversible`.
  - Added `lookup_math_var_wrap` so Wall-1 checks `.wrap` operand types (params, locals, fields, `result`) even for non-`.wrap` destinations (`wrap_sub` & `wrap_sub_u8` now prove!).
- **`PP-86` (`vlv_frontend_core.vlv` — Lean 4.16.0 exporter `15/26 → 21/26`):**
  - Added `out_push_fn_suf` (`fn_suf_ord` ordinal suffixes across Lean, SMT2, and axioms).
  - Fixed Lean 4.16.0 exporter: typed BV literals in `nk == 3`/`nk == 6`, cross-width BV widening in `==`/`!=`, **`ml_tok`/`ml_ty` tracking for `let` bindings** (fixes dropped `u32(...)` casts and **critical soundness bug** where signed `i64` `r_end_64`/`d` in `vos_fb_core` emitted `BitVec.ule`), precise `simp only` collection, `nk == 50` (`f(x).k`) via `tuple_proj_pure_ast`, accurate skip comments, `fn_ret_arity < 2` guard, and non-zero exit on exporter buffer overflow.
  - Verified live with Lean 4.16.0 (`rc=0`, 0 `sorry`): `vdb_wire_core`, `vos_cap_core`, `vos_pe32_core`, `vcodec_video_core`, `vdb_core`, `vtui_core`. (Remaining 6: `vshield_rule_pure` line 323 `ite` literal typing; `vos_fb_core`/`vfuse_core`/`vproxy_core`/`vstream_core` need Fix #4 helper lemmas; `vvault_core` eager `let` subst blowup.)
  - Full `QF_BV` struct/payload-enum/tuple lowering in `--export-smt2` designed and queued for Wave 28.
- **`PP-87` (`prover_cegis.vlv`, `prover_egraph.vlv`, `vlv_wasm_lift_check.vlv`, `velvetc.vlv`, `vlv_x86_backend_core.vlv`):**
  - Allowed `ninp=0..8` in `??(...)` (verified `??(8, 0, 0, "(eq v0 42)")` passes!).
  - Fixed `superopt` returning `"kept"` → `"unknown"` on timeout/abstention, added `255` to const pool (verified `w=8 (and v0 255)` → `v0` with `vcrt_ok:true`), raised `PCG_MAX_ROWS`/`PCG_MAX_ROUNDS` `64 → 256`, and added `~x+1 -> -x` / `x+(-y) -> x-y` `egraph` rules.
  - Bumped `--lift-wasm` export cap `128 → 256` (`exp_names` `4096 → 8192`).
  - Added backend peephole tag `40` (`xor -1 → not r64`, 3B) and dead identity DCE (`x+0/x-0/x^0/x|0` when FLAGS dead). (Tag `41` `*7 → mov; shl 3; sub` was reverted after `fuzz_stage67` flagged 10 abstentions and 10B > 9B `mov; imul`.)
- **`PP-88` (`vlv_frontend_core.vlv`, `velvetc.vlv`, `prover_solver.vlv`, `apps/konvokace/konvokace.vlv`):**
  - Fixed full `\uXXXX` UTF-8 escapes (distinct `\xHH` states `6`/`7` so `\xff` stays 1 byte; companion fix `K\u00c4\u008d` → `K\u010d` in `konvokace.vlv:1539`).
  - Raised include depth `4 → 12` with `REJECTED [velvetc:include_depth_exceeded]` (verified relative depth-6 include chain!).
  - Switched all 7 `modifier` sites to `parse_contract_expr()` and added parenthesized `implies`/`iff`/`=>` support via `in_contract_expr`.
  - Added entry `TRAP_UD2` for `cap(io)` refined params (`g(0)` traps SIGILL exit `132`).
  - Exempted `enum` in `expr_is_math_ok`, emitted enum discriminant disjunction for `__call_k`, raised pure call arity `8 → 16` (12-arg `law` proved!), reclaimed `g[47]` (`jk == 17`) + finished `2048 → 4096` `sub_env` bounds (`vcrypto_ct_core.vlv` clears `:54:30` and now hits `json_stack` at `:207:4`), and widened `page_up` prover mask cap to `1G` (`1073741823`; 4K/2M/1G all proved!).
- **Apps & crypto (live-verified):** `apps/httpd/velvet_bench_v3.vlv:278` (`cap(net, io)`), `apps/httpd/httpd_sys.vlv` (removed dup `sys_getpid()`), `apps/vgitdb/vgitdb.vlv` (`crc32c_bytes_seeded`, crash-test 4/4), `crypto/velvet_tls13_{client_guardrails,client_lib,ktls}.vlv` (AES S-box `.secret`, both self-tests pass).
- **Wave 27 regression suite results:** `PAINPOINTS_REGRESSION_PASS (40/40)`, `STAGE25_PASS` (live Intel RPL-S GPU 256/256), `test_std_stage43` PASS, `test_ve_vk` PASS, `test_ve_vfx` PASS (`0.445 ms` AVX2 vs `7.569 ms` scalar), `test_ve_mem` PASS, `fuzz_stage67` **`259/260 (miscompiles=0, abstentions=0, superopt_mismatch=0, def_compile_fail=1)`**, `vshowcase --cert` `8/14`.
- **Triage & Wave 28 queue:** `apps/vbench/vfuzz_crypto.vlv` genuinely calls `cap(io)` `std/sha512.vlv` and passes `--check --allow-cap`; `apps/vdns/vdns_core.vlv` hits `split_budget_exhausted` in `vdnc_hdr_self_check`; `apps/vcrypto/vcrypto_ct_core.vlv` hits `json_stack` at `:207:4`; Lean Fix #4 (`umod_lt`/`div_add_mod`/`mul_le_mul`), `vshield_rule_pure:323` `ite` literal typing, `vvault_core` `let`-subst blowup, full `--export-smt2` `QF_BV` struct/enum/tuple lowering, `PP-91` (`prove-cli eq -`, `egraph` const-fold cert), `PP-92` (`x86_tv` remaining encodings), and `PP-93` (`bare-x64` intrinsics).

---

## Wave 11 & Wave 27 (`0eace48`) Live Verification Findings (`PP-95`–`PP-98`)

### PP-95 — Wave 27 (`0eace48`) Live Re-Check Delta
- **Status:** `open` (major wins confirmed) | **Severity:** High
- **Confirmed FIXED live on `0eace48`:**
  - `PP-85.2` `declassify_ct` caller over-taint: `outer(x: u64.secret) -> u64 = d_helper(x) + 1` clears Wall-2 cleanly (Wall-1 even catches `+ 1` overflow witness `u64::MAX - 1`).
  - `PP-49` pure `law` arity (`8 -> 16`): `sum12(...) <= 12` proves.
  - `PP-63`/`PP-88` parenthesized `implies`/`iff` and `implies` inside `modifier` both prove.
  - `PP-86` Lean 4.16.0 exporter: `vdb_wire_core.vlv` and `vos_cap_core.vlv` both verified live `lean_rc=0` (`0` sorry).
- **Still open / new findings live on `0eace48`:**
  - `apps/vcrypto/vcrypto_ct_core.vlv` clears `:54:30` `sub_env`, now hits **`ERROR [compile:table_overflow] (json_stack) at vcrypto_ct_core.vlv:207:4`**.
  - **NEW Lean 4 exporter literal-width bug (`apps/vcrypto/ed25519_core.vlv:386:37`):** emits `((2251799813685229 : BitVec 32) - (1 : BitVec 32))` where `BitVec 64` is expected (`ed_lean_rc=1`).
  - **`--cert` / `x86_tv` abstentions unchanged** on all 8 sampled cores (`vblob_core`, `vstream_core`, `vdb_merkle_core`, `vfuse_core`, `vos_fs_core`, `vcache_crdt_core`, `vqueue_eo_core`, `vdemand_graph_core` — all `rc=3`, `abstract_domain_inconclusive`).
  - **`x86_tv:lift_failed` on 3 new Wave 10–11 cores:** `vmod_algebra.vlv` (`pipe_write_guarded`, `e8 ed 00 00`), `vdns_dnssec_core.vlv` (`vds_cmp_triple_consistent`, `sym_dag_err`), `vmail_auth_core.vlv` (`vmac_spf_step_eval`, `sym_dag_err`).

### PP-96 — New `x86_tv` Bugs, `cabi:so` Limit & Wall-1/Lean Exporter Gaps (Wave 11)
- **Status:** `open` | **Severity:** Medium-High
- **`x86_tv` `malformed_json` compiler bug (`apps/vobs/vobs_alert_core.vlv`):** `let sil: u32 = if supp_flags == 1 or supp_flags == 3 { 1 } else { 0 }` passes Wall-1/SMT2/Lean/WASM but fails `--emit-so` with `FAIL x86tv_va_eval_pipeline -> {"status":"error","msg":"malformed_json"}` (workaround: flat `if/else if`).
- **`x86_tv` missing `cmp [rbp-disp8], r14` (`4c 39 75 d0`/`d8`):** hit by `vpkg_lock_core` (`>= 7` params or 6-param callee spilling) and sibling `vpkg_core.vlv` (`vpkc_semver_compat`).
- **`x86_tv` `abstract_domain_inconclusive` patterns:** `u64` saturating add `if b <= MAX - a { a + b } else { MAX }` (`vqueue_eo_core`), dual-half subtraction `i64(pn >> 32) - i64(pn & 0xFFFFFFFF)` (`vcache_crdt_core`, while 2-arg `vcrdt_pn_val_pair(p, n)` passes!), and `x86_tv` `summary_call_abstract` false `disproved` (`vc_wasm_orbit`).
- **`cabi:so` 8-arg SysV thunk limit:** `vvault_kms_core.vlv` passes `x86_verify=OK` & `x86_tv=PROVED`, then exits `11` (`ERROR [cabi:so]: SysV x86-64 thunk supports at most 8 scalar args`).
- **`--emit-so -o <prefix>` omits `.so` extension** (emits `<prefix>` instead of `<prefix>.so`).
- **Lean 4 `bv_decide` timeouts on 64-bit BV AC sums:** `vqueue_eo_core.vlv` (`208/212`, 4 AC-sum timeouts needing `acNf` hint); Z3 5s timeouts on 2 of those same sums.
- **`with Summary` inside `law` `requires` drops callee postconditions** (`vdb_mvcc_core`: spurious `disproved` witness on `mvcc_compute_gc_watermark` & `mvcc_rw_edge`).
- **Wall-1 abstract domain gaps (all proved immediately by Z3/Lean):** full 64-bit CT borrow/OR-fold (`vvault_kms_core`, `vidp_pkce_core`), `((a + 2^32) - b) & 0xFFFFFFFF` (`vdns_dnssec_core`), variable shifts (`vcache_crdt_core`, `vcloud_tenant_iso`, `vcluster_raft_core`), 2-var `popcount7` (`vcluster_raft_core`), and lack of opaque callee boundaries (`split_budget_exhausted` on `vqueue_eo_core`, `vpkg_lock_core`).
- **Minor syntax/ergonomics:** refinement ranges reject `const` names (`syntax:invalid_range`), `let` rejects array literals, `return` disallowed in `if` expression RHS, no `align(N)` on `state` arrays (AHCI/VirtIO DMA), `velvetc` error line numbers use flattened post-`include` offsets, `sys_rdtsc()` naming on `--target bare-x64`.

### PP-97 — Real Bugs Caught in `apps/vgit/vgit_v4.vlv` & Cross-Module Libraries
- **Status:** `open` | **Severity:** Medium
- **`apps/vgit/vgit_v4.vlv` record stride mismatch (`VG4_VERR_BOUNDS = 7`):** `VG4_REC_COMMIT` is `516` (line 141) vs `512` serialized (`+4 B`), and `VG4_REC_FN` is `772` (line 144) vs `752` serialized (`+20 B`), breaking `vg4_load_repo_verify()` above ~213 functions. Also: `VG4_MAX_SRC = 64 KB` / `VGB_MAX_FN_POOL = 256` / `VGB_MAX_COMMITS = 64`, `vg4_alpha_slot` clamps at 32 distinct IDs, `--laws N` stamps file count onto every fn, `--text` merge prints `THEIRS` when `--no-cap-escalation` blocks (`cap_blocked=1`), and no single-command `reset --hard`.
- **`apps/velvetos/vos_fb.vlv` glyph bugs:** `vfb_glyph_u64(60)` (`'<'`) and `(62)` (`'>'`) are swapped; `(40)` (`'('`) and `(41)` (`')'`) are horizontally mirrored; `vfb_surf_put_pixel` does not mark `vfb_meta` dirty.
- **`apps/vsearch/vsearch_vec.vlv:555-568` asymmetry:** `vsrv_brute_force_topk` recomputes norms on every doc for `COSINE` (no pre-normed/unrolled 64-dim path), making `BF_COSINE` `2.03–2.33x` slower than `BF_DOT`.
- **`apps/vfuse/vfuse_end_to_end.vlv` / `apps/vdb/vdb_proof_index.vlv`:** stale `vpi_exec_sort_seq_asc` dereferences NULL caller scratch pointers; `vpi_exec_amt_range_sum` reports `pages_touched = num_pages` instead of zone-map stats.
- **`apps/vcodec/vcodec_dyn_deflate.vlv` / `vcodec_png.vlv`:** `vcodec_dyn_deflate` lacks `BTYPE=00` stored fallback & bundled decoder; `vcodec_png` lacks `BTYPE=10` dynamic Huffman; `vcodec_video.vlv` static caps (`VCV_MAX_W=320, VCV_MAX_H=240`) block `512x384` directly.
- **`apps/vcodec_video/vcodec_semantic_diff.vlv` & `apps/vsandbox/vshield_bpf_fusion.vlv`:** define `fn main()`, preventing direct `include` as libraries (`velvet-fork/1` and classic-BPF helpers should be extracted into library modules).
- **`apps/vdb_sql/vdb_sql.vlv`:** lacks `EXPLAIN`, `COUNT(DISTINCT)`, `IS [NOT] NULL`, `%` modulo, and `all_visible_before_ts` page visibility watermark (per-row `vsq_row_visible` dominates scan cost).
- **`std/linux.vlv`:** omits `F_GETFL`. `std/proc.vlv` `proc_run_capture` runs `execve` with empty `envp` / no `$PATH`. `apps/vgit/vgit_v4_pack.vlv` assumes repo-root cwd for Corpus (a).

### PP-98 — `--target bare-x64` Hardware Notes (Wave 11)
- **Status:** `open` | **Severity:** Low-Medium
- `vos_fs.vlv` hardware SSE4.2 `crc32` triggers `#UD` on baseline QEMU `qemu64` (requires `-cpu max`/`+sse4.2`).
- VirtIO-GPU partial `TRANSFER_TO_HOST_2D` requires `offset = (y * width + x) * 4` (not `0`).
- `bare-x64` halts via `cli; hlt` rather than ACPI S5 poweroff or UEFI `ResetSystem`.

---

## Wave 12 Full-Stack Production Bridges (`PP-99`–`PP-101`, `0eace48`)

### PP-99 — Wave 12 Verified Fixes & Remaining Compiler/Stdlib Gaps
- **Status:** `open` | **Severity:** Medium
- **Confirmed FIXED out-of-repo on Wave 27 (`0eace48`):**
  - `crypto/velvet_tls13_client_lib.vlv`, `crypto/velvet_tls13_client_guardrails.vlv`, `crypto/velvet_tls13_client.vlv`, and `crypto/velvet_tls13_ktls.vlv` ALL compile cleanly and pass self-tests + live loopback TLS 1.3 + kTLS (`vproxy_tls_probe` 18/18, `150 hs/s`, `69/71 MB/s`) with **zero patches**.
  - `apps/velvetos/vos_fb.vlv` updated (`'('`/`')'`/`'<'`/`'>'` fixed on disk; `'1'` `0x007E181818181C18` still has backwards top serif + heavy bottom bar, fixed in `vos_fb_v2.vlv`).
- **Prebuilt `build/velvetc` vs source lag:** `hw_sgdt`/`hw_sidt` appear in `velvetc/vlv_frontend_core.vlv` but the `10:46` `build/velvetc` binary rejects them with `undefined_function` (hit by `vos_bare_ring3` and `vos_bare_smp_apic`).
- **`velvetc` preprocessor / diagnostics:** `//#file` markers emit `<basename>` only (no full path, include chain, or source context) and silently skip include cycles (solved externally by `build/vdev-diag`). One file in `apps/` lacks a trailing `\n`.
- **Wall-1/Wall-2 & syntax notes:** `const` cannot reference another `const` (`vshield_bpf_lib`); `ptr_of(call())` rejected (`vobs_dashboard_live`); `align(32)` rejected on local `let` arrays (`vsearch_cos_fast`); `as` cast unsupported (`velvet_fork_lib`); tuple return capped at 4 (`vpkg_registry_live`, `vobs_dashboard_live`, `velvet_fork_lib`); no `page_align` attribute on `state` arrays (`vos_bare_ring3`); no bare-x64 `rdtsc`/`naked fn`/CS-reload syntax (`vos_bare_tcp_full`, `vos_bare_ring3`, `vos_bare_smp_apic`).
- **FP codegen overhead (`vsearch_cos_fast`):** `vsrv_dot64_avx2` emits `vzeroupper` (`simd_end()`) on every doc inside tight loops, and scalar `f32` multiply does GPR<->XMM stack round-trips (`+0.83 ns/doc`).
- **`--lift-wasm`:** requires `-o <out.vlv>` and lifts only `f0` despite 114 exports (still performs full 0-import Wall-2 audit).

### PP-100 — Missing Shared Stdlib Helpers (`std/`)
- **Status:** `open` | **Severity:** Low-Medium
- No shared `std/http.vlv` (HTTP/1.1 framing/header parser duplicated across `vpkg_registry_live`, `vgit_v5_net`, `vcuriosity_v5`, `vobs_dashboard_live`).
- No `std/sha256_freestanding.vlv` (`std/sha256.vlv` pulls in `std/linux.vlv`, preventing `--target bare-x64` reuse in `vos_bare_fs_scale`).
- No recursive dir-walk / `rmdir_rf` / hash-table helpers in `std/linux.vlv`; `std/simd.vlv` AVX2 helpers assume caller padding (`+32..64 B`); `std/json.vlv` lacks hex/base64 KV helpers.
- `apps/vgit/vgit_v4.vlv`: superseded by `build/vgit-v5` (exact strides, 4 MiB files, 4,096 fns, 512 commits, 512 alpha IDs, real compressed blobs, `reset --hard`, self-hosting `velvet-lang` 24/24!). Note `vgit-v4 commit --expr "(bad_op x)"` still exits `0` without AST op validation.

### PP-101 — TLS 1.3 & Crypto Remaining Gaps (Read-Only Observation)
- **Status:** `open` | **Severity:** Medium
- `crypto/velvet_tls13_*` supports `TLS_AES_128_GCM_SHA256` (`0x1301`) only (no ChaCha20-Poly1305 `0x1303`), pure-Velvet bit-serial GHASH caps throughput at `~69–71 MB/s` (no PCLMULQDQ), and `velvet_tls13_client_lib.vlv` hashes but does not verify server `Certificate`/`CertificateVerify` chains.
- `crypto/velvet_tls13_ktls.vlv` defines `fn main()` and binds `0.0.0.0:<port>` (extract server API into a reusable library accepting a bind IP).

---

## Wave 28 Live Results (6/6 Bit-Identical Self-Hosting Bootstrap)

Promoted `build/` SHA-256 (`S2 == S3` 6/6 match):
- `vlv_frontend`: `01838c716d83be0b`
- `velvet-be`: `f66e6cc01d07309f`
- `velvet-cert`: `32c5979bbb4f900b`
- `velvet-interop`: `16c56a20a9ee80e7`
- `prove-cli`: `3e4b9133e3f5591b`
- `velvetc`: `9abd60820653763d`

### Verified Fixed in Wave 28
- **Lean 4.16.0 exporter (`21/26 → 26/26`, 0 errors, 0 `sorry`, 0 warnings):** `vshield_rule_pure`, `vos_fb_core`, `vfuse_core`, `vproxy_core`, `vstream_core`, `vvault_core`, plus `ed25519_core` all verify cleanly with `/home/jan/.elan/bin/lean`.
- **`--export-smt2` `QF_BV` scalar flattening (`PP-86B`):** all 13 `apps/vshowcase/*.vlv` cores now export (was 0/13); Z3 verifies **13/14** (`vdb_wire_core` + 12/13 showcase cores) with **`1,537/1,537 unsat` + `149/149 sat` witnesses, 0 errors, 0 unknowns, 0 false `sat`**. `vshield_rule_pure` exports cleanly (`45 unsat` before 30s timeout).
- **`PP-91`:** `prove-cli eq -` / `velvetc --verify-eq -` (proved, disproved, RUP `vcrt_ok:true`), `prove-cli egraph -` const-fold `512` (`vcrt_ok:true`, `rc=0`), `prove-cli ct -` `secret=` alias + `leak.pub_vals` (backwards-compat `"pub":0` retained).
- **`PP-95` / `PP-96`:** `vobs_alert_core --cert` (`rc=0 CERTIFIED`, `malformed_json` cap raised `262144 → 1048576`), `vvault_kms_core --emit-so` (`rc=0`, 29 symbols, 20-arg SysV thunk), `vdb_mvcc_core --cert` (`rc=0 CERTIFIED`, `with Summary` in `law` `requires`).
- **`PP-90` (`x86_tv` + `vdns_core`):** `vblob_core`, `vstream_core`, and `vdb_merkle_core` all flipped to **`rc=0 CERTIFIED`** (`wrap_op_no_ovf` `Add`/`Sub`, DBM `Wrap` `Sub`, bounded recursive `const_fold_int_val_d`). `vdns_core` Wall-1 now proves 100% (`eov == 0 and esp == 0` guard in `prover_solver.vlv:1000`; `x86_tv` hits `vdnc_is_srv_label_char_ok` `sym_dag_err`).
- **`PP-94` / `PP-97` / `PP-98` / `PP-99`:** `hw_sgdt` / `hw_sidt` live on `--target bare-x64` (`sgdt_rc=0`), `vos_fs.vlv` emits **0** `crc32` instructions, `vos_smp.vlv` adds `vosm_set_apic_id`, `vos_fb.vlv` glyphs fixed, `ed25519.vlv` rejects small-order points `E[8]`, `vblob.vlv` checks expiry before `ved_verify`, `vgit_v4.vlv` record strides fixed (`512`/`752`, compiles `rc=0`).
- **Backend/Frontend P0s & Table Caps:** backend 5 stale `3668988` guards raised to `14679040` (+ fail-closed `hdr[11] = 1`), `state_decl` `4096 → 8192` (`st_ht` `16384`, `warn_st_read` `8192`), `const_decl` `2048 → 4096` (`cn_ht` `8192`, loud `ot == 54`), `ERR_DUP_CONST` (`compile:duplicate_const`), `f(x).k` OOB (`compile:tuple_index_out_of_bounds`), `vcrypto_ct_core` unmasked from `json_stack` to `json_steps`.
- **Ergonomics & `std/`:** `\b` escape (`0x08`), top-level `witness` (`wit0` & `wit1` both `witness_found`), `std/linux.vlv` (`O_DIRECTORY`, `O_NOFOLLOW`, `sys_fchmod`, `sys_argc`, `F_GETFL`), `std/fmt.vlv` (`fmt_is_ready` guard), `std/proc.vlv` (`proc_run_capture_env`).
- **Core Regressions:** `test_painpoints_regression` **40/40**, `test_stage25_modules_comptime_gpu` **PASS** (Intel RPL-S Vulkan 256/256), `test_std_stage43` **PASS**, `test_ve_vk`/`test_ve_vfx`/`test_ve_mem` **PASS**, `vshowcase --cert` `8/14`.

### Open Follow-Ups (Next Wave)
- `proceed(x).field` inside `modifier` (`parse_contract_expr` postfix loop).
- `vcrypto_ct_core` shared JSON `"lets"` (to eliminate exponential call-by-name `json_steps` expansion).
- `x86_tv` `sym_dag_err` (`vdnc_is_srv_label_char_ok`, `vgit_dag_pure` `classify_fn`, `vshield_rule_pure` `evaluate_access_stage`) and runtime modifier wrapper pre-pass (`mvcc_ledger`, `vmod_algebra`).
- `PP-99`–`PP-101` remaining items (`vobs_dashboard_live`, `std/http.vlv`, `std/sha256_freestanding.vlv`, ChaCha20-Poly1305 / PCLMULQDQ / cert-chain verification in `crypto/velvet_tls13_*`).
- Compiler note: `let (a, b) = if cond { (u8, u8) } else { (u8, u8) }` widens tuple bindings to `u64` (worked around in `vlv_frontend_core.vlv`).

---

## Wave 29 Live Results (6/6 Bit-Identical Self-Hosting Bootstrap)

Promoted `build/` SHA-256 (`S2 == S3` 6/6 match; `prove-cli` re-verified bit-identical after 4-line `b_om`/`a_om` fix):
- `vlv_frontend`: `d58652994b29aeca`
- `velvet-be`: `72b438043ba5212e`
- `velvet-cert`: `31a91accadce4bc8`
- `velvet-interop`: `442f49a806ddf29a`
- `prove-cli`: `e796617d4c9cff3e` (initial 6/6 S2==S3: `c7067388fbe2cd04`, then 4-line `b_om`/`a_om` fix S2==S3: `e796617d4c9cff3e`)
- `velvetc`: `3e4bc7cad0f3698a`

### Verified Fixed in Wave 29
- **P0 Regressions (`#40`, `#41`, `#42`, `#43`):**
  - `w93_unified`: **`rc=0`**, **401 proved, 74 witness_found, 0 FAIL/unknown/error** (`if_join_mode` 2-pass fallback + `abs_match_const_iv_atom`, `ct_gc_sym`/`ct_gc_val`/`ct_gc_sgn` bumped `2048 -> 4096`).
  - `w92_unified`: **`rc=0`**, **401 proved, 74 witness_found, 0 FAIL/unknown/error** (`signed_bound_from_hyp` for checked signed `Add`/`Sub`).
  - `vcrypto_ct_core.vlv`: **`rc=0`**, **7 proved, 0 FAIL/unknown/error** (shared JSON `"lets"` hoisting eliminated exponential `json_steps` expansion).
- **`PP-96` Wall-1 Abstract Domain (`9/9` un-workarounded laws `PROVED`, `4/4` negative soundness checks `REJECTED`/`disproved`):**
  - Full 64-bit CT borrow `((x | (0 - x)) >> 63) & 1 == 1` (`x in 1..=0xFFFFFFFFFFFFFFFF`): `proved` (1 path); without `x >= 1`: `disproved` (`x=0`).
  - Full 64-bit CT OR-fold `z0..z5 & 1 == 1` (`x in 1..=0xFFFFFFFFFFFFFFFF`): `proved` (1 path).
  - Modular wrap difference `((a + 2^32) - b) & 0xFFFFFFFF` (`a >= b` and `a < b`): both `proved` (3 paths; DBM `(va+C)-vb` tightening + upper-bits `BitAnd` + `eq_mod_u_peel` `+c`/`-c` + same-type `trunc_u_bits`).
  - Variable shifts `gset_has(gset_add(s, e), e) == 1` (`proved`, 1 path) and `e1 != e2 => gset_has(gset_add(s, e1), e2) == gset_has(s, e2)` (`proved`, 3 paths); `l_s_shl_e`/`l_s_shl_31`/`l_ne0`/`l_flip`/`l_no_s_var`/`l_shl_comm`/`l_lit_e` 7/7 `proved`; without `e1 != e2`: `disproved` (`s=0, e1=63, e2=0`).
  - 2-var `popcount7` pigeonhole: `>= 4 => (m1 & m2) != 0`, `>= 4 => popcount7(m1 & m2) >= 1`, `>= 5 => popcount7(m1 & m2) >= 3` all `proved` (5 paths); `>= 4 => >= 2` abstains, `>= 4 => (m1 & m2 & m3) != 0` `disproved` (`m1=127, m2=127, m3=0`).
  - Fixed `b_om`/`a_om` (`sp_out[5]` is `rom`, not overflow flag) in `7c`/`7d` so `== 1` and `popcount >= k` (`k >= 1`) fire cleanly.
- **`vos_pager_pure --cert` (`CERTIFIED`, `vshowcase` pure cores `8/13 -> 9/13`):**
  - Raised `const_fold_int_val_d` depth cap `8 -> 16` (`pte_make_mmio_nx` depth-9 flags), added `cn` fallback in `wrap_op_no_ovf` (`canonicalize_48`), and emitted `"callee_vid"` metadata on scalar `__call_k` params so `x86_tv` matches `call_seq` by callee `vir_id` instead of blind `E8` order (`walk_wx_safe`, `walk_translate_4k`, `map_page_4k`).
  - `vos_pager_pure.smt2` Z3: `z3_rc=0 unsat=160 sat=12 unk=0 err=0`.
  - Remaining 4 pure showcase `--cert` failures: `mvcc_ledger` (`x86tv_vis_value_or`), `vgit_dag_pure` (`classify_pair` lift_failed), `vmod_algebra` (`pipe_secure_submit` lift_failed), `vshield_rule_pure` (`x86tv_cidr_matches`; Z3 30s timeout isolated to 64x64 `bvmul` in `tb_gain_mtk` on obligations #45/#46).
- **`PP-99`, `proceed(x).field`/`.0`, and Tuple Widening:**
  - `const` referencing `const` + `const` names in refinement ranges, `state` `page_align`, `proceed(x).a == x` inside braced `modifier` laws, `zero_arg().0`, `fwd_pair(x).a` (same-order), and `let (p, q) = if c { (u8, u8) } else { (u8, u8) }` all verified live (`pp99_v6` `PROVED`).
  - Include cycle diagnostic: `REJECTED [velvetc:include_cycle] a.vlv -> b.vlv -> a.vlv` + full-path `//#file` markers + `from <parent>:<line>` chain suffix.
  - Parenthesized `(x as u64)` prints `ERROR [syntax:unsupported_as_cast]`.
  - `x86_tv` modifier wrapper lifting (`fn_has_def`, `prelift_helpers_for`, `cnret == 5`) and DAG-sharing `__tv_k` hoisting (`tv_let_*` + iterative `else`-chain emission for `k == 19`).
  - `apps/httpd/velvet_httparena_v7.vlv`: CT violations cleared (hits unrelated `ast_kind=13: if_stmt` at line 234).
- **`std/` Promotions:**
  - `std/sha256_freestanding.vlv` (zero `include`/`syscall`/`state`; verified `--target bare-x64 --allow-cap` `rc=0`); `std/sha256.vlv` wraps it (`test_std_stage43` PASS).
  - `std/http.vlv` (`test_vstd_http_lib`: `SUMMARY pass=182 fail=0`, `102,186 req/s`).
  - `std/fs.vlv` (`test_vstd_fs_walk_lib`: `ALL TESTS PASSED!`).
  - `std/linux.vlv`: added `DT_*`, `S_IF*`, `sys_stat` (4), `sys_fsync` (74).
- **Regressions:** `test_painpoints_regression` **40/40**, `test_stage21_diamond_a` **PASS**, `test_stage25_modules_comptime_gpu` **PASS** (Intel RPL-S Vulkan 256/256), `test_std_stage43` **PASS**, `test_ve_vk`/`test_ve_vfx`/`test_ve_mem` **PASS**, `fuzz_stage67` **259/260** (`miscompiles=0`, `abstentions=0`, `superopt_mismatch=0`, `def_compile_fail=1`).

### Remaining Open Items (Next Wave)
- Bare `x as u64` (unparenthesized) still falls through to `E0425: undeclared identifier 'as'` (parenthesized `(x as u64)` emits `syntax:unsupported_as_cast`).
- Forward-declared `fwd_pair(x).a` (single-pass parser lookup returns `>= 8192`).
- Remaining 4 pure `apps/vshowcase/*.vlv` `--cert` failures: `mvcc_ledger`, `vgit_dag_pure`, `vmod_algebra`, `vshield_rule_pure`.
- `vshield_rule_pure.smt2` Z3 timeout on #45 (`call_requires_tb_step_state_tb_consume_tokens_2`) and #46 (`def_tb_step_state`) due to 64x64 `bvmul` in `tb_gain_mtk` (needs width-narrowing or sound `unsat`-only over-approximation).
- `PP-101` TLS 1.3 remaining features (X.509 DER chain parser, RSA-PSS / ECDSA P-256, `PCLMULQDQ` intrinsic) and `--lift-wasm` multi-export selection (`select_export_auto()` picks only `f0`/index 0).
- `fuzz_stage67` pre-existing 1/260 `def_compile_fail` (`seed_67090_a5_p2bool.vlv`).

---

## Wave 30 Live Results (20-Agent Sweep + 2 P0 Bonus Checks, 6/6 Bit-Identical Bootstrap)

Promoted `build/` SHA-256 (`S2 == S3` 6/6 match; `vlv_frontend`/`velvet-cert` re-verified `S2 == S3` after the two 1-line follow-ups):
- `vlv_frontend`: `9a5088c54b61b46a` (initial 6/6: `c877bcfd1d4d6c7a`)
- `velvet-be`: `5f199ddee3060575`
- `velvet-cert`: `058f294ea4e25915` (initial 6/6: `38a1acbe471f0c52`)
- `velvet-interop`: `5ff0b6036409f54c`
- `prove-cli`: `46b3f8e6ecff2d0b`
- `velvetc`: `641744968324aae6`

### Verified Fixed in Wave 30
- **P0 Soundness — `x86_tv` silent worklist truncation (`velvetc/vlv_x86_tv_core.vlv`):** `exec_x86_region` broke on `steps >= 2048` without setting `ok = 0` or checking `sp != 0`, silently dropping unexplored branches (causing false `disproved` on `x86tv_vdnc_zone_rr_admit`, `x86tv_vpic_blend_over_rgba`, `x86tv_vpic_node_valid`). Now fails closed (`REJECTED [x86_tv:lift_failed]`); **0 false `disproved`**.
- **P0 Compiler/Soundness — `emit_sum_call_ensures_ex` (`velvetc/vlv_frontend_core.vlv`):** restoring `g[21] = call_env` after `gd_k` left `g[47] = 1` / clobbered `sub_*`, creating a self-cycle that hit `jw_push` silent saturation and emitted `"a":,"b":` (`malformed_json`, `rc=0`) in `vsc_core`. Fixed via `setup_sum_subst(k, 1)`. **`apps/vscore/vsc_core.vlv`**: `rc=0`, **96 proved, 0 fail**.
- **`fuzz_stage67`: `259/260 -> 260/260 PASS` (`failed=0`, `miscompiles=0`, `abstentions=0`, `superopt_mismatch=0`, `def_compile_fail=0`)!** Fixed `ml_wrap: [u8; 32]` preserving `.wrap` bit on top-level `let` bindings (`seed_67090_a5_p2bool.vlv`).
- **`prove-cli superopt -` (`prover_cegis.vlv`, `prover_egraph.vlv`, `prover_cdcl.vlv`, `prover_cert.vlv`): `11/11 PROVED, vcrt_ok:true`!**
  - Raised `MUL` cost `3 -> 4` (synced `pcg_op_cost` + `vcrt_rw_op_cost`), added even-factor `2^tz` decomposition (`*6/*10/*12/*60`), and added non-circular Tseitin gate hash-consing (`pcd_gc_*` + `vcrt_rw_gc_*`, clearing `VCRT_O_RW_GC_GEN` unconditionally for `VTRC1` slab reuse).
  - `w=64 *17` dropped from 1 MiB+ overflow/timeout to **11,684 B RUP** (`vcrt_ok:true`); `w=64 *6/*10/*12` proved (`12,076–12,272 B` RUP, `vcrt_ok:true`); `w=32 *60` proved (`915,244 B`, `vcrt_ok:true`).
- **`vshield_rule_pure.smt2` Z3 (`QF_BV`): `timeout -> rc=0, unsat=136, sat=10, unk=0, err=0` (29.37s)!**
  - Pure-`QF_BV` `bvand` range-narrowing on bounded unsigned `bvmul` operands (`(bvmul (bvand elapsed (_ bv1048575 64)) (bvand rate_per_sec (_ bv1048575 64)))`), including fixing `lookup_subst_idx(vt) >= 1 and < 4096` (sentinel `9999`, not `0`). All **14/14** showcase/wire cores now verify cleanly in Z3 `QF_BV`.
- **`apps/vshowcase/*.vlv --cert` progress (`9/13` pure cores `CERTIFIED`, all 4 remaining cores unblocked past prior bugs):**
  - `mvcc_ledger`: `x86tv_vis_value_or` & `x86tv_outcome_payload_i64` **FIXED** (canonical `add_wrap_i64(var, 0)` in `vlv_x86_tv_core.vlv`).
  - `vgit_dag_pure`: `classify_pair` `lift_failed` **FIXED** (`s_subst_memo` `depth >= 48 -> 512`).
  - `vmod_algebra`: `pipe_secure_submit` `lift_failed` + `pipe_write_guarded` **FIXED** (removed overly strict `shr` signed guard; scoped `k == 8,9,10` `eff_signed2` override to `is_sig_fn == 1` so `vobs_pure` `x86tv_vobs_zigzag_enc64` stays **`CERTIFIED`**).
  - `vshield_rule_pure` (on disk): all 3 `abstract_domain_inconclusive` (`cidr_matches`, `cidr_is_canonical`, `rule_matches_ip`) **FIXED** (`u64` widening).
- **Frontend/Diagnostics/Ergonomics:**
  - Bare unparenthesized `x as u64`, `let y: u64 = x as u64`, and `for i in 0..x as u64` (previously silently skipped!) all emit `ERROR [syntax:unsupported_as_cast]`; valid `as` identifiers preserved via `tok_nl_before(c_op) == 0`.
  - Forward-declared call postfix (`fwd_pair(x).a`, `mk_t(x).0`, `mk0().a`, `.len`) fixed via deferred side table `dcp_*` + `resolve_deferred_call_postfixes()` (`fwd_rc=0`, all `proved`).
  - Local array zero-initializers `[0.0; N]`, `[0, 0, ...]`, `[0.0, 0.0, ...]`, `[]` (`arrz_rc=0`).
  - `apps/httpd/velvet_httparena_v7.vlv`: `hex_val` rewritten as `if/else if/else` expression (**`rc=0`, 68 proved, 0 fail**).
- **Backend/Cross-Target/Headroom:**
  - `velvetc/browser/browser_x86_backend.vlv`: `bx_sym_buf` `524288 -> 1048576` (fixed real OOB write in `parse_vir_syms`).
  - `velvetc/vlv_x86_backend_core.vlv`: fail-closed `hdr[11] = 1` on `opc == 24`, doubled `ro_patch_*` / `bss_patch_*` (`32768 -> 65536`), suppressed redundant per-doc `vzeroupper` in call-free pure-VEX functions (`vsrf_cos_bf_topk`: `7 vzeroupper == 7 ret`), peephole tags `41`/`42` keeping chained scalar `f32` results in `xmm0`.
  - `--target bare-x64`: added `hw_reload_segs` (25B) and `hw_rdtscp` (17B) (`hw_rc=0`; **23/23 `vos_bare_*.vlv` compile `rc=0`**).
  - `--lift-wasm`: multi-export lifting (`8/8` pure exports on test module, backwards-compatible `.vwasm.json` receipt) + optional `--export <name>` selector (`--export f1` verified).
- **`std/` & `apps/`:**
  - `std/json.vlv`: added `json_b64_char`, `json_hex_bytes`, `json_b64_bytes`, `json_kv_hex_bytes`, `json_kv_hex32`, `json_kv_hex64`, `json_kv_b64`.
  - `std/simd.vlv`: added safe tail-handling `simd_find_byte_safe`, `simd_eq_bytes_safe`, `simd_ascii_mask_safe`, `simd_dot_i8_safe`, `simd_dot_u8i8_safe`.
  - `apps/vgit/vgit_v4.vlv` (on disk, untracked dir): `commit --expr "(bad_op x)"` now validates via `vg4_sx_parse` and exits `1`.
  - `apps/vshowcase/test_vbackup_pure.vlv` (on disk, untracked dir): added trailing `\n` (`velvetlint apps/vshowcase`: `L01: 0`).
- **Regressions:** `test_painpoints_regression` **40/40**, `test_stage21_diamond_a` **PASS**, `test_stage25_modules_comptime_gpu` **PASS** (Intel RPL-S Vulkan 256/256), `test_std_stage43` **PASS**, `test_ve_vk`/`vfx`/`mem` **3/3 PASS**, `w93_unified` **`rc=0`, 403 proved, 0 fail**, `fuzz_stage67` **`260/260`**.

### Ready Design Specs / Remaining Open Items (Next Wave)
- **`PP-101` TLS 1.3 specs ready to wire:** ChaCha20-Poly1305 `0x1303` (`apps/vcrypto/aead_poly1305.vlv` passes RFC 8439 + 1,136 tamper checks at ~146/151 MB/s; needs `apps/vcrypto/` committed first), X.509 DER subset + Ed25519 `CertificateVerify` `0x0807` (`apps/vcrypto/vx509_der.vlv` & `ed25519.vlv` already exist untracked), VEX3 128-bit `VPCLMULQDQ`/`VAESENC` on opcode `179`, and `velvet_tls13_ktls_lib.vlv` extraction with `bind_ip`.
- Remaining 4 pure `apps/vshowcase/*.vlv` `--cert` cores: `mvcc_ledger` (`check_transfer`/`apply_transfer`), `vgit_dag_pure` (`classify_pair`/`classify_inputs` `abstract_domain_inconclusive`), `vmod_algebra` (`pipe_secure_submit`/`pipe_audited_clamp`), `vshield_rule_pure` (`summary_call_abstract` on `tb_refill` / `evaluate_access_stage`).
- `x86_tv` CFG diamond merging (to turn fail-closed `lift_failed` on `vdns_core`, `vpic_core` into `CERTIFIED`) and `sete` after `and` lifting (`0f 94 c0`).
- `superopt -` `w=64 *7/*15/*60` (2-adder vs 1-subtractor — needs non-circular carry-invariant RUP lemma or ring-telescoping rule) and `s26_cmd_eq` misreporting `S26_RUP_CAP` truncation as `solver_unknown_or_timeout`.
- `return` inside `if` expression RHS (parser patch ready; hold until `lean_emit_expr` / `smt2_emit_expr` reject non-tuple-proj `nk == 50` with `ast_kind[ast_a] == 17`).
- `vlv_frontend_core.vlv` latent sibling site: termination-measure emitter `g[21] = 0` (`:26811-26825`) and `jw_push` silent saturation at `sp == 511`.

---

## Waves 13–15 App-Side Bugs & Speed Findings (`PP-102`–`PP-104`)

### PP-102 — CRITICAL Silent Miscompile: `simd_sub_i32` emits `vmovdqu` store!
- **Status:** `fixed` (Wave 31, 2026-12-25) | **Severity:** CRITICAL (silent wrong codegen / potential memory write!)
- **Root cause:** `BI_SIMD_SUB_I32` collides with `BI_SIMD_STORE_128` on opcode `179`, `sub == 44` (`velvetc/vlv_frontend_core.vlv:17111` & `velvetc/vlv_x86_backend_core.vlv:6927,7039`). Calling `simd_sub_i32` emits `vmovdqu %xmm5, (%rdi)` instead of `vpsubd` (making line 7039 dead code).
- **Independently confirmed via `objdump` by:** `apps/vai/vai_tensor_core.vlv` and `apps/vdb/vdb_vector_exec.vlv` (worked around via `simd_add_i32` + `simd_xor` 2's complement / `f32` `vsubps`).
- **Fix (Wave 31):** Moved `BI_SIMD_STORE_128` to VIR4 op `179` `sub == 45` across `vlv_frontend_core.vlv` and `vlv_x86_backend_core.vlv` (`ymm_use_mask`, `ymm_def_mask`, `hi_ymm`, `imm32 > 48`, encoder). `tests/test_stage20_simd_llm.vlv` goes from `SIGSEGV (rc=139, 0 vpsubd)` to `rc=0 (1 vpsubd)`; locked in `tests/test_painpoints_regression.vlv` (`pp102_simd`).

### PP-103 — CRITICAL `x86_tv` Regression & False `disproved` (`vlv_x86_tv_core.vlv` `__tv_0..31`)
- **Status:** `fixed` (Wave 31, 2026-12-25) | **Severity:** CRITICAL (cert soundness / false rejections)
- After the `11:28` rebuild adding `__tv_0..31` DAG-sharing `let` aliases in `velvetc/vlv_x86_tv_core.vlv`, **3 pure cores** verified exact at runtime + Wall-1 + Z3 hit false `disproved` / regression:
  1. `apps/vtime/vtime_hlc_core.vlv` (`x86tv_vtime_vc_recv_tick`): **regressed from `PROVED` (at `11:27`, `9/9` artifacts!) to `abstract_domain_inconclusive`**, plus false `disproved` probe (`local_vc=0x544b186180a30d6d, msg_vc=0xbcbc73333f1152ef, node=0`, real `base + 1 = 0xbcbc733380a352f0`).
  2. `apps/vpic/vpic_core.vlv` (`x86tv_vpic_node_valid`): false `disproved` (`op=1, cur_idx=0, c0=4294967295, c1=4294967295, param=1, blend_mode=0`).
  3. `apps/vpic/vpic_core.vlv` (`x86tv_vpic_blend_over_rgba`): false `disproved` (`src_rgba=1, dst_rgba=0`).
- **Fix (Wave 31):** Routed pure `__tv_*` DAG-sharing lets directly into `jlet_expr` (`prover_json.vlv`) instead of consuming `VarSlot` (`32`-slot cap), guarded `tv_plan_lets` against invalid `>= 64` shift subtrees, added topological lowest-`pc` CFG diamond join-point merging + `sete`/`imul` `[rbp+disp]` lifting (`vlv_x86_tv_core.vlv`), and extended cross-width / guarded-subtraction equivalences (`prover_solver.vlv`). `vtime_hlc_core.vlv`, `vpic_core.vlv`, `vdns_core.vlv`, `vft_core.vlv`, `vobs_pure.vlv`, `vgit_dag_pure.vlv`, `vdb_wal_pure.vlv`, `vui2_core.vlv`, `vos_elf_core.vlv`, and `vgeo_s2_core.vlv` all certify `rc=0` with **0 false `disproved`**.

### PP-104 — Codegen Speed & Runtime Gaps (Biggest Wins Ready for Backend!)
- **Status:** `fixed` (Wave 31 core items landed; optional `vbroadcastss`/`prefetcht0`/`tuple(>4)` remain future work) | **Severity:** High (performance multiplier across entire stack)
- **Register allocation (`apps/vlang/vlang_regalloc.vlv` prototype):** Velvet emits all-stack `-0xXX(%rbp)` spills on hot loops (`vsearch_hnsw_int8` `~63 ns/heap sift`, `vengine_ecs_csr`, `vntt_poly`). Our pure-Velvet allocator prototype measured **`3.14×` avg speedup** (Chaitin-Briggs, `37/41` moves coalesced, `4.70×` HNSW sift, `4.21×` CRC-32C SB8, `3.68×` ChaCha20) and **`1.72–1.91×`** via 1 µs Linear-Scan!
  - **Wave 31 landed:** Fixed `init_fn_args` skipping `FUNC_RET` (`lopc == 31`) + tracking intra-block must-defs `def_b`, added sound CFG live-web splitting for recycled locals/temps (`0..63`, `192..255`) with shared spill slots (`ra_orig`), and widened GPR tracking to two-sided `[ra_duse_lo, ra_duse_hi]` + `256` intervals/GPR (`ra_g_lo[3072]`). Eliminates **`-20,887` `(%rbp)` spills (`-22.0%`, `-74.1 KB`)** across the 6 toolchain binaries and speeds up `vsearch_hnsw_int8` by **`1.20×`** (`-38.4%` spills).
- **AVX2/SIMD bugs & gaps:** `let v: Vec[T, N] = 4` ignores the literal reg pin and allocates **`ymm0`**, which `simd_hsum_i32`/`simd_hsum_f32`/`simd_splat_f32` silently clobber (`vai_tiny_gpt`, `vengine_vk_fuse`). Missing: `vpmullw`/`vpmulld` (AVX2 NTT), `simd_hmax_f32` (Softmax), `vbroadcastss ymm, xmm` (FP16 Q4_0), `prefetcht0`, `ror eax, imm` fusion (`vos_sha256_bare`), and `shl $0x20; sar $0x20` elimination on `i32`.
  - **Wave 31 landed:** Converted `ymm_cnt` to 16-bit occupancy bitmasks, honored `let v: Vec[T, N] = 1..=15` literal/const register pins (invalid pins emit `ERROR [compile:invalid_simd_reg_pin]`), added `ymm_fp_clob_mask` to save/restore live `ymm0`/`ymm1` across scalar FP/AES ops and `simd_hmax_f32`/`hsum`, and added `simd_mullo_i32` (`vpmulld`, sub 46), `simd_mullo_i16` (`vpmullw`, sub 47), and `simd_hmax_f32` (sub 48).
- **Atomics / concurrency (`vlockfree_ring`, `vwork_steal_pool`):** `hw_sfence`/`hw_lfence`/`hw_mfence` rejected on Linux x64 (`bare-x64` only, `vlv_x86_backend_core.vlv:5741`); no `atomic_load_acquire`/`atomic_store_release` builtins; `atomic_xadd_u64`/`cmpxchg` require 16B `{base, len}` meta-handle.
  - **Wave 31 landed:** Ungated unprivileged VIR4 opcode `241` (`hw_mfence`, `hw_sfence`, `hw_lfence`, `hw_rdtscp`, `atomic_cmpxchg_ptr`) on `linux-x64`, added raw-pointer `atomic_load_acquire`, `atomic_store_release`, `atomic_xadd_ptr`, and `atomic_xchg_ptr`, and wired `--axioms` (`ATOMIC_AXIOM`).
- **Minor stdlib/frontend gaps:** `tuple(4)` return cap (`vdns_resolver_live`, `vmutate_fuzz_lib`, `vwork_steal_pool`, `van_gait_proc`), no `sys_mprotect` / `sys_lseek` wrapper in `std/linux.vlv` (x86-64), no `f64_to_bits`/`bits_to_f64`/`fmt_f64` sci-notation / `math_log10` / `std/sha1` / `std/base64`, `cpu_has_simd()` not cached in zero-`state` libs, `apps/vgit/vgit_v5.vlv` `VG5_MAX_FNS=4096` truncates `425` fns on 100 real files (and flat index rewrite dominates `query` wall time), and `velvetc --target bare-x64` without `fn main()` exits `0` calling last fn.
  - **Wave 31 landed:** Added `PROT_*`, `SEEK_*`, `sys_mprotect`, `sys_lseek` (`std/linux.vlv`); `math_log10` (`std/math.vlv`); `std/math64.vlv` (`f64_to_bits`, `bits_to_f64`, `math64_log`/`log2`/`log10`, IEEE helpers); exact bignum round-half-to-even `fmt_f64` & `fmt_f64_sci` (`std/fmt.vlv`); freestanding FIPS 180-4 `std/sha1.vlv`; freestanding RFC 4648 std + URL-safe `std/base64.vlv` (`tests/test_std_w31.vlv` `143/143 PASS`).
- **Lean 4 exporter:** `_vlv_bv_solve` macro's `split <;> first` hits `whnf` timeouts on 3 `vtime_hlc_core` theorems that direct `bv_decide` proves in ~1s (`265/265` verified!).
  - **Wave 31 landed:** Replaced unguarded `rw [if_pos]` and `split` in `_vlv_bv_solve` with `with_reducible apply` lemmas (`_vlv_bv_ite_umod_lt`, `_vlv_bv_ite_umod_bounds`, `_vlv_bv_ite_pos_umod_lt`, `_vlv_bv_ite_umod_lt_eq`); **26/26** exported Lean files (`2,460` theorems, `0 sorry`, `0` timeouts) verify cleanly under Lean 4.16.0.

---

## Wave 31 Live Results (6/6 Bit-Identical Self-Hosting Bootstrap)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match):
- `vlv_frontend`: `3cbe03ed3211d15ebe9e5c6f2511a021df93141a749f3ec725a143443f530bda` (`944,560 B`)
- `velvet-be`: `8be47bf74490684668f9467cab9107374fdd98f12def61269256c1a0c18070fa` (`607,264 B`)
- `velvet-cert`: `ea94d3473e41344bf4476e59730e103125562f9acfce05bccdca7dd58e8536d3` (`331,928 B`)
- `velvet-interop`: `b33f4dcbbe2ad5884eae14d3b2b842283474eed145bfd05f05fe20d5dc68afd8` (`240,536 B`)
- `prove-cli`: `a77f95d9ebb415385f55c6c1abf897cb4748a1a9e73c4b1a988228a9c55a0e8f` (`767,512 B`)
- `velvetc`: `e6d6adeda5352aed4cc1c0ba6e52285ef8a707cd939b5f53b9532ce76cfa506f` (`131,800 B`)

### Verified Fixed in Wave 31
- **`PP-102` (CRITICAL AVX2 `simd_sub_i32` silent miscompile):** Disentangled `BI_SIMD_STORE_128` (`sub == 45`) from `BI_SIMD_SUB_I32` (`sub == 44`) on VIR4 op `179`; `test_stage20_simd_llm.vlv` fixed from `SIGSEGV` to `rc=0` (`1 vpsubd` emitted).
- **`PP-103` + `x86_tv` CFG Diamond Merging & Core Certifications (`85+/138` cores certified, `10/13` `apps/vshowcase/*_pure.vlv` certified):**
  - Routed pure `__tv_*` lets into `jlet_expr`, added topological lowest-`pc` CFG diamond join-point merging + `wl_push_merge`, lifted `and`/`or`/`xor` flags for `sete`/`jcc` (`0f 94 c0`) + `0F AF` `[rbp+disp]` `imul` + `sym_is_u64_masked` unsigned `jcc`, fixed `sp_out[10]`/`sp_out[12]` collision, added cross-width unsigned `eq_peel_bitwise` + `If`/`Eq..Ge`/`Div`/`Rem`/`Shl` + peeled-`If` `dec_implies_cmp` `Sub` no-underflow + frame-aware nested `env_dec` lookup, and raised TCB-replayed tiny-domain cap `256 -> 4096`.
  - Live `CERTIFIED`: `vtime_hlc_core`, `vpic_core`, `vdns_core`, `vft_core`, `vobs_pure`, `vgit_dag_pure`, `vdb_wal_pure`, `vui2_core`, `vos_elf_core`, `vos_alloc_core`, `vgeo_s2_core`, `vqueue_core`, etc. (**0 false `disproved`**).
- **`PP-104` (Regalloc, SIMD Pins/Clobbers/Ops, Linux x64 Atomics/Fences, Stdlib, Lean 4.16):**
  - CFG live-web splitting + `FUNC_RET` arg-clobber fix + 256 intervals/GPR (`-20,887` spills `-22.0%` across 6 toolchain binaries; `1.20×` `vsearch_hnsw_int8`).
  - 16-bit `ymm_cnt` masks + `let v: Vec[T, N] = 1..=15` pin enforcement (`compile:invalid_simd_reg_pin`) + `ymm_fp_clob_mask` live `ymm0`/`ymm1` preservation + `simd_mullo_i32`/`simd_mullo_i16`/`simd_hmax_f32`.
  - Linux x64 `hw_mfence`/`hw_sfence`/`hw_lfence`/`hw_rdtscp` + raw-ptr `atomic_load_acquire`/`atomic_store_release`/`atomic_xadd_ptr`/`atomic_xchg_ptr`/`atomic_cmpxchg_ptr` + `--axioms` (`ATOMIC_AXIOM`).
  - Stdlib `std/linux.vlv` (`sys_mprotect`, `sys_lseek`, `PROT_*`, `SEEK_*`), `std/math.vlv` (`math_log10`), `std/math64.vlv`, `std/fmt.vlv` (`fmt_f64`, `fmt_f64_sci`), `std/sha1.vlv`, `std/base64.vlv` (`test_std_w31`: **143/143 PASS**).
  - Lean 4.16 `_vlv_bv_solve` reducible `ite`/`umod` lemmas (**26/26** files, **2,460** theorems, **0 `sorry`**, **0 timeouts**).
- **`PP-105` & Full `apps/` Sweep (`406/406` entry points build `rc=0`, `170/170` app test binaries pass):**
  - Fixed `eq_frame[0]` leaking into `abs_check_pred_nosplit_impl` (`prover_solver.vlv`), fixing `vos_sched_core` (`test_vos_sched_core` & `vos_kernel_sim` `rc=0`).
  - Fixed `PP-106` duplicate `std/linux.vlv` constants across `apps/vbench/{vdev_diag,velvet_build}.vlv` and `apps/vlang/vexpr_jit_vm.vlv`, and `PP-108` stale comment in `apps/vwire/vwire_shm_ipc.vlv`.
- **Prover `superopt -` (`w=64 *7, *15, *60`), `eq -` Honest RUP Cap & `PP-35` Closure:**
  - Added non-circular bit-by-bit inductive carry-invariant RUP lemmas (`pcd_emit_carry_inv_lemmas`, zero `prover_cert.vlv` TCB changes): `prove-cli superopt -` proves `w=64 (mul v0 7)`, `(mul v0 15)`, and `(mul v0 60)` (`vcrt_ok:true`).
  - `prove-cli eq -` now reports `"reason":"rup_cap_exceeded","rup_bytes_needed":...,"rup_cap":1048576` instead of `solver_unknown_or_timeout`.
  - Confirmed `PP-35` 4-var injectivity and `filomenka` callee `ensures` reuse both pass `rc=0`.
- **Frontend `return` in `if`-expr RHS & Fail-Closed Stack Saturation:**
  - Supported diverging `return [expr]` inside `if`/`else` expression arms (`op = 122`, `nk == 50`), enforced Wall-2 CT secret-return check, rejected `fn_has_seq_expr17` fail-closed in `--export-lean`/`--export-smt2`, fixed `emit_decreases_json` `g[21] = 0` substitution self-cycle, and converted `jw_push`/`vw_push`/`sw_push`/`collect_sum_expr`/`emit_decreases_json` saturations to fail closed (`ot = 4, 55..58`).
- **Verification & Regression Suites:** `prove-cli --self-test` `"ok"`, `test_painpoints_regression` **50/50**, `test_std_w31` **143/143**, `test_stage20_simd_llm` / `stage21` / `stage22` / `stage24` / `stage25` (live Intel RPL-S Vulkan 256/256) / `std_stage43` / `test_ve_vk` / `test_ve_vfx` / `test_ve_mem` **ALL PASS**, `fuzz_stage67` **260/260 (`failed=0`)**, `w93_unified` compatibility **`rc=0`**.

### Open Items Logged in Wave 31 Sweep (Wave 32 Queue)
- **`PP-107` (Open, Low-Medium — Wall 1 float-field `struct` signature):** Pure `fn` taking or returning a `struct` with `f32`/`f64` fields fails with `ERROR [wall1:unsupported_pure_construct] (unsupported_sig_type)` (scalar `f32`/`f64` pure functions work; `struct` flattening in Wall-1 currently restricts fields to integer/bool scalars).
- **Minor syntax / `--cert` / typing ergonomics observed in `apps/` sweep:**
  - No `0o...` octal integer literal syntax (`0o755` -> decimal `493` or `0x1ED`).
  - No `u64.wrap(x)` function-style cast syntax (`let w: u64.wrap = u64(x)` works).
  - Two sequential `for` loops in a single pure `fn` under `--cert` (`loop_vind1` handles single-loop bodies; split into helper fns).
  - Inside a `-> u32` pure `fn`, reading `state arr: [u64; N]` types `arr[i] >> 63` under the `u32` return context unless bound via `let v: u64 = arr[i]`.
  - Step 2 Chaitin-Briggs move-coalescing regalloc, `vbroadcastss`/`prefetcht0` AVX2 ops, and remaining 3 `apps/vshowcase/*_pure.vlv` `--cert` cores (`mvcc_ledger`, `vmod_algebra`, `vshield_rule_pure`).

---

## Wave 32 Live Results (6/6 Bit-Identical Self-Hosting Bootstrap & 13/13 Showcase `--cert`)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match):
- `vlv_frontend`: `7e612f67702cf1f963c462f4d7c3891a0a427bbf1863486e295e63c537d36cd5` (`944,912 B`)
- `velvet-be`: `fe4f072a31e5bc17ea19fa0e02cd21d20e540663fc5b4df9999a2d5de4553502` (`614,144 B`)
- `velvet-cert`: `af287a605977286a4c2c384b85e97b33a3fb5c496893df4829719dee3eeaa4f9` (`338,856 B`)
- `velvet-interop`: `22a63c0aede0ce995ebd797773562da8c5c7d95a535839f1e818da7fee2da1c9` (`233,928 B`, `-6,608 B` vs Wave 31)
- `prove-cli`: `7d3f8ed5866b6ce726db04c6bc28fc62f69b52030b6582f19a18836992d8e991` (`757,400 B`, `-10,112 B` vs Wave 31)
- `velvetc`: `6940161e25cc961a262cf8e0770725887b4d0faf852f8a70fe7f9e7f26a86e4a` (`127,536 B`, `-4,264 B` vs Wave 31)

### Verified Fixed in Wave 32
- **13/13 (100%) `apps/vshowcase/` Pure Cores `CERTIFIED` (`0` `disproved` repo-wide):**
  - Emitted exact `callee_vid` + scalarized `call_args` (including `struct`, payload `enum`, and `f32`/`f64` fields) on summary-call parameters (`emit_sum_call_args_json`), matched multi-field & branch-disjoint `__call_k` calls in `vlv_x86_tv_core.vlv` (widening `p_*` `16 -> 32` and marking summary-abstracting callees `fn_lifted = 0xFFFFFFFF`), emitted per-argument equivalence obligations as standalone `x86tv_<fn>__sc_<ri>_<j>` lines (`emit_sc_arg_lines`) with `tv_plan_lets` hoisting, and fixed signed two's-complement `eq_point_val` (`0`, `-1`) + frame-aware `edge_ok_no_lin` in `eq_peel_bitwise` (`prover_solver.vlv`).
  - Newly `CERTIFIED`: `mvcc_ledger.vlv`, `vmod_algebra.vlv`, `vshield_rule_pure.vlv` (joining `vos_pager_pure.vlv`, `vbackup_pure.vlv`, `vcache_pure.vlv`, `vcuriosity_pure.vlv`, `vdb_wal_pure.vlv`, `vgit_dag_pure.vlv`, `vhttp_req_pure.vlv`, `vobs_pure.vlv`, `vqueue_pure.vlv`, `vstream_pure.vlv`).
- **`PP-107` (Float-field `struct`s in Wall 1 & `--cert`):**
  - Enabled 1..4-field `struct`s containing `f32`/`f64` fields across pure Wall-1 functions, IEEE-754 NaN-aware `x86_tv --cert` lifting (including summary-call callers), and `--export-lean` (verified under Lean 4.16.0; fails closed in `--export-smt2`).
- **Frontend Syntax, Typing & `bare-x64` Ergonomics:**
  - `0o...` / `0O...` octal integer literals (with `_` digit separators and `syntax:invalid_number` / overflow diagnostics).
  - `<IntType>.wrap(<expr>)` function-style wrapping casts (`u64.wrap(x)`, `u32.wrap(x)`, `u16.wrap(x)`, `u8.wrap(x)`, etc., including statement-initial expressions).
  - `--target bare-x64` without `fn main()` now fails closed with `ERROR [velvetc:missing_main]` (`rc=2`).
  - Reading `state arr: [u64; N]` element shifts/indexing inside narrow-return (`-> u32`) pure functions preserves `u64` operand width.
- **Step-2 Register Allocation & x86-64 Peepholes (`PP-104`):**
  - Per-function exact 16-bit caller-saved GPR backward liveness (`li`/`lo`), 3-tier slot-to-slot & ABI-param copy coalescing, duplicate loop-header back-edge dedup + span tie-breaking in `stage74_regalloc_slots` (`prove-cli` `-911` `(%rbp)` spills / `-10,112 B`, `vlv_frontend` `-775` spills, `velvet-interop` `-669` spills `-10.6%`).
  - Expression-form 32/64-bit `rol`/`ror` (`0xC1 /0, /1`, VIR4 `opc == 204`) fusion + `vlv_x86_tv_core.vlv` lifting, plus `movsxd` (`0x63`) & redundant `i8`/`i16`/`i32` sign-extension elimination (Tags 43 & 44).
- **AVX2 Broadcast, Prefetch & VEX.128 Hardware Crypto Intrinsics (`PP-104` & `PP-101`):**
  - `simd_broadcast_lane0_f32` / `simd_bcast_lane0_f32` (`vbroadcastss ymm, xmm`, VIR4 op `179` `sub = 49`), `simd_broadcast_f32_mem` alias, `hw_prefetch_t0(ptr)` (`prefetcht0 [rdi]`, VIR4 op `241` `imm8 = 9`), 128-bit `Vec[u64, 2]` / `Vec[u8, 16]`, and VEX.128 `simd_clmul_{lo,hi,lh,hl}` (`vpclmulqdq`, `sub = 50..53`) + `simd_aesenc` / `simd_aesenclast` (`vaesenc` / `vaesenclast`, `sub = 54..55`), verified against NIST FIPS-197 AES-128 & NIST SP 800-38D AES-128-GCM test vectors (`test_painpoints_regression` **54/54 PASS**).

---

## Wave 33 Live Results (Prover Pointer/BV Algebra, `cap`-Free Verified Sub-Slices & LE Reads, and 4M-AST / 16K-Fn Capacity Lifts)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match):
- `vlv_frontend`: `22beaf2f10232f0741a401723b42494d28513c3641def762170a33f05b1b592d` (`963,160 B`)
- `velvet-be`: `9ce95bf424bb07f8f0ef4323fd52900fe54574e6e0de5da7bb8dddd0b6954bd1` (`614,144 B`)
- `velvet-cert`: `67f5a6a33f6b4dec9fb3053dbdc30853021e273c9d583391f143fa13f23dece4` (`340,120 B`)
- `velvet-interop`: `541d98a7bc5e49e85f8d91896d475f2cd90a47d2e6535d4924e382db9ba91bcf` (`233,928 B`)
- `prove-cli`: `46314ed890707c749e708978913861ece1867b18632d053844f97bdbb246879e` (`775,184 B`)
- `velvetc`: `6940161e25cc961a262cf8e0770725887b4d0faf852f8a70fe7f9e7f26a86e4a` (`127,536 B`)

### Verified Fixed in Wave 33
- **Pillar 1 — Prover Pointer / Bit-Vector Algebra & 32-Bit Granlund-Montgomery `UDiv` (`prover/prover_solver.vlv`, `velvetc/vlv_x86_tv_core.vlv`):**
  - **4-Term Modular Pointer Affine Normalizer (`eq_wrap_affine_eq`):** Canonicalizes arbitrary nested `Add` / `Sub` / `Neg` / constant-multiplied linear combinations over `Z / 2^w Z` (`((p + 24) + s) - (p + 8) == s + 16`, `p + (e - p) == e`, `(a + b) - (b + c) == a - c`), wired into both `eq_bv64_wrap_eq` and `expr_eq_rec_body`.
  - **Power-of-2 Alignment Mask & Relational Bracket Laws:** Proves `x - (x & (A - 1)) == (x & -A)`, `(((x & -A) + (A - 1)) & -A) == (x & -A)`, nested mask absorption `((x & m1) & m2) == (x & m1)`, monotone unsigned `BitAnd` interval tightening `[alo & -A, ahi & -A]` when `(alo & -A) == (ahi & -A)`, `x & m <= x`, `x - c <= (x & -A)` (`c >= A - 1`), and wrap-free `x <= ((x + (A - 1)) & -A)` (strictly guarded on `Checked` or `wrap_op_no_ovf`; unbounded wrapping `u64.wrap` soundly disproved with counterexample `2^64 - 1`).
  - **Width-Safe `sext(zext)` Round-Trips (`eq_peel_sext_nonneg`):** Peels `Sub(BitXor(e, 2^(sw-1)), 2^(sw-1)) -> e` strictly when `e` is provably `< 2^(sw-1)` (or `< 2^sw` with bit `sw-1` known zero); unbounded `i64(i32.wrap(x: u32)) == i64(x)` soundly disproved (`x = 2^32 - 1`).
  - **32-Bit Granlund-Montgomery Magic-Multiply `UDiv` Recovery (`gm_recover_u32_div`, `match_gm_div32`):** Exact ceiling/floor witness verification (`m * d - 2^k in [1, d - 1]` and `d * (2^k - m * d) < 2^32 + m * d`) + `sym_fits_u32` guard in `vlv_x86_tv_core.vlv`, certifying 32-bit `u32` constant-divisor division (`x / 10`, `x / 7`, `x / 3`, etc.) under `--cert`.
- **Pillar 2 — First-Class `cap`-Free Verified Sub-Slices & Little-Endian Byte Reads (`velvetc/vlv_frontend_core.vlv`):**
  - Pure builtins `slice_sub(s, off, len) -> slice[T]` and `slice_u16_le(s, off) -> u16`, `slice_u32_le(s, off) -> u32`, `slice_u64_le(s, off) -> u64` on `slice[u8]` (`0 cap(io)`, `0 RAW_PTR`, `verdict: ZERO_UNVERIFIED_AXIOMS`).
  - Emits wrap-free Wall-1 proof obligations `off <= s.len` and `(off <= s.len) => len <= s.len - off` / `W <= s.len - off` (rejecting wrapping `off + len <= s.len` with witness `2^64 - 1`), models `slice_sub(s, off, len).len == len` directly for partition conservation proofs (`a.len + b.len == s.len`), supports untyped `let a = slice_sub(...)` inference, deduplicates congruent `slice_u{16,32,64}_le(s, off)` reads across `requires`/`ensures`/bodies, preserves `const` slice immutability (`compile:const_slice_mutation`), enforces Wall-2 CT `secret` taint rejection on `off`/`len` (`wall2:constant_time_violation`), and emits defense-in-depth `--bounds-check` runtime trap `203` across all 4 backends (x86-64, ARM64, Win64, WASM).
- **Pillar 3 — Compiler Capacity Ceiling Lifts & Sentinel/Diagnostic Hardening (`velvetc/*`):**
  - Eliminated all `9999` "not found" sentinel collisions (`-> 0xFFFFFFFF`), moved modifier body sentinel `8191 -> 16383`, moved `fsig` summary-call encoding `8192 + fm_i -> 65536 + fm_i`, fixed stale `lookup_subst_idx_env` (`2048 -> 4096`) and `rodata_buf` (`512 KiB -> 2 MiB`) guards, added O(1) `ct_gc_ht` (`32,768`-slot) hash table for `ct_lookup_val`, and added explicit `err_ovf_tbl` diagnostics on `parse_one_def`, `fn_vir_id`, `parse_params`, `parse_module` (`65,536` top-level decls), `dcp_defer`, and `.align(N)`.
  - Raised `ast_nodes` **`1,048,576 -> 4,194,304`** (`4M`), `const` & `#43` `ct_scalar_consts` **`4,096 -> 16,384`** (`cn_ht` `32,768`), `state` **`8,192 -> 16,384`** (`st_ht` `32,768`), `fn` **`8,192 -> 16,384`** (`fn_ht` `32,768`, `par_*` `65,536`), and coupled backend/verifier/TV/CABI/WASM caps (`vlv_x86_backend_core.vlv` `32,768`, `vlv_win64_backend.vlv` `32,768`, `vlv_export_cabi.vlv` `16,384` + 15-bit VIR4 fn-IDs, `vlv_x86_verify_core.vlv` & `vlv_x86_tv_core.vlv` `16,384`, `vlv_wasm_backend_core.vlv` `16,384` fns / `512 MiB` `.bss` / `2 MiB` `.rodata`, `browser_frontend.vlv` `2 MiB` `bf_ro`).
  - Live verified against `w93_unified` (`rc=0`) and `w94_unified` (**540/540 obligations proved**, including `def_xmm_pshufd_op`, `def_xmm_shufps_op`, and `def_pptr_join_cong`, `rc=0`), `test_painpoints_regression` **58/58**, `13/13` `apps/vshowcase/` `--cert`, `fuzz_stage67` **260/260**, and `browser_frontend.vlv --wasm`.

---

## Wave 34 Live Results (3-Layer Algebraic & Spatial Pointer Calculus: Storjohann Howell mod 2^64, First-Class `Ptr[T]`/`MutPtr[T]`, Provenance & Pure McCarthy Frame Rule)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match):
- `vlv_frontend`: `3dd72a8b0821652cca6f79c0abd5b1688a5b56df5bc5de3cd5a5fb5546b6748a` (`1,036,792 B`)
- `velvet-be`: `9ce95bf424bb07f8f0ef4323fd52900fe54574e6e0de5da7bb8dddd0b6954bd1` (`614,144 B`)
- `velvet-cert`: `67f5a6a33f6b4dec9fb3053dbdc30853021e273c9d583391f143fa13f23dece4` (`340,120 B`)
- `velvet-interop`: `541d98a7bc5e49e85f8d91896d475f2cd90a47d2e6535d4924e382db9ba91bcf` (`233,928 B`)
- `prove-cli`: `48fec9decc8cacb8b74b831119b21bc3c2652047157449d81681fa8624eb8814` (`817,112 B`)
- `velvetc`: `6940161e25cc961a262cf8e0770725887b4d0faf852f8a70fe7f9e7f26a86e4a` (`127,536 B`)

### Verified Fixed in Wave 34
- **Wave 34A — Layer 1 Prover Ring + Order + Alignment Calculus (`prover/prover_u128_howell.vlv`, `prover/prover_farkas.vlv`, `prover/prover_domain.vlv`, `prover/prover_solver.vlv`, `prover/prover_main.vlv`, `verify/velvet_verify_main.vlv`, `velvetc/browser/browser_prove_cli.vlv`):**
  - **Storjohann Howell Normal Form over `Z / 2^64 Z` (`hr_*`):** Full Hensel odd inverse (`hr_odd_inv64`), signed arithmetic-shift odd-unit normalization, pivot takeover, `2^(w-q)` annihilator queue, zero-trust UNSAT verifier, bottom-up residue extraction, and generation-stamped (`hr_active_gen`) frame synchronization (`hr_sync_frame` / `hr_query_scaled_pair` / `hr_query_scaled_diff` / `hr_query_pred`).
  - **Bidirectional `congruence_lift` (`Z / 2^w Z -> Z`) + Zero-Syscall `.bss` Farkas (`pfk_solve`):** Lifts wrap-free modular linear equations over `Z / 2^64 Z` into exact integer intervals, N-var -> 2-var DBM projections, and joint Farkas feasibility checks (with zero-syscall `.bss` `pfk_fm_buf` so `prove_cli.wasm` compiles cleanly), plus DBM tightening for `OpKind.Sub` (`Checked` & `Wrap`) and exact unsigned shift-roundtrip identity `Shr(x, c) == y` in `expr_eq_rec` for `x86_tv --cert`.
  - **Upgraded Power-of-2 `(aln, rem)` Tnum Lattice:** Exact 1-step borrow `kb_tnum_sub`, exact `(aln, rem)` + shift-and-add `kb_tnum_mul`, `OpKind.Neg`/`Shl`/`Rem`/`Min`/`Max` propagation, and `dom_cong_join` across `If` joins.
  - Verified **8/8** positive Howell/Farkas/tnum theorems proved & executed and **7/7** negative soundness tests disproved with concrete counterexamples.
- **Wave 34B — Layers 2 & 3 First-Class Capability Pointers, Provenance & Pure McCarthy Frame Rule (`velvetc/vlv_frontend_core.vlv`):**
  - **First-Class 2-Slot Capability Pointer Types:** `Ptr[T]` (`tc = 81`) and `MutPtr[T]` (`tc = 82`, with `MutPtr[T] <: Ptr[T]` subtyping) backed by `(addr: u64, cap: u64)`, operators `p + k`, `p2 - p1 -> u64`, `p1 ==/!=/</<=/>/>= p2`, `p[i]`, `mp[i] = v`, `*p`, `p.len`/`p.cap`, and 20 pure intrinsics (`ptr_from`, `mut_ptr_from`, `ptr_sub`, `mut_ptr_sub`, `ptr_split`, `mut_ptr_split`, `slice_split`, `ptr_add`, `ptr_diff`, `ptr_sdiff`, `ptr_is_aligned`, `ptr_disjoint`, `ptr_read`, `ptr_deref`, `ptr_write`, `ptr_u{16,32,64}_le`, `simd_load_ptr`, `simd_store_ptr`).
  - **Compile-Time Provenance, Lifetime, Immutability & Constant-Time Gates:** Rejects cross-region `p2 - p1` / `p1 <= p2` (`compile:pointer_provenance_mismatch`), dangling local-stack buffer returns (`compile:dangling_stack_return`), mutating `Ptr[T]` or `mut_ptr_from(CONST)` (`compile:const_slice_mutation`), secret offsets (`wall2:constant_time_violation`), and unframed aliasing `MutPtr` params or OOB `p + k` (`wall1:proof_failed` with counterexample), plus defense-in-depth `--bounds-check` trapping (`VELVET_OOB_TRAP`, `rc=134`).
  - **Pure Verified McCarthy Read-Over-Write Frame Rule (`pm_*`):** Symbolic heap executor over 4-exabyte canonical address bounds (`0x3FFFFFFFFFFFFFFF`) proves non-aliasing preservation across `mut_ptr_split`, distinct `.align(N)` local buffers, and `requires ptr_disjoint(p1, p2)` with `0 cap(io)`, `0 raw_ptr_sites`, and `ZERO_UNVERIFIED_AXIOMS`; `Ptr[u64]` `p + k` / `q - p` / `q.len` certified end-to-end under `--cert` (`wall1=PROVED x86_verify=OK x86_tv=PROVED`).
  - **End-to-End Verification:** `prove-cli --self-test` `"ok"`, `velvet-verify`, `browser_frontend.vlv --wasm`, `browser_prove_cli.vlv --wasm`, `test_painpoints_regression` **60/60** (normal & `--bounds-check`), `test_std_w31` **143/143**, `test_std_stage43`, `test_stage20_simd_llm`, `stage22`, `stage24`, `stage25` (live Intel RPL-S Vulkan 256/256), `fuzz_stage67` **260/260 (`failed=0`)**, **13/13** `apps/vshowcase/*.vlv` `--cert`, Lean 4.16 export, `w93_unified` (`rc=0`), and `w94_unified` (`rc=0`).

---

## Wave 35 Live Results (Dual Simplex + `i128` Farkas, Discrete Calculus over $\mathbb{Z}/2^w\mathbb{Z}$, Pure `MutPtr[T]` Loops + McCarthy Frame Rule, Fat-Tuple Returns, Scalar `state` & Pure `f32_to_bits`)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match):
- `vlv_frontend`: `c0e0a194b67732ae6d469f84d2975e15a0a47338ad29332892b4d6c8e422aa5f` (`1,065,480 B`)
- `velvet-be`: `9ce95bf424bb07f8f0ef4323fd52900fe54574e6e0de5da7bb8dddd0b6954bd1` (`614,144 B`)
- `velvet-cert`: `67f5a6a33f6b4dec9fb3053dbdc30853021e273c9d583391f143fa13f23dece4` (`340,120 B`)
- `velvet-interop`: `541d98a7bc5e49e85f8d91896d475f2cd90a47d2e6535d4924e382db9ba91bcf` (`233,928 B`)
- `prove-cli`: `2800b27e1cf9c2f361a5313b8833d4270ab379d11f7d361e2670d11bd9c74902` (`888,936 B`)
- `velvetc`: `6940161e25cc961a262cf8e0770725887b4d0faf852f8a70fe7f9e7f26a86e4a` (`127,536 B`)

### Verified Fixed in Wave 35
- **Wave 35A — Exact Bounded-Variable Dual Simplex + Zero-Trust `i128` Farkas Verifier (`prover/prover_simplex.vlv`, `prover/prover_solver.vlv`, `prover/prover_s26_cli.vlv`):**
  - Zero-syscall `.bss` bounded-variable Dual Simplex (`SPX_MAX_R=32`, `SPX_MAX_V=32`, `SPX_MAX_C=64`, `SPX_MAX_PIVOTS=256`) with exact `i64/i64` reduced rationals, `SPX_I64_MIN` guards, largest-violation $\to$ Bland anti-cycling, and zero-trust `tcb_verify_farkas_i128` verifying `mu >= 0`, `lo <= hi`, and exact `i128` LHS min > RHS before ever returning UNSAT.
  - Wired into `lin_check_le_raw`, `hr_congruence_lift_frame` (fallback beyond Fourier-Motzkin limits), `check_frame_complete`, and `prove-cli --self-test` (`"simplex":1`), proving 4–14 variable weighted linear cycles cleanly while staying fail-closed on Q-SAT/overflow/wrapping assumptions.
- **Wave 35B — Discrete Calculus Engine over $\mathbb{Z}/2^w\mathbb{Z}$ (`prover/prover_disc_calc.vlv`, `prover/prover_solver.vlv`):**
  - Zero-syscall `.bss` exact AST-degree multivariate finite-difference grid verifier (`<= 3` vars, deg `<= 3`, grid `<= 64`) in both `MOD_2W` and `Z_EXACT` (with exact `s128` grid + `(D_old * d) | \Delta^k N(0)` divisibility check), `dc_odd_div_mod2w` (reusing `hr_odd_inv64`) + parity guard for `k*S == P(x)` substitution (proving triangular `/2` step, cubic `6*s` step, and 2D stride `(y*W + x) + W == (y+1)*W + x`), plus shifted Newton DMVT monotonicity (`i*(i+1) <= n*(n+1)`) and tight quadratic range / checked-`Sub` non-underflow (`i*(10-i) <= 25`, `i*i - i >= 2`).
- **Wave 35C — Pure `for` Loops Mutating `MutPtr[T]` with McCarthy Frame Rule (`velvetc/vlv_frontend_core.vlv`):**
  - Pure (`0 cap(io)`, `ZERO_UNVERIFIED_AXIOMS`) `for i in lo..hi max N [with (...) invariant ...]` loops mutating `MutPtr[T]` (`dst[i] = ...`, `ptr_write(dst, i, ...)`) verified directly inside `pm_exec_stmts` with loop-carried pre-havoc, tight sub-range framing (`for i in 2..6 { dst[i] = ... }` preserves `dst[0]` and `dst[7]`), `ptr_disjoint` / `mut_ptr_split` / local-buffer frame preservation, empty-loop preservation, and fixed `hsp != 0` empty-span havoc + `pm_hv_gen` post-havoc self-equality.
- **Wave 35D — Fat-Tuple Returns, Scalar `state`, and Pure `f32_to_bits`/`bits_to_f32` (`velvetc/vlv_frontend_core.vlv`, `prover/prover_{types,json,refute,solver}.vlv`):**
  - **General Fat-Tuple Returns (up to 4 ABI slots):** `-> (slice[T], u64)`, `-> (Ptr[T], Ptr[T])`, `-> (MutPtr[T], u64)`, wildcard slot skipping `let (_, n) = ...`, `f().0`/`f().1`, reassign `(a, b) = ...`, plus compile-time `ERR_DANGLING_RET` and `compile:const_slice_mutation` enforcement across tuple elements.
  - **Scalar `state x: T [= const_init]`:** Supports integer/`bool`/`f32`/`f64` scalar `state` (with optional `.secret`/`.align` and one-time `.bss`-guarded constant init prologue safe under recursive `main`), Wall-2 pure-fn write rejection, and CT checks.
  - **Pure Wall-1 `f32_to_bits` / `bits_to_f32`:** Exact `OpKind.F32ToBits = 39` / `BitsToF32 = 40` with IEEE-754 bit-order interval transfers, `BitsToF32(BitAnd(F32ToBits(x), 0x7FFFFFFF)) === FAbs(x)` (`pure_fast_abs_f32`), roundtrips, and bit-exact `f64_same_bits_expr` soundness (`-0.0 != +0.0`).
- **End-to-End Verification:** `prove-cli --self-test` `"ok"` (`"simplex":1`), `velvet-verify`, `browser_frontend.vlv --wasm`, `browser_prove_cli.vlv --wasm`, `test_painpoints_regression` **66/66** (normal & `--bounds-check`), `test_std_w31` **143/143**, `test_std_stage43`, `test_stage20_simd_llm`, `stage22`, `stage24`, `stage25` (live Intel RPL-S Vulkan 256/256), `fuzz_stage67` **260/260 (`failed=0`)**, **13/13** `apps/vshowcase/*.vlv` `--cert`, Lean 4.16 export, `w93_unified` (`rc=0`), and `w94_unified` (`rc=0`).

---

## Wave 36 Live Results (Target-Independent Calculus Mid-End `VCIR`, Canonical Multi-Target VIR4 Opcodes `242..246`, and Supercharged Algebraic `modifier`s)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match; VCIR shrank `prove-cli` by -43.7 KB, `velvet-interop` by -6.0 KB, `velvet-cert` by -4.6 KB, and `velvetc` by -1.3 KB):
- `vlv_frontend`: `4ee92d0f12572d1c5a4a41292922e8e20a775b1152d9ff3d408cde393c24e33a` (`1,192,024 B`)
- `velvet-be`: `e8c76445d55632d156cc3c013f5878bfef9c229e848509b1fa63844dc677fff7` (`624,824 B`)
- `velvet-cert`: `9c56f6db7ecbbba3286942147c18d3d4d3d2cab99911308fc5d4feff989bf873` (`335,544 B`)
- `velvet-interop`: `a6ff21a7a57dd45bc4d8e8319c94122669b3228f2c1041db8f9ff281270fdd7d` (`227,912 B`)
- `prove-cli`: `a71aa15d2abc0e79a5fa5cb037e96f61d9d74ed2b1e763c2fea3cb3f041a50bc` (`845,232 B`)
- `velvetc`: `cfd5290fa7be4192319602f6283a271cd6d0b2a11d329d31b0223b61fb70b0e7` (`126,280 B`)

### Verified Shipped in Wave 36
- **Pillar 1 — Target-Independent Calculus Mid-End `VCIR` (`velvetc/vlv_vcir{,_types,_lattice,_opts,_lower}.vlv`, 6,354 LOC, 0 syscalls, ~795 KiB `.bss`):**
  - Function-scoped structured SSA-CFG mid-end inside `vlv_frontend` (`--vcir=0|1|2`, default `1`, auto-resets cleanly inside `browser_frontend.wasm`, compiles 170K-LOC `w94_unified` end-to-end in **1.74 s**):
    1. **Pass 1 (Nelson-Oppen Reduced Product, `NP_MAX_ROUNDS=4`):** Bidirectional `Interval ↔ Tnum ↔ Alignment ↔ Howell` + bounded Dual Simplex (`24x24`, 128 pivots) with zero-trust `i128` Farkas verification + Provenance/McCarthy store log + RT5B-01 narrow-uint soundness + monotone `taint_secret`.
    2. **Pass 2 (Howell mod $2^w$ Affine Collapse):** Sparse Howell (`<= 8` terms) cancels inverse pointer/offset terms, folds duplicate variables, preserves provenance & Checked overflow traps, and emits canonical `242 = ADD_SCALED`.
    3. **Pass 3 (Discrete Calculus $\Delta^k P$ Loop Strength Reduction):** Degree 1–3 Newton forward differences with exact finite-difference divisibility verification turn `i*(i+1)/2` and `i*i` loops into pure additive recurrences (0 `imul`, 0 `div`), guarded on `cap(io)`/non-`--cert` loops and accumulator budget `<= 6`.
    4. **Pass 4 (Global Redundancy Elimination + Dominator-Tree GVN):** Deletes proved `BoundsChk`, redundant `& mask`/`ZEXT`/`SEXT`, folds `AlignChk` and dead branches, runs scoped dominator-tree GVN + McCarthy Store→Load forwarding, and lowers pure/CT diamonds to `243 = SELECT_CT`.
    5. **Pass 5 (Bounded E-Graph Cost Extraction):** Standalone 512-node / 256-class hash-consed e-graph with fact-conditioned bit/algebraic rewrites (`(b & m) + (b ^ m) -> b | m`, `((hi<<32)|lo)>>32 -> hi`) and CT-safe cost guard (`UDIV/SDIV/UREM/SREM/LOAD = INF` under `taint_secret`).
- **Pillar 2 — Supercharged Algebraic `modifier`s (`velvetc/vlv_frontend_core.vlv`, `velvetc/velvetc.vlv`, `prover/prover_{json,types,solver}.vlv`):**
  - Decoupled `fn_mod_bits[16384]` from `fn_flags & 64` (fixing the `.wrap` vs bounds-check collision).
  - **Zero-Cost Inline Stacked Modifier Fusion (`try_fuse_rt_modifiers`):** Splices fusible user modifier stacks inline with alpha-renaming into a single function (0 `_int_*` wrappers, 0 `call` frames, Howell-collapsing `(x + 1) * 2 + 5` to a single `lea [rax+rcx*2+0x7]`).
  - **`with Checked` / `with Checked(strict)` + Trusted `//#bc_safe` Feedback:** All 13 `is_bc_active_at(nd)` sites elide Wall-1-proved checks to 0 bytes (while neutralizing all user `//#*` pragmas to block spoofing and keeping exit-134 `VELVET_OOB_TRAP` on unproved accesses).
  - **`with ConstantTime` (`ct_synth_fn`):** Automatically synthesizes branchless $\mathbb{Z}/2^{64}\mathbb{Z}$ bitmask arithmetic for secret comparisons and pure secret `if` expressions/statements (0 `jcc` verified in `objdump`), enforces speculative-arm safety, and still rejects secret indices/loops/div/shifts/leaks via Wall-2.
  - **`with Vectorize` / `with Vectorize(strict|fma)` + `with NoAlias` + `with Pure`:** Generalizes AVX2 vectorization to `Ptr`/`MutPtr`/`slice`/`state`/`lbuf`/`const` for `f32`, `i32` (`vpaddd`/`vpsubd`/`vpmulld`), and `u8` (`vpaddb`/`vpsubb`) including pure functions; emits 4×-unrolled `vmovaps`/`vmovdqa` when 32B-aligned (`ptr_is_aligned(..., 32)` / `.align(32)`), `vfmadd231ps` only under `fma`, pairwise `requires ptr_disjoint(...)` injection for `NoAlias`, and purity enforcement for `Pure`.
- **Pillar 3 — Canonical Multi-Target VIR4 Opcodes (`242..246`) & Wall-3 `--cert` Parity:**
  - Lowered `242 = ADD_SCALED`, `243 = SELECT_CT`, `244/245 = SIMD_{LOAD,STORE}_ALIGNED`, `246 = EXT_WIDTH` + `opc 187` `sub_m=10..13` (`vmovaps`/`vmovdqa`) + `opc 179` `sub=56..63` across all 7 backends (`x86-64`, `Win64` + fixed `emit_simd_mem`, `ARM64`, `Mach-O ARM64`, `Wasm`, `SPIR-V`, `PTX`).
  - Added `0F BE`/`0F BF` (`movsx`) decoding & symbolic lifting plus VEX store CSR bounds checks across `vlv_x86_len.vlv`, `vlv_x86_verify_core.vlv`, and `vlv_x86_tv_core.vlv`.
- **End-to-End Verification:** `6/6 S2 == S3` bit-identical bootstrap, `prove-cli --self-test` `"ok"`, `velvet-verify`, `browser_frontend.wasm` & `browser_prove_cli.wasm`, `test_painpoints_regression` **72/72** (normal, `--bounds-check`, `--vcir=0`, `--vcir=2`), `test_std_w31` **143/143**, `test_std_stage43`, `stage20/22/24/25` (live Intel RPL-S Vulkan 256/256), `fuzz_stage67` **260/260 (`failed=0`)**, **13/13** `apps/vshowcase/*.vlv` `--cert`, Lean 4.16 export, `w93_unified` (`1.76 s`, self-test `"ok"`), and `w94_unified` (`1.74 s`, self-test `"ok"`).

---

## Waves 37–42 Live Results (Unified `VPF2` + IPA + `VCRT_SEC_VCIR`, Full Coupled VCIR Mid-End, Calculus-Only `mod`, Zero-Tech-Debt Consolidation, Stolen Prover Math, and Zig-Style Exhaustive I/O)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match; 0 syscalls in `browser_frontend.wasm` & `browser_prove_cli.wasm`):
- `vlv_frontend`: `9748d468c79e154f2d4bcddfffedd465c20e0fd92ecb1b7630e49156463b48d7` (`1,629,712 B`)
- `velvet-be`: `b3b52b90946f7722a0650338afb433a270d64fe68b8e5b11fa0a983bb46793ce` (`660,656 B`)
- `velvet-cert`: `475001bd0c31e42b2a06a36f377840f4772dd7992023df175bae616904ae6811` (`419,984 B`)
- `velvet-interop`: `ca9a3a7c5a3f87157f61b15d7b9a2ae8f748a880c050085a6502f02dfa6f1441` (`258,576 B`)
- `prove-cli`: `e0ca2e8b01641d6b33dab5e1864fd407c1dbe3a97133ac1801d6070f119eb962` (`945,248 B`)
- `velvetc`: `04baf877aedd6c0b3ace3026e7f79858c550be4eef2c2a58308661d837c93395` (`131,264 B`)
- `velvet-verify`: `153,168 B` | `browser_frontend.wasm`: `4,236,636 B` | `browser_prove_cli.wasm`: `1,629,704 B`

### Verified Shipped in Waves 37–42
- **Wave 37 — Unified `VPF2` Fact Channel, Whole-Program IPA, `VCRT_SEC_VCIR`, AVX2 Masked Ops & Wall-3 `VIND1`/VEX TV:**
  - `prover/prover_{types,json,solver,main,cert,s26_cli}.vlv`: 9-fact binary `VPF2` channel (8-core `MAP_SHARED` bit-identical to `-j1`) + `VCRT_SEC_VCIR = 7` rewrite certificate section (+ 5 tamper tests in `--self-test`).
  - `velvetc/vlv_vcir_ipa.vlv` & `velvetc/vlv_vcir_cert.vlv`: Zero-syscall CSR call graph + iterative Tarjan SCC + bottom-up effect/bloom/return summaries + top-down call-site lattice & 28-bit pairwise disjointness propagation; 5 zero-trust TCB rewrite witness verifiers + `"VCIR1\0\0\0"` serializer.
  - `velvetc/vlv_{x86_backend_core,win64_backend,x86_len,x86_verify_core,x86_tv_core}.vlv`: AVX2 `opc 179 sub=64..74` (`vcmpps/pd`, `vpcmpeqd/gtd`, `vblendvps/pd/vb`, `vbroadcastsd`, `hsum_f64`, `vmin/maxpd`, `vpmin/maxsd`), `opc 243 mode=2` (`SELECT_CT_ULT`), `0xC2` imm8 length, VEX store CSR checks, `VIND1` 3-part inductive loop TV, and 8-lane symbolic YMM/VEX lifting.
- **Wave 38 — Full Coupled 2-Round VCIR Mid-End (`velvetc/vlv_vcir*.vlv`, `velvetc/velvetc.vlv`, `velvetc/browser/browser_frontend.vlv`):**
  - Zero-tempfile `memfd_create` `--facts-out-fd` -> `--facts-fd` VPF2 bridge (`bf_vpf` `cmd=6/8` on Wasm), `--vcir-cert` across all 7 targets, target-parametrized E-Graph (`--vcir-target=0..4`), expanded VCIR coverage (`f32`/`f64`, `Ptr`/`MutPtr`, `lbuf`, `while`/`loop`+`break`, `match`, scalarized structs/tuples, RPO live-range slot reuse), coupled 2-round pipeline, CFG LICM, dynamic-`lo` LSR with empty-loop guard, adjacent loop fusion, and VCIR-native multi-statement/horizontal-reduction/masked AVX2 vectorizer.
- **Wave 39 — Calculus-Only `mod` & Algebraic Modifiers 2.0 (`velvetc/vlv_fe_{lex,mod,parse,check,vir}.vlv`, `velvetc/vlv_vcir*.vlv`):**
  - Contextual `mod` shorthand keyword (alongside `modifier`) with hard purity gate (`ERR_IMPURE_MOD` `g[42]=78`), algebraic `+` modifier bundles (`ERR_MOD_CONFLICT` `g[42]=79`), multi-`proceed`/branching/CPS inline fusion, `ConstantTime ∘ Checked` branchless clamping (`ERR_CT_CHECKED_LEN` `g[42]=80`, 0 branches & 0 traps), `AutoDiff` (`g[42]=81`), `Memoize(N)` (`g[42]=82`), `Parallel(N)` (`g[42]=83`), and `SoA` (`g[42]=84`, 32B-aligned `vmovaps`).
- **Wave 40 — Zero-Technical-Debt Consolidation (`std/calc_kern{,_tcb}.vlv`, `velvetc/vlv_fe_*.vlv`, `prover/*`):**
  - Extracted pure `std/calc_kern.vlv` (570 LOC, 0 `cap(io)`, 0 `state`, 0 `loop`, 0 syscalls; 43/43 Wall-1 proved in `0.31 s`) and zero-syscall `std/calc_kern_tcb.vlv` (unified `i128` Farkas TCB, CRT64, `wide256`, prefix-safe `CK_SHA256_K`/`ck_sha256_*` delegated by `std/sha256_freestanding.vlv`), deduplicating `-848 LOC` from `prover/` and `-615 LOC` from `vlv_vcir*`.
  - Retired legacy `//#dead`/`//#bc_safe` text pragmas to O(1) `vpf_lookup` (retaining `strip_user_dead_pragmas`), deleted unreachable `--superopt` branch, fixed `opc 243 mode=2` read mask, and mechanically split 44.7K-LOC `velvetc/vlv_frontend_core.vlv` into a 13-line umbrella + 8 submodules (`vlv_fe_{state,lex,mod,parse,check,vir,math,export}.vlv`).
- **Wave 41 — Zig-Inspired Exhaustive I/O & Error-State Discipline (`std/io_safe.vlv`, `tests/test_wave41_strict_io.vlv`, `velvetc/vlv_fe_*.vlv`, `velvetc/vlv_vcir*.vlv`):**
  - Contextual `error enum` & `must_use enum`, 2-register `T ! E` / `() ! E` error unions, contextual `Ok(v)`/`Ok`/`Err(e)`, `try`/`catch` (with `|e|` binding), `discard_err(...)`, hard compile errors `g[42]=85..90` on silent/wildcard `_ = ...` discarding and raw `sys_*` inside `with StrictIo` / `--strict-io`, O(1) `mod_flags[0] & 16` zero-overhead fast path when unused, pre-Wall-1 desugaring, and VCIR 2-slot tagged-enum scalarization + IPA `Ok(v)` variant summaries feeding dominating facts into VCIR Pass 1.
- **Wave 42 — Prover Math Stolen from `w96_unified` (`prover/prover_mod_cong.vlv`, `prover/prover_disc_calc.vlv`, `std/mod_shapes.vlv`, `velvetc/vlv_vcir_{xbus,abduct,fpdom}.vlv`):**
  - Full-64-bit ext-GCD CRT64 + arbitrary-modulus multi-variable linear congruence closure (`prover_mod_cong.vlv`, zero-trust TCB replay + O(nv) pure-pow2 fast path), exact $\mathbb{Z}$ coupled multi-variable Discrete Calculus, verified `std/mod_shapes.vlv` (21/21 Wall-1 proved), 7-packet cross-domain `xbus` reduced-product pass (dominator-sound same-block backward inversion + exact `ck_range_cong_tighten_u64` snapping), demand-driven interprocedural backward-slicing abduction (`vlv_vcir_abduct.vlv`), and pure-integer IEEE-754 finite-range/`fptosi` + `Interval-Coll` byte-interval framing + `rstruct` ownership (`vlv_vcir_fpdom.vlv`).
- **End-to-End Verification:** `6/6 S2 == S3` bit-identical bootstrap (13 s total), `prove-cli --self-test` **14/14 `"ok"`**, `std/calc_kern.vlv` **43/43 proved** (`0.31 s`), `std/mod_shapes.vlv` **21/21 proved**, `velvet-verify`, `browser_frontend.wasm` & `browser_prove_cli.wasm`, `test_painpoints_regression` **76/76** (normal, `--bounds-check`, `--vcir-cert`, `--vcir=2`), `test_wave41_strict_io` (`--vcir-cert`), `test_stage79_modifiers`, `test_std_stage54`, `test_std_w31` **143/143**, `test_std_stage43`, `stage20/22/24/25` (live Intel RPL-S Vulkan 256/256), `fuzz_stage67` **260/260 (`failed=0`, `miscompiles=0`, `abstentions=0`)**, **13/13** `apps/vshowcase/*.vlv` `--cert`, Lean 4.16 `--export-lean std/calc_kern.vlv`, `w93_unified` (`2.30 s`, self-test `"ok"`), and `w94_unified` (`2.35 s`, self-test `"ok"`).

---

## Waves 43–46 Live Results (100% Calculus Across All 4 Pillars: VCIR Coverage, Cross-Block Memory SSA + Polyhedral 2D/3D Loops, Calculus ISel + Graph-Coloring RA + 7-Backend `247..249` + Wall-3 BMI1/FMA3, Linear Resource & `LockOrder(N)` Calculus, plus All Wave 42 Prover-Session Field Fixes)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match; 0 syscalls in `browser_frontend.wasm`, `browser_prove_cli.wasm`, and `vlv_wasm_backend.wasm`):
- `vlv_frontend`: `51f7a2a2aee6dbda1478a10a9f7b76611d08a18e45538f932b77ff229428cced` (`2,497,120 B`)
- `velvet-be`: `798cd072dbf3dd9e19bdef023711f434c8b25b29d8b71e43b80571697bc6af04` (`872,664 B`)
- `velvet-cert`: `02d2d8dba7bae3e96e1c439a3d8a556801e446dc093b6411b1eefac69a722557` (`539,032 B`)
- `velvet-interop`: `2b6c5c003fe109a09e4dc8078976a13636b6922f66b6cd0bc80070cad2f50ebf` (`316,464 B`)
- `prove-cli`: `e91c76c71909055d48fd202d657498516b3c9dbe5c246a3244f8eb2f2768a64e` (`1,235,432 B`)
- `velvetc`: `ba3314d62b80b247e28422c5615d8c6bc15c3ad7cd358943c38746dece4944d3` (`178,864 B`)
- `velvet-verify`: `235,288 B` | `browser_frontend.wasm`: `5,412,494 B` | `browser_prove_cli.wasm`: `2,178,167 B` | `vlv_wasm_backend.wasm`: `123,425 B`

### Verified Shipped in Waves 43–46
- **Pillar 1 (Wave 43) — VCIR 99% Coverage & 9–11× O(1) Compile-Time Speedup (`velvetc/vlv_vcir_{types,lattice,opts,lower,ipa}.vlv`):**
  - Lowered multi-arg `>= 9` ABI slots, wide/nested structs, payload enums, closures/indirect calls, `state` & `lbuf` indexing, `for`/`while`/`loop`+`continue`/`break`, AST `with Inline` expansion (guarded off under `--cert`), and mega-module (`g[8] > 4800`, 190K+ LOC) compact tail lowering so 193K-LOC `w96_unified` compiles cleanly under default `--vcir=1` / `--vcir=2` (`compiled=4029`).
  - Added O(1) Euler-tour DFS timestamps (`vc_dom_tin`/`vc_dom_tout`) for `vc_dominates`, `fl == rv` short-circuit in `vc_apply_dom_facts_val`, and O(1) generation-stamped `vc_eg_ht_gen` — cutting `vlv_frontend.vlv` self-compile from `54.1 s -> 5.9 s` and `w93_unified` from `66.3 s -> 6.1 s` (**9.1×–11× speedup**).
- **Pillar 2 (Wave 44) — Cross-Block Memory SSA + WPTA & Polyhedral 2D/3D Loops (`velvetc/vlv_vcir_memssa.vlv`, `velvetc/vlv_vcir_poly.vlv`):**
  - Cross-block Memory SSA (`MemoryDef`/`MemoryPhi`/`MemoryUse`) with whole-program points-to & region disjointness (`WPTA`), cross-block store-to-load forwarding, and BFS-verified dead-store elimination (with monotonic generation counters preserved across functions).
  - Polyhedral 2D/3D affine loop-nest analyzer performing exact dependence-verified loop interchange (`poly_ic`) and cache tiling (`poly_tile`) with zero syscalls.
- **Pillar 3 (Wave 45) — Calculus ISel, SSA-Interference Graph Coloring RA, 7-Backend Opcodes `247..249` & Wall-3 BMI1/FMA3 (`velvetc/vlv_vcir_isel.vlv`, `velvetc/vlv_*_backend*.vlv`, `gpu/backends/vlv_{ptx,spirv}_backend.vlv`, `velvetc/vlv_x86_{verify,tv}_core.vlv`):**
  - Target-aware Calculus ISel & SSA-interference Chaitin-Briggs graph-coloring register allocator emitting `247 = FMA_SCALAR`, `248 = BIT_EXTRACT` (`BEXTR`/`ANDN`/`BLSI`/`BLSR`/`TZCNT`/`LZCNT`), `249 = CMOV_CC`, and `REG_HINT` across all 7 backends (`x86-64`, `Win64`, `ARM64`, `Mach-O ARM64`, `Wasm`, `SPIR-V`, `PTX`), plus raised Wasm backend buffer limits (`10 MiB` IR / `16 MiB` Wasm / `1M` insns).
  - Wall-3 `--cert` VEX BMI1 (`ANDN`/`BLSR`/`BLSI`/`BEXTR`) & scalar FMA3 (`vfmadd213sd`/`ss`) verifier & symbolic TV lifting (`13/13` `apps/vshowcase/*.vlv --cert` CERTIFIED).
- **Pillar 4 (Wave 46) — Linear Resource Typestate & Algebraic `LockOrder(N)` Calculus (`velvetc/vlv_fe_linear.vlv`, `std/linear_io.vlv`, `tests/test_wave46_linear_calculus.vlv`):**
  - First-class `linear` / `resource` types with compile-time use-after-consume, leak-on-return/overwrite, and branch-join linearity checks, plus algebraic `LockOrder(N)` deadlock-freedom calculus verified statically at zero runtime cost.
- **Wave 42 Prover-Session Field Fixes (`P0`–`P3`, `velvetc/vlv_fe_{lex,parse,check,vir,math,export}.vlv`, `prover/prover_{domain,solver,main}.vlv`):**
  - **P0 (`w96_unified` 193K LOC):** Fixed `wk == 56` (`with SoA`) & `nk == 30` tuple-return Wall-1/recursion handling so 193K-LOC `w96_unified` compiles and passes all 65 self-tests (`"self_test":"ok"`, `rc=0`) under both `--vcir=0` and `--vcir=2`.
  - **P1 (`Checked(strict)` × `state [T; N] with SoA`):** Composed `Checked(strict)` and `SoA` seamlessly across `check_row` & `run_batch` in `proto_mod_solver` (`100% PROVED & PASS`).
  - **P2 (Prover Precision & Diagnostics):** Added relational shift-bound & congruence snapping (`cong_delta` proves without `& 63`, `cong_snap_lo`/`cong_snap_hi` prove without redundant `lo > 0xFFFFFFF` guards) plus improved witness diagnostics.
  - **P3 (Wall-1 Early-`return` & `with Inline` / Summary Ergonomics):** Lowered pure early-`return` statements into Wall-1 with `--allow-cap` contract-less helper guards (`fn_pe_early_ret`/`mo_used_er`) preserving full backward compatibility with `w93_unified`/`w94_unified`/`w96_unified`.
- **End-to-End Verification:** `6/6 S2 == S3` bit-identical bootstrap, `prove-cli --self-test` **14/14 `"ok"`**, `std/calc_kern.vlv` **43/43 proved**, `std/mod_shapes.vlv` **21/21 proved**, `velvet-verify`, `browser_frontend.wasm`, `browser_prove_cli.wasm`, `vlv_wasm_backend.wasm`, `test_painpoints_regression` **77/77** (normal, `--bounds-check`, `--vcir-cert`, `--vcir=2`: `mssa=5 dse=2 poly_ic=1 poly_tile=1 fma=78 bit=7 cmov=41 ra=301`), `test_wave41_strict_io` (`--vcir-cert`), `test_wave46_linear_calculus`, `test_stage79_modifiers`, `test_std_stage54`, `test_std_w31` **143/143**, `test_std_stage43`, `stage20/22/24/25` (live Intel RPL-S Vulkan 256/256), `fuzz_stage67` **260/260 (`failed=0`, `miscompiles=0`, `abstentions=0`)**, **13/13** `apps/vshowcase/*.vlv` `--cert`, Lean 4.16 `--export-lean std/calc_kern.vlv`, `w93_unified --vcir=2` (`"self_test":"ok"`, `rc=0`), `w94_unified` (`"self_test":"ok"`, `rc=0`), `w96_unified --vcir=2` (`"self_test":"ok"`, `rc=0`), and `proto_mod_solver` (`Checked(strict)` × `SoA`, `100% PROVED & PASS`).

---

## Wave 47 Live Results (All 6 Prover v3 Field Notes: Bare `Ok` Include-Order Fix, `Checked(strict)` × VCIR Compound `and`/`SoA`/Bail Telemetry, Statement `catch`, `LockOrder(N)` Params, 3-Slot `T ! E`, `with Summary` Struct Stacked `mod`s & 8-Field `struct`/`SoA`)

Promoted `build/` SHA-256 & byte sizes (`S2 == S3` 6/6 deterministic fixed-point match; 0 syscalls in all 3 browser Wasm targets):
- `vlv_frontend`: `da319d0a61757f7c49f9a069a6380966c9cc00564d2f8cd8f2bde8c5b685b924` (`2,562,848 B`)
- `velvet-be`: `0d2df6c04dd76a36d96a50720a41d17a7fa8d89bf01da00e8ed0aac26c7114b3` (`873,224 B`)
- `velvet-cert`: `43d8b0066913008b24e033c0eaa926ea81f9536f590b45c870b7d1a3e32636cf` (`538,664 B`)
- `velvet-interop`: `4540da5c7e517a3690d9105b599b7caec1baaeddb0f88f841f564770dfb72e69` (`316,448 B`)
- `prove-cli`: `b1203ff1aafe11d13686cfe90e6a937733741841c21b952129a15e9c370dd25b` (`1,235,080 B`)
- `velvetc`: `b6858e95a2c18d7434566e94a93b37914f2f41e3680391a212934791ee614707` (`178,752 B`)
- `velvet-verify`: `235,128 B` | `browser_frontend.wasm`: `5,528,186 B` | `browser_prove_cli.wasm`: `2,177,556 B` | `vlv_wasm_backend.wasm`: `123,425 B`

### Verified Shipped in Wave 47 (Addressing 100% of `WAVE46_NOTES_AND_PAINPOINTS.md`)
- **P1-A — Bare `Ok` Include-Order Fix (`velvetc/vlv_fe_parse.vlv`):** Excluded `"Ok"` from `parse_expr()`'s fast-path so `include "std/calc_kern.vlv"` before `include "std/linear_io.vlv"`, `{ return Ok }`, and `Ok;` all flow through `ep_step_val()`.
- **P1-B — `Checked(strict)` × VCIR Bounds Elision & Structured Bail Telemetry (`velvetc/vlv_fe_{state,lex,vir}.vlv`, `velvetc/vlv_vcir{,_types,_lattice,_lower}.vlv`):**
  - Fixed speculative auto-vec probing (`av_is_arr_at_i_ty`/`av_match_store_stmt`) poisoning `g[42] = 73` before VCIR ran — plain `state [u64; 8]` and single-field `SoA` single-statement `for` loops now elide 100% of bounds checks under `Checked(strict)`.
  - Added recursive `vc_record_cond_facts_d` unpacking of `VC_OP_PHI` (short-circuit `and`/`or`), `VC_OP_AND`/`VC_OP_OR`, `VC_OP_SELECT`, plus `VC_OP_SELECT` `min_u`/`max_u` tightening (`for idx in 0..n max K` proves `idx < K` without manual clamps, and compound `if op == 1 and dst < 32` / 3-way `and` guards elide 100% of bounds checks).
  - Fixed `vcir_snap_restore()` wiping `g[42] = 73` in `vcir_emit_vir4` (exact offending array-access line now reported) and added structured `vcir_fn_bail_reason`/`aux`/`pos` printing `note: function '<name>' bailed from VCIR (reason=..., detail=...) so bounds elision did not run`.
- **P2-A — Statement-Position `catch` on `() ! E` (`velvetc/vlv_fe_parse.vlv`):** Added `ep_in_arm_top()` and widened newline expr-stmt termination inside braced expression arms (`catch |e| { ... }`, `if { ... }`, `else { ... }`) so `munmap_lin(slab) catch |_e| { ... }\nreturn Err(e)` parses cleanly.
- **P2-B — `LockOrder(N)` + `consume lk: LinLock` Parameters (`velvetc/vlv_fe_linear.vlv`, `velvetc/vlv_fe_lex.vlv`):** `LinLock` params inherit enclosing `LockOrder(N)` rank, preserve rank across moves, enforce call-site rank compatibility (`linear:lock_order_violation`), and emit an actionable hint when no static rank is present.
- **P2-C — 3-Slot `T ! E` Payloads & Dedicated `error_union_payload_too_large` Diagnostic (`velvetc/vlv_fe_{state,lex,parse,vir}.vlv`, `velvetc/vlv_vcir_lower.vlv`):** Lifted enum/`T ! E` payload support from `2 → 3` slots (+ 1 tag = 4 ABI regs `(rax, rdx, r8, r9)`), and added `ERR_EU_PAYLOAD_SLOTS` (`g[42] = 98`) for `> 3`-slot payloads and tuple `! E` returns.
- **Rewrite Multiplier #1 — `with Summary` Value-`struct` Returns Inside Stacked `mod`s (`velvetc/vlv_fe_{state,lex,parse,math}.vlv`, `velvetc/vlv_frontend.vlv`):**
  - Enabled zero-cost inline modifier fusion (`try_fuse_rt_modifiers`) for `fn_ret_ty == 12`, added `nk == 43/46/26` hoisting & `proceed` rewriting, and fixed latent AST rollback zeroing (`ast_rollback`).
  - Separated `ast_depth < 128` from `call_depth < 12` in `expand_abs_inlines`, lifted `sc_*` (`16 → 64`), `ml_*`/`cr_cl_*` (`32/64 → 128`), `slc_*` (`512 → 2048`), `jhl_buf` (`256 KiB → 512 KiB`), `json_steps` (`64K → 256K`), added per-field `Summary` frame-equality forwarding + dead-field pruning (guarded off under `--cert-mode` for `x86_tv`), and added per-field `jhl_*` hoisting + `nk == 7` peel + struct-only `law` hoisting (`jhl_allow = 2`, `jhl_cnt <= 84`).
- **Rewrite Multiplier #2 — 8-Field `struct` & `SoA` Tables (`velvetc/vlv_fe_{state,lex,parse,vir,math,export}.vlv`, `velvetc/vlv_vcir_lower.vlv`):**
  - Lifted `struct` & `SoA` field cap from `4 → 8` across parser (`st_soa_f_sid[131072]`, 4-bit `fidx & 15`), VCIR (`vc_mval_out[8]`), VIR4 fallback (slots `248..251` + `ts <= 247` + 8-col SoA auto-vec), Wall-1 math, and `--export-smt2` (`& 7`, Z3 100% UNSAT across `_vlv_sf0..7`), with dedicated `ERR_RET_SLOTS` (`g[42] = 97`) for `> 4`-slot return-by-value.
- **End-to-End Verification:** `6/6 S2 == S3` bit-identical bootstrap, `prove-cli --self-test` **14/14**, `std/calc_kern.vlv` **43/43**, `std/mod_shapes.vlv` **21/21**, new `tests/test_wave47_prover_v3_ergonomics.vlv` (all 5 gates + `--vcir=0` fallback + Z3 SMT2 + 0 `_int_` wrappers + 0 OOB traps + 8/8 negative diagnostic tests), `test_painpoints_regression` **77/77**, `test_wave41_strict_io`, `test_wave46_linear_calculus`, `test_stage79_modifiers`, `test_std_stage54`, `test_std_w31` **143/143**, `test_std_stage43`, live Intel RPL-S Vulkan `stage25` **256/256**, `fuzz_stage67` **260/260 (`failed=0`)**, **13/13** `apps/vshowcase/*.vlv` `--cert`, Lean 4.16 `--export-lean std/calc_kern.vlv`, `proto_prover_v3` (`bailed=5`), `proto_mod_solver`, `w93_unified --vcir=2`, `w94_unified`, and `w96_unified --vcir=2` all **100% PASS**.

## Wave 48 Live Results (Prover v3 Milestone 1 + Capacity Lifts + `velvet-llm v2` Field Report)

### Promoted 6-Binary Deterministic Bootstrap (`S2 == S3` 6/6 Bit-Identical) + Wasm
- `vlv_frontend`: `a12e6038659b751add88a8d9e551e4a62b6ac74df6f357c1822458f22a403edf` (`2,648,504 B`)
- `prove-cli`: `801f096df1b305e5e3faa91d8c3c848772a5f23d40f881aae81538aa9426727e` (`1,291,120 B`)
- `velvet-be`: `319bf1c5099cf783ad493abdd6d9651b9feafc4b8dbef6f9df007fb92267e1f2` (`877,832 B`)
- `velvet-cert`: `923a81eef8eb953147c4d72b211083b5b6d6e399730dbc90c2231094890ac0fa` (`551,184 B`)
- `velvet-interop`: `ba7340a1646cc154e7a00d2202459098efee2d6a9edfc07aa3d7c2a96f1e8473` (`317,664 B`)
- `velvetc`: `44d1f1860707a91db2e1d72eb755c2f5f183573a6d2b372cfdba8509d880d217` (`180,152 B`)
- `velvet-verify`: `075173e1607620c41913ee8a03913d0a37df0fd5cf3b9b25ec15a68e1d4f3fb9` (`240,584 B`)
- `browser_frontend.wasm`: `523f4c1e8df75d195c135191abbd3ca367b9ca49019ee7d45cd35beb624c3ecf` (`5,654,423 B`)
- `browser_prove_cli.wasm`: `67078acdd0293fca4999e2a6c6254a758c1a20e71e10211bd3f1d5e91ff62444` (`2,302,300 B`)
- `vlv_wasm_backend.wasm`: `2c2f4fa0e7783db144ca2f2ecab2aae46a5cd74f01d50a77b88c6ad95d0223cd` (`124,425 B`)

### Verified Shipped in Wave 48 (`WAVE47_PROVER_V3_PAINPOINTS.md`, `WAVE47_CAPACITY_AND_MOD_LIMITS.md`, & `velvet-llm/docs/WAVE47_FIELD_REPORT.md`)
- **P0 Prover & Compiler Soundness / Codegen Fixes:**
  - **P0-1 (`velvetc/vlv_fe_math.vlv`):** Exempted explicit `with Pure` from `--allow-cap` early-return skip (`(fn_mod_bits[fid] & 32) != 0 and (fn_mod_bits[fid] & 32768) == 0`) and distributed block-scoped `let` / tuple destructuring over `nk == 30` tuple returns.
  - **P0-2 (`velvetc/vlv_fe_math.vlv`, `prover/prover_{types,json,checker,main}.vlv`, `velvetc/browser/browser_prove_cli.vlv`):** Added `"summary_weakened":true` flag & TCB enforcement (`OUT_UNK_R4` `"summary_ensures_weakened"`) so weakened summary queries can never produce false `Disproved` counterexamples.
  - **P0-3 & Capacity Lifts (`velvetc/vlv_fe_{state,lex,parse,vir,math,export}.vlv`, `velvetc/vlv_vcir_lower.vlv`):** Lifted `for_max_expr`/`for_inv_head`/`for_w_*` `256 -> 4096` (fixing `999` sentinel), `fw_*` `1024 -> 16384`, `mod_*` `128 -> 512`, `mod_mem_*`/`mcl_*` `512 -> 2048`, `str_int_*` `512 -> 4096`, and made all synthetic token allocators fail loudly (`err_ovf_tbl[0] = 70/11`).
  - **`W47-A2-1` & `W47-A2-2` (`velvetc/vlv_vcir_opts.vlv`):** Fixed `vc_pass_autodiff_fp_opt` `imm = 0` (`f64`) -> `if ty == 10 { 1 } else { 0 }` (`f32`) on factored `a1*x + b1*x` (`0.5 * x * x`'s derivative now returns `3.0` instead of `0.0`!) and gated non-bit-exact FP rewrites off under `--cert`.
  - **`W47-A3-1` (`velvetc/vlv_fe_{state,vir,math}.vlv`, `velvetc/vlv_vcir_lower.vlv`, `velvetc/vlv_{x86,wasm}_backend_core.vlv`):** Added `ymm_meta[16]` so 128-bit `Vec[u8, 16]` `simd_load_ptr`/`simd_store_ptr` checks 16B & emits 128-bit `vmovdqu %xmm`, and upgraded dynamic-len VIR4 opcode `203` (`imm8 = 1`) to pass actual `len` register into `__vlv_oob_trap` (e.g. `idx=16 len=15` instead of `len=0`).
  - **`W47-A3-2` & `W47-B1-3` (`velvetc/vlv_vcir_{lower,opts,lattice}.vlv`, `velvetc/vlv_fe_{math,vir}.vlv`):** Fixed the root-cause self-hosted VCIR RPO slot-reuse bug (`vc_val_first_def` + monotonic `vc_slot_max_end` + sound PHI-chain coalescing `vcir_try_coalesce_phi_slot` + fixpoint backedge lifetime extension) that miscompiled `vc_pass_vectorize` itself (`vec=0 -> vec=6` on `PP77`, `vec=9` on `test_wave_a3`, `vec=12` on `golden_v2`, lifting `v2k_rmsnorm_f32` **13.4×** from `4.65 GB/s -> 62.172 GB/s`!). Wired AVX2 `use_fma` (`vfmadd231ps`/`pd`), fixed `v2k_softmax_f32` `FCMP` skip, added 0-load constant-splat `Vectorize(strict)` fill loops, and emitted VPF2 `"ast_id"` (`vpf2=0 -> 1090` on `PP77`, `1445` on `prover_v3`, `2884` on `w96_unified`).
  - **`W47-A1-1` (`velvetc/vlv_fe_linear.vlv`):** Fixed `lin_err(48) -> lin_err(50)`, lifted snapshot stack `32 -> 64`, added zero-slot inactive-state sentinel `1000`, and iteratively flattened `else if` chains (`nk == 6` & `nk == 13`).
  - **`W47-B1-5` (`velvetc/vlv_fe_{lex,math,export}.vlv`):** Capped `ast_new` `< 4194302`, raised `tok_eq_tok` guard to 16 MB, reset `pm_ret_s[6]`/`pm_bad_pos`, and made all synthetic token allocators fail loudly.
- **P1/P2 VCIR `Checked(strict)`, Stacked `mod`, Linear IPC, Prover Domains, `--cert` `x86_tv`, & Stdlib:**
  - **P1-A (`velvetc/vlv_fe_{parse,math}.vlv`):** Guarded `sc_fld_alias` under `WithFailClosed` (6-layer `FullBus6` proves `< 32` params) + multi-proceed `ty == 12` fusion (`mf_ty_supports_zero` + `nk == 13` capture).
  - **P1-B & `W47-A2-5/6/7`, `A1-8`, `B1-1/2/4`, `B2-5`, `A1-2`, `B2-4`, `A1-5` (`velvetc/vlv_vcir{,_lattice,_opts,_lower,_memssa}.vlv`):** Added `vcm_pass_load_cse` (eliminating `3,445` redundant global loads on `w96_unified`), transitive/symmetric `vc_apply_dom_facts_val_d`, `VC_OP_SELECT` symbolic `min`/`max` relational facts, `vc_vals_struct_eq` + GVN before bounds elision, reverse Simplex fact scan skipping boolean `EQ(phi, 0)`, unsigned transitive `ULE`/`ULT`/`EQ` closure & overflow-free `a + b < L` / `L >= a_ulo + rem_ulo` sub-range theorems, callee `ensures` seeding, 2/3-slot `Struct ! E` & 1-field `linear struct` VCIR lowering (`prover_v3` `bailed=0`, `test_wave_a1`/`a2`/`b2` `bailed=0`), and `--allow-cap --cert` VCIR parity on `cap(io)` fns.
  - **P1-C & `W47-F1` (`std/linear_io.vlv`, `velvetc/vlv_fe_{check,linear}.vlv`):** Added `LinChild`, `LinPipe`, `ForkState`, `WaitState`, `pipe_lin`, `pipe_split`, `fork_lin`, `wait_lin`, `exit_lin`, `lin_buf_as_ptr`, `lin_buf_as_mut_ptr`, `lin_buf_ptr`, `lin_buf_mut_ptr`, `write_lin_all`, `read_lin_all`, `read_lin_exact`, `fsize_lin`, `read_file_lin`, plus diverging `sys_exit`/`exit_lin` in expression-`match` and linear checking.
  - **P2-1 & `W47-B2-1/3` (`velvetc/vlv_fe_{parse,check,vir}.vlv`):** Empty/assign-only/`break`/`continue`/`if`/`else` inside `catch` blocks, nested `match e` meta fix on 3-slot `T ! E`, local `[u8; N]`/`[T; _]` array literals & inferred-length `const [u8; _]`, and scoped SoA whole-row write slot reuse (36+ writes, 0 `too_many_locals`).
  - **P2-2 & `W47-A2-4`, `A1-9`, `A3-3`, `A3-4` (`prover/prover_solver.vlv`, `velvetc/vlv_fe_{parse,math}.vlv`):** All 6 prover abstract domain rules (disjunctive `!=`, `eq_close_frame` congruence closure gated on non-singleton vars, symbolic shift monotonicity, tnum `(zm & om) == 0 => om <= ~zm`, `x - (x & mask)` non-underflow, nonlinear `a <= MAX / b => a * b <= MAX` + `spx_goal`-fixed `Add` Simplex fallback), short-circuit `BOr`/`BAnd`/`Implies` overflow splits, `(x >> k) * C <= ceil(C / 2^k) * x` & multi-layer `align32` monotonicity, `pm_eval_expr` pure FP builtins + exact `ast_pos`, and `pm_disj_mask` + `MutPtr`-only `NoAlias` (`& 64` fix).
  - **P2-3 & `W47-A1-4/6/10`, `A2-3/8`, `A3-7` (`velvetc/vlv_x86_tv_core.vlv`, `velvetc/vlv_fe_{lex,check,export}.vlv`, `velvetc/velvetc.vlv`, `std/{math,mod_shapes}.vlv`):** Layer-3 `x86_tv` `_pm*` `Ptr[u8/u16/u32/f32/u64]` load lifting, pure non-faulting `ptr_prefetch_t0`, pure SSA `std/math.vlv` (0 `assign`s), `std/mod_shapes.vlv` `FreeList` sentinel `!= 0` fix, `--warn-unused` SoA suppression, single `VCIR_STATS` print, `--vcir=3`/`--vcir-log`, byte-length on `string_literal_too_long`, and explicit diagnostics for `(u64, u64) ! E`, nested `linear struct`, `wall1:unsupported_pure_construct`, and `wall2:capability_denied`.
- **End-to-End Verification:** `6/6 S2 == S3` bit-identical bootstrap, `prove-cli --self-test` **14/14**, `std/calc_kern.vlv` **43/43**, `std/mod_shapes.vlv` **23/23**, `std/math.vlv --check`, new `tests/test_wave48_prover_v3_m1.vlv` + `tests/test_wave48_llm_field_report.vlv` (plus `--cert` on `AutoDiff` + `Ptr[u8/f32]` + `cap(io)` `Checked(strict)` & all negative soundness/diagnostic tests), `test_painpoints_regression` **77/77** (`vec=6, vpf2=1090`), `test_wave41_strict_io`, `test_wave46_linear_calculus`, `test_wave47_prover_v3_ergonomics`, `test_stage79_modifiers`, `test_std_stage54`, `test_std_w31` **143/143**, `test_std_stage43`, live Intel RPL-S Vulkan `stage25` **256/256**, `fuzz_stage67` **260/260 (`failed=0`)**, **12/12** pure `apps/vshowcase/*.vlv --cert`, Lean 4.16 `--export-lean std/calc_kern.vlv`, `prover_v3/v3_main.vlv` (`bailed=0`, `bc_elid=1371`, `vpf2=1445`, 4/4 benches), `proto_prover_v3` (`bailed=0`), `w93_unified`/`w94_unified`/`w96_unified` (`mssa=3445..4046`, `vpf2=2053..2884`), and all **5/5** `velvet-llm v2` suites (`A1`/`A2`/`B2` `bailed=0`, `A3` `vec=9` `62.172 GB/s` RMSNorm, `golden_v2` `vec=12`) all **100% PASS**.












