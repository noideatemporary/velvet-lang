#!/usr/bin/env node
// ===========================================================================
// End-to-End Verification Suite for the Pure-Wasm Browser Velvet Toolchain
// Tests all 6 self-hosted .wasm modules in Node.js with ZERO native calls!
// ===========================================================================

import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import zlib from "node:zlib";

const WASM_DIR = "/home/jan/velvet-lang/build/browser_wasm";
const MODULES = [
  "vlv_frontend.wasm",
  "prove_cli.wasm",
  "vlv_wasm_backend.wasm",
  "vlv_x86_backend.wasm",
  "vlv_x86_verify.wasm",
  "vlv_x86_tv.wasm",
];

const enc = new TextEncoder();
const dec = new TextDecoder();

class BrowserWasmTool {
  constructor(name, bytes) {
    this.name = name;
    this.rawBytes = bytes.length;
    this.gzipBytes = zlib.gzipSync(bytes, { level: 9 }).length;
    const t0 = performance.now();
    this.module = new WebAssembly.Module(bytes);
    const imports = WebAssembly.Module.imports(this.module);
    assert.equal(imports.length, 0, `${name} must have ZERO Wasm imports (got ${imports.length})`);
    this.instance = new WebAssembly.Instance(this.module);
    this.loadMs = performance.now() - t0;
    this.main = this.instance.exports.main;
    this.memory = this.instance.exports.memory;
    this.inPtr = this.main(0, 0, 0, 0);
    this.outPtr = this.main(1, 0, 0, 0);
    this.errPtr = this.main(2, 0, 0, 0);
    this.in2Ptr = this.main(6, 0, 0, 0);
    this.inCap = this.main(7, 0, 0, 0);
    this.in2Cap = this.main(8, 0, 0, 0);
  }

  run(input, arg1 = 0, input2 = null) {
    const u8 = new Uint8Array(this.memory.buffer);
    const inBytes = typeof input === "string" ? enc.encode(input) : input;
    assert(inBytes.length <= this.inCap, `${this.name}: input ${inBytes.length} > cap ${this.inCap}`);
    u8.set(inBytes, this.inPtr);

    let a2 = 0;
    if (input2 !== null) {
      if (typeof input2 === "number") {
        a2 = input2;
      } else {
        const in2Bytes = typeof input2 === "string" ? enc.encode(input2) : input2;
        assert(in2Bytes.length <= this.in2Cap, `${this.name}: input2 ${in2Bytes.length} > cap ${this.in2Cap}`);
        u8.set(in2Bytes, this.in2Ptr);
        a2 = in2Bytes.length;
      }
    }

    const t0 = performance.now();
    const rc = this.main(5, inBytes.length, arg1, a2);
    const ms = performance.now() - t0;

    const outLen = this.main(3, 0, 0, 0);
    const errLen = this.main(4, 0, 0, 0);
    const out = new Uint8Array(this.memory.buffer.slice(this.outPtr, this.outPtr + outLen));
    const err = new Uint8Array(this.memory.buffer.slice(this.errPtr, this.errPtr + errLen));
    return {
      rc,
      ms,
      out,
      err,
      outText: () => dec.decode(out),
      errText: () => dec.decode(err),
    };
  }
}

// ---------------------------------------------------------------------------
// Load & Verify All 6 Modules (Zero Imports, Pure Wasm Sandbox)
// ---------------------------------------------------------------------------
console.log("=== 1. Loading & Auditing All 6 Pure-Wasm Toolchain Modules ===");
const tools = {};
let totalRaw = 0;
let totalGzip = 0;
for (const file of MODULES) {
  const bytes = fs.readFileSync(path.join(WASM_DIR, file));
  const tool = new BrowserWasmTool(file, bytes);
  tools[file] = tool;
  totalRaw += tool.rawBytes;
  totalGzip += tool.gzipBytes;
  const pages = tool.memory.buffer.byteLength / 65536;
  console.log(
    `  ${file.padEnd(23)} raw=${(tool.rawBytes / 1024).toFixed(1).padStart(7)} KB` +
    `  gzip=${(tool.gzipBytes / 1024).toFixed(1).padStart(6)} KB` +
    `  mem=${(pages * 64 / 1024).toFixed(1).padStart(5)} MB` +
    `  load=${tool.loadMs.toFixed(1).padStart(5)} ms  imports=0`
  );
}
console.log(
  `  ${"TOTAL".padEnd(23)} raw=${(totalRaw / 1024).toFixed(1).padStart(7)} KB` +
  `  gzip=${(totalGzip / 1024).toFixed(1).padStart(6)} KB\n`
);

