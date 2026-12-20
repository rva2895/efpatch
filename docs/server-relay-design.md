# Server-Relay Networking Layer — Design & Implementation Status

**Status:** stage 1 VERIFIED in-engine; lobby-scoped sessions added (shim connects/disconnects on lobby enter/leave, efserver runs concurrent per-lobby rooms keyed by the DP session GUID)
**Targets:** `battlegrounds_x2.exe` (CC and EF; standalone and Voobly builds via `common.cpp` patch APIs)
**Last updated:** 2026-12-20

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

### 2.2 Message inventory (`CommOut` call sites, exhaustive)

| Type | Producers | Class |
|---|---|---|
| `'>'` 0x3E | `new_command` 85619; autosave 86038/86081; `NotifyStartSaving` 95954 | divert |
| `'D'` 0x44 | DoCycle 85903; ping handlers 87317/87438 | divert |
| `'M'` 0x4D | `SendChecksumMessage` 89587 | divert |
| All others (`'Z'` `'K'` `'Q'` `'C'` `'S'` `'8'` `'?'` `'Y'` `'}'` `'I'` `'+'` `'P'` `'U'` `'W'` `'@'` `'{'`) | various | aux → stay DP |

`FastSend` (unicast) never carries 0x3E/0x44/0x4D (call-site sweep).

### 2.3 The −2 derivation (stage 2 correctness)

Announce at turn-entry X: `A = X + inc_q` (engine-computed from the field). Delivered coverage at that moment = `A − 1` (the named slot is in progress). Gate into Z: `ack ≥ Z−1` where `ack = A − r`, r = receive-side interpretation constant. Safety requires `r ≥ 2`; tightness requires `r = 2`. Vanilla identity: grants = 2 reproduces the shipped gate exactly.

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

---

## 3. Seam manifest (all patching via `common.cpp`)

Installed once at init by `setServerRelayHooks()` from `setHooksCC()`/`setHooksEF()`. Gate: `cd.*` config flag; no server configured ⇒ hooks installed, permanently in passthrough.

