# Velvet Core Architecture (Stage 30)

Velvet stays small, fast, and self-hosted by separating **6 irreducible core primitives** from **untrusted compile-time search** and **one tiny trusted certificate kernel (`VCRT1`)**.

---

## 1. The 6 Irreducible Primitives

1. **Bit-exact refined data:** `u1..u64`, `i1..i64`, `in lo..hi`, `.wrap`, `f32`/`f64`, `bool`, 256-bit SIMD vectors, `[T; N]`, `Slice[T]`, `struct`, `enum`, `opaque`, `fn`.
2. **Formal proof contracts (Wall 1):** `requires`, `ensures`, `invariant`, `decreases`, `law`, `witness` — fail-closed (`unknown` is never admitted).
3. **Composable modifiers:** `modifier`, `with`, `proceed` — unifies wrappers, `Inline`, `Summary`, `Checked`, `GPU(spirv|ptx)`, `TSU(ising|potts|gaussian)`, and proof-carrying barriers.
4. **Capability isolation (Wall 2):** `cap(...)` (`io`, `thermo`, etc.) Quarantines effects inside one single mechanism.
5. **Constant-time side-channel taint (Wall 2):** `.secret` — the only taint that truly requires instruction-level auditing (branches, `/`, `%`, shift counts, memory indices).
6. **Modules & comptime:** `import`, `pub`, `const` generics, `comptime`, `@sizeof`/`@offset`, `??(...)` compile-time holes.

---

## 2. One Engine, Four Queries, Zero New Hard Keywords

All advanced proof, optimization, and security capabilities reduce to **relational or existential queries verified by one trusted `VCRT1` certificate kernel** (`prover/prover_cert.vlv`):

| Capability | Mathematical Query | Untrusted Search | Trusted Checker (`VCRT1`) | CLI |
|---|---|---|---|---|
| **Superopt + E-Graph** | `∀x. old(x) == new(x)` | E-graph equality saturation (`prover_egraph.vlv`) + CEGIS (`prover_cegis.vlv`) | `RUP` + `REWRITE` + `vlv_x86_tv` | `prove-cli egraph -`, `prove-cli superopt -`, `velvetc --superopt --cert` |
| **Constant-Time** | `∀p, s₁, s₂. f(p, s₁) == f(p, s₂)` | Self-composition (`prover_cegis.vlv`) | `RUP` (or exact leaking `(p, s₁, s₂)` + test) | `prove-cli ct -`, `velvetc --verify-ct -` |
| **Reversible / Bijective** | `∀x₁, x₂. f(x₁) == f(x₂) ⇒ x₁ == x₂` & `∀x. g(f(x)) == x` | Self-composition (`prover_rev.vlv`) | `RUP` (or exact collision `(x₁, x₂)` + test) | `prove-cli reversible -`, `prove-cli verify-inverse -`, `velvetc --verify-reversible -` |
| **Hole Synthesis (`??`)** | `∃c ∀x. spec(x, c)` | CEGIS loop (`prover_cegis.vlv`) | `RUP` (or `unsat` proof) | `prove-cli synth -`, `??(w, "<spec>")` in `.vlv` |
| **Strided Aliasing & Loops** | `y ≥ 0, yᵀA = 0, yᵀb < 0` / 3-VC induction | Fourier-Motzkin (`prover_farkas.vlv`) + Houdini/CEGAR (`prover_loop.vlv`) | Exact i128 `FARKAS` + witnessed `VIND1` (`VCRT_REJ_VIND_UNWITNESSED=70`) + decoded-`Jcc` `VTRC1` | `prove-cli emit-vcert`, `vlv_x86_verify --vcert` |

---

## 2A. Stage 30 Hardening & Verification Milestones

- **`VIND1` proof-witness & `.text` binding:** `VIND1` records now require a `.text`-aligned `hdr_va` (when `HAS_TEXT==1`) and a verified `RUP`/`FARKAS` proof witness (`VCRT_REJ_VIND_UNWITNESSED=70`).
- **`VTRC1` decoded-`Jcc` validation:** `VTRC1` `Prune` records are validated directly against decoded x86-64 `Jcc` opcodes via `vcrt_x86_jcc_at`.
- **Frontend output arena & diagnostics:** Frontend output buffer raised from 2 MiB to 16 MiB (inside the 20 MiB arena) with named `compile:table_overflow` tables, plus dedicated `compile:invalid_ptr_of` diagnostics for non-addressable `ptr_of(...)` expressions (while `ptr_of("literal")` interns `.rodata`).
- **Lean 4.16.0 proof export (`--export-lean`):** Emits pure `BitVec N` theorems verified directly against real Lean 4.16.0 `Std.Tactic.BVDecide` (0 errors, 0 `sorry`, 0 warnings).
- **`vlv_x86_tv` coverage:** Covers `movzx` (`0F B6`/`0F B7`), 2–4 field struct returns, and concrete constant-slice calls (eliminating `__call_k` abstraction for constant string-literal slice calls while keeping modular summaries for general/runtime slices).