const fe = tools["vlv_frontend.wasm"];
const prover = tools["prove_cli.wasm"];
const wasmBe = tools["vlv_wasm_backend.wasm"];
const x86Be = tools["vlv_x86_backend.wasm"];
const x86Ver = tools["vlv_x86_verify.wasm"];
const x86Tv = tools["vlv_x86_tv.wasm"];

// Helper to parse NDJSON prover lines
function parseVerdicts(text) {
  return text
    .trim()
    .split("\n")
    .filter((l) => l.length > 0)
    .map((l) => JSON.parse(l));
}

// ---------------------------------------------------------------------------
// Pipeline A: Wall-1 SMT Verification (Requires + Ensures, Laws + Witness, Comptime, Wall-2)
// ---------------------------------------------------------------------------
console.log("=== 2. Pipeline A: Wall-1 Formal Verification (source -> frontend -> prove_cli) ===");

// A1: Requires + Ensures
const progReqEns = `
fn clamped_fee(amount: u32 in 0..=100000, bps: u32 in 0..=1000) -> u32
    requires amount <= 50000
    ensures result <= 5000
=
    (amount * bps) / 10000

fn main(amount: u32 in 0..=50000, bps: u32 in 0..=1000) -> u32 =
    clamped_fee(amount, bps)
`;
{
  const t0 = performance.now();
  const rFe = fe.run(progReqEns, 2);
  assert.equal(rFe.rc, 0, `A1 frontend failed: ${rFe.errText()}`);
  const rPr = prover.run(rFe.out, 0);
  const dt = performance.now() - t0;
  assert.equal(rPr.rc, 0, `A1 prover failed: ${rPr.outText()}`);
  const vs = parseVerdicts(rPr.outText());
  assert(vs.length >= 2 && vs.every((v) => v.status === "proved"), `A1 expected all proved: ${rPr.outText()}`);
  console.log(`  [PASS] A1 Requires+Ensures: ${vs.length} obligations proved in ${dt.toFixed(1)} ms (fe=${rFe.ms.toFixed(1)}ms, prove=${rPr.ms.toFixed(1)}ms)`);
}

// A2: SoundTenantGate (Modifier with Laws + Witness) — law proved, witness found!
const progTenantSound = `
modifier SoundTenantGate() {
    law no_cross_tenant(req_tenant: u32 in 1..=1000, row_tenant: u32 in 1..=1000):
        not (req_tenant != row_tenant and proceed(req_tenant, row_tenant, 0) == 1)
    law same_tenant_allowed(t: u32 in 1..=1000):
        proceed(t, t, 0) == 1
    witness admin_override_exists(req_tenant: u32 in 1..=1000, row_tenant: u32 in 1..=1000):
        req_tenant != row_tenant and proceed(req_tenant, row_tenant, 1) == 1
}

fn check_tenant(req_tenant: u32 in 1..=1000, row_tenant: u32 in 1..=1000, is_admin: u32 in 0..=1)
    with SoundTenantGate
    -> u32
    ensures result <= 1
    ensures not (result == 1) or (req_tenant == row_tenant or is_admin == 1)
=
    if req_tenant == row_tenant or is_admin == 1 { 1 } else { 0 }

fn main(req_tenant: u32 in 1..=1000, row_tenant: u32 in 1..=1000) -> u32 =
    check_tenant(req_tenant, row_tenant, 0)
`;
{
  const t0 = performance.now();
  const rFe = fe.run(progTenantSound, 2);
  assert.equal(rFe.rc, 0, `A2 frontend failed: ${rFe.errText()}`);
  const rPr = prover.run(rFe.out, 0);
  const dt = performance.now() - t0;
  const vs = parseVerdicts(rPr.outText());
  const mathLines = rFe.outText().trim().split("\n").map((l) => JSON.parse(l));
  assert.equal(vs.length, mathLines.length, "A2 verdict count must match query count");
  let nProved = 0, nWitnessFound = 0;
  for (let i = 0; i < vs.length; i++) {
    const qname = mathLines[i].name || "";
    if (qname.startsWith("witness_")) {
      assert.equal(vs[i].status, "witness_found", `A2 witness ${qname} expected witness_found, got ${JSON.stringify(vs[i])}`);
      assert(vs[i].witness, `A2 witness ${qname} missing witness object`);
      nWitnessFound++;
    } else {
      assert.equal(vs[i].status, "proved", `A2 obligation ${qname} expected proved, got ${JSON.stringify(vs[i])}`);
      nProved++;
    }
  }
  assert(nProved >= 4 && nWitnessFound >= 1, `A2 expected >=4 proved & >=1 witness, got ${nProved}/${nWitnessFound}`);
  console.log(`  [PASS] A2 SoundTenantGate (Laws + Witness): ${nProved} obligations proved + ${nWitnessFound} existential witness found in ${dt.toFixed(1)} ms`);
}