| # | API | Target | Function |
|---|---|---|---|
| H1 | `setHook` | `0x00439872` (CommOut GTD branch: the 5-byte `mov eax, DPInterface` = `A1 6C 37 6A 00`, a few bytes before the send call at 0x00439884 = `FF 56 68`) | `sr_send_hook(void* dpMarker, DPID from, DPID to, DWORD flags, void* buf, DWORD len)` — `__stdcall`, DP Send's exact signature. Filters type ∈ {`'>'`,`'D'`,`'M`'} + session active → queue to server, return S_OK. Else call the real Send via the DPInterface vtable. Vanilla `mov esi, eax` at 0x00439887 stays intact (3-byte patch doesn't touch it). |
| H2 | `setHook` | `0x00433C00` (`GetDPLAYMessages`) | `__fastcall(thisp, edx)` wrapper: field bracket + drain shim queue + call scratch (replays stolen `mov eax, DPInterface` 5-byte prologue + falls into original body). |
| H3 | `setHook` | `0x00447920` (`SetActualLatency`) | `__fastcall(thisp, edx, playerNo, msec)` wrapper: substitute msec with server RTT before calling scratch. |
| H4 | `setHook` | `0x00438B00` (`StoreForResend`, __thiscall: ecx=handler, stack serial/buf/size/destmap) | `__fastcall(thisp, edx, serial, buf, size, destmap)` wrapper: SRVLOG every frame stored for repair, then call scratch. |
| H5 | `setHook` | `0x0043D160` (`UpdatePlayer`, __thiscall, IDB-verified) | `__fastcall(thisp, edx, PlayerNo, Notify)` wrapper: post-call roster event -> lobby connect / re-home. |
| H6 | `setHook` | `0x0043B9D0` (`InitializePlayers`, __thiscall) | post-call roster reset event (comm init + session close) -> arms the leave debounce. |
| H7 | `setHook` | `0x004369E0` (`DropDeadPlayer`, __thiscall) | post-call roster removal event. |
| H8 | `setHook` | `0x0043C5C0` (`PackPlayersDown`, __thiscall) | post-call: match-start roster compaction (renumbers `Me`/`dcoID[]` silently — no `UpdatePlayer` calls); absorbed while the countdown lock is armed. |
| H9 | `setHook` | `0x005195B0` (`TribeMPSetupScreen::startGame`, __thiscall) | post-call: countdown begins → room LOCKed server-side (relocation decisions frozen). |
| H10 | `setHook` | `0x0051ACD0` (`TribeMPSetupScreen::cancelScreen`, __thiscall) | post-call: countdown cancelled → room UNLOCKed. |

Non-patching runtime access: `PlayerOptions.dcoID[]`, `CommandTurnIncrement`, `MaxGamePlayers`, `ProgramState` via named struct fields (layout pinned by `static_assert`); `comm` global 0x006A35E0; `DPInterface` global 0x006A376C.

---

## 4. Transport (UDP)

Datagram: `[u32 magic][u32 token][u8 type][u8 aux][u16 len][payload]`. Session token = per-client secret from WELCOME; verified on every datagram. Control frames idempotent. Whole game messages never split; batching per pump tick; datagrams < ~1200 B.

Shim socket: `WSAIoctl(SIO_UDP_CONNRESET, FALSE)` — prevents stale ICMP port-unreachable from wedging `recvfrom` with `WSAECONNRESET`. Server: same disabled on its socket. Socket thread → lock-free-ish CS queue → game thread (inject hook).

---

## 5. Stage 1 — relay

Field stays 2 everywhere. Pace = star-max via H3. Verified in-engine: 04:55 session, ~4 min 41 s of continuous relayed play, 976/954 diverts vs 974/954 injects, efserver `DATA relayed 1938`, zero watchdog/stall/recv-error lines, out-queue `q ≤ 3` throughout.

### 5.1 Lobby lifecycle (sessions scoped to the DP session)

The connection mirrors the DirectPlay session and is **event-driven through engine hooks - no engine-state polling**:

- **Event sources:** H5 UpdatePlayer post, H6 InitializePlayers post (roster wipe in UnlinkCurrentLevel), H7 DropDeadPlayer post, H8 PackPlayersDown post (the engine match-start compaction - verified: it renumbers Me/dcoID[] silently, without UpdatePlayer calls, and runs inside startGame's launch sequence via ClearPlayersAcknowledged), plus the H2 post-hook reconciling after every pump. All run on the game thread.
- **Room creation is host-only.** The shim knows host-ness from MeHost (set in CreateMultiplayerGame and by DP host messages in EvaluateSystemMessage; both in-pump). Host sends HELLO{key, selfDPID, epoch, expectedHumans, flags(host)} = create-or-rejoin; joiner sends FIND = join-or-NOROOM, never creates. Server member ids are internal, frozen at join, never renumbered; the {memberId -> DPID} table is broadcast (SLOTTABLE) on every membership change.
- **Inject resolution is DPID-direct:** incoming DATA carries the origin member id; the shim maps id -> DPID via the table and passes dcoFrom = origin-DPID to PreprocessMessages. The engine resolves DPID->player itself - so PackPlayersDown compaction, Me reassignment and in-game host migration never affect routing. (Stage-1 dcoID[server-slot] attribution worked only because join order matched engine slots.)
- **Room key** = the first nonzero roster DPID (session creator). DPIDs are session-global (all members agree) and minted per session (unique per lobby). A key change while UNLOCKED re-homes (BYE + reconnect); while LOCKED (countdown) the key is frozen - the change is the match-start compaction and is absorbed.
- **Completeness gate:** expectedHumans (live nonzero-DPID roster count, recomputed on every roster event) vs the server seated count (SLOTTABLE size). Divert requires a complete room; incomplete => the DP mesh carries the match instead of a hang. Covers post-relocation stragglers and racing joins.
- **Countdown lock:** H9 startGame post => LOCK{key} to the server + lock armed (verified: compaction and ProgramState=5 happen at launchGame, inside the lock window; the roster is untouched during the countdown). H10 cancelScreen post => UNLOCK + unlock. While locked: no re-key, no re-home, no relocation. In-game RELOCATE is refused (PackPlayersDown-seen flag).
- **Relocation (pregame, director-less):** members probe fleet peers (PING/PONG, stateless) and report vectors (REPORT); the hosting server evaluates RMS (squared-mean) per candidate - the peer must beat local by >=20% with a 30 s dwell, room unlocked - then bursts RELOCATE{key, addr, epoch} x3, tombstones the key (REDIRECT for stragglers, superseded by newer epochs) and frees the room. Members BYE + re-form on the target (host creates, joiners FIND). Chat suppressed on relocation reconnects. Verified end-to-end with two peer-configured efservers (test_client.py <ip> <port> relocate): RELOCATE => re-form on B => DATA relays => straggler REDIRECT => joins as slot 3.
- **Fallback ladder:** server death mid-match => same-server reconnect => DP mesh (stage-3 migration out of scope); FIND exhausted + roster stable => host creates on its own server; REDIRECT target dead => FIND continues => DP mesh floor.


## 6. Stage 2 — per-client pipeline (field + wrap)

Server grants `inc_q = 2 + ceil((RTT + jitter + margin) / τ)` per client via HEARTBEAT. H2 (inject hook) maintains `PlayerOptions.CommandTurnIncrement = inc_q` and brackets the field to 2 during injected `PreprocessMessages` calls. Gate math: `ack = A − 2 = q_current + (inc_q − 2)`; world enters Z when pipelines cover Z. Grant constant per game.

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
| `server/udp_relay.py` | Windows host UDP relay (127.0.0.1:4380 ↔ WSL2) |
| `server/test_client.py` | 2-client smoke test |
| `server/install_service.py` | efserver systemd unit installer |
| `server/dump_shim.py` / `dump_window.py` / `check_session.py` / `check_efserver.py` | Log analysis tools |
| `server/dump_exe.py` / `probe_path.py` | Binary/PATH verification tools |

---

## 9. Next steps

1. Run a fresh 2-player session with the hardened DLL: diverts must drain (`q` stays ≤2), injects must appear, and both routes must hold for ≥5 min of in-game play.
2. If the pump stall recurs, the watchdog's `WATCHDOG ... phase %u` line names the wedged call (flush/upkeep/recv/process) — take it from there; gameplay meanwhile still falls back to DP via the game-thread detector.
3. Stage 2: server-side `inc_q` grants + field bracket activation.
4. Stage 3: server turn authority (see docs §8).

---

## 10. Open items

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

See §2.2 for the full inventory. Wire header: `[0]=type, [1]=seq, [4]=ExecuteOnTurn, (GTD)[8]=serial`.
