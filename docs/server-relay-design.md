# Server-Relay Networking Layer — Design & Implementation Status

**Status:** stage 1 VERIFIED in-engine; lobby-scoped sessions added (shim connects/disconnects on lobby enter/leave, efserver runs concurrent per-lobby rooms keyed by the DP session GUID)
**Targets:** `battlegrounds_x2.exe` (CC and EF; standalone and Voobly builds via `common.cpp` patch APIs)
**Last updated:** 2026-12-22 (§9 S1+S2 IMPLEMENTED + suite-verified: reliable uplink, downlink replay, protocol v2, updrop/updrop50/upblackout/dndrop/dnblackout/highrtt/jitter suites; S3 RESEND retirement for sim types + S3.1 tail-latency hardening; S3.2 grant/recovery overhaul: effective-RTT grant input, hysteresis, DUP-SEND stopgap, DPID re-ack; S3.2.1 protocol v3 reverse-state trailer; **S4+S5 stream mode IMPLEMENTED + FULL SUITE VERIFIED (18/18 suites incl. the 30% ordinal-1 acceptance variant) - in-engine A/B next**; complete message audit §2.2, gate-formula correction §2.8, pacing model + patch map §2.7, originator finding, stage-2 experiments §6.1/§6.2 + limitation §6.2, RESEND disposition §2.9, stage-3 plan §9)

## Constraint summary

- DirectPlay session and the Zone/Voobly-style lobby stay authoritative; the game always runs inside a real DP session.
- All binary patching goes through the dedicated APIs in `common.cpp` (`setHook`, `setHookCall`, `writeByte/Word/Dword(/F)`, `writeNops`, `writeData`). No naked inline asm.
- No handler replacement; the dormant `TCommunications_Handler2` scaffold is not used.
- A server layer carries **only** the lockstep-critical stream (`'>'`, `'D'`, `'M'`); all auxiliary comm stays on DirectPlay.
- End-state (stage 3) follows the AoE2:DE model: the server is the authority on which turn a command executes at.
- Engine-struct editing is permitted where it simplifies (one field is maintained; everything else is fed through vanilla code paths).

---

## 1. Goals

1. Replace the mesh's *all-clients-to-all* latency coupling with per-client *client↔server* latency.
2. Stage 1: world pace = `max_p RTT(p,S) + margin` instead of `max_{p,q} RTT(p,q) + margin`; upstream traffic O(N²) → O(N).
3. Stage 2: a high-RTT client's RTT no longer sets anyone's pace — it only deepens that client's own input pipeline (per-client `CommandTurnIncrement` grant).
4. Stage 3 (AoE2:DE semantics): server owns the turn clock and turn assignment; per-client latency adaptation becomes a server-side scheduling decision; zero redirected bytes on DP.
5. DirectPlay compatibility throughout: lobby/Zone launch, roster, DPIDs, votes, chat, file transfer, kicks all keep working unchanged; per-message fallback to stock behavior at every failure point.

---

## 2. Verified ground truth

All addresses from the IDA listing/decompile (`battlegrounds_x2.exe`), cross-checked against raw `.lst`, `network.cpp` asm, and PE byte dumps.

### 2.1 Send / receive topology

| Fact | Evidence |
|---|---|
| All broadcast traffic funnels through `CommOut` 0x00439530; all receive through `GetDPLAYMessages` 0x00433C00 → `PreprocessMessages` 0x004340D0 | decompile; `get_command` 0x00432720 consumes `InQ` |
| CommOut's GTD branch has **one** DP Send call site: **0x00439884** (`FF 56 68` = `call dword ptr [esi+68h]`, vtable +104); the non-GTD branch has a separate site at **0x0043997A** (`FF 52 68`) | `.lst` + PE byte dump |
| Wire header: `[0]=type, [1]=seq, [4]=ExecuteOnTurn, (GTD)[8]=serial`; header 12 B GTD / 8 B non-GTD | `CommOut` decompile |
| `RGE_Guaranteed_Delivery` = byte at handler+0x1DD0; branch at 0x00439800 (`jz 0x00439 93B` = non-GTD); mKillComm = dword +0x4710 (checked at loc_439866, **upstream of the hook point**) | `.lst` + PE byte dump |
| `DPInterface` global = **0x006A376C** (`.lst` data def; network.cpp `sub_5D3540` reads it); `dcoID` global = **0x006A4484** (DoCycle `GetPlayerCaps` second arg) | `.lst` data defs |
| `TCommunications_Handler` total size = **0x47D0**; `PlayerOptions` at +0x1E34; `ProgramState` +0x1E3C; `dcoID[10]` +0x1E48; `CommandTurnIncrement` +0x1E74; `MaxGamePlayers` +0x12DC; `Humanity[10]` +0x1FB8; `Me` +0x10E0; `Multiplayer` +0x10E4 | `static_assert` pins pass; `network.cpp` asm cross-check |
| `AllPlayersAcknowledged`'s gate field is `LastTurnAck[10]` at handler+0x2040 (immediately after `PlayerOptions` which ends at 0x2040); the decompile's `i[34]` / `v14[132]` accesses are pointer-type confusion over adjacent named handler fields | offset arithmetic |
| `CommandTurnIncrement` is **never mutated by the engine** after init (9 write instructions, all `mov byte, 2`, at ctor/destroy/unlink/create) | `.lst` write-site sweep |
| Lockstep gate: announce at turn entry (`A = X + inc`), receiver `ack = A − 2`, world enters T+1 when `∀q: ack[q] ≥ T`; commands stamped `Y + inc` issued during turn `Y = Z − inc` | decompile + .lst |
| Pacing: `RGE_Communications_Speed` ctor defaults 10 frames × 90 ms; host `AnalyzeGameSpeed` 0x00447FC0 sizes from `'D'`-reported telemetry | decompile |
| Latency: `'1'/'2'` pings per pair every ~8 s → `SetActualLatency` 0x00447920 (single call site); `GetHighLatencyCenti` 0x00447C00 = max over peers; `'D'` stamps it | decompile |

### 2.2 Message inventory — COMPLETE audit (2026-12-21, two receive layers verified)

The protocol has **two receive layers** with different lockstep roles:

**Layer 1 — `PreprocessMessages` explicit cases (pre-serial-gate; these frames do NOT occupy GTD serial space):**