// A3: BuggyTenantGate — Prover REFUTES and emits a concrete counterexample witness!
const progTenantBuggy = `
fn buggy_tenant_gate(req_tenant: u32 in 1..=1000, row_tenant: u32 in 1..=1000, is_admin: u32 in 0..=1) -> u32 =
    if req_tenant <= row_tenant or is_admin == 1 { 1 } else { 0 }

law no_cross_tenant_leak(req_tenant: u32 in 1..=1000, row_tenant: u32 in 1..=1000):
    not (req_tenant != row_tenant and buggy_tenant_gate(req_tenant, row_tenant, 0) == 1)
`;
{
  const t0 = performance.now();
  const rFe = fe.run(progTenantBuggy, 2);
  assert.equal(rFe.rc, 0, `A3 frontend failed: ${rFe.errText()}`);
  const rPr = prover.run(rFe.out, 0);
  const dt = performance.now() - t0;
  assert.equal(rPr.rc, 1, `A3 expected rc=1 (disproved), got ${rPr.rc}: ${rPr.outText()}`);
  const vs = parseVerdicts(rPr.outText());
  const dis = vs.find((v) => v.status === "disproved");
  assert(dis && dis.witness, `A3 expected disproved with witness: ${rPr.outText()}`);
  console.log(`  [PASS] A3 BuggyTenantGate REFUTED with counterexample witness=${JSON.stringify(dis.witness)} in ${dt.toFixed(1)} ms`);
}

// A4: Comptime Specialization (`fn f[const ...]` + `comptime if`)
const progComptime = `
const MODE_ADD: u64 = 0
const MODE_MUL: u64 = 1

fn scale_shift[const MODE: u64, const SCALE: u64](x: u64 in 0..=10000) -> u64 =
    comptime if MODE == 0 { x + SCALE }
    else if MODE == 1 { x * SCALE }
    else { x ^ SCALE }

fn main(v: u64 in 0..=1000) -> u64
    ensures result == (v + 10) + (v * 8)
=
    scale_shift[MODE_ADD, 10](v) + scale_shift[MODE_MUL, 8](v)
`;
{
  const t0 = performance.now();
  const rFe = fe.run(progComptime, 2);
  assert.equal(rFe.rc, 0, `A4 frontend failed: ${rFe.errText()}`);
  const rPr = prover.run(rFe.out, 0);
  const dt = performance.now() - t0;
  assert.equal(rPr.rc, 0, `A4 prover failed: ${rPr.outText()}`);
  const vs = parseVerdicts(rPr.outText());
  assert(vs.length >= 1 && vs.every((v) => v.status === "proved"), `A4 expected all proved: ${rPr.outText()}`);
  console.log(`  [PASS] A4 Comptime Specialization: ${vs.length} obligations proved in ${dt.toFixed(1)} ms`);
}

// A5: Wall-2 Capability Gate rejection
const progCapDenied = `
fn main() cap(io) -> u64 = 42
`;
{
  const rFe = fe.run(progCapDenied, 0);
  assert.equal(rFe.rc, 2, `A5 expected Wall-2 exit 2, got ${rFe.rc}`);
  assert(rFe.errText().includes("REJECTED [wall2:capability_denied]"), `A5 unexpected err: ${rFe.errText()}`);
  console.log(`  [PASS] A5 Wall-2 Gate denied cap(io) in strict pure mode (${rFe.errText().split("\n")[0]})`);
}