---

## 2B. Language / ABI Limits & Ergonomics

Keep these compiler, prover, and ABI constraints in mind when writing `.vlv` code or calling `prove-cli`:

- **Tuple return arity ≤ 4:** Register returns occupy `rax, rdx, r8, r9`; returning a 5-tuple fails with `expected tuple(4), got tuple(5)`.
- **`cap` is a reserved keyword:** Do not use `cap` as a parameter, variable, or struct field name (e.g., use `capacity`).
- **No unary `~`:** Prefer `^ mask` (e.g., `0xFF ^ 0x40`); `~` is unsupported by `--export-smt2` and skipped by `--export-lean`.
- **No `&&`, `||`, `!`:** Use `and`, `or`, and `not`.
- **Tuple destructuring typing & purity:** Write explicit types on tuple destructuring (`let (a: u64, b: u64) = ...`). Note that `tuple_let` is rejected in pure Wall-1 functions (`ERROR [wall1:unsupported_pure_construct]`).
- **No bare-array → `slice[T]` coercion:** Pass `slice(arr)` (or `slice(arr, off, n)`).
- **No `buf` inside recursive functions (`ERR_BUF_REC`):** Large `.bss`-backed `buf` arrays (> 48 KiB per function) in direct or mutual recursion fail with `ERROR [compile:buf_in_recursion]`; avoid `buf` in recursive functions generally.
- **Avoid `continue` as the first label-allocating construct:** A `continue` inside a `loop` with no preceding `if`/`for` can hit `ERROR [syntax:continue_outside_loop]` (see `docs/SPEC.md` §11).
- **`--export-lean` witnesses are comments only:** Modifier `witness` obligations are emitted as `-- witness obligation witness_...` comments; Lean checks validity theorems via `bv_decide`.
- **`prove-cli` stdin syntax (`superopt`/`egraph`/`reversible`/`verify-inverse`/`ct`/`synth`):** Use directive `w=<8|16|32|64>` (not `width=32`, which returns `unknown_directive`) and S-expr ops `add sub mul and or xor not neg shl lshr ashr eq ne ult ule slt sle ite` (not SMT-LIB2 `bvxor`, which returns `unknown_op`). Current Stage 36+ `prove-cli` accepts both decimal and `0x`/`0X` hex literals (older builds accepted decimal only; see `prove-cli --help`).

---

## 3. Deliberately Dropped / Excluded

### Removed from the Compiler Core
- **`.stochastic` taint pass (removed in Stage 27):** Unlike `.secret`, probabilistic hardware samples only need a type-level quarantine boundary — not instruction-level side-channel auditing. Pure **`opaque ThermalU32` + `cap(thermo)` + `with TSU(ising)` + explicit `trust` barrier modifier** enforces the exact same invariant without `loc_secret` aliasing or vacuous-`ensures` bypasses. *(Note: per `docs/SPEC.md`, `opaque` guards `.seal(...)` behind `trust(T)` while `.raw(...)` remains read-only inspection so receipts like `CheckedVerdict` stay readable by callers.)*

### Audited Duplicates (0 Repo Usages — Safe to Keep Excluded)
- `offsetof(...)` (0 repo usages — `@offset(...)` is canonical).
- `sizeof(...)` (0 repo usages — `@sizeof(...)` is canonical).
- `.sat` qualifier (0 repo usages — express saturating math as a helper/modifier; keep `.wrap` which has 1,918 usages).
- Future consolidation: unify `buf [T; N]` (344 usages) into genuine stack `[T; N]` (removing the no-recursion restriction) and alias `u8x32..f64x4` (116 usages) onto a single `Vec[T, N]`.

### Deliberately Out of Scope (Conflict With Zero-GC, Static, Deterministic Design)
- **Interaction nets / HVM / Bend:** dynamic graph-rewriting runtime conflicts with static frames, cache locality, and exact `.text`-bound proofs.
- **Multi-shot algebraic effects / resumable continuations:** break static `align16` stack layout and blow up Wall-1 proof complexity.
- **Full graded modal type systems (Granule):** overlap with `in lo..hi`, `requires`/`ensures`, `cap(...)`, and `.secret`; express budgets as refined `u64` ghost/state bounds or modifiers.
- **Runtime backtracking / Verse-style failure control flow:** destroys deterministic latency and leaks `.secret` timing; keep search strictly at compile time (`??`, e-graph, CEGIS).
- **Janus-style global "no bit erasure":** opt-in `reversible` / `verify-inverse` achieves bijectivity & inverse verification without forcing every function to be non-erasing.
- **Unbounded full MPST choreographies:** keep protocol verification scoped to bounded, deterministic framing/handshake state machines where `VCRT1` proves deadlock freedom cleanly.