| type | function | lockstep |
|---|---|---|
| `'Z'` 0x5A | lobby mini-options sync (`convertMiniOptionsToPlayerOptions`; pregame-gated; no CommOut site in the EF binary — CC/Voobly compat) | no — pregame, serial-free |
| `'@'` 0x40 | no-op (`return 1`) | no |
| `'{'` 0x7B | comments-log write (host) | no |
| `'R'` 0x52 | player-ready flag (pregame, host-side) | no |
| `'1'` 0x31 / `'2'` 0x32 | latency ping/response → triggers the announce `'D'` + `SetActualLatency` | gate-*adjacent* (measurement only; loss-tolerant — announces re-sent every turn) |
| `'3'` 0x33 / `'4'` 0x34 | debug pings (chat log) | no |
| `'Y'` 0x59 | hold-ring clear for a player (repair cleanup; FastSent) | repair-adjacent, loss-tolerant (stale holds dropped by network4's replay check) |

**Layer 2 — the GTD serial gate → `EvaluatePlayerMessage` (serial-tracked, stored, pulled, replay-ordered — 14 types):**

| type | function (decompile `EvaluatePlayerMessage` 00434D10) | lockstep |
|---|---|---|
| `'>'` 0x3E | **`InQ::AddItem(ExecuteOnTurn, …)` — the simulation input queue** | **CRITICAL — diverted** |
| `'D'` 0x44 | **the gate announce**: `LastTurnAck[origin] = ExecuteOnTurn − own grant` (monotonic), + `SetPlayerTurnSpeed` (pacing) | **CRITICAL — diverted** |
| `'M'` 0x4D | `RGE_Communications_Synchronize::Add` — **OOS checksum accumulation** | **CRITICAL (detection) — diverted** |
| `'S'` 0x53 | `SetFutureSpeedChange` — turn-*pace* change (order must be identical on all peers; GTD-repaired on DP; rare — 1 store trace in the experiment session) | sim-adjacent (pacing) |
| `'C'` 0x43 | chat + taunt→AI (`TribeAITauntReceived`, expert mode — immediate, non-turn-stamped: vanilla wart, GTD-repaired on DP) | sim-adjacent (AI input) |
| `'Q'` 0x51 | pause-vote (`PlayerStopTurn`) + vote dialog | pacing/session |
| `'8'` 0x38 | vote system status | session/UI |
| `'K'` 0x4B | kick (`DropDeadPlayer`) | membership |
| `'+'` 0x2B / `'U'` 0x55 / `'P'` 0x50 / `'W'` 0x57 | game-start / phase transitions (ProgramState 4↔5) | session boundary |
| `'}'` 0x7D | save-notification (UI) | no |
| `'N'` 0x4E | **no-op** (`return 1`; never sent by this binary — CC/Voobly compat) | inert serial-space keep-alive |

`FastSend`-only types (non-GTD, fire-and-forget, no serial): `'A'` 65 (ACK — dead in the live build), `'X'` 88 (resend request), `'Y'` 89, `'?'` 63 (invalid-player report), `'1'`–`'4'`, the `byte_6A4478` 8-byte probes. Re-verified: **no FastSend site carries 0x3E/0x44/0x4D** — all simulation content is GTD.

**Divert verdict:** `'>'`/`'D'`/`'M'` = exactly the *recurring per-turn* lockstep stream (commands, gate announce, OOS detection). The remaining serial-tracked types are event-driven and rare (options/kick/vote/pause/save/phase/speed/taunt) — they ride DP-direct under the same GTD store/pull repair (verified: `'S'`×157 store traces; zero OOS through 402 relay drops), which is correct. **Serial space is SHARED across all 14 Layer-2 types** — a lost event-driven frame stalls the shared counter (and parks relayed frames) until the peer-pull repairs it: the documented hold-coupling.

### 2.4 Key discovery 1: the relay-loop freeze (fixed)

The relay's 30-second WSL-IP resolution (`wsl.exe` subprocess) can **hang indefinitely** — Python's `check_output(timeout=5)` kills `wsl.exe` but a WSL-side grandchild holds the stdout pipe, so `communicate()` blocks past the timeout. When this happens, the relay's main loop freezes: it stops servicing both directions. Client→efserver datagrams queue in the frozen listen-socket buffer (~64 KB, absorbs ~10 min at shim traffic rates) → efserver starves → drops both slots at +10 s.

Fix (in `udp_relay.py`): the resolution runs in a **dedicated daemon resolver thread**; the main loop only reads the published IP and re-points uplinks on change. The resolve itself is now hang-proof: child stdout/stderr go to a **temp file** (never a pipe), so a WSL-side grandchild holding the write end cannot wedge us on pipe EOF, and `Popen.wait(timeout)` reliably returns after the kill. Failures keep the last-known-good IP.

### 2.5 Key discovery 2: the shim socket-pump stall (proven primary cause, hardened)
The decisive evidence for both the 02:48 and 03:19 sessions (shim log timestamps are **UTC**, machine TZ +3):

- The shim diverts its first in-match `'D'` at `q=1`; the queue drains **exactly once** (next divert again sees `q=1`, matching efserver's `DATA relayed 2`), then `q` climbs monotonically (86→100 / 121) until the players quit. **`q` is the out-queue depth** — a monotonic climb means the socket pump stopped swapping entirely.
- Heartbeat PONG answers (sent by the same pump) stop at the same moment; efserver drops both slots at +10 s.
- Zero `inject slot=` lines in every session ever (the peer's relayed frames were never delivered to the game).
- Zero `recv error`, zero `out queue full`, and **no `server unresponsive` line** — the 5 s loss detector lives in the same pump and died with it, so the shim never fell back and the games froze until the users quit.
- A frozen *relay* cannot produce this: `sendto` into a frozen relay's kernel buffer still succeeds, so the pump would keep draining (`q` stays ~1) and keep answering PONGs. The stall is **inside the shim pump**, one iteration after the first DATA flush.

**ROOT CAUSE (found via the step-granular watchdog + per-datagram trace, 04:30 session): `sr_pump_pre` leaked `g_sr_inLock` on its exit path.** The drain loop ended with a re-`EnterCriticalSection` as its last statement and no `Leave` on the queue-empty exit, so the FIRST call while `state==2` (right after joining) returned still owning the CS. Every later call on the same thread re-entered its **own** critical section (CSs are reentrant) and never blocked — which is why the game thread sailed on happily (diverts, chat) while the lock stayed taken forever. The pump thread acquires this CS in exactly one place — the `SR_T_DATA` inQ push — so the first in-match `'D'` exchange was the first cross-thread acquisition: it blocked forever, deterministically, on both clients, in every session. Trace signature: `pump: DATA frame built len=25` with no `DATA locked` partner, watchdog phase 44. Fix: release on the loop-exit path.

Hardening (in `serverrelay.cpp`):

1. **Non-blocking pump socket** (`FIONBIO`) — `sendto`/`recvfrom` can no longer block forever (`WSAEWOULDBLOCK` instead); `SO_RCVTIMEO` kept as belt-and-braces.
2. **Watchdog thread** samples the pump's phase, step-granular (10=flush, 20=upkeep, 30=recv, 40=process, 41-45=per-case); a stall >3 s logs `WATCHDOG socket pump stalled in phase %u` — this is what pinpointed the leak.
3. **Drain-liveness serial** (`g_sr_flushSerial`, +1 per pump iteration) plus a **game-thread stall fallback** in `sr_try_divert`: if `q>8` while the serial is frozen for >2 s, the game thread itself forces state→CONNECTING (`SR_CHAT_LOST`, `out queue stalled ... -> DP fallback`). A wedged pump degrades to the designed DP fallback within seconds instead of freezing the match; a healthy pump resets the window on every advance, so bursts can't false-trigger it.
4. Throttled `sendto failed %d (N dropped)` accounting on the flush path; per-datagram `pump: recv/process/<case> enter/done` trace plus `pump thread start/exit` so any future stall shows a trace line without its "done" partner.
5. Pump + watchdog threads created with `_beginthreadex` (correct for the /MD config, though it was not the cause).

### 2.6 Key discovery 3: the RESEND recovery is DP-direct — the delivery-path map

The task: when a relayed GTD frame is lost, does the RESENDER repair store deliver it, and through which path? All addresses verified in the decompile + `.lst`, then **cross-checked against network.cpp's `setNetworkHooks`, which REPLACES most of the vanilla machinery at runtime**. Two layers:

**Layer 1 — vanilla ground truth (decompile, the engine contract).** `CommOut`'s GTD branch stores every diverted frame in the repair store (`StoreForResend` 0x00438B00 — a `qmemcpy` of the same buffer DP Send got, so the stored copy is byte-identical to the wire frame). The receiver compares each frame's serial against its per-peer high serial; serial == expected executes, serial > expected (gap) parks the frame in `OnHold[]` and asks for a re-send, serial < expected is a duplicate. `ExecuteIncoming` replays held frames (`PreprocessMessages(..., fromHold=1)`) once the gap fills. Vanilla ACKs (`TXAcknowledgeMessage` 0x00438C10, 8-B `'A'`) drain the store via `PurgeAcknowledgedStoredMessages` 0x00438CE0. **Every recovery send exits through the direct `DPInterface` vtable+104 call inside its own function — never through `CommOut`, so H1 (a CommOut-only seam) can never divert recovery traffic back into the relay. The repair data plane is the raw DP mesh.**

**Layer 2 — the live replacement (network.cpp, active in every build).** `setNetworkHooks` rewrites the cluster:

- Store and hold are **ring buffers indexed `serial & 0x1FFF`** on the same bases: store = `[handler+0x1DDC]` (network12, 16-B entries), hold = `[handler+0x1DE0]` with per-player position counters at `[handler+0x1DE4+4p]` (network4/network11; the vanilla 502-entry linear tables and `PlayerHighSerialNumber`@0x2040 are bypassed). H4 (`StoreForResend` entry → network12) and H2 (GetDPLAYMessages) already sit on the live layer.
- **ACKs are disabled**: `TXAcknowledgeMessage` = `ret 8` (0x00438C10), `PurgeAcknowledgedStoredMessages` = `ret` (0x00438CE0) — `WaitingForAck` never moves; ring overwrite manages the store instead. The remaining vanilla `call TXAcknowledgeMessage` sites are dead calls.
- **The gap branch is short-circuited**: network3's stub at the `StoreIncoming` arg-push block (0x4353D5) ring-stores via network11 and **returns immediately** — the vanilla `TXAcknowledgeMessage`/`TXResendRequest` tail (0x4353E4..0x435408) never executes.
- **Recovery requests are receiver-timer-driven**: the `SendStoredMessages` slot is network13 (0x00438DD0) — a per-peer timer that sends 8-B `'X'` (88) requests for the peer's next expected serial (DP-direct via `sub_5D3540`, the mKillComm-guarded vtable+104 wrapper; 256 ms dedupe) — not a stored-frame re-send.
- **Recovery delivery is on-demand**: the RX `'X'` branch (`PreprocessMessages` 0x43533B..0x435346, reached via network2's stub so pregame requests are answered too) calls `TXResendReply` → network14 (0x004391F0): ring lookup by the requested serial → **the stored wire copy re-sent DP-direct**. The duplicate serial case returns the per-player next-expected counter — the sender answers the receiver's actual hole.
- Hold replay: network4 (`ExecuteIncoming` 0x00438690) walks the hold ring per player and replays via `PreprocessMessages(..., fromHold=1)`.

**Consequence (the answer)**: a frame lost on the relay is recovered entirely over the raw DP mesh — receiver gaps on the serial → per-peer `'X'` request (network13) → sender re-sends the stored copy (network14, DP-direct) → the receiver gets it through `GetDPLAYMessages` (the H2 bracket) and processes it natively: **no `inject` trace for that serial**. The relay is never re-entered. Distinction per frame: `inject ... serial=N` = RELAY-delivered; `rx ... serial=N` (hold=0) without an inject = DP/RESEND-delivered; `rx ... hold=1` = executed from the hold ring after the gap filled.

### 2.7 The pacing model (`RGE_Communications_Speed`) — audited 2026-12-21, with the existing patch map

The turn duration is **not a constant**: it is a buffer model driven by `RGE_Communications_Speed`:

1. Each turn owns a frame budget: `CurrentBufferFrames × CurrentBufferGranularity` ms. `DoCycle` consumes one sim frame per call via `BufferTimeToUse(turn)`; when real time can't cover the remaining budget (`RealTimePassed + OverheadFactor < granularity × remaining`), the frame **drops** (`DroppedFrames++`, no advance); when the budget empties, `ReloadBufferFrames` refills it **and applies any pending `'S'` pace change whose `ExecTurn` has passed** (`SetFutureSpeedChange` stores one pending change; guarded — later `'S'` frames are ignored until applied). The refill accounting is tied to the ack gate (`AllPlayersAcknowledged → AllAcknowledgedBuffersRemaining += …`).
2. `AnalyzeGameSpeed` periodically recomputes (granularity, buffer frames) from per-player latency stats; `SetPlayerTurnSpeed` per-player hints ride the `'D'` announce payload (bytes 8/9); `SetActualLatency` feeds measured RTT (**our H3 substitutes the server-measured RTT here — the game's own pacer already adapts on relay-derived data**).
3. `RGE_Communications_Synchronize` accumulates the `'M'` checksums into a 55-entry ring (`Add` → immediate `ValidateChecksums`; **`StopOnSyncFail = 1` by default — a mismatch HALTS the game**); `mChecksumTurnIncrement` sets the check cadence.

**Existing patches landing there (all attributed):**

| where | what |
|---|---|
| network.cpp `0x4473AC ← -1500`, `0x4473C3 ← 2000` | `TCommunications_Sessions::Refresh` constants (lobby enumeration — **not** pacing) |
| rge_comm_speed.cpp `0x448129 jmp` | `AnalyzeGameSpeed`: forced branch + replaced stat block (latency histogram relocated to DLL data, min granularity **17 ms**, bucket caps 100) |
| `0x447A13 ← 17` | `GetBufferGranularityAdjusted` clamp |
| `0x447947/0x44794B ← 17` | `SetActualLatency`: latency→bucket conversion clamp (~510 ms max counted) |
| `0x4474E4 ← 30` | Speed ctor default granularity 30 ms |
| `setHook 0x447B79` | `BufferTimeToUse`: budget computation replaced (`(remaining_frames) × granularity` shape) |
| `setHook 0x432E46` | DoCycle's turn advance additionally gated on `SpeedControlEnabled` |
| `0x43589E nop`, `0x434D9B/0x4350FD ← 4`, `0x4332FC ← 3` | DoCycle/announce-path constant retunes |
| `0x4383EE nop`, `0x4383FA ← 8` | `SendSpeedChange`: the `'S'` frame's buffer-count byte forced to 8 |
| `0x4494BA ← 60` | **Sync ctor: `mChecksumTurnIncrement` 40 → 60** — OOS validation cadence ~60 turns (≈33 s at 1.8 tps; vanilla ≈22 s) |

**Who originates pace changes — the host, exclusively (verified 2026-12-21):** DoCycle's turn-advance path is `MeHost`-gated for the analysis call:

```
ReloadBufferFrames();
if (MeHost) AnalyzeGameSpeed(&NewGranularity, &NewBufferFrames, ChangeAlso=1);
current_turn++;
turnMissedArray[counter] = timeGetTime() - bufferFramesZeroTime;   // the JUST-COMPLETED turn's wall duration
```

`AnalyzeGameSpeed` steers toward a **250 ms target turn duration** (its tail computes `abs(measured − 250)`, tolerance 250 ms, caps 2000 ms, patched granularity floors) and, **only when the computed depth/granularity differ from current**, applies `SetFutureSpeedChange` locally and broadcasts `'S'` (`SendSpeedChange(v12, v11, 0)` — ExecTurn 0 = applied at the next reload). `SendSpeedChange` has exactly one call site — inside `AnalyzeGameSpeed`. So:

- the **host** is the sole `'S'` originator; every other client only receives and applies;
- every client nevertheless contributes **measurements** (its own per-turn durations into `turnMissedArray`, announce-carried `SetPlayerTurnSpeed` hints, `SetActualLatency` pings — H3-substituted with server RTT);
- empirically: the forced-loss session logged **157 `'S'` stores on the host** (the adaptive loop chasing relay-induced turn misses — re-scheduling the budget ~every 2.5 s); the stage-2 session logged **zero** (grants eliminated the misses, so the host's pacer never re-scheduled). The host steers toward 250 ms, but the achieved pace in both sessions was ~550 ms/turn — the difference is the gate waiting on the delayed client's execution; the host's budget adaptation absorbs the lag instead of dropping frames.

**Implications for the design:**

1. **τ is live and quantized.** Turn duration comes from the buffer model (bounds after patching: granularity ≥ 17 ms, buffer frames ≥ 2, ≤ 2000 ms). Our stage-2 `turn_ms` EWMA (DATA-gap estimate) tracks this automatically — the AUTO grant is pace-adaptive by construction. The experiment's `turn ~145–414 ms` swings were this estimate chasing the buffer model through the shim's flush quantization (~100 ms) — the known τ-accuracy weakness. Upgrade path: shim-reported `turn_ms` (computed locally from `world:` turn deltas — exact, 1-turn resolution) piggybacked on the up-channel, replacing the efserver-side gap estimate.
2. **`'S'` pace changes are safe where they are**: serial-ordered, GTD-repaired, applied at `ExecTurn` identically on all peers; the single-pending-change guard makes them inherently low-rate. Not diverted, correctly.
3. **Stage-3 extension of the single-writer rule**: pace belongs to the authority too. In 3a/3b the server should *originate* pace changes (it can emit `'S'`-equivalents as a virtual serial origin) and neutralize the client-side `AnalyzeGameSpeed` heuristic loop (already heavily patched — the hook body is ours to simplify), instead of two distributed pacers negotiating.
4. **OOS detection cadence is ~60 turns (patched)** — a hypothetical divergence surfaces within ~33 s and hard-stops the game (`StopOnSyncFail=1`). The delivery counters + RESEND traces give faster signal. Byte-identical repair (§8.3) keeps the `'M'`/`worldrandom` stream consistent, so the detector remains sound under the relay.
5. **The delay lever interacts with the client-side pacer** (a delayed client's `AnalyzeGameSpeed` sees high latency and may deepen its own buffer) — the stage-2 experiment showed pace parity anyway (1.82 tps both), i.e., the buffer model is gate-protected and did not diverge the pace.

### 2.8 The −derivation — CORRECTED (2026-12-21, from the `EvaluatePlayerMessage` `'D'` case at 0x00435425)

Announce at turn entry X: `A = X + inc` (CommOut 0x439633: `ExecuteOnTurn = CommandTurnIncrement + current_turn`). **The receiver's recorded ack is `A − inc_receiver` — it subtracts the RECEIVER's own grant, not a fixed 2** (`ack = ExecuteOnTurn − PlayerOptions.CommandTurnIncrement`, monotonic-clamped into `LastTurnAck[origin]`). Gate into Z: `∀ acks ≥ Z − 1`.

In vanilla every client carries the uniform field value 2 (nine write sites, all `mov byte, 2`), so `A − 2` and `A − inc_receiver` coincide — which is why the original derivation read "r = receive-side constant, must be 2". Under stage-2 server-ordered asymmetric grants the live formula is what makes them **natively supported**, with the trailing geometry:

- the delayed client B (grant `g_B`) discounts announces by its own depth: its gate tolerates A's announce being `g_B` turns ahead of B's execution — exactly B's wall-clock trail from its slow link (verified §6.1: pace parity at grants 2 vs 3 under a 300 ms injected delay);
- the clean client A (grant 2) credits B's sent-but-not-executed pipeline (`Z_B + g_B − 2`), so B's lag never gates A as long as `g_B ≥ 1 + trail/τ` — which is precisely the AUTO grant formula.

Consequences:
1. The stage-2 grant formula is the *correct* depth, not a tuning knob on a fixed-2 gate: a grant too shallow stalls the whole field (B's discounted ack trails), a grant too deep only delays B's own commands.
2. Grant flapping (§6.1) changes B's trail tolerance by ±1 turn — the anti-flap hardening is therefore correctness-adjacent, not cosmetic.
3. **Stage 3 retires this field-based gate entirely** — the server's turn stream replaces announce/ack, so `CommandTurnIncrement` and the receiver-side subtraction disappear. Until then, any code deriving acks from a *fixed* constant (rather than the receiver's own grant) would break asymmetric grants.
4. The recovery machinery (serial space) never reads the field (verified: zero 0x1E74 references in 0x438690–0x43952F) — grants and repair are orthogonal, so the RESEND path cannot introduce grant-related divergence (see §8.3 for the single-writer rule that Stage 3 must preserve).

### 2.9 Stage-3 RESEND disposition — **skip storage at admission** for sim types; keep the full lane for the rest

The cleanest cut is at **admission time**: H4's wrapper (`sr_sfr_hook`) checks the frame type and **skips `StoreForResend`/network12 entirely for sim types** (`'>'`/`'D'`/`'M'`, or whatever the divert set becomes). Aux frames keep the full lane.

Why this is cleaner than filtering the pull/reply: the store's `Serial`-match lookup **misses naturally** on never-stored serials — network14 walks `Resend[serial & 0x1FFF].Serial == requested`, fails on the empty slot, and sends nothing. Empty slots and stale aux entries both miss exactly. So network13 (pull) and network14 (reply) need **zero changes**; the store's emptiness *is* the type discriminator, and no sim frame can ever be served DP-direct — the 3b hazard (pre-stamp proposal copy outracing the server's authoritative copy) is removed at the source.

**Hard pairing requirement:** skipping storage removes the engine's ability to repair a *lost uplink* sim frame (peer-pull → lookup miss → nothing; counter stalls forever → field freeze — strictly worse than today's repairable loss). Therefore the skip lands **together with the shim↔server reliable uplink**:

- the shim retains its own diverted sends in a small ring (serial → datagram; ~30 KB covers a 10 s stall);
- efserver tracks the highest contiguous GTD serial per member (it already parses the payloads) and signals gaps (NACK down, or cumulative "received-through S" ACK piggybacked on HEARTBEAT);
- the shim re-transmits gaps from its ring; the receiving engines dedup repeats by serial natively (serial ≤ counter → discarded).

**Kept/retired state:** the uplink re-send source for diverted frames is the **shim's own send ring** (diverted datagrams are retained until the server acks their serial; efserver detects uplink gaps and NACKs). The engine ring keeps storing **aux frames only** — their repair lane needs it; sim frames are never stored, so the ring holds no pre-authority copies any reply path could serve — the intro hazard is structurally absent. Retired with the lane: the `'X'`/`'Y'`/`'A'` control frames. `ExecuteIncoming`/the hold ring stay as an inert safety net (reliable in-order shim delivery keeps it empty). The `'M'`/Sync OOS detector survives unchanged and remains the independent divergence alarm (now validating the shim injection path as well).

Sequencing: land the reliable uplink **first** (store kept — redundant but harmless), then the skip as the cleanup commit. Never the skip alone.

Secondary benefit: dropping the store write removes network12's per-frame `operator_new` + copy on the diverted hot path.

Unchanged: aux GTD frames keep store/pull/DP-direct reply (load-bearing for options/kick/vote integrity on non-guaranteed DP; rare traffic). `ExecuteIncoming`/hold ring stays as an inert safety net. The `'M'`/Sync OOS detector survives unchanged. Lookup-miss semantics verified in the decompile: network14 compares the slot's stored `Serial` field against the requested serial — empty slots and stale aux entries both miss cleanly, no false serves.

---

## 3. Seam manifest (all patching via `common.cpp`)

Installed once at init by `setServerRelayHooks()` from `setHooksCC()`/`setHooksEF()`. Gate: `cd.*` config flag; no server configured ⇒ hooks installed, permanently in passthrough.

| # | API | Target | Function |
|---|---|---|---|
| H1 | `setHook` | `0x00439872` (CommOut GTD branch: the 5-byte `mov eax, DPInterface` = `A1 6C 37 6A 00`, a few bytes before the send call at 0x00439884 = `FF 56 68`) | `sr_send_hook(void* dpMarker, DPID from, DPID to, DWORD flags, void* buf, DWORD len)` — `__stdcall`, DP Send's exact signature. Filters type ∈ {`'>'`,`'D'`,`'M`'} + session active → queue to server, return S_OK. Else call the real Send via the DPInterface vtable. Vanilla `mov esi, eax` at 0x00439887 stays intact (3-byte patch doesn't touch it). |
| H2 | `setHook` | `0x00433C00` (`GetDPLAYMessages`) | `__fastcall(thisp, edx)` wrapper: field bracket + drain shim queue + call scratch (replays stolen `mov eax, DPInterface` 5-byte prologue + falls into original body). |
| H3 | `setHook` | `0x00447920` (`SetActualLatency`) | `__fastcall(thisp, edx, playerNo, msec)` wrapper: substitute msec with server RTT before calling scratch. |
| H4 | `setHookCall` | `0x004398AA` (the `StoreForResend` call site, inside CommOut's GTD branch after the H1 hook point) | `__fastcall(thisp, edx, serial, buf, size, destmap)` wrapper (returns int): SRVLOG the RESENDER store trace, then call the engine through the IDB pointer (the entry is network.cpp's `network12` reimplementation). |
| H5 | `setHook` | `0x0043D160` (`UpdatePlayer`, __thiscall, IDB-verified) | `__fastcall(thisp, edx, PlayerNo, Notify)` wrapper: post-call roster event -> lobby connect / re-home. |
| H6 | `setHook` | `0x0043B9D0` (`InitializePlayers`, __thiscall) | post-call roster reset event (comm init + session close) -> arms the leave debounce. |
| H7 | `setHook` | `0x004369E0` (`DropDeadPlayer`, __thiscall) | post-call roster removal event. |
| R1 | `hooktramp` (10 B steal) | `0x004340D0` (`PreprocessMessages`, int __thiscall) | the per-frame delivery-path discriminator: `rx t=D(0x44) len=%u from=%08X recv=%08X hold=%d serial=%u` — hold=0 fresh (DP mesh incl. RESEND-recovered frames), hold=1 hold-ring replay (network4); shim injects are flagged out (their `inject ... serial=` lines name them). SRVLOG-gated. |
| R2 | `setHookCall` | `0x00435342` (the live `call TXResendReply` in PreprocessMessages' RX-`'X'` branch) | a peer's resend request answered — the stored wire copy goes back over the DP mesh (network14): `RESEND txrpl serial=%u to=%u`, always logged (fires only on real loss). The wrapper tail-calls the IDB pointer → network14's entry E9. |

The R-seams are pure pass-through traces (wrapper tail-calls the trampoline/IDB pointer and returns its int — the wrapper-signature audit rule); a refusal costs only the trace lines. The vanilla `TXAcknowledgeMessage`/`TXResendRequest`/`SendStoredMessages`/`PurgeAcknowledgedStoredMessages` entries are NOT hookable (disabled or pre-hooked by network.cpp — §2.6 layer 2) and would trace dead code. New layout pins: `WaitingForAck`=0x1DD8, `Resend`=0x1DDC (the live ring base), `ResentToOther`=0x1330 (verified at .lst 0x00438DAE / 0x00438D9B / 0x004390A6). The inject trace now carries the GTD serial (`inject origin=N serial=S`) — the per-frame correlation key against the R-traces.

Non-patching runtime access: `PlayerOptions.dcoID[]`, `CommandTurnIncrement`, `MaxGamePlayers`, `ProgramState` via named struct fields (layout pinned by `static_assert`); `comm` global 0x006A35E0; `DPInterface` global 0x006A376C.

---

## 4. Transport (UDP)

Datagram (v2): `[u32 magic][u32 token][u8 type][u8 aux][u16 len][u32 seq][payload]`. Session token = per-client secret from WELCOME; verified on every datagram. Control frames idempotent. Whole game messages never split; batching per pump tick; datagrams < ~1200 B. The `seq` field (v2, header 12 -> 16 B, offsets 0..11 unchanged) is the per-direction DATA datagram sequence, hole-free per sender: uplink = the shim's divert order (efserver tracks contiguity per member - §9 S1), downlink = the server's fan-out order per destination (the shim NACKs it in S2). 0 on control frames. Deliberately NOT the GTD serial: that space is shared with aux frames which never reach the server (§2.2/§2.9). A v1 datagram fails the v2 length check cleanly (12+len < 16+len).

Shim socket: `WSAIoctl(SIO_UDP_CONNRESET, FALSE)` - prevents stale ICMP port-unreachable from wedging `recvfrom` with `WSAECONNRESET`. Server: same disabled on its socket. Socket thread → lock-free-ish CS queue → game thread (inject hook).

S1 hardening notes (2026-12-21): Python 3.13 dropped `socket.SIO_UDP_CONNRESET` (so `udp_relay.no_reset` was a silent no-op) and the reset still surfaces on current Windows even with the ioctl accepted - the load-bearing defense is the `ConnectionResetError` catch-and-continue in both forward loops (the relay always had it; the harness recv thread now does too - it previously died on the first stale reset, which cost the delayed-uplink suites their first WELCOME). The shim's constant was wrong (`0x1800000F`; correct is `_WSAIOW(IOC_VENDOR,12)` = `0x9800000F`) - fixed; the shim's pump ignores ioctl failures and was never wedged by this.

---

## 5. Stage 1 — relay

Field stays 2 everywhere. Pace = star-max via H3. Verified in-engine: 04:55 session, ~4 min 41 s of continuous relayed play, 976/954 diverts vs 974/954 injects, efserver `DATA relayed 1938`, zero watchdog/stall/recv-error lines, out-queue `q ≤ 3` throughout.

### 5.1 Lobby lifecycle (sessions scoped to the DP session)

The connection mirrors the DirectPlay session and is **event-driven through engine hooks - no engine-state polling**:

- **Event sources:** H5 UpdatePlayer post, H6 InitializePlayers post (roster wipe in UnlinkCurrentLevel), H7 DropDeadPlayer post, plus the H2 post-hook reconciling after every pump. All run on the game thread. PackPlayersDown is deliberately NOT hooked: its renumbering is absorbed by the design (room key stable unless the host leaves, expectedHumans invariant under packing, server member ids frozen, injects resolve by DPID) - verified in-engine (pregame quit triggering packing, match launched and ran).
- **Room creation is host-only.** The shim knows host-ness from MeHost (set in CreateMultiplayerGame and by DP host messages in EvaluateSystemMessage; both in-pump). Host sends HELLO{key, selfDPID, epoch, expectedHumans, flags(host)} = create-or-rejoin; joiner sends FIND = join-or-NOROOM, never creates. Server member ids are internal, frozen at join, never renumbered; the {memberId -> DPID} table is broadcast (SLOTTABLE) on every membership change.
- **Inject resolution is DPID-direct:** incoming DATA carries the origin member id; the shim maps id -> DPID via the table and passes dcoFrom = origin-DPID to PreprocessMessages. The engine resolves DPID->player itself - so PackPlayersDown compaction, Me reassignment and in-game host migration never affect routing. (Stage-1 dcoID[server-slot] attribution worked only because join order matched engine slots.)
- **Room key** = the first nonzero roster DPID (session creator). DPIDs are session-global (all members agree) and minted per session (unique per lobby). A key change while UNLOCKED re-homes (BYE + reconnect); while LOCKED (countdown) the key is frozen - the change is the match-start compaction and is absorbed.
- **Completeness gate:** expectedHumans (live nonzero-DPID roster count, recomputed on every roster event) vs the server seated count (SLOTTABLE size). Divert requires a complete room; incomplete => the DP mesh carries the match instead of a hang. Covers post-relocation stragglers and racing joins.
- **In-game freeze (two-stage):** the SERVER freezes relocation decisions for any room carrying recent DATA (the DATA-recency gate, 15 s guard) - no client-side countdown hooks needed (the H9/H10 UI-class seams were reverted: their trampoline interaction correlated with in-game stack corruption). The shim additionally refuses in-game RELOCATEs (ProgramState==5 published from sr_pump_post). In the lobby (no DATA for the guard period) the room unlocks and relocations resume. Pre-game member churn does not block relocations.
- **Relocation (pregame, director-less):** members probe fleet peers (PING/PONG, stateless) and report vectors (REPORT); the hosting server evaluates RMS (squared-mean) per candidate - the peer must beat local by >=20% with a 30 s dwell, room unlocked - then bursts RELOCATE{key, addr, epoch} x3, tombstones the key (REDIRECT for stragglers, superseded by newer epochs) and frees the room. Members BYE + re-form on the target (host creates, joiners FIND). Chat suppressed on relocation reconnects. Verified end-to-end with two peer-configured efservers (test_client.py <ip> <port> relocate): RELOCATE => re-form on B => DATA relays => straggler REDIRECT => joins as slot 3.
- **Fallback ladder:** server death mid-match => same-server reconnect => DP mesh (stage-3 migration out of scope); FIND exhausted + roster stable => host creates on its own server; REDIRECT target dead => FIND continues => DP mesh floor.


## 6. Stage 2 — per-client pipeline (field + wrap) — IMPLEMENTED (auto grant)

Server computes the grant **per member** (auto mode, default; `argv[4]` fixes it):

```
turn_ms = EWMA(¼) of relayed-DATA gaps per room        (intra-batch gaps < 40 ms ignored)
rtt_ewma, jitter = EWMA(¼) of PROBE/PONG samples per member
grant = 1 + ceil((rtt_ewma + jitter) / turn_ms), clamped [2, 10]
```

`grant_for()` (efserver.c) feeds WELCOME + HEARTBEAT; loopback/LAN computes to the
floor 2 (rtt below the turn period changes nothing — the sketch's `+margin`
would have granted 3 even at rtt 0, pure waste). The shim stores the grant
(`g_sr_grant`), logs changes (`grant 2 -> 3 (server-scheduled pipeline depth)`),
applies it to `CommandTurnIncrement` outside the inject bracket (injected frames
see vanilla 2, engine ticks see the grant), and the `world:` trace carries the
applied value (`... grant=N`). Experiment lever: `udp_relay.py --delay-peer PORT
--delay-ms X [--delay-dir down|up|both]` (simulated slow link, per
client/direction, FIFO preserved).

### 6.1 Stage-2 experiment result (2026-12-21, 2 instances, ordinal-2 victim, +300 ms down)

- **Grant response:** the delayed client deepened 2→3 within 3 s of joining (RTT EWMA converged to ~350–376 ms); the clean client **held grant 2 throughout**.
- **Pace parity (the win condition):** identical turn rate on both — 674 turns each over the same ~371 s window (~1.82 turns/s); turn 600 reached within 0.6 s of each other; simulation clocks within 136 ms. The delayed client did **not** gate the field.
- **Health:** zero stalls, zero OOS, zero fallback on both; delivery counters accumulated on both (~relay+dp acted per client, transport split shifted toward DP repair on the delayed client — its 300 ms hold lets the loopback repair copy win the race, relay copies mostly dup-discarded).
- **Defect found + fixed:** the grant flapped 3↔4 (79 changes, spike to 6) — the `turn_ms` EWMA (¼ rate, 40 ms batch filter) swung 145–414 ms under delay+burst gaps. Hardening: batch filter 80 ms, EWMA rate ⅛, grant adoption requires 2-heartbeat persistence + ±1-step-per-heartbeat rate limit. (Flapping is a latency-envelope quality issue, never a desync — stamps stay self-consistent per origin.)
- Scheduling note for Stage 3: grant flapping interacts badly with server-assigned turns if the assignment reads the same noisy estimate — the same persistence rule applies to any Stage-3 turn-clock computation.

### 6.2 Stage-2 limitation found: downlink lag still couples the field PACE (quantified)

The asymmetric session exposed a pace coupling the grants do **not** remove. Same build, comparable session lengths:

| session | field pace | notes |
|---|---|---|
| forced-loss, no delay (402 drops) | **3.26 tps (307 ms/turn)** | relay drops repaired, pace intact |
| +300 ms on one client's downlink | **1.82 tps (549 ms/turn)** | zero drops — the *delay* itself slowed the field |

**+242 ms pass-through (~79% of the injected delay) applied to BOTH clients** — the clean client's turn duration stretched by the delayed client's lag. Host `'S'` budget re-schedules: 157 in the delayed session, 0 in a no-delay session — the host's pacer (§2.7) formalized the stretched cadence into the buffer budget for everyone.

**Mechanism — two couplings, only one of which Stage 2 fixes:**

1. **Uplink pipeline** — *fixed by the grant*: B's commands are pre-stamped (deep announce coverage), so they never gate the field (§6.1's acted-counters + §2.8's trailing geometry).
2. **Downlink announce handshake** — *not fixed*: the `'D'` announce is **emitted at turn entry** (CommOut 0x439633 fires at entry; the grant deepens the announce *value*, not its *timing*). B enters turn T only after receiving A's turn-T announce — delayed D — and A's advance into T+1 waits for B's post-delay announce. The handshake serializes each turn across the delayed link: field period ≥ τ + D once D exceeds the pipeline slack. The host's pacer then measures the stretched durations and re-schedules the budget (`'S'` ×157), enshrining the slow cadence for both clients.

Consequences and options:

- The AUTO grant (deepening only the delayed client) fixes the uplink coupling; the window (turns in flight ≈ `g_B − g_A + 1` ≈ 2) computes a serialization cap well above the observed 1.82 tps — the binding constraint is the **host budget adaptation**, not the serial window.
- Deepening *both* grants raises the window cap but does not touch the budget adaptation — partial relief at best.
- Suppressing the host's `'S'` re-schedules does not restore pace either: the turns still stretch (the gate waits on B regardless); the budget only records the stretch.
- **Stage 3 is the actual fix**: the server's turn stream replaces the announce-at-entry handshake — clients simulate on arrival, so a slow client's lag becomes *its own private wall-clock offset* while the clean client's cadence follows the server stream. This is the responsiveness quantification already sketched in the Stage-3 analysis (clean player ~1 turn ≈ 250 ms; delayed player ≈ rtt + 1 turn), now with empirical evidence that Stage 2 cannot deliver it.
- The coupling is genre-inherent: vanilla ack-lockstep couples the field pace to the slowest peer's RTT identically — Stage 2 removed the *uplink* half of the coupling; Stage 3 removes the *downlink* half. Stage-3 precision (per the client-death policy, §9 S2): the server clock never gates on client *acknowledgments* — but it pauses *deliberately* on the silence policy (a silent member stalls the stream ≤ 5 s, then the vanilla wait-timeout/drop machinery runs natively). That pause is a vanilla-faithful UX decision (bounded, recoverable), distinct from the ack-gate coupling Stage 2 could not remove.

---

## 7. Session findings

### 02:48 / 03:19 runs (verbose tracing on)

- Both instances joined the relay (slots 1 + 2) at startup ✓
- Per-client divert trace: 101–122 `'D'/'M'` frames queued to the shim out-queue, `q` climbing **monotonically from 1** — only the first 1–2 datagrams ever left each shim (efserver `DATA relayed 2` total); see §2.5
- Zero `recv error`, zero `out queue full`, zero `session-inactive` rejections, and **zero `inject slot=` lines** in every session (§2.5)
- efserver's outgoing heartbeats continued every ~0.5–1 s until the +10 s slot drop (its send path is independent of the shim pump)
- The earlier §7 conclusion "shim socket threads stayed alive, PONG answers continued" was a misread of an uncorrelated wall clock — with the corrected UTC↔local offset the PONGs stop at the same second as the last DATA, proving the shim pump stall
- The relay freeze (§2.4) remains a real latent defect (fixed now) but is **not** what produced the observed signature; the relay process itself stayed alive and forwarding throughout both sessions

---

## 8. Implementation files

| File | Role |
|---|---|
| `cheatdll/serverrelay.h/.cpp` | All seams + queue + state machine + logging |
| `server/efserver.c` | Standalone Linux UDP server |
| `server/protocol.h` | Shared datagram format |
| `server/udp_relay.py` | Windows host UDP relay (127.0.0.1:4380 ↔ WSL2); `--drop-every K` forced-loss injection (§11) |
| `server/test_client.py` | 2-client smoke test |
| `server/trace_paths.py` | Per-serial delivery-path classifier for the RESEND/inject traces (§11) |
| `server/install_service.py` | efserver systemd unit installer |
| `server/dump_shim.py` / `dump_window.py` / `check_session.py` / `check_efserver.py` | Log analysis tools |
| `server/dump_exe.py` / `probe_path.py` | Binary/PATH verification tools |

---

## 8.1 Delivery-path observability & forced-loss experiments

Question this section answers experimentally: when a relayed frame is actually lost, does the RESEND recovery deliver it, and through which path? (Ground truth: §2.6.)

**The levers:**

- `udp_relay.py --drop-every K [--drop-dir down|up|both] [--drop-after S] [--drop-skip N] [--drop-peer PORT]` — deterministic loss: every Kth `SR_T_DATA` datagram (control frames always pass) is blackholed, per (client, direction) counter, armed after S seconds. `down` = efserver→client (receiver-side loss, the classic case); `up` = client→efserver (sender-side loss — the frame still entered the sender's repair store, peers gap on it). Client identity = its local UDP port (logged at relay startup as `new client ('127.0.0.1', PORT)`). S1 addition: `--blackout-up S --blackout-ms MS` - a 100% uplink DATA loss window (control frames pass, so the seat and heartbeat survive; recovery comes from the S1 lane once traffic resumes).
- `--delay-peer PORT / --delay-ordinal N --delay-ms X [--delay-dir down|up|both]` — the stage-2 lever (simulated slow link, per client/direction). S1 addition: `--delay-jitter MS` adds uniform random 0..MS per datagram - the unstable-RTT lever; with jitter > the send interval (333 ms at 3 tps) datagrams genuinely reorder within a client stream, exercising efserver's out-of-order window, the NACK path and the grant anti-flap. `--seed N` pins the RNG.
- The verbose shim build (build with the `CL` env var — `$env:CL='/DEFPATCH_SERVERRELAY_VERBOSE'` before MSBuild — so the vcxproj stays clean) provides the per-frame `inject ... serial=` / `rx ... hold=` traces; `RESEND txrpl` is always-on (fires only on real loss). S1 shim traces: `divert ... seq=` (the uplink seq), `NACK seqs A..B -> n re-sent from send ring` (always-on, throttled 1 s), `uplink unacked > 2000 ms -> re-sent n datagram(s)` (stall timer).

Event vocabulary (all prefixed "serverrelay:"; message type is always
`t=X(0xNN)` — char first, hex companion; the divert line carries the serial):
- `divert t=D(0x44) len=L serial=S slot=K q=Q` — H1 diverted S to the server (sender)
- `msg t=X len=L to=P via=SERVER|DP` — H1 routing decision incl. DP passthrough + reason
- `RESENDER store serial=S` — H4: S entered the repair store (sender)
- `inject origin=N t=D(0x44) serial=S` — RELAY-delivered S (receiver)
- `rx t=X(0xNN) ... hold=H serial=S` — engine-native delivery: hold=0 fresh
  (DP mesh incl. RESEND-recovered frames), hold=1 hold-ring replay (network4)
- `RESEND txreq-hit serial=S to=N: store hit|store miss` — repair pull; hit =
  copy re-sent DP-direct, miss = pull pointed past the send pointer (§8.3)
- `world: time=T turn=U state=S` — 1 Hz world health trace
- `frames acted relay=R dp=D replayed=P | relay hold/dup=A/B dp hold/dup=C/E aux=F other=G | last Ns: relay+=r dp+=d rp+=p` — every 30 s while lockstep flows: the accumulated **acted-on** counts per transport (the engine executes the first copy of a serial — the next-expected counter delta around the processing call classifies each frame executed / parked / duplicate), plus the 10s..30s deltas. The same report goes to the in-game chat as a one-liner: `srv: r=%u dp=%u rp=%u rtt=%u g=%u turn=%u` (chat is not mirrored into the client log; the full line above is).
  Buckets: `relay` = executed from the shim-injected copy; `dp` = executed from an engine-native copy (RESEND repair + race-wins); `replayed` = executed from the hold ring after a gap filled; `hold` = parked; `dup` = discarded later copy; `aux`/`other` = non-lockstep/control traffic. Counters reset on roster reset (H6).

**The procedure (2 instances, relayed room):**

1. Restart the relay with the drop lever (e.g. `--drop-every 4 --drop-dir down --drop-after 90`); launch both instances, join, launch the match; play ≥2 min past the arm time.
2. Classify: `python server/trace_paths.py` (two newest logs) or with explicit paths.
3. Expected signature for every dropped serial S — receiver log: **no `inject ... serial=S`**; `rx ... serial=S+1 .. hold=0` lines that never execute (parked in the hold ring), world trace dips; then `RESEND txrpl serial=S` on the **sender** (the peer's `'X'` request answered — network13/network14), then `rx ... serial=S hold=0` on the receiver (DP-native delivery), then `rx ... serial=S+1 hold=1` (hold-ring replay), and the world trace resumes — the turn stream recovers without the drop-timeout, which is the recovery proof.
4. Success criteria: per-serial verdicts show the dropped lockstep serials (`>`/`D`/`M`) as `dp-recover` (rx hold=0, no inject, peer txrpl) while healthy ones are `relay`; aux types (`rx` without inject) are expected DP-native; zero `WATCHDOG`/`DP fallback` lines (the shim and pump stay healthy — only the relay dropped DATA).
5. Baseline: the same session without the drop options must produce zero `RESEND txrpl` lines and zero `hold=1` replays (any there = real DP-mesh loss, also visible).

### 8.2 Experiment result (2026-12-20, 2 instances, `--drop-every 4 --drop-dir down --drop-after 300`)

The relay dropped **402** DATA datagrams over an ~8 min match. Verdicts (trace_paths.py): **371 serials dp-recover** (arrived DP-native, no inject), **2141 relay**, **23 relay-hold**, ~175 aux-native. World trace: 333 samples, time 0→491476, **turn 4→1146, zero stalls ≥3 s**; zero WATCHDOG/DP-fallback lines. **The RESEND machinery delivered every forced loss; the turn stream never stalled.**

Measured recovery shape (one window, receiver view):

```
43.712 inject 2600            ← relay
43.897 rx hold=0 2601         ← 2601 relay-DROPPED, delivered DP-native
43.961 inject 2602            ← relay
43.961 rx hold=0 2602         ← DP repair copy lands in the same millisecond (deduped)
44.706 rx hold=0 2605         ← relay-DROPPED, delivered DP-native, BEFORE the next relay frame
44.955 inject 2606            ← relay
```

Key findings beyond the vanilla contract:

1. **The repair channel is continuous, not gap-driven.** network13's per-peer 4 Hz `'X'` requests carry the requester's *next-expected* serial and advance with it (counter at handler+0x1DE4+4p, advanced in the live ==-branch at 0x00435425). The sender answers from its store (network14, DP-direct). Net effect: **both transports deliver the whole stream in parallel** — per frame, whichever copy lands first executes, the other is deduped by serial (the dup path's TXAcknowledgeMessage call is dead, so nothing extra is emitted). A relayed loss is filled within one repair tick (≤256 ms + RTT), before the lockstep can notice — hence zero stalls.
2. rx-fresh volume ≈ inject volume per client: most frames arrive via both paths. `relay`/`dp-recover` verdicts attribute the FIRST delivery; dp-recover runs follow the forced drop pattern exactly (serials 4523/4527/4531... in the experiment log).
3. **relay-hold is rare** (23 vs ~400 drops): the DP copy usually wins the race against the next relayed frame, so the hold ring rarely parks anything.
4. `txrpl serial=1` hum (~4 Hz per peer): requests emitted before the requesting slot's counter has its first-contact init (counter 0 → request serial 1 → store lookup misses, nothing sent). Engine-native noise, harmless.
5. Baseline confirmation: the loss-free minutes before arming produced no dp-recover serials.

### 8.3 Why some serials never get a DP copy: the pull can point past the send pointer

Follow-up from the same session — the lifecycle of a healthy frame (client log, serial 2007):

```
14.444 txreq-hit serial=2007 to=2   <- 1st pull   } all six MISSES:
14.570 txreq-hit serial=2007 to=2   <- retry      } B's counter (=2006) makes
14.698 txreq-hit serial=2007 to=2                  } 2007 next-expected, but A has
14.826 txreq-hit serial=2007 to=2                  } not diverted it yet - the
14.954 txreq-hit serial=2007 to=2                  } store-ring lookup finds
15.065 txreq-hit serial=2007 to=2   <- misses by  } nothing, sends nothing
15.067 RESENDER store serial=2007   <- 2 ms later, A finally diverts/stores it
15.190 inject serial=2007           <- the relay copy lands and executes
```

Mechanism: the repair pull requests `counter+1` (the receiver's next-expected), but the counter advances in bursts — and when repair copies themselves execute back-to-back (2005/2006 arrived via DP at 14.444), the next-expected jumps **ahead of the sender's send pointer**. network14's ring lookup (`Resend[serial & 0x1FFF].Serial == serial`) then finds nothing and sends nothing. Every store miss is a pull for a serial that does not exist on the sender yet; every forced loss, by contrast, **stays** next-expected until filled, so its pulls always eventually hit — which is why all 402 forced drops were repaired.

Consequences worth keeping:
- The repair channel covers exactly the serials the receiver is *stuck* on (real gaps), plus occasional race-wins on healthy frames when a pull lands between the store write and the relay copy's arrival (the dup-discarded class).
- Serials executed via relay between two pull ticks are never re-transmitted: the store keeps them, but nothing ever asks. The store is a safety net, not a second stream.
- R2's trace names hit vs miss per event (`RESEND txreq-hit ... store hit|store miss`, mirroring network14's lookup), so future sessions can split the pull population without guesswork.

---

## 9. Stage-3 implementation plan (sequenced; each step independently testable)

Ground rules carried from the audits: single-writer (§2.9 intro), type-split repair lanes (§2.9), the server clock is never min-ack-gated (§6.2), anti-flap persistence on any pacing computation (§6.1).

**S1 — shim↔server reliable uplink** *(protocol + shim + efserver; no engine change) — IMPLEMENTED + suite-verified 2026-12-21*
- shim send-ring (128 slots, indexed `seq & 127` - the engine's own RESEND-ring shape) retains diverted uplink datagrams until ACK-covered; efserver tracks per-member contiguity in **SHIM-SEQ space** (`rx_next` + a 64-frame out-of-order bitmap), NACKs gaps (`SR_T_NACK{from,to}`, rate-limited 250 ms, 32-seq cap, tick re-NACK while a gap persists), suppresses duplicates (no double relay), and piggybacks the cumulative received-through seq on every HEARTBEAT (payload `rtt,grant,ack` - offsets 0/4 unchanged).
- **WELCOME carries `expected_seq`** (payload `token,grant,rtt,expected`): 1 on a fresh seat, the retained counter on a re-ack - both sides agree at WELCOME time in every reconnect path. Adopted on genuine (re)join only: a re-ack WELCOME answering a late HELLO must not reset the counter mid-session (that collides seqs, the server dup-drops a REAL frame, and the turn stream gets a hole - found by the jitter suite; guarded in both the shim and the harness).
- **Sender stall timer** (beyond the original sketch): the pump re-sends the unacked set once the oldest entry has been outstanding > 2 s (two missed heartbeats). A server NACK only sees gaps with later traffic behind them - the last frame before a silence (match pause, end of a 100%-loss window) is invisible to it; the timer closes that window. Duplicate re-sends are idempotent (efserver dedups without relaying). Required before S3 can retire the peer-pull.
- The downlink DATA seq is already stamped per destination (hole-free fan-out order) - S2's shim NACK consumes the same field unchanged.
- **Test (protocol-level, `run_tests.py`)**: `updrop` (every-3rd uplink drop), `updrop50` (50%), `upblackout` (100% window, 3 s), `highrtt` (400 ms uplink delay -> grant deepens on the victim, floor on the clean peer, bounded movement), `jitter` (200 ms + 0..700 ms jitter -> real reordering -> out-of-order window + NACK + dedup). All PASS; `basic`/`rooms`/`full8`/`ingame`/`churn`/`relocate` PASS unchanged on the v2 wire. Assertions are ORDER-INSENSITIVE by design (`verify_lockstep_gapless`): a NACK re-send can arrive after the frame that exposed the hole (the engine parks those in its hold ring and replays in order, §2.6), so arrival order is not asserted - sorted turns exactly +1 consecutive, each exactly once, count == sender's tx count.
- Independent: yes — engine untouched. In-engine smoke deferred (transport-only change).

**S2 — server replay window (downlink)** *(efserver + shim client side; protocol unchanged — the NACK type and the per-destination downlink seq already exist) — IMPLEMENTED + suite-verified 2026-12-21*
- efserver builds every fan-out datagram straight into the member's replay ring (`dl_seq & 127`, byte-identical); the shim tracks its downlink seq (contiguous + 64-frame bitmap), NACKs holes (C→S `SR_T_NACK`, rate-limited 250 ms, re-fired while the hole persists), dedups re-stream copies **before** inject, and abandons a hole after 2 s (the DP peer-pull covers it until S3). Injection is never gated on this state — out-of-order frames inject immediately and the engine's hold ring replays in order (§2.6).
- **Downlink tail loss**: a fan-out dropped with nothing behind it never triggers a NACK — the mirror of the uplink stall timer closes it: the shim piggybacks its received-through downlink seq on the 1 Hz KEEPALIVE (+4 B payload), and efserver's tick re-streams anything unacked > 2 s (dedup makes it idempotent).
- **Tests (protocol-level)**: `dndrop` (every-3rd down drop → NACK/re-stream exchange, gapless + exactly-once, post-loss fan-out survives via the stall timer) and `dnblackout` (100% down window → receiver blind while it lasts, no NACKs possible; recovery via keepalive-ack → stall timer → replay: 3.4 s DATA silence bridged, replay copies deduped, stream complete). `updrop`/`updrop50`/`upblackout`/`highrtt`/`jitter` and all pre-existing suites PASS unchanged.
- Independent: yes — pairs with S1 but landed separately. In-engine smoke deferred (efserver + shim client-side only; the inject path is untouched).
- **Client-death policy (amends S2/S4 — CORRECTED per design review: stall, don't cut)**: heartbeat silence from a member → the server **holds the turn stream** — the field pauses in the vanilla "waiting" state (natively driven: the clients' DoCycle stream-gate finds no next-turn data). Grace window **5 s** (larger than vanilla's native ~3-4 s silence constants — Stage 3 is more forgiving than vanilla before escalating). During the grace, recovery is seamless: heartbeats resume → the held turns release → the recovered client burst-catches-up (≤ 5 s / τ ≈ 20 turns) → normal play, zero membership impact. **At the deadline: proceed to the vanilla wait-timeout** — the server stops covering for the member (no hold, no window reservation; its absence is simply visible), and the surviving clients' native machinery runs the vanilla flow: silence detection → wait-timeout → **vanilla drop machinery** removes the member if it never recovers within the engine's native timeout. Our layer's involvement in the drop is invisible to the vanilla — it handles it exactly natively. The `SR_T_DROPPED` broadcast remains shim slot-table hygiene only. **Test**: kill -9 mid-match in the 3-player harness → the field pauses ≤ 5 s, then resumes without the dead member while the native wait-timeout/drop flow runs on the survivors; zero synthetic roster events; no OOS. A recovery inside the grace → seamless resume (verify burst catch-up). Verify at implementation: the native silence constants (~3-4 s — patches 0x4332FC/0x432D50/0x434D9B/0x4350FD) and the drop chain (CheckPingTime → SendIResendMsg → TimeOutPlayer → KillAnyMissingPlayers/DropDeadPlayer) — confirm the grace holds the native timers through the full 5 s.

**S3 — RESEND retirement for sim types** *(shim only; no new engine patch sites — the existing H4 entry hook at 0x00438B00 changes logic, not bytes) — IMPLEMENTED 2026-12-21, in-engine loss verification pending*
- `sr_sfr_hook` (the H4 wrapper) returns int and skips network12 for sim types (`'>'`/`'D'`/`'M'`, the H1 divert set); the store keeps aux frames only; network13/14 untouched (sim-serial pulls miss the store naturally — verified slot-compare semantics); the hold ring stays as an inert safety net. Skip returns a fixed success value in EAX (StoreForResend's int return is not consumed by the caller at 0x004398AA; the aux path passes network12's EAX through unchanged).
- R2's always-on `store miss` line demoted to verbose — under S3 a sim-serial pull missing the store IS the steady state; `store hit` (real aux repair) stays always-on.
- **Test (in-engine) — RAN 2026-12-21 (`--drop-dir both --drop-every 4`)**: S3 mechanics verified (`dp=0` in every `frames acted` report — no sim frame DP-repaired; `RESEND store SKIP` on every sim divert; zero watchdog/fallback), **but the field crawled: 96/287 one-second samples with zero turn advance, advances in +1.92-turn bursts.** Root cause (three stacked layers):
  1. the vanilla ack-lockstep gate (§2.1/§2.8) makes ANY delayed client gate the whole field (§6.2's downlink coupling);
  2. the stage-2 grant is fed by PROBE RTT — control frames the loss lever never drops — so **loss-induced delay is invisible to the grant** (it held 2 all session) and no pipeline deepening absorbed the recovery hiccups;
  3. the DP peer-pull repaired within ≤256 ms because network13 polls *continuously* — the S1/S2 NACK lanes fire only on out-of-order arrivals, so a hole with no follower (a **tail hole**) was invisible until the **2 s stall timers** fired; during a gate stall nobody produces frames, so every new hole became a tail hole → most recoveries cost 2–2.5 s → freeze/burst/freeze.
  All stalls recovered (no abandonment fired); the failure was latency, not correctness.
- **S3.1 hardening (landed)**: tail-recovery latency cut ~2.5× — server heartbeat 1 s → 500 ms (uplink ACK cadence; grant anti-flap now evaluates 2×/s, still ±1 step/heartbeat), shim uplink stall timer 2 s → 800 ms, shim keepalive 1 Hz → 300 ms (downlink ACK cadence), server downlink stall threshold 2 s → 800 ms; harness mirrors both. Loss suites re-run PASS on the new cadences. **The structural fix for "slow client stalls the field" is S4/S5** — the server turn clock never gates on client acknowledgments; slow clients trail privately (§6.2's conclusion).
- Gate: satisfied — landed only after S1+S2 were verified (without them this step converts repairable loss into a freeze).

**S3.2 — grant/recovery overhaul (loss-driven grant) — IMPLEMENTED + FULL SUITE VERIFIED 2026-12-21**

Motivation: the S3 in-engine loss run proved the stage-2 grant blind to loss — its input was PROBE RTT (control frames the loss lever never drops), so loss-induced delay never deepened the pipeline. The overhaul re-derives the grant from the quantity that actually stalls the gate: the effective round trip of a DATA frame, measured where each half is observable.

*Grant input — the 1→3 effective RTT, per leg:*

- Effective RTT = first send → delivered/acked, per leg: the **uplink** leg is measured by the shim (divert → server-acked per frame; reported on the keepalive), the **downlink** leg by efserver (fan-out → acked per frame). DATA only — control frames are never the input, so loss is inherently visible.
- Both legs are **MAX-over-window** statistics (8 × 1 s buckets): the gate stalls on the *tail* of the delay distribution, so the grant covers the tail, not the mean.
- Samples are corrected for ack-cadence quantization by the **FULL interval** (heartbeat 250 ms / keepalive 150 ms): a MAX statistic sits at the quantization ceiling by construction; half-corrections leave it pinned there and churn.
- `turn_ms` (the ms→turns denominator) is measured **per origin** — each origin's own DATA frame gaps are its turn cadence. The old room-wide gap EWMA measured ~τ/N across N origins and halved the conversion.

*Hysteresis (anti-flap; replaces the stage-2 ±1-step/heartbeat limiter):*

- **Deepen** when need > 125% of the covered depth (`g × turn_ms`); **shallow** when need < 75% of the next-shallower depth; **HOLD** between. Sticky-deep: a constant predictable command delay beats a shorter oscillating one.
- **Release damper:** 3 consecutive down-evaluations required to shallow. Evaluation window 1 s; movement is inherently ±1 step/evaluation.
- **Floor 2 = vanilla parity + 1 turn of recovery slack — DO NOT LOWER.** The hysteresis bands rest on it; S5 retires the field entirely.
- `grant_eval()` returns g / g+1 / g−1; adoption: deepen after 2 consecutive evals, shallow after 3 (`SR_GRANT_RELEASE_N`).
- Chat report: `srv: r=%u dp=%u rp=%u rtt=%u g=%u turn=%u` (50-char budget; `turn` = CurrentBufferFrames × CurrentBufferGranularity read from the H3-cached `RGE_Communications_Speed` object, validated by its Comm back-pointer).

*Recovery hardening landed in the same commit:*

- **DUP-SEND (STOPGAP):** every DATA datagram is sent twice, both directions — a single loss is covered by its twin at zero recovery latency. Deliberately flagged as a stopgap: protocol v3 replaces it with an **8 B reverse-state trailer `{rack, hmask}`** appended to every DATA datagram (reverse ack + hole mask, tail detection at frame cadence), retiring the duplicate sends; standalone re-streams remain the payload carrier. (Direction user-approved; not landed.)
- **DPID re-ack (critical fix):** a re-HELLO carrying an already-seated DPID re-acks the seat **in place with the token preserved**. Re-tokening raced the WELCOME fan-out and left clients holding stale tokens (unknown-token keepalives → member timeouts → room dissolves). No staleness guard on the re-ack: the duplicate-seat class was worse. Seat claiming is unauthenticated by design (documented).
- **Creator timeout no longer closes the room** — only a deliberate BYE does.

*Tests (server/run_tests.py)*: `grant` (deterministic floor/widen/HOLD/heal via the `force_ul_rtt` knob), `grantsweep` (RTT 0/400/800 × jitter 0/300 × loss 0/30/60 matrix + cross-scenario ordering), `loss90` (90% both directions: grant inflates, streams complete exactly-once given time), `updrop`/`updrop50`/`dndrop`/`dnblackout` (randomized `--drop-pct` levers — p² kills both dup copies, genuinely exercising NACK/stall), `upblackout`/`highrtt`/`jitter`, plus the pre-existing `basic`/`rooms`/`full8`/`ingame`/`churn`/`relocate`.

**S3.2.1 — protocol v3: reverse-state trailer (piggybacking) — IMPLEMENTED 2026-12-21**

Replaces the S3.2 DUP-SEND stopgap. Every `SR_T_DATA` datagram gains an 8 B trailer **appended after the payload** — `[u32 rack][u32 hmask]` — describing the sender's **reverse-stream** view:

- `rack` — the sender's contiguous received-through seq on the reverse stream (shim→server datagrams carry the shim's *downlink* view; efserver→member datagrams carry that member's *uplink* view). `0` = nothing received yet.
- `hmask` — bit *i* = reverse seq `rack+1+i` **already received** (the low 32 of the receiver's ooo bitmap; mirrors the existing bitmap convention). Repair duty: holes = seqs in `(rack, my_sent_seq]` with bit **clear** → re-send/re-stream once per newly-confirmed hole; each later trailer still showing the hole re-arms one attempt — the retry cadence *is* the frame cadence.

Design properties:

- **No header bump.** `sr_parse` already tolerates trailing bytes; v3 presence is derived from `type==SR_T_DATA && dlen >= 16+len+8`. The relay is untouched (type/aux at fixed offsets). Mixed fleets degrade to v2 recovery (trailer ignored), never break.
- **Retired: DUP-SEND** (both directions, shim `sr_send_dg` duplicate param, efserver `send_raw` ×2, harness `send_data` ×2). Net DATA traffic halves; +8 B/datagram (~2%) overhead; single-loss recovery ≤ 1 frame cadence + RTT instead of 0 ms at 2× cost.
- **Kept as backstops:** `SR_T_NACK` (the churn A/B lesson — never starve legacy recovery in the step that adds new machinery) and both stall timers (the only coverage for a *true* tail). HEARTBEAT/KEEPALIVE acks remain the S3.2 grant-input RTT source.
- **Stale trailers:** ring-replayed datagrams embed send-time trailers — receivers take `max(rack)` per peer (monotonic guard + trailer-change check) and ignore the rest.
- **Mask depth** 32 seqs above the frontier (the NACK cap's worth); deeper catastrophe falls to the stall timers.
- **RTT-aware age gate:** a sent datagram younger than the measured round trip (+50 ms) is *in flight*, not lost — re-sending it would triple traffic under pure delay (the first v3 suite run showed exactly that on the 400/800 ms delay suites). True losses re-send once their age exceeds the gate; each later trailer still showing the hole re-arms the attempt. Gate defaults to aggressive when no RTT is measured yet.
- New/changed state: efserver per-member `tr_rack`/`tr_hmask` (memset-zeroed on fresh seats, preserved on re-acks); shim `g_sr_trRack`/`g_sr_trHmask` (reset on genuine rejoins, preserved on re-acks); harness `Client.tr_rack/tr_hmask/tr_resends_tx`. Trace: efserver `trailer slot=%u rack=%u -> %u downlink re-streamed` (verbose 2), shim throttled `uplink trailer rack=%u -> %u re-sent from send ring`, harness `TRAILER <name> rack=%d -> %d uplink re-sent`.
- Suite impact: the uplink recovery-exchange check accepts trailer-driven re-sends (`tr_resends`) alongside server NACKs — either proves the loss lever armed and recovery fired.

**S4+S5 — server-authoritative turns (stream mode) — IMPLEMENTED + VERIFIED (the report-driven G, the fixed W=125, the loss-resilience pair: the abandonment removed + the server loss-unrecoverable drop, the mock-engine family - the clean-link acceptance on the deployed remote); in-engine A/B next**

Merged per design review: S4-as-pass-through is engine-neutral (no-op in-engine), and S4-as-server-assigned diverges without echo-execution — the steps share an atomic core and are designed/implemented as one arc (design review Option 1), verified at two milestones (protocol suite, then in-engine A/B).

#### The verified vanilla facts this design is built on (decompile + .lst, 2026-12-22; 35/35 assertions)

- `new_command` (0x00432900): `if (Multiplayer) CommOut(0x3E, …) else { GetNextSequence; AddItem }` — **the originator does not self-add in multiplayer**; the old S5 "self-add suppression seam" (in `new_command`) does not exist.
- The originator's execution is **CommOut's own local AddItem** (GTD tail): `if (MsgType == 62) AddItem(InQ, ExecuteOnTurn, frame, len, Me, frame[1])` — commands only. This is the one multiplayer local add (survey: all other `InQ::AddItem` sites are SP-branch mirrors or the wire-receive branch).
- The receive path has **no own-player filter**: EvaluatePlayerMessage's `'>'` case is an unconditional `AddItem(InQ, ExecuteOnTurn, content, len, fromPlayer, seq)`; `InQ::AddItem` inserts unconditionally (ring slot, `Code = seq + 1000×player` canonical ordering key); `GetNextItemOrdered(current_turn)` pulls the lowest-Code entry with `ExecTurn == current_turn` — arrival order irrelevant, the InQ parks by turn tag. DirectPlay never delivers self-sends, so vanilla never needed a filter — the receive path is echo-ready.
- `'M'`: the creator **locally Adds its own checksum** (`sendCrcValues…` → `Sync::Add(WhoAmI, …)`) then sends; `Sync::Add` appends to the 54-ring and immediately `ValidateChecksums`, which compares ring entries with `WTurn == worldturn` (WTime/cs/Random mismatch → OOS halt) — **`'M'` tags must stay creator-local; re-stamping breaks `WTurn` matching → false OOS**.
- `'S'` = `{BuffCount u16, BuffGran u16, ExecTurn u16}`; `SetFutureSpeedChange` stores ONE pending change (`NextLatencyChangeTurn`), `ReloadBufferFrames` applies it when `current_turn ≥ ExecTurn` — **turn-indexed application verified** (all clients switch schedules at the same turn, skew-immune). `SendSpeedChange` is host-only, ExecTurn = current_turn + inc.
- The vanilla advance: the engine self-acks `LastTurnAck[Me] = current_turn` at turn entry; emits `'D'` for others (turn > 6); the gate scans `LastTurnAck[q] ≥ current_turn` over Humanity{2,5} (the scan walks LastTurnAck at 0x2040) → pass: `ReloadBufferFrames` + `AnalyzeGameSpeed` (MeHost) + `current_turn++`. `BufferTimeToUse` meters the schedule against real time: a sim frame is granted only when real ≥ frames_run × G (game ≤ real), `remaining--` per granted frame; remaining == 0 → the gate decides. Field pace = max(BF × G schedule, ack-wait) — **the ack-wait is the §6.2 coupling** (measured 2026-12-22: 1.66 tps under the 30% ordinal-1 lever with zero hard stalls — the field runs at half pace, permanently).

#### The role reassignment (why the variables change jobs)

| vanilla role | stream-model role |
|---|---|
| `ExecuteOnTurn` = fixed 2 (ping absorber: 2-turn command flight) | **server-assigned per collection window** — the latency absorber itself (late command → next window) |
| `BufferFrames` scales turn duration for ping | **retired as a network role** — derived: `BF = W_desired / G` |
| `Granularity` = real-ms per sim step (slow-machine accommodation, host-steered via `'S'`) | **shared tick schedule, server-owned** (game-ms per sim step on every client; adapted server-side for slow machines) |
| `'S'` frame = host-originated re-target | **retired** — schedule changes ride the per-window release frame; host `AnalyzeGameSpeed` neutered (H-S) |
| announce/ack mesh accumulation gates the advance | upstream `'D'` = per-member progress telemetry; downstream **grant `'D'`** fills all acks (H-D) |

#### The stream-mode architecture

Transport: all three lockstep frames flow client→server (the existing H1 divert). Per-type server semantics:

- `'>'` command → stamped with the **collection-window turn** (arrival order; late → next window) → fan-out to **ALL members including the originator** → injected → `InQ` via the wire branch — the suppressed local add's exact entry (same player/seq), with the server's authoritative turn. H-1 suppresses the creator's local add; the echo is the only execution.
- `'M'` checksum → pass-through **unrestamped** (creator-local `WTurn` tag; re-stamping breaks `ValidateChecksums`' WTurn matching) → fan-out **excluding the originator** (the creator-local `Sync::Add` at 102106 stays — the ring's own entry). H-M suppresses the creator's local add for symmetry of the insertion principle: **lockstep frames are never locally Added; the server-relayed copy is the single insertion** — wait, correction: for `'M'` the creator-local Add is KEPT (verified design: re-stamp harmful, own-echo redundant); the uniform principle applies to `'>'` only. `'M'` delivery is byte-identical to today.
- `'D'` upstream → telemetry: `announced[m] = A − inc` (per-member progress; the controller's input; base adoption at match start). Never relayed peer-to-peer.
- Window close → the server releases the collected set (stamped) and emits the **grant** `'D'{A = turn + inc}` per member. H-D (the hooked `'D'` receive case) fills `LastTurnAck[q] = A − inc` for ALL human players — the vanilla DoCycle gate (`∀ human q: LastTurnAck[q] ≥ current_turn`) passes → advance. The server is the sole pacer: the client's turn rate = the grant rate.
- The shim holds the grant's injection until it is **dl-contiguous** (the released set's datagrams precede it on the same ordered/reliable per-member stream) → **turn-entry set-completeness guaranteed** (`GetNextItemOrdered` never waits — verified; a straggler command after turn entry would never execute → divergence). Ordinary `'>'`/`'M'` inject immediately (out-of-order-safe: the InQ parks by turn tag).

#### The engine hooks (stream-gated by the runtime flag `g_sr_serverTurns`; vanilla mode preserved for A/B)

| hook | site | stream-mode behavior |
|---|---|---|
| H-1 | CommOut GTD tail: `AddItem(InQ, …)` under `MsgType == 62` | skip (suppress the creator's local `'>'` add; the echo is the execution) |
| H-M | `sendCrcValues…`: `Sync::Add(WhoAmI, …)` | **NOT A SEAM** — the prose correction below stands (verified design: re-stamp harmful, own-echo redundant): the creator-local Add is KEPT, `'M'` fan-out excludes the originator, delivery byte-identical to today |
| H-D | EvaluatePlayerMessage `'D'` case | grant interpreter: `LastTurnAck[q] = A − inc ∀ human q`; ignore `SetPlayerTurnSpeed` hints (buffer telemetry, retired) |
| H-S | `onAnalyzeGameSpeed` (0x448036, existing hook) | neuter in stream mode (no client-side pace decisions, no competing `'S'` originator) |
| — | DoCycle 0x432E46, `BufferTimeToUse` 0x447B79 | **untouched** — the vanilla advance + metering, fed by grants (H-D) and the shared schedule |

#### The server-side pace controller (replaces AnalyzeGameSpeed's policy)

State per room: `BF` (steps per turn, from TURNBASE), `G` (game-ms per step), `grant_turn`, `announced[m]`, persistence counters. Per window close:

```
lag_max = max over live members(grant_turn − announced_turn[m])   # normal pipeline ≈ 1–2

if lag_max ≥ HIGH (3) for PERSIST (2) consecutive windows:   # a client can't keep up the sim
    G ← min(G × 1.25, G_max)                                 # coarser steps: less work per game-ms
elif lag_max ≤ LOW (1) for PERSIST (2) consecutive windows and G > G_min:
    G ← max(G ÷ 1.25, G_min)                                 # finer steps: smoother simulation
else: hold

BF ← clamp(round(W_desired / G), 1, BF_max)                  # W_desired = 250 ms default (steerable)
release cadence ← BF × G                                     # the server paces grants to match the schedule
emit 'S'{BF, G, ExecTurn = grant_turn + 1} per member        # the vanilla turn-indexed applier applies
                                                             # the new schedule at the same turn everywhere
```

- Verified mechanics: `BufferTimeToUse` grants a sim frame only when `anchor + real_elapsed ≥ frames_run × G` — game time never outruns real; a machine that iterates slower than its schedule consumes frames at its own rate (game time below 1× real) and `lag_max` grows → `G` rises until its game rate covers real → lag stabilizes. Headroom → `G` falls (finer frames) until the slowest machine's margin is consumed.
- **Loss never triggers the controller**: under v3 the lanes deliver every granted turn eventually-once; a lossy client executes turns at real-time pace, its announce tracks the grant frontier, lag stays flat → no false trigger. Loss is the stamps-and-lanes problem; slowness is the granularity problem — the clean split.
- Dead members self-exclude via the existing 10 s timeout. Clamps: `G ∈ [17, 200]` → turn duration ∈ [170, 2000] ms (the stage-2 floor and vanilla's 2000 ms cap). Anti-flap: the §6.1 discipline (persistence, one step per episode, hysteresis band).

#### What retires

- The `'S'` frame's **policy** (host latency steering) — the **mechanism** (turn-indexed parameter application via `SetFutureSpeedChange`/`NextLatencyChangeTurn`/reload) is reused, server-originated.
- Announce/ack mesh accumulation (`'D'` peer-to-peer) — replaced by upstream telemetry + downstream grants.
- `BufferFrames`' ping-absorber role — latency is absorbed by the server-assigned stamps.
- H3's clock role (dormant until S6); `'1'`/`'2'` pings keep flowing until S6.

#### Invariants (each maps to a verified decompile property)

1. **Tick-determinism**: all clients run identical step sequences (shared `{BF, G}`, turn-indexed application — verified `NextLatencyChangeTurn` consumer at ReloadBufferFrames).
2. **Game-time ≤ real-time, → 1×** (`BufferTimeToUse` schedule check — verified body).
3. **Turn-entry completeness**: the grant is dl-contiguity-held → the entire released set arrived before turn entry (Check: `GetNextItemOrdered` never waits).
4. **One execution per command**: H-1 suppresses the creator's local add; the echo inserts the identical InQ entry (player/seq preserved, turn server-assigned).
5. **`'M'` tags comparable**: pass-through unrestamped → `WTurn` matching compares same-turn states (verified validator).

#### Implementation order (next session)

1. `protocol.h`: TURNBASE `{current_turn, inc, BF, G}`; release frame `{grant_turn, BF, G}` (the grant `'D'` gains the schedule fields, or a dedicated type — implementer's choice, documented).
2. efserver: room turn base, collection windows, `'>'`-only stamping, echo fan-out (drop `except_slot` for `'>'`), grants per window close, the controller.
3. shim: H-1, H-M, H-D, H-S, the grant contiguity hold, TURNBASE emission at match start.
4. harness: `suite_turnstamp` (monotonic stamps, echo, identical assignment, late→next-turn, grant pacing under loss) + the flipped origin-exclusion assertions + the field-pace assertion.
5. Full suite → in-engine A/B (vanilla mode vs stream mode via `g_sr_serverTurns`) → the 30% ordinal-1 acceptance run (field holds W; victim trails privately; zero OOS).

#### Second-round hardening (2026-12-22, the responsiveness/resilience pass)

1. **The client reports its machine capability; the server no longer infers it.** G is driven by the engine's own per-frame cost measurement (GetAvgFrameRate = the 50-frame mean of the FrameTSLC intervals - the wall duration of each granted frame's full loop iteration, pacing waits excluded by the Set/Skip recording - verified decompile 216972-217045, 101084-101087), riding the announce hint byte 9 the engine already populates. The report carries 1.15 headroom (smaller than the server's 1.25 raise step, pinning the fixed point inside the hold band). The lag inference (delivered - announced) is retired as a G input; the delivered frontier remains for the schedule-change debt gate and the recovery lanes. The fast client never pays for a slow client connection: the shared schedule reacts to machine capability only, self-reported at the source - connection problems can delay the report but never change its value.
2. **Fixed W=125** (the responsiveness lever): the input latency scales with W; the game-time rate stays 1:1 (the buffer model). SR_TICK_MS 100->15 (the close quantization tax: tick/W was 24%, now 12%); the keepalive 150->75 ms (the delivered-frontier quantization under W). The turn exceeds the target only when a machine's granularity demands it (G > W forces BF=1).
3. **The schedule ladder is reachability-gated**: an episode fires only when every fresh member's engine turn has passed the previous episode's ExecTurn (min announced >= sr_last_exec). Without it, the ladder steps dropped on lagging clients (the single-pending guard) and their schedules diverged (the slow-machine OOS the mock caught). The release cadence also starts at the clients' own TURNBASE schedule and walks to the W target one step per cooldown episode - an immediate jump would put ExecTurn beyond a lagging client's reach and the cadence would outrun the field.
4. **The loss-resilience pair**: the client-side hole abandonment is REMOVED entirely (a skipped datagram is server-authored turn content - resuming past it diverges the world; the clock holds instead, the vanilla waiting state) and replaced by the server's loss-unrecoverable drop (the delivered frontier lagging > 16 turns for > 3 s - vanilla wait-timeout semantics; the game continues without the member, which re-joins fresh). The recovery cadence rebalanced to outpace the sustained-loss hole rate at W=125 (the stall pass 400->150 ms; the per-pass and per-trailer volume caps bound the flood that congested the probe RTT and disabled the age gate).
5. **The mock-engine game grew smoothness/responsiveness/granularity acceptance**: the engines emulate machine cost (the turn wall = BF x max(cost, G)), report need = 1.15 x EWMA(cost), and measure the world-advance rate (the smoothness), the command latency (the responsiveness) and the applied granularity. The clean-link acceptance runs on the deployed remote (the WSL NAT path congests at ~60 dg/s and degrades the W=125 cadence - a test-environment ceiling, not a protocol one). Results: the world-advance rate 0.95 (was 0.82 pre-tick-fix), the command latency median ~260 ms, G monotone with zero oscillation, the slow machine accommodated (G 58 vs need 52) with its advance restored to ~0.93, the lossy+fast member never raising the shared schedule (the principle).

#### Implementation record (2026-12-22 — all five steps DONE except step 5's in-engine leg)

Protocol (v3.1): `SR_T_RELEASE{grant_turn, BF, G}` (sequenced like DATA: per-destination dl seq, S2 replay ring, reverse-state trailer — the recovery lanes own it) and `SR_T_TURNBASE{current_turn, inc, BF, G}`; WELCOME +4 B flags (bit0 = stream-capable — the mixed-version skew guard: an old server keeps the shim vanilla). efserver: per-room stream state armed by the first TURNBASE (later TURNBASEs widen the base pre-first-release), collection windows on the BF×G cadence, '>'-only collection + echo fan-out, 'D' telemetry consumption, per-close controller + releases, the §9-S2 silence grace (hold ≤ 5 s on a member silent > 1.2 s), the lag controller against the **delivered frontier** (see below). Shim: H-1 (setHookCall at 0x004399C3), H-D (writeData jmp at the case-'D' entry 0x00435781, 6-byte steal; naked asm grant interpreter → the case's return-1 exit 0x00435C35), H-S (the runtime flag check inside the existing naked onAnalyzeGameSpeed hook → the no-change epilogue 0x0044819C), the TURNBASE arm on the first in-game divert (out-queue-ordered with the flag flip under the out-queue lock), the RELEASE hold + grant/'S' synthesis, the self-origin serial rewrite at inject, and `g_sr_serverTurns` resets on every session departure. **H-M is NOT implemented as a suppressor**: the §9 prose correction stands (re-stamp harmful, own-echo redundant) — 'M' delivery is byte-identical to today (creator-local Add kept, fan-out excludes the originator).

**H-M correction is confirmed twice over** by the mock-engine work: the creator-local `Sync::Add` validates with the ADDED entry's own WTurn — a re-stamped or echoed duplicate adds nothing the validator can use, and re-stamping breaks the WTurn matching.

**New verified facts surfaced by the mock-engine game (each is a decompile-verified engine constraint the design must respect):**

1. **The serial-gate echo gap.** The receivers' per-origin GTD serial gate (PlayerHighSerialNumber, verified 0x00435359..0x00435441) parks any frame whose serial exceeds counter+1. In stream mode the server CONSUMES 'D' telemetry — the senders' serial space has permanent gaps at the receivers where the 'D' serials would be — every later '>'/'M' from that origin parks behind the first missing 'D' serial forever. **Fix: the server restamps every relayed frame with its own hole-free per-origin serial** (`sr_serial[slot]`) — the relayed stream is server-authored, stamps and serials alike. (The originator's own echo is rewritten locally by the shim anyway: CommOut advanced `PlayerHighSerialNumber[Me]` at send, so the vanilla gate would dup-drop the echo — the shim rewrites self-origin serials to counter[Me]+1 at inject.)
2. **The turn alignment.** The set collected in window W must be stamped **W+1** — the turn the accompanying grant A=W opens. The receivers' turn-W sim ran at the START of window W (entered on the grant A=W−1 at the close of W−1); a W-stamped set released at the close of W lands below their turn and strands forever (GetNextItemOrdered pulls ExecTurn == current_turn only). Stamped W+1, the set arrives during the receivers' turn W and executes the moment they enter W+1 — the one-turn pipeline the collection adds IS the latency absorber ("late → next window").
3. **The schedule-change protocol.** The engine's single-pending `SetFutureSpeedChange` guard (`if (!NextLatencyChangeTurn)`, verified 0x004497B0-ish body) drops a change when two arrive before a reload applies the first — under loss the 'S' arrivals can bunch NON-deterministically per client → schedule divergence → OOS. **Fix, three coordinated pieces**: ExecTurn = grant_turn + SR_SCHED_MARGIN (4 turns — the turn-indexed applier applies at the same reload everywhere; verified ReloadBufferFrames 0x00447A50: `current_turn < ExecTurn` refills with the OLD schedule, `>=` applies); the controller changes the schedule at most once per SR_SCHED_COOLDOWN (5 windows); and NO change while any fresh member's delivery is behind the release frontier (the debt deferral — sound by the contiguous-ack property: when the debt is zero, the member's ack covers every earlier datagram INCLUDING the previous 'S', so the new 'S' always arrives promptly on all clients, well before its ExecTurn).
4. **The lag controller's input is the DELIVERED frontier, not the release frontier.** lag = sr_delivered[m] − announced[m] (the grant_turn of the last RELEASE the member ACKED, minus its announced progress): under loss the ack stalls with the delivery, the announced catches up, lag stays flat (loss never triggers the controller — the clean split, now mechanically enforced); a genuinely slow machine consumes turns slower than its clean downlink delivers them, lag grows. Measuring against the release frontier conflated recovery delays with slowness (the controller raised G under loss).
5. **The recovery rings had to grow.** The stream-mode fan-out is denser than the stage-3 relay's (the released set + the release per window, per member): at 128 slots a hole not recovered within ~128 newer datagrams wrapped the per-member replay ring and became permanently unrecoverable (the 30% mock game abandoned a 3-turn hole). dl_ring/sr_relw → 512 (efserver), the shim's send ring → 512.

**The mock-engine suite** (`suite_mockgame` in test_harness.py — `mockgame`, `mockgame30`, `mockgame-vanilla` in run_tests.py): N emulated battlegrounds engines advance a deterministic world `world(t+1) = f(world(t), commands(t))` — the state mixes the EXECUTION TURN and the APPLIED SCHEDULE in (game_time accumulates BF×G per turn) — and issue all three lockstep frames ('D' at every turn entry — the announce fires from turn 1, the `current_turn > 6` gate verified to wrap only the SetPlayerTurnSpeed hints (decompile 85866-85905); '>' every 3rd turn; 'M' every 10th). The engines implement the verified lockstep semantics: the serial gate, the InQ turn-tag parking with the Code ordering, H-1/H-D (stream) vs the announce/ack mesh (vanilla), the creator-local 'M' Add with the 54-ring WTurn-matching validator, SetFutureSpeedChange's single pending + the turn-entry reload, the BF×G budget, AllPlayersAcknowledged. They run behind a shim layer mirroring serverrelay.cpp (the serial rewrite, the RELEASE → grant/'S' translation, the dl-contiguity hold on releases — a release arriving ahead of a downlink hole must not advance the field's turn). Assertions: zero OOS halts; **identical world states at the common turn** (the divergence killer — the protocol-level suites cannot make it); every issued command executed exactly once on every engine; identical 'S' application; no stranded stamps. All three variants PASS (clean / 30% ordinal-1 / vanilla A/B).

**Suite status**: all 21 suites PASS end-to-end (basic, rooms, full8, ingame, loss90, grant, grantsweep ×6+orderings, updrop, updrop50, upblackout, dndrop, dnblackout, highrtt, jitter, turnstamp, turnstamp30, mockgame, mockgame30, mockgame-vanilla, churn, relocate) — loss90 shows residual variance at its 90%-loss margin (a hole can exhaust the 10 s abandonment when every re-stream copy dies for 10 s straight; pre-existing, outside this milestone). Remaining: step 5's in-engine leg.

#### In-engine procedure (step 5, remaining)

- The A/B lever is `EFPATCH_STREAM_TURNS` (env): unset = vanilla (the stage-3 relay), set = stream mode (armed only on a stream-capable server's WELCOME bit). `Release\efpatch.dll` is built with the verbose CL define.
- The deployed remote (***REDACTED***) still runs v3: a v3.1 shim against it stays vanilla (no WELCOME flags bit) — safe mixed-version behavior; redeploy with `server/deploy_remote.py <host> <user> <pw> 4380 1` when the credentials are at hand.
- Run 1 (vanilla A/B): two game instances, relay clean, `EFPATCH_STREAM_TURNS` unset. Run 2 (stream): the env set. Check: the shim log's `stream mode armed (TURNBASE ...)`, the server log's `STREAM MODE armed` + per-window releases, zero `WATCHDOG`/fallback lines, the `frames acted` reports (all lockstep frames server-streamed), zero OOS dialogs.
- Run 3 (acceptance): the standing relay armed `--drop-pct 30 --drop-dir both --drop-ordinal 1 --seed 1234`, stream mode on: the field holds ~250 ms turns, the victim trails privately, zero OOS.

#### Open verification items (in-engine)

- Match-start base alignment (TURNBASE snap; the DoCycle seam can force-set `current_turn` — our hook).
- ~~Turns 1–6~~ — RESOLVED by the implementation audit: the vanilla announce fires at EVERY turn entry from turn 1 (the `current_turn > 6` gate wraps only the SetPlayerTurnSpeed hints, decompile 85866-85905); grants cover from TURNBASE, announces feed the telemetry from turn 1.
- Pause/resume backlog release under stream mode.
- Mid-match join alignment (the joiner's engine clock vs the grant stream).
- `'M'` ring consistency under server-aligned turns (zero OOS over a long match = the gate).

**S6 — control-plane cleanup** *(shim + efserver)*

- retire `'1'`/`'2'`/`'D'`-announce/`'S'`/grant/H3; the server owns pace changes (originates `'S'`-equivalents as a virtual serial origin, or as stream metadata); `'M'` stays (OOS detection). The game-speed setting must reach the server (lobby option or config — open item, see §10).

Exit criteria for the whole stage: the Stage-2 asymmetric test re-run — clean client at τ_game real-time, delayed client trailing privately, zero OOS, and the `frames acted` report showing all lockstep frames server-streamed.

---

## 10. Open items

0. **Ingame/churn suite flakiness — root-caused + fixed 2026-12-21.** `remaining 3 clients exchange after mid-game quit` (ingame) failed bistably: the **standing relay silently dropped fan-out bursts** — its per-client uplink sockets and the shared listen socket had the small default UDP send buffer, the forward `sendto` swallowed EAGAIN, and a burst (4 members × dup twins + re-streams) overflowed it, killing a datagram AND its adjacent dup twin for several members at once. Fixed with 256 KB SO_SNDBUF/SO_RCVBUF on every relay socket (`udp_relay.py`); ingame has been clean since (was ~50% flaky). `no frames from the departed origin` needed its settle extended 0.6 s → 2 s: the quitter's pre-BYE frames land within the 400 ms stall + re-stream transit envelope, and survivors genuinely need them for gapless streams. A related idea — making the downlink stall clock progress-aware (ack advance resets the re-stream clock) — was **A/B-tested and REVERTED**: it starved the relentless legacy re-firing that churn's re-form rounds depend on (churn round 0 failed 2/2 with it, passed without). Residual: churn round 0 flaked once with a single vanished straggler frame (server relayed it, both survivors missed it — in-box, relay-free, mechanism not fully pinned); watch it during protocol v3, whose reverse-state trailer retires the dup-send burst-pair exposure entirely.

1. `SRH_RXPackets` offset (0x10FC) unverified — marked TODO in code.
2. Waypoint-count soft bound (player-spammable) — no engine constant found.
3. The user should confirm: does the WSL2 VM auto-start when the relay's resolver thread calls `wsl.exe`? (Python's subprocess spawns `wsl.exe` which boots the VM ✓ expected but untested under load.)
4. The `msg t=` trace lines fire for every GTD-branch send including menu/lobby traffic — noisy in verbose mode but correct; gated behind the compile-time define.
5. ~~The relay's per-datagram DEBUG logging~~ — removed; the relay only logs state changes (new client, IP change, resolve failures) so a frozen loop is distinguishable from a quiet one by the absence of new `new client` lines.

---

## Appendix A — Verified handler offsets

| Offset | Field | Verified by |
|---|---|---|
| 0x10E0 | `Me` | network.cpp asm |
| 0x10E4 | `Multiplayer` | network.cpp asm |
| 0x12DC | `MaxGamePlayers` (u16) | network.cpp asm |
| 0x1DA0 | `GTDSerialNo` | .lst (CommOut) |
| 0x1DA8 | `DestMap[10]` | .lst (CommOut StoreForResend setup) |
| 0x1DD0 | `RGE_Guaranteed_Delivery` (u8) | .lst (CommOut GTD branch check) |
| 0x1DD8 | `WaitingForAck` (vanilla repair-store depth) | .lst (PurgeAcknowledgedStoredMessages `inc [edi+1DD8h]` at 0x00438DAE) — dead at runtime: Purge is disabled by setNetworkHooks |
| 0x1DDC | `Resend*` | .lst (Purge `mov esi,[edi+1DDCh]`) — **live**: the ring base network12/14 index by `serial & 0x1FFF` (16-B entries), not the vanilla RESENDER[502]×56 |
| 0x1330 | `ResentToOther` (cumulative timer re-sends) | .lst (SendStoredMessages `inc [esi+1330h]` at 0x004390A6) — dead at runtime: network13 replaces SendStoredMessages |
| 0x1DE0 | `OnHold*` (hold ring base) | .lst + network.cpp network4/network11/network17 (`[edi+1DE0h]`, stride 0x18, `serial & 0x1FFF` slots) |
| 0x1DE4 | per-player hold position / next-expected serial `[10]` | .lst ("+++First contact with P#%d Next Serial" at 0x0043536E; network4 `[esi+ebx*4+1DE4h]`) — replaces vanilla `PlayerHighSerialNumber`@0x2040 |
| 0x1E34 | `PlayerOptions` base | derived: ProgramState − 8 |
| 0x1E3C | `PlayerOptions.ProgramState` | network.cpp asm |
| 0x1E48 | `PlayerOptions.dcoID[10]` | network.cpp asm |
| 0x1E74 | `PlayerOptions.CommandTurnIncrement` (u8) | .lst write-site sweep |
| 0x1FB8 | `PlayerOptions.Humanity[10]` | network.cpp asm |
| 0x2040 | `LastTurnAck[10]` (gate field) | offset arithmetic (PlayerOptions end) |
| 0x6A35E0 | `comm` global (`TCommunications_Handler**`) | common.cpp |
| 0x6A376C | `DPInterface` global | .lst data def + network.cpp sub_5D3540 |
| 0x6A4484 | `dcoID` global | .lst data def (DoCycle GetPlayerCaps arg) |

## Appendix B — Message catalog

See §2.2 for the full inventory. Wire header: `[0]=type, [1]=seq, [4]=ExecuteOnTurn, (GTD)[8]=serial`.**

#### Second-round hardening (2026-12-22, the responsiveness/resilience pass)

1. **The client reports its machine capability; the server no longer infers it.** Gâs input is the engineâs own per-frame cost measurement (GetAvgFrameRate = the 50-frame mean of the FrameTSLC intervals â the wall duration of each granted frameâs full loop iteration, pacing waits excluded by the Set/Skip recording â verified decompile 216972-217045, 101084-101087), riding the announce hint byte 9 the engine already populates. The report carries 1.15 headroom (smaller than the serverâs 1.25 raise step, pinning the fixed point inside the hold band). The lag inference (delivered â announced) is retired as a G input; the delivered frontier remains for the schedule-change debt gate and the recovery lanes. The fast client never pays for a slow client connection: the shared schedule reacts to machine capability only, self-reported at the source â connection problems can delay the report but never change its value.
2. **Fixed W=125** (the responsiveness lever): the input latency scales with W; the game-time rate stays 1:1 (the buffer model). SR_TICK_MS 100â15 (the close quantization tax: tick/W was 24%, now 12%); the keepalive 150â75 ms (the delivered-frontier quantization under W). The turn exceeds the target only when a machineâs granularity demands it (G > W forces BF=1).
3. **The schedule ladder is reachability-gated**: an episode fires only when every fresh memberâs engine turn has passed the previous episodeâs ExecTurn (min announced â¥ sr_last_exec). Without it, the ladder steps dropped on lagging clients (the single-pending guard) and their schedules diverged (the slow-machine OOS the mock caught). The release cadence also starts at the clientsâ own TURNBASE schedule and walks to the W target one step per cooldown episode â an immediate jump would put ExecTurn beyond a lagging clientâs reach and the cadence would outrun the field.
4. **The loss-resilience pair**: the client-side hole abandonment is REMOVED entirely (a skipped datagram is server-authored turn content â resuming past it diverges the world; the clock holds instead, the vanilla waiting state) and replaced by the serverâs loss-unrecoverable drop (the delivered frontier lagging > 16 turns for > 3 s â vanilla wait-timeout semantics; the game continues without the member, which re-joins fresh). The recovery cadence rebalanced to outpace the sustained-loss hole rate at W=125 (the stall pass 400â150 ms; the per-pass and per-trailer volume caps bound the flood that congested the probe RTT and disabled the age gate).
5. **The mock-engine game grew smoothness/responsiveness/granularity acceptance**: the engines emulate machine cost (the turn wall = BF Ã max(cost, G)), report need = 1.15 Ã EWMA(cost), and measure the world-advance rate (the smoothness), the command latency (the responsiveness) and the applied granularity. The clean-link acceptance runs on the deployed remote (the WSL NAT path congests at ~60 dg/s and degrades the W=125 cadence â a test-environment ceiling, not a protocol one). Results: the world-advance rate 0.95 (was 0.82 pre-tick-fix), the command latency median ~260 ms, G monotone with zero oscillation, the slow machine accommodated (G 58 vs need 52) with its advance restored to ~0.93, the lossy+fast member never raising the shared schedule (the principle).