// ---------------------------------------------------------------------------
// Pipeline B: Compile to WebAssembly in WebAssembly & Execute Live!
// ---------------------------------------------------------------------------
console.log("\n=== 3. Pipeline B: Wasm-in-Wasm Compilation & Execution ===");

const progWasmExec = `
fn double_plus_ten(a: i64 in -100000..=100000, b: i64 in -100000..=100000) -> i64
    ensures result == a * 2 + b * 10
=
    a * 2 + b * 10

fn main(a: i64 in -100000..=100000, b: i64 in -100000..=100000) -> i64 =
    double_plus_ten(a, b)
`;
{
  const t0 = performance.now();
  const rFe = fe.run(progWasmExec, 0);
  assert.equal(rFe.rc, 0, `B1 frontend failed: ${rFe.errText()}`);
  const rBe = wasmBe.run(rFe.out, 0);
  assert.equal(rBe.rc, 0, `B1 wasm backend failed: ${rBe.errText()}`);
  const userInst = new WebAssembly.Instance(new WebAssembly.Module(rBe.out));
  const res = userInst.exports.main(120, 1);
  const dt = performance.now() - t0;
  assert.equal(res, 250, `B1 expected main(120, 1) == 250, got ${res}`);
  console.log(`  [PASS] B1 source -> VIR4 (${rFe.out.length}B) -> .wasm (${rBe.out.length}B) -> main(120, 1) === ${res} in ${dt.toFixed(1)} ms`);
}

// B2: Comptime program compiled to Wasm & executed live!
{
  const t0 = performance.now();
  const rFe = fe.run(progComptime, 0);
  assert.equal(rFe.rc, 0, `B2 frontend failed: ${rFe.errText()}`);
  const rBe = wasmBe.run(rFe.out, 0);
  assert.equal(rBe.rc, 0, `B2 wasm backend failed: ${rBe.errText()}`);
  const userInst = new WebAssembly.Instance(new WebAssembly.Module(rBe.out));
  const res = userInst.exports.main(100);
  const dt = performance.now() - t0;
  assert.equal(res, 910, `B2 expected main(100) == (100+10)+(100*8) == 910, got ${res}`);
  console.log(`  [PASS] B2 Comptime -> .wasm (${rBe.out.length}B) -> main(100) === ${res} in ${dt.toFixed(1)} ms`);
}

// ---------------------------------------------------------------------------
// Pipeline C: Full 4-Layer `--cert` x86-64 ELF64 Certification + 1-Bit Flip Detection!
// ---------------------------------------------------------------------------
console.log("\n=== 4. Pipeline C: Full 4-Layer --cert ELF64 Certification (100% Client-Side Wasm!) ===");

const progCert = `
fn sound_tenant_gate(req_tenant: u32 in 1..=1000, row_tenant: u32 in 1..=1000, is_admin: u32 in 0..=1) -> u32
    ensures result <= 1
    ensures not (result == 1) or (req_tenant == row_tenant or is_admin == 1)
=
    if req_tenant == row_tenant or is_admin == 1 { 1 } else { 0 }

fn clamped_fee(x: u32 in 0..=1000) -> u32
    requires x <= 500
    ensures result == x + 100
=
    x + 100

law no_cross_tenant_leak(req_tenant: u32 in 1..=1000, row_tenant: u32 in 1..=1000):
    not (req_tenant != row_tenant and sound_tenant_gate(req_tenant, row_tenant, 0) == 1)

fn main(x: u32 in 0..=500) -> u32 =
    clamped_fee(x)
`;

