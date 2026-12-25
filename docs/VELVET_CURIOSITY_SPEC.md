# Velvet Curiosity — Product & Architecture Specification

> **Identity:** *"Velvet is a fast, lightweight social network where everything you share is alive and remixable — from interactive mini-apps and games to photos and short videos."*

The platform is written in Velvet (`.vlv`): `platform/main.vlv` includes `platform/*.vlv` and `modifiers/*.vlv` and
is compiled by `velvetc` (Wall 1 via the pure-Velvet prover `prove-cli`). It is a native `x86_64` HTTP server with
a WAL (`platform/guardrails_state.vlv`, `platform.wal`; CRC32C-checked page stores in `db_core/`). Browser apps
are compiled to WebAssembly by the pure-Velvet `VIR3/VIR4 → .wasm` backend (`velvetc --wasm`).

> **Build status (verified 2026-12-20 with `build/velvetc`):** `velvetc --allow-cap platform/main.vlv` is
> **rejected**: `REJECTED [wall2:constant_time_violation]` at `platform/crypto_json.vlv:39` (`sha_w[i] = nw`
> stores a `u32.wrap.secret` into public `state`). The Stage 15/16 `.secret` hardening rejects it. The platform
> source in this repository does not build until that is fixed. The deployed site is not built from this tree's
> current state.

---

## 1. Core Architectural Principle (Retiring the 1 KB Rule)

- **The 1 KB brick-size limit is retired.** Earlier prototypes capped leaf bricks at 1 KB to make legacy analysis tractable. With the current pure-Velvet compiler + 3-Wall admission engine, entire modules and composable `modifier` stacks go through admission directly. The goal is that every obligation is **decided & proved or rejected**. Today that holds for pure code compiled without `--allow-cap`. With `--allow-cap`, which any program with an effectful `main` needs, contracts Wall 1 cannot lower are skipped rather than rejected (see the Wall 1 caveat below).
- **3-Wall Admission Box (Silent by Default):**
  - **Wall 1 (Formal Proof):** Pure functions, their `ensures`, and `law` declarations (the old `forbid` form is now `law … : not (…)`) are sent to `prove-cli`. Caveat: the platform has a `cap(io)` `main`, so it must be built with `--allow-cap`. Under that flag, pure functions whose contracts Wall 1 cannot lower (e.g. mixed `u32`/`i64` arithmetic) are admitted **without** an obligation (see `docs/SPEC.md` §11). `ensures` on `cap(io)` functions is never checked.
  - **Wall 2 (Capability Sandbox):** Browser `.wasm` targets strictly deny OS/network syscalls; server capabilities (`cap(io)`) are explicit and isolated.
  - **Wall 3 (Runtime/Budget Guardrails):** Bounded memory, deterministic execution, rate/anti-cheat bounds.
- **Zero Proof Jargon in the UI:** Everything visible on the wall has already passed admission silently. Never clutter the user-facing interface with `"PROVED"`, `"Wall-1"`, `"WASM KB"`, `"SMT"`, or compiler milliseconds — only surface a clear explanation when submitted code is **rejected**.

---

## 2. Visual Feel & Interaction Rules

1. **Living Arcade / Makerspace — Not a Play Store, Not a Noisy Ticker:**
   - Every creation sits alive behind clean glass rather than dead store icons or overwhelming dashboards.
2. **X/Twitter Monochrome Clarity:**
   - Pure black `#000000` (with crisp Light Mode toggle), 3-column layout (`Left Rail | 600px Center Stream | Quiet Right Rail`), minimum buttons visible at every moment.
   - **Zero emojis or pictograms** — crisp monochrome inline SVGs only.
   - **Rock-steady interaction:** apps never tilt or free-float while you use them.
   - **Mobile-first ergonomics:** on small viewports, the bottom nav hides cleanly while scrolling down and wakes on swipe-up or when entering `See Through`.

---

## 3. Quiet Glass Feed & Deterministic Action Tapes (`velvet-tape/1`)

- **Scrolling stays sacred:** Feed cards render apps in **Quiet Glass mode** (`?feed=1`):
  - **Muted by default** (zero audio while scrolling).
  - Heavy toolbars, menus, and blocking start screens stay hidden so text posts, charts, SaaS tools, medical demos, and 3D games flow uniformly.