let certifiedElf = null;
let certifiedMathIr = null;
{
  const t0 = performance.now();
  // Step 1: Wall-1 SMT Proof
  const rFeMath = fe.run(progCert, 2);
  assert.equal(rFeMath.rc, 0, `C1 frontend(mode 2) failed: ${rFeMath.errText()}`);
  const rProve1 = prover.run(rFeMath.out, 0);
  assert.equal(rProve1.rc, 0, `C1 Wall-1 prover failed: ${rProve1.outText()}`);
  const vs1 = parseVerdicts(rProve1.outText());
  assert(vs1.every((v) => v.status === "proved"), `C1 Wall-1 not all proved: ${rProve1.outText()}`);

  // Step 2: VIR4 -> Static Linux x86-64 ELF64
  const rFeVir = fe.run(progCert, 0);
  assert.equal(rFeVir.rc, 0, `C1 frontend(mode 0) failed: ${rFeVir.errText()}`);
  const rX86 = x86Be.run(rFeVir.out, 0);
  assert.equal(rX86.rc, 0, `C1 x86 backend failed: ${rX86.errText()}`);
  assert(rX86.out[0] === 0x7f && rX86.out[1] === 0x45 && rX86.out[2] === 0x4c && rX86.out[3] === 0x46, "C1 bad ELF magic");

  // Step 3: Binary structural + W^X + exact decode + 16B alignment + zero-syscall verifier
  const rVer = x86Ver.run(rX86.out, 1);
  assert.equal(rVer.rc, 0, `C1 x86_verify failed: ${rVer.errText()}`);
  assert(rVer.outText().includes("VERIFIED [x86_64:ok]"), `C1 unexpected verify out: ${rVer.outText()}`);

  // Step 4: Wall-3 Machine-Code Translation Validation (raw .text -> SMT -> prove_cli)
  const rTv = x86Tv.run(rFeMath.out, 1, rX86.out);
  assert.equal(rTv.rc, 0, `C1 x86_tv failed: ${rTv.errText()}`);
  const rProveTv = prover.run(rTv.out, 0);
  assert.equal(rProveTv.rc, 0, `C1 TV prover failed: ${rProveTv.outText()}`);
  const vsTv = parseVerdicts(rProveTv.outText());
  assert(vsTv.length >= 3 && vsTv.every((v) => v.status === "proved"), `C1 TV not all proved: ${rProveTv.outText()}`);

  const dt = performance.now() - t0;
  certifiedElf = rX86.out;
  certifiedMathIr = rFeMath.out;
  console.log(
    `  [PASS] C1 FULL --cert CERTIFIED! ELF64=${certifiedElf.length}B, Wall-1=${vs1.length} proved, Wall-3 TV=${vsTv.length} proved in ${dt.toFixed(1)} ms`
  );
  console.log(
    `         breakdown: fe(math)=${rFeMath.ms.toFixed(1)}ms, prove1=${rProve1.ms.toFixed(1)}ms, fe(vir)=${rFeVir.ms.toFixed(1)}ms, x86_be=${rX86.ms.toFixed(1)}ms, verify=${rVer.ms.toFixed(1)}ms, tv=${rTv.ms.toFixed(1)}ms, prove_tv=${rProveTv.ms.toFixed(1)}ms`
  );
  console.log(`         x86_verify: ${rVer.outText().trim()}`);
}

// C2: 1-BIT TAMPER ATTACK on the certified ELF64!
// Find the immediate `100` (0x64) inside `clamped_fee`'s x86-64 machine code in .text,
// flip 1 bit (100 -> 101, 0x64 -> 0x65), so the binary is STILL 100% valid x86-64 ELF64
// passing W^X & stack alignment, yet semantically wrong — and verify vlv_x86_tv + prove_cli CATCHES IT!
{
  const tampered = new Uint8Array(certifiedElf);
  // Locate the executable PT_LOAD and scan after e_entry for an imm8/imm32 `0x64` (`add eax, 100` = 83 C0 64 or `lea eax, [rdi+0x64]` = 8D 47 64 or `mov ..., 100`)
  const dv = new DataView(tampered.buffer);
  const e_entry = Number(dv.getBigUint64(24, true));
  const e_phoff = Number(dv.getBigUint64(32, true));
  const e_phnum = dv.getUint16(56, true);
  let textStart = 0, textEnd = 0;
  for (let i = 0; i < e_phnum; i++) {
    const po = e_phoff + i * 56;
    const p_type = dv.getUint32(po, true);
    const p_flags = dv.getUint32(po + 4, true);
    const p_offset = Number(dv.getBigUint64(po + 8, true));
    const p_vaddr = Number(dv.getBigUint64(po + 16, true));
    const p_filesz = Number(dv.getBigUint64(po + 32, true));
    if (p_type === 1 && (p_flags & 1)) {
      textStart = p_offset + (e_entry - p_vaddr);
      textEnd = p_offset + p_filesz;
      break;
    }
  }
  let flipOff = -1;
  for (let p = textStart; p < textEnd; p++) {
    if (tampered[p] === 0x64) {
      // Try flipping 1 bit (0x64 ^ 0x01 = 0x65) and verify x86_verify still passes while TV catches it!
      tampered[p] ^= 0x01;
      const rVerT = x86Ver.run(tampered, 1);
      const rTvT = x86Tv.run(certifiedMathIr, 1, tampered);
      const rPrT = rTvT.rc === 0 ? prover.run(rTvT.out, 0) : null;
      if (rVerT.rc === 0 && (rTvT.rc !== 0 || rPrT.rc !== 0)) {
        flipOff = p;
        const detail = rTvT.rc !== 0
          ? `vlv_x86_tv rejected: ${rTvT.errText().trim()}`
          : `vlv_x86_tv lifted & prove_cli REFUTED (rc=${rPrT.rc}): ${parseVerdicts(rPrT.outText()).find((v) => v.status === "disproved")?.witness ? JSON.stringify(parseVerdicts(rPrT.outText()).find((v) => v.status === "disproved").witness) : rPrT.outText().trim()}`;
        console.log(`  [PASS] C2 1-Bit Tamper Attack (offset 0x${flipOff.toString(16)}: 0x64->0x65): x86_verify passed, Wall-3 TV REJECTED! (${detail})`);
        break;
      }
      tampered[p] ^= 0x01; // restore and try next 0x64
    }
  }
  assert(flipOff !== -1, "C2 failed to find a semantic 1-bit flip in .text caught by Wall-3 TV!");
}

// C3: W^X Tamper Attack — flip PF_W bit on executable PT_LOAD header
{
  const rwxElf = new Uint8Array(certifiedElf);
  const dv = new DataView(rwxElf.buffer);
  const e_phoff = Number(dv.getBigUint64(32, true));
  const e_phnum = dv.getUint16(56, true);
  for (let i = 0; i < e_phnum; i++) {
    const po = e_phoff + i * 56;
    if (dv.getUint32(po, true) === 1 && (dv.getUint32(po + 4, true) & 1)) {
      dv.setUint32(po + 4, dv.getUint32(po + 4, true) | 2, true); // set PF_W on PF_X!
      break;
    }
  }
  const rVerRwx = x86Ver.run(rwxElf, 1);
  assert.equal(rVerRwx.rc, 3, `C3 expected W^X rejection rc=3, got ${rVerRwx.rc}`);
  assert(rVerRwx.errText().includes("rwx_segment_violation"), `C3 unexpected err: ${rVerRwx.errText()}`);
  console.log(`  [PASS] C3 W^X Tamper Attack caught by vlv_x86_verify.wasm: ${rVerRwx.errText().trim()}`);
}

// ---------------------------------------------------------------------------
// Pipeline D: SMT-LIB2 (mode 6), Lean 4 (mode 5), and Axioms Receipt (mode 4)
// ---------------------------------------------------------------------------
console.log("\n=== 5. Pipeline D: SMT-LIB2, Lean 4 & Axioms Export ===");
{
  const rSmt = fe.run(progCert, 6);
  assert.equal(rSmt.rc, 0, `D1 SMT2 export failed: ${rSmt.errText()}`);
  const smtText = rSmt.outText();
  assert(smtText.includes("(set-logic") && smtText.includes("(check-sat)"), `D1 invalid SMT2: ${smtText.slice(0, 200)}`);
  console.log(`  [PASS] D1 SMT-LIB2 export (mode 6): ${rSmt.out.length} bytes in ${rSmt.ms.toFixed(1)} ms`);

  const rLean = fe.run(progCert, 5);
  assert.equal(rLean.rc, 0, `D2 Lean 4 export failed: ${rLean.errText()}`);
  const leanText = rLean.outText();
  assert(leanText.includes("def ") && leanText.includes("theorem "), `D2 invalid Lean 4: ${leanText.slice(0, 200)}`);
  console.log(`  [PASS] D2 Lean 4 export  (mode 5): ${rLean.out.length} bytes in ${rLean.ms.toFixed(1)} ms`);

  const rAx = fe.run(progCert, 4);
  assert.equal(rAx.rc, 0, `D3 Axioms receipt failed: ${rAx.errText()}`);
  assert(rAx.out.length > 0, "D3 empty axioms receipt");
  console.log(`  [PASS] D3 Axioms receipt (mode 4): ${rAx.out.length} bytes in ${rAx.ms.toFixed(1)} ms`);
}

console.log("\nALL 6 PURE-WASM BROWSER TOOLCHAIN MODULES & PIPELINES A/B/C/D PASSED 100%!");