- **Exact Action Replays — Not Video Files:**
  - Because pure-Velvet `.wasm` modules are 100% deterministic, a 10-second demo or player clip is a tiny **~200–400 byte deterministic `(tick, action)` tape** (`velvet-tape/1`), stored directly in VelvetDB — zero MP4s, zero transcoding, instant 60 fps native playback.
  - **Watch → Tap → Hijack Mid-Frame:** While scrolling, centered cards silently play their deterministic action tape with subtle tap ripples. **The instant you tap**, the tape stops and hands your live inputs straight into the **exact same live `.wasm` state** — controls wake up and you take over mid-frame.
- **Bottom-of-Window Controls:** `See Through` and `Open` sit quietly at the bottom inside the window (never in a top header bar above it).

---

## 4. Signed Voting (`▲ score ▼`) & Quality Ranking

- **Unified Signed Votes (the "Signed Votes Engine" section of `modifier CuriosityCore` in `modifiers/curiosity_modifiers.vlv`, WAL `rt == 31`):**
  - Per-user signed voting (`+1` upvote, `-1` downvote, `0` clear) on **feed posts** and **app community threads**.
  - Intended ranking invariant: downvotes strictly decrease rank, so broken or low-effort creations drop off **"For you"** quickly. It is written as `law downvote_boosts_rank` (and `law upvote_hurts_rank`) over `vote_rank_score(up, down, has_tape) = 3·up − 4·down + 2·has_tape`. **It is not currently proved.** `vote_rank_score` mixes `u32` parameters with an `i64` result, which Wall 1 reports as `ERROR [wall1:unsupported_pure_construct]`. The `--allow-cap` platform build skips it silently (verified 2026-12-20).
  - Apps with a recorded 10-second action tape receive a subtle quality boost.

---

## 5. Organic App Communities (The "Fireplace" Effect — Without the Word or Flame)

- Every app organically becomes a gathering place without anyone setting up a subreddit or Discord.
- On the feed card: a clean monochrome speech-bubble icon + subtle green live presence dot when people are inside.
- Clicking into an app opens the **App Space View** (live interactive app on top + 4 lightweight tabs underneath, backed by the `AppCommunity` section of `modifier CuriosityCore`, WAL `rt == 33`):
  1. **`Talk`** — Reddit-style threaded discussions with `▲/▼` signed voting and tags (`Tip`, `Idea`, `Bug`).
  2. **`Clips`** — 10-second playable `velvet-tape/1` action clips recorded by players/users right inside the app; click any clip to replay live or hijack mid-frame.
  3. **`Remixes`** — automatic lineage of every remix/fork built from this app.
  4. **`Live`** — real-time room chat + live presence count (*"2 people here now"*).

---

## 6. "See Through" (3D Exploded Slices), Connections & Cross-Domain Remixing

- **One button (`See Through`):** smoothly explodes any app into 3D stacked layers (UI slice, pure Velvet/Wasm logic slice, backend/VelvetDB slice) with drag-to-orbit and zero hover twitch.
- **Take UI, logic, or backend:** clicking any slice or element drops its real Velvet modifier/code into the dock — enabling cross-domain reuse (e.g., taking scheduling from an email app for an MMORPG, or taking `modifier HighScoreBoard` (`modifiers/fps_modifiers.vlv`) or `modifier ClinicalSafetyFloor` (`modifiers/derma_modifiers.vlv`)).
- **Strict ban on hardcoded remix recipes:** no bespoke one-off transformations; general Velvet modifiers + LLM/agent blending handle arbitrary combinations.
- **Connections view:** toggle inside `See Through` to widen an app and inspect how its modifiers, `.wasm` exports, and VelvetDB tables wire together.

---

## 7. Shared Identity, Identical Custom-Domain Apps & App-Carrying Invites

- **Zero-signup joining (`GET /api/identity/me` + iframe handshake):** every app/game automatically receives the logged-in Velvet user's `@handle` — no separate accounts inside apps.
- **Identical apps everywhere:** an app looks and behaves identically whether private in a **Space**, shared on the **public wall**, or published under its **own custom domain** (`adoptujsipolitika.cz`, `evropskakonvokace.cz`, `kmspraha.cz`).
- **App-carrying invite links (`/?invite=<code>`, VelvetDB WAL `rt == 34`):** automatically links the invited friend (mutual follow) and lands them straight into the shared app.
- **Human + Agent Co-Mediation:** MCP endpoints with granular per-agent permissions, isolated sandboxes, and human-only promotion to live.
