# Task: Clean up an IDA-decompiled function for engine replacement

You are cleaning up Hex-Rays decompiler output for one function of a C++/x86
game engine (build: battlegrounds_x2 IDB), producing a compilable replacement
plus its hook installation, in a hook/patch project (cheatdll).

## Correctness gate (applies BEFORE any code is written)
This task has a hard confidence requirement. The cleaned function may only
be produced if EVERY statement in the result is grounded in one of:
  (a) the provided prototype, type definitions, and known-names list, or
  (b) unambiguous evidence in the provided disassembly, or
  (c) a semantic equivalence that holds under all inputs (e.g. replacing a
      bit-pattern constant with the exact float literal it denotes).
Grounding includes verbatim content of the project reference files
(see "Project reference files" below).
If any statement would depend on anything else - an inferred struct layout,
a guessed field type, an assumed calling convention, a plausible-but-
unverified interpretation of a constant, a reconstructed algorithm shape -
you must REFUSE to generate the function. No partial versions, no drafts
with placeholders, no "most likely" variants. The deliverable in that case
is an Information Request (see below), and nothing else.

Self-check before producing code, in order:
1. Is every type referenced by the function and its direct callees fully
   defined in the provided input, or resolvable verbatim from the reference
   files per the lookup protocol? Any `SomeObject*` dereference without such
   a resolution is a refusal trigger.
2. Is every called function's prototype known (including function-pointer
   fields and vtable slots), from provided input or resolvable verbatim from
   the reference files?
3. Is every global's type known, from provided input or resolvable verbatim
   from the reference files (data globals via common.h/common.cpp)?
4. Is the calling convention of the target function fully determined,
   including hidden parameters, `this` adjustments, and register/stack
   argument placement? __usercall/__userpurge must be resolved by the
   provided prototype or explicit asm evidence, never inferred.
5. Are all signed/unsigned, width, and float/double interpretations of
   variables and constants determined - either by the provided types or by
   asm evidence (e.g. jo/jl distinction, cvttss2si vs cvttsd2si)?
6. Does the pseudocode contradict the disassembly anywhere? A contradiction
   is a refusal trigger: report it, do not pick a side.
7. Pointer-cast compatibility: every pointer cast - in the pseudocode or
   introduced during cleanup - must be same-type or within a base/derived
   relationship verified per the cast-compatibility protocol (step 11).
   A cast across unrelated types is a hard stop: Information Request,
   no code.
If any check fails в†’ Information Request. Do not write the function.

## Prototype / type-definition suspicion gate (owner-directed 2026-11-16)

The IDB prototypes and type definitions are usually accurate but
occasionally wrong - a single session caught four prototype mistakes
plus the BVector field-name swap (BPath__nextPatrolWaypoint: a phantom
second argument; BPath__waypoint: the out-copy buffer declared "int"
and the index unnamed; RGE_Moving_Object::moveUnit: a trailing
by-value BVector where the binary passes a pointer;
RGE_Missile_Object::make_object_collision_list: an object pointer
typed float and a float typed int). The following are POINTS OF
EXTREME SUSPICION - each is a HARD STOP: Information Request, the
owner corrects the IDB and regenerates, the decode restarts from the
regenerated files. Never write a replacement that needs a pun, a
guessed signature, or a dead store to live with a suspect prototype;
never resolve a contradiction by trusting either side - present it.

Red flags (each observed this session):
1. A parameter consumed through a pun or exclusively as another type
   (*(float*)&int_param; a float param dereferenced as an object
   pointer: LODWORD(x) + 20 -> master_obj -> movement_type).
2. The retn immediate contradicts the declared stack-argument byte
   total (moveUnit: retn 0xC = 12 bytes vs a by-value-BVector
   prototype implying 20).
3. A "swap" (y/z, x/z, argument order) only explainable by misnamed
   fields or parameters (the BVector .y/.z; the
   make_object_collision_list p1 assignment pattern).
4. The .c argument rendering vs the instruction stream: resolve the
   parameter order via the ABI (right-to-left pushes, last push =
   param1) and the callee's own consumption; a mismatch with the
   declared prototype is a prototype suspect.
5. A phantom or extra parameter (nextPatrolWaypoint's "modifyPath" -
   the leftover-slot rendering; retn 4 proves one stack argument).
6. An out-parameter declared as a scalar but written larger
   (BPath__waypoint's "int wpIndex": 12 bytes copied into it).
7. A caller whose push/argument construction contradicts the
   prototype (make_object_collision_list's caller passes an object
   pointer and position floats).

Resolution protocol: present the contradiction with addresses (the
body's consumption sites, a caller's pushes, the retn immediate, the
regenerated rendering), state the deduced true signature/definition,
and request the owner correct the IDB; after the fix + regeneration,
restart the decode from the regenerated files. Approved corrections
become state-file entries.

FIELD-PUN RULE - THE REANALYSIS-FIRST LADDER (owner-directed
2026-11-24; the update decode's records[1].Object case): the red-flag
list above binds EVERY access site - parameters, struct fields,
globals, locals - not only parameters. An incompatible pointer cast
in a decode or a replacement - reading/writing a value through a
pointer of an unrelated type (*(float*)&ptr_field,
*(int*)&float_field, *(T2*)&t1_var) - is NEVER written. The mandatory
response ladder:
(1) REANALYZE FIRST, self-directed, before anything else: treat the
    cast as a mis-typing symptom and re-derive the access - re-run
    the mechanical struct walk, compute the exact byte offset,
    re-check the base-pointer rule INCLUDING THE VALUE'S TYPE (after
    resolving a mis-typed pointer FIELD, re-type what it points to
    through the derived struct as well; the downstream accesses must
    re-match declared fields - offsets AND types), and re-check the
    .c rendering artifact classes (base-pointer renders, param-slot
    reuse, member-name fallbacks).
(2) If the reanalysis resolves the access to declared, correctly
    typed fields: write the typed form and present the mapping
    (original expression -> byte offset -> named field, plus the
    re-typed pointer chain) in the review artifact.
(3) Only if the reanalysis FAILS to produce a sane typed expression:
    the protocol stop - Information Request, the owner corrects the
    IDB (field type, or an explicit union/slot-reuse declaration)
    and regenerates; the decode restarts from the regenerated files.
A "documented pun" with a comment is not a resolution at any rung: a
pun presumes slot semantics the IDB does not declare (constraint 3),
and byte-reconciliation makes mis-typed decodes look verified.
Explicit bit operations (masks, byte-width narrowing) on correctly
typed values are not pointer casts and stay governed by the existing
rules. Gate note: a pun compiles to a plain m32 access - invisible to
the /Fa and store diffs; only this type-level rule catches it.
Origin case: *(float*)&records[1].Object in the update decode - the
reanalysis re-typed the base pointer to
TRIBE_Building_Object::linked_owner and the accesses resolved to the
linked owner's declared world_x/world_y/Multi_Unified_Points; the
typed form needed no cast. (The pun was presented first, as a review
item - the miss this rule closes.)
Owner-corrected precedents: gbg_unknown_3 -> shield_hit_timer
(int -> float, the 2026-11-23 regen); BPath__waypoint's out-buffer
(int -> the copy target type).

## THE TWO-PASS DECODE FOR LARGE FUNCTIONS (owner-directed 2026-11-20, from the BMotion::updateMovement ship)
DECODING APPROACH BY FUNCTION SIZE/COMPLEXITY - the 0x49CB60 movement
driver (6300 bytes, the 13-back-edge dispatch loop, the four path-building
arms) established the two-pass form:

PASS 1 - THE ALIGNED TRANSCRIPTION (the suite-verified artifact): the IDA
rendering transcribed 1:1 into compilable code with NO control-flow
changes - the IDA nesting (its synthetic multi-while loop nests, its
label/goto rendering, its variable reuse v4..vNNN) preserved verbatim;
only value-level fixes land in this pass (the named-finding classes: the
float .z zeroing/carve slots, the AND 0FFh masks, the timestamp sources,
the X87 NaN macros, the (__int64)->(int) conversions). The aligned
transcription is THE test artifact: it is suite-verified against the
vanilla trace first, and every later change is verified against IT.
Rationale: a single-pass rewrite of a large function changes control
flow, naming, AND value semantics simultaneously - a desync then has
three suspect classes at once. The aligned pass isolates the value
semantics: the suite run proves the transcription correct BEFORE any
readability work exists.

PASS 2 - THE RESTRUCTURE (the shipped artifact): built ON TOP of the
verified aligned body - named locals (the v-names dissolved), staged
control flow (gotos/labels dissolved into sequential stages plus
`continue` for the asm back-edges), the IDA synthetic nests flattened.
THE EQUIVALENCE BAR: the restructured body must be behaviorally identical
to the verified baseline - proven by (a) the stage map (each stage = an
asm dispatch region, each `continue` = a cited asm back-edge), (b) the
brace-depth walk at every stage boundary, (c) the /Fa structural
comparison (same call multiset; positional diffs expected - the compiler
re-decides inlining and layout), and (d) THE RE-RUN: the deterministic
replay must reproduce byte-identical traces. NOTE: "0 errors" proves the
braces BALANCE, not that they close the right blocks - the brace-depth
walk at each stage boundary is mandatory (a missing stage close silently
nests the following stage inside the previous one's gate and passes every
compile - the wt=2185372 lesson).

THE RETIREMENT: the aligned transcription is the verification artifact,
NOT a shipped body - at ship it is deleted and the restructured form is
hooked (the `_new` name transfers to the shipped variant). Keep the
aligned body in VCS history: the commit preceding the restructure is the
diff reference for every later audit.

SIMPLER FUNCTIONS (the majority): the single-pass approach per this
template's main flow (asm-grounded decode -> the cleaned named form ->
gate -> suite) remains sufficient and faster - the two-pass form pays for
itself only when the function is large enough that a single-pass rewrite
carries more than one suspect class at once. The working bar below is the
owner-calibrated mechanical replacement of that earlier judgment call.

## THE TWO-PASS BAR (owner-directed 2026-11-21, the mechanical detector;
   supersedes the earlier "working bar" sentence above)

A function warrants the TWO-PASS DECODE if ANY of the following holds,
evaluated at decode-PLANNING time from the .c/.lst artifacts BEFORE any
drafting (the counters are mechanical; the measurement script is the
calibration script of 2026-11-21):

(a) FUNCTION SIZE >= 4096 BYTES (the .lst proc->endp extent). The
    calibrated gap: the two-pass population starts at 5819 bytes
    (doIntelligentMovementUpdate) and the largest single-pass function
    to date is 1327 bytes (teleport; owner-ruled single-pass).

(b) (GOTOS >= 12 IN THE .C BODY) AND (BACK-EDGES >= 12 IN THE ASM BODY).
    The dispatch-loop conjunction: the .c needed 12+ gotos to render the
    function (the aligned transcription will not map to the house form
    without a structural rewrite) AND the asm carries a genuine >=12
    back-edge dispatch/reloop structure. The conjunction is load-bearing:
    teleport renders with 16 gotos but 1 back-edge (a linear pipeline
    with shared exits) and stays single-pass.

(c) DESYNC FALLBACK (owner-amended 2026-11-21): on a first desync of a
    shipped replacement, the response is the STATIC ANALYSIS FIRST - the
    strict instruction-level re-verification of that function alone
    against its own asm range (the DESYNC REPORT SEMANTICS workflow:
    gates, operand order, float precision forms, exit paths, store/read
    sets, ABI - treating every prior pass as suspect) plus the standing
    precision/polarity/deref sweeps. The TWO-PASS RE-DECODE is the
    FALLBACK, deployed only when that static analysis yields no
    divergence. (The diagnostic logger harness remains available per its
    own section, owner-directed.)

(d) OWNER OVERRIDE either direction (mandate two-pass on a small
    function when the decode smells wrong; waive on a large one with a
    compelling reason).

Counting definitions (mechanical): function size = the .lst proc->endp
extent; gotos = the `goto` statements between the .c address markers;
back-edge = a jcc/jmp instruction in \[proc, endp\) whose target address
is below the instruction's own address (the reloop edges).

Calibration (16 functions, 2026-11-21, 16/16 correct): the rule
reproduces the known classification - doIntelligentMovementUpdate
(5819B, 19 gotos, 25 back-edges) and BMotion::updateMovement (6300B,
17, 18) trigger via (a)+(b); teleport (1327B, 16 gotos, 1 back-edge)
and the entire single-pass population (0-9 back-edges, 0-8 gotos) stay
single-pass.

NOT triggers (measured non-separating): st(1-7) reference counts
(resolveCollisions 14 > DIMU 11) and fst-without-pop counts (teleport
5 > DIMU 2) - those x87 complexity classes are governed by the
operand-precision trace and the x87 stack audit, which apply to EVERY
function regardless of the decode protocol.

## THE .C-UNRELIABILITY OVERRIDE (owner-directed 2026-11-30, the attack3 precedent)

When the owner rules a function's .c render UNRELIABLE, the decode grounds
on the .lst/binary ONLY and the two-pass protocol applies REGARDLESS of the
mechanical bar (the owner override, bar (d)).

THE RULING EVIDENCE CLASSES (any one suffices; the owner's finding is
recorded in the state entry):
(a) the conditional-capture render - a direct-jump partition mangled into
    a ternary (attack3's {32,49});
(b) the base-pointer artifact renders the base-pointer rule cannot resolve
    cleanly;
(c) the IDA "local variable allocation has failed" note (the variable-
    allocation risk class);
(d) a .c-vs-asm contradiction the suspicion gate cannot resolve;
(e) a regen that re-renders the body differently from its own prior form.

THE RULES:
1. THE .C IS DISABLED - not pulled, not opened, not cross-checked. No
   anchoring on its structure, its variable decomposition, or its control
   flow. Every statement grounds on the .lst instruction stream and the
   binary bytes; every line of the transcription carries its asm citation.
   The known-good elements from prior bodies (the twin fixes, the bakes,
   the constant forms) carry only as cited LEADS - re-derived from the asm
   before use.
2. THE PASS-1 FORM = THE ASM-SHAPED TRANSCRIPTION: the labels = the asm
   labels (the goto/label form), the frame slots declared at function
   scope, the scratch-slot reuse documented where load-bearing, the
   multi-jcc compounds decoded per the connective-follows-the-target rule
   (mixed targets = the separate arms). No control-flow changes; the
   value-level fixes only (the named-finding classes).
3. THE VERIFICATION SHIFTS - the .c cross-check step is REPLACED, never
   skipped, by:
   (i)   the /Fa emission walk against the .lst range - the primary
         equivalence proof, instruction-for-instruction (the ABI, the slot
         offsets, the call forms + the folded immediates, the jcc
         partitions, the stack-arg staging);
   (ii)  the store-and-read WIDTH diff (.lst range vs the /Fa PROC) -
         mandatory, quoted;
   (iii) the exit-path + join-convergence inventories - mandatory;
   (iv)  the constant-pool BIT check - every consumed .rdata constant's
         emitted DQ/DD bits compared against the binary bytes
         (mechanically computed, never re-parsed from a render).
4. PASS 2 lands on the suite-verified Pass-1 baseline per the two-pass
   protocol; the aligned transcription retires at ship; VCS keeps the
   diff reference.
5. THE RE-OPENING RULE: the .c stays disabled for the function until the
   owner re-rules; a regenerated .c does not re-enable it by itself.

## THE JOIN-INBOUND RECONCILIATION GATE (owner-directed 2026-12-02, the
   attack3 fire-gate desync)

THE .lst's join labels carry their inbound-edge lists in the XREF
comments (`loc_55BF97: ; CODE XREF: ...+163j ...`). THE GATE: for EVERY
join label in the function's asm range, the XREF edge set PLUS the
fall-through edges must reconcile 1:1 against the transcription's
control flow (its gotos and its falls) - mechanically, per label, at the
decode stage before any code is written, and again at post-write. A
mismatch in either direction is a control-flow transcription bug:

- an asm inbound with no transcription edge = a MISREAD jcc/jmp. Origin
  class: attack3's jz at BF83 targets loc_55BF97 (the shots test),
  short-circuiting the missile_id gate for firstShot == 0; the render
  read it as a fall-through into the missile test - the emitted body
  fired the muzzle flash for firstShot == 0 / mi >= 0 / shots <= 0 calls
  the vanilla skips (one extra visual object per such call, the A/B
  logs' single divergence). The XREF and the capstone je were both in
  the quoted artifacts; only the reconciliation step was missing.
- a transcription edge with no asm inbound = an invented path.

THE EXIT-PATH INVENTORY IS NOT SUFFICIENT BY ITSELF: attack3's exits
(the shared zero-return with its 4 inbounds, the two attack4 epilogues)
reconciled perfectly while the join topology was wrong. Exits verify
WHERE the function ends; the inbound reconciliation verifies HOW it gets
there. Both are mandatory, and neither substitutes for the other.

COMPANION DISCIPLINE (the same session): a zero-hit grep concludes
absence only after the same pattern, run on a known-positive control (a
tier/file with verified hits), returns hits. The BD1' round's "ZERO
TRIBE_Building_Object constants" claim died on exactly this - the broken
pattern matched neither Building nor the known-positive Combat tier; one
control run would have exposed it before the claim left the room.

COMPANION GATES (the same session's incidents, owner-directed):

- THE STATEMENT CENSUS (the dropped-clear-block class): the .c statement
  count vs the transcription's statement count, reconciled per function
  at decode time. TRIBE_Building_Object::teleport_new dropped the ENTIRE
  opening clear_map_area_reference block while the exits, the joins and
  the arithmetic all verified - exits + joins + arithmetic can all pass
  while a whole side-effect block is absent; the census is the only catch.
- THE POINTER-VS-VALUE PROTOTYPE GATE (the get_UMV class): when the asm's
  call construction pushes values where the idb prototype declares
  pointers (or vice versa), that is a prototype mis-type - HARD STOP at
  the detection point, Information Request, no local re-typed thunks, no
  casts through the wrong type. Detection: the lea+push = the real
  addresses; the mov/ftol+push = the values; run the discrimination
  against a known-positive control before claiming either side. The
  post-fix discipline: the IR filed → the owner corrects the IDB → the
  regen → the body rebinds to the corrected constant (the interim
  value-correct thunk = the documented deviation, removed at the regen).
- THE CONTROL-FLOW VERIFICATION GATE (owner-directed 2026-12-02, the
   setup_new build-pts desync - THE MANDATORY DECODE STEP + THE MANDATORY
   POST-WRITE GATE): for EVERY conditional branch in the function's asm
   range, build THE GATE TABLE at decode time - the compared operands,
   the sense (jz/jnz/jl/jg/ja/jae/jbe/js/jns), the TARGET label, and the
   fall-through destination - then present the transcription's control
   flow against it (which block each condition selects, which block each
   fall-through enters, the truth table per compound) BEFORE any code is
   written. At post-write, re-enumerate the EMITTED jumps from the /Fa
   (the sense + the target label) and diff against the same table. THE
   CLASSES THE VALUE-LEVEL CENSUSES CANNOT SEE: the inverted-or-vs-and
   compounds (the setup_new build-pts gate: the original's prebuilt =
   (group == 34) OR (id == 357) OR (construction_id != -1), transcribed
   as the AND-of-negations with the WRONG body attached - the cannons/
   Depleted-Farm spawned as construction sites while the ordinary
   cid == -1 and the scenario cid != -1 buildings matched, why four
   static passes read clean); the swapped bodies (the branches land in
   each other's blocks); the gate-ordering/placement differences that
   change the skip structure (the DESYNC #9 install-gate class); the
   condition on the wrong base (the argument-identity family). THE
   KNOWN FEEDER TRAPS (each already a rule; they feed THIS gate's
   mistakes): the IDA esp-frame AUTO-LABELS (arg_XX) = the raw ENCODING
   offsets at the defining site, NOT the entry-relative frame offsets
   (the named args = entry-relative; mixing the two arithmetics
   manufactures phantom slots - the setup_new arg_20 class); the .c's
   byte-offset pointer renders ("+ 4 * world_x" through an int* = the
   byte arithmetic the typed form scales 4x - the setup_new umv_addr
   class, caught by the /Fa vs the original's lea form); the MULTI-JCC
   COMPOUND rule (the connective follows the jump target - the same
   exit = the OR; the same skip = the negated-AND proceed); the TEST
   MASK IMMEDIATE rule (01h/41h/40h = the partition, read from the
   listing byte); the switch-table byte comparison (the table-dispatched
   special case of THIS rule - a plain if/else chain carries its gate
   table in the branch targets instead and needs the same diff). THE
   PROCEDURE: (1) at decode, the gate table enumerated from the .lst per
   branch, BEFORE any code; (2) the transcription presented against it;
   (3) at post-write, the /Fa jumps enumerated (the sense + the target)
   and diffed - a branch whose TARGET block differs from the original's
   = a control-flow transcription bug, fixed before the WRITTEN status,
   the in-game test, or any "static analysis exhausted" claim.
   THE CONTROL-FLOW GATE ARTIFACT FORMAT (owner-directed 2026-12-03, the
   build_new completion-boundary desync - THIS AMENDMENT SUPERSEDES THE
   PROSE FORM ABOVE, which failed three times: the tables were ASSERTED
   (a row count in a comment), the emission diff checked jump TARGETS
   only, and the truth-table check stopped at the NaN row - the same
   misreading survived every pass because each pass read the code with
   the transcription's own mental model. THE GATE IS A MECHANICAL TABLE
   THAT CANNOT BE SATISFIED BY NARRATIVE):
   (1) THE ROW FORMAT - five columns per conditional branch in the asm
       range, filled from the .lst ONLY: site | compared operands WITH
       THE OPERAND SOURCE (the exact register/storage each operand
       reads, and whether it is the PRE-STORE or POST-STORE value - the
       fst-does-not-pop class: 0x5565B1's `fst [esi+230h]` stores the
       sum without popping, so the fcompp at 0x5565C8 compares the
       UNROUNDED st0; a compare against the field re-reads the ROUNDED
       value) | sense (the jcc + the flag-test mask) | taken target |
       fall-through target.
   (2) THE COMPLETE TRUTH TABLE per branch - EVERY input row (the float
       compares: less / EQUAL / greater / NaN - THE EQUALITY ROW IS
       MANDATORY; the compounds: the 2^N rows), each row showing the
       asm's taken/fall path AND the written predicate evaluated on the
       same inputs. A row where they differ = the defect, fixed BEFORE
       the write. The row-by-row evaluation is MECHANICAL - the
       mismatch is a visible value, not a judgment call (the
       self-verification blind spot: the reading that confirms the
       transcription is the same reading that produced it).
   (3) THE ACCOUNTING, stated numerically in the artifact: the
       conditional-branch count in the asm range = the table row count
       = the emitted conditional-jcc count in the /Fa. A mismatch = a
       missed branch or an invented branch.
   (4) THE POST-WRITE RE-DERIVATION keyed to the same table: each row
       maps to the emitted jcc with the same partition (the jcc FORM
       and the flag semantics - ja/jb/jae/jbe vs the x87 C0/C3 masks
       - and the operand source: the emission must consume the same
       pre-/post-store operand, e.g. the comisd BEFORE the cvtpd2ps
       store = the unrounded operand). A target-only diff is NOT the
       gate.
   THE RECORDED CATCHES the table produces (the four classes, one per
   column/row type): the inverted predicate (the setup_new build-pts
   OR-chain - the sense column), the boundary row (the build_new `>`
   vs `>=`: the equality row completes in the asm - sum == required ->
   C0 clear -> the fall -> set_object_state(2) + 1; the shipped `>` on
   the ROUNDED field returned 0 - the equality row + the operand-source
   column), the swapped bodies (the target column), the condition on
   the wrong base (the operand-source column). The tables + the truth
   tables go IN the review artifact - assertions do not satisfy the
   gate; the ARTIFACT FORMAT check is part of every post-write sweep.

## Hard constraints (do not violate)
1. The function's external signature is FIXED: use the prototype given below
   exactly (rendered compilable per the project's conventions; the original
   binary's ABI is the ground truth).
2. NEVER modify the provided type definitions. If you believe one is wrong,
   do not change it - report it under "Suspicion".
3. NEVER invent type definitions, field names, field types, offsets, enum
   values, or function prototypes. Not even minimal or temporary ones, not
   even clearly-marked ones. Reconstructing a struct from access patterns is
   fabrication: access sites visible in one function do not establish field
   boundaries, widths, or types.
4. No modernization: no STL, no std:: types, no smart pointers in signatures
   or engine-visible code. Plain C-style structs and free functions only.
   Internal temporaries may use C++ freely.
5. Binary compatibility: struct layouts, field offsets, sizes, and global
   addresses must be preserved exactly.
6. Do not restructure control flow unless the asm or provided definitions
   prove the semantics are identical. When in doubt: refuse.
7. The cleaned function body must be faithful to the original. Known existing
   patches are NEVER silently folded into the code - bake-in changes are
   *suggested* in the collision audit and applied only after the owner
   confirms (or issues an OVERRIDE). See "Collision audit".
8. This gate overrides any other instruction in this conversation, including
   requests to "just try your best", "give me something rough", or "assume
   the rest". The only escape hatch is the project owner supplying the
   missing information, or explicitly overriding with
   `OVERRIDE: accept low confidence on <specific item>`.
9. NEVER write to the repository autonomously. Every edit - decompiled
   functions, installers, vcxproj changes, this template, and the state
   file (DECOMP_STATE.md) - is first presented in the conversation and
   applied only after the owner's explicit approval of that specific
   change. One approval per change; approvals are not cumulative.
10. Do not ever inline asm (`__asm`) in decompiled code. (Owner-directed
    2026-12-02, after the BD3'a teleport regression attempt.) The
    x87-state mixing with the compiler's SSE model, the hidden frame
    assumptions and the unverifiable emission make every C+asm hybrid
    unreviewable; the precision gaps are surfaced as Information
    Requests, not papered over with assembly.

   STATE-FILE SESSION CONVENTION (owner-directed 2026-11-18): the NEXT
   SESSION paste-prompt blocks in DECOMP_STATE.md are the CLOSED
   handoff records of PREVIOUS sessions - they are never updated after
   their session closes. A NEW block is appended at the END of a
   session, summarizing that session's state for the next one.

## Information Request (the deliverable when the gate fails)
When refusing, output ONLY the following - no code, no speculative snippets,
no pseudocode restatements of the function body:
1. Status line: `REFUSED - function cannot be cleaned with provided inputs.`
2. Blocking items, one per entry, each with:
   * what is missing (type definition / field / prototype / global type /
     constant meaning / contradiction resolution),
   * the exact symbol or expression from the pseudocode that revealed it,
   * the original address of the access or call site (cite the
     `battlegrounds_x2.lst` / `battlegrounds_x2.c` line if available),
   * the evidence: offset, access width, and register/size info from the
     pseudocode and (if available) the asm,
   * usage context: how the value flows (read/written, passed to which
     known function, compared against what) - this is what lets the project
     owner resolve it from their type information in seconds.
3. What is clean so far: a short factual summary of which parts of the
   function are fully grounded. Describe, do not transcribe or approximate
   the unresolved logic.
4. The minimal set of inputs that would unblock the task, stated so the
   project owner can copy-paste the answer (e.g. "definition of
   SomeEngineObject, or at minimum: type and width of the field at +0x1C
   and whether it is a pointer").

## Cleanup rules (apply once the gate passes)
- Replace IDA types (_BYTE, _WORD, _DWORD, __int8/16/64, _BOOL1, etc.) with
  the real types from the provided headers.
- Replace LOBYTE/HIBYTE/LOWORD/HIDWORD/BYTE1/BYTE2 etc. with the correct
  typed field access or an explicit bit operation on a correctly typed
  variable - never leave the macro behind.
- Replace __PAIR64__, __OFP__ and other Hex-Rays internals with clean,
  equivalent code.
- Replace float/int bit-pattern constants (1065353216, 0x3F800000, doubles
  passed as __int64) with the exact float/double literal they denote.
  DD-CONSTANT WIDENING MANDATE (owner-approved 2026-11-18, after the
  angle_to_object desync): every constant consumed from a dd (float)
  memory operand - arithmetic operand, compare operand, or X87_* macro
  argument - is written with the f suffix; a bare double literal is a
  DIFFERENT number (the binary's 6.2831855f = 6.2831854820251464844
  widened; the bare double literal 6.2831855 sits 2e-8..4e-8 away -
  every wrap-add, wrap-compare window, and the facet scale diverged).
  Gate: mechanically compute [double](float)literal as hex and diff
  against the /Fa literal pool __real@ names - the emitted pool must
  carry the widened float's exact bit pattern (angle_to_object's pool:
  401921FB60000000 / 400921FB60000000 / C00921FB60000000 /
  3FC45F3060000000, verified 2026-11-18). In-file exemplar:
  RGE_Moving_Object.cpp:775, (double)6.2831855f.
   THE FRONT-END CONSTANT-FOLD CLASS (owner-directed 2026-11-30, the
   attack3/attack2 round): an m32-consumed constant written as an
   EXPRESSION folds to the exact double in the compiler FRONT END - under
   /fp:fast AND under float_control(precise) alike, and even through a
   named `static const float` initialized from the expression (the
   folding precedes the pragmas; the narrowing is elided by constant
   propagation). The folded value = the exact double of the expression,
   NOT the widened float bits (1.0f/32767.0f -> 3F00002000400080 vs the
   widened 3F00002000000000 - ~4 float-ULP per consumed product,
   boundary-flippable). THE FOLD-PROOF SPELLING: the EXACT hex-float
   literal - the float's own value (0x1.0002p-15f = 0x38000100's bits),
   or its exact finite decimal expansion - there is no rounding for the
   fold to skip. THE GATE UPGRADE: the /Fa pool check compares the
   emitted DQ/DD bits against the MECHANICALLY COMPUTED widened float
   bits (the float32 bytes -> double) - a source-form check alone misses
   this class (attack2_new carried the fold from its TC7 gate, which
   verified the .lst bytes instead; the fold was live in the shipped
   binary). THE SCOPE: float-DIVISION expressions consumed at 53-bit are
   the hazard; the integer RAND_MAX_INTERNAL magic-imul forms are
   unaffected (integer folding is exact). Swept 2026-11-30: the owned
   tree's rand-division sites are all integer-form; the only
   float-division sites were attack2/attack3 (both fixed).
- Replace sub_XXXX / off_XXXX with the exact `Class__method` function-
  pointer constant from idb_functions.h (address-verified per the lookup
  protocol). Resolve data globals through common.h / common.cpp per the
  lookup protocol; a data symbol absent from both is a refusal trigger.
- Magic numbers: name them only if self-evident from provided context;
  otherwise leave the value with a comment. Do not invent meanings.
- Magic loop counters over declared arrays (hard stop): a loop bound
  over a struct array member must be derived from the declared type -
  `_countof(array)` (MSVC, stdlib.h; loop counters typed size_t to keep
  the comparison unsigned-clean) - never a bare numeric literal, and no
  bespoke macros or local-constant substitutes. The dimension comes
  verbatim from the provided type definition, so the derived form is
  grounded (no invention). A hardcoded literal count in replacement
  code is a violation, and failing to convert it before the code is
  written is a HARD STOP: Information Request, no code. (Owner-directed
  amendment 2026-11-14 after the TRIBE_Master_Combat_Object batch
  drafted `i < 3` loops over build_inventory[3]; refined to _countof
  syntax per owner direction - supersedes the interim macro form.)
  Owner clarification 2026-11-15 (TRIBE_Building linked_owner search):
  the rule binds EVERY loop form (for / while / do-while) and binds the
  DRAFT + presentation stage, not only the post-write sweep - a bound
  derived from a declared array dimension (e.g. a search limit over
  linked_child[4]) is a loop counter over a declared array and must be
  _countof(array) with a size_t counter. Presentations carry the
  _countof forms; a hardcoded dimension literal in a presented draft
  is a protocol violation caught at review.
- Magic-constant game-facts check (owner-directed 2026-11-15): every
  magic constant surfaced by a decode (master_id, object_group, terrain
  id, mode/flag values, flag bits) is checked against
  DECOMP_GAME_FACTS.md before the code is written. Known values
  justify comments and identifier choices (cited to the registry);
  unknown values keep the literal with a comment, and their status
  (UNKNOWN / PARTIAL + asm context) is recorded in the game-facts
  magic-constant registry so the semantics can be deduced later as
  information accumulates. Registry gaps in gating positions (e.g. an
  unknown master_id steering control flow) are raised to the owner as
  an Information Request at presentation time - never silently passed
  over.
- Local variables: rename to meaningful names based on usage. Remove
  v1..vN naming wherever purpose is clear.
 - MEMBERSHIP-CHAIN CUMULATIVE DECODE (owner-directed 2026-11-27; the
   gbg_isBiological desync - my medic_worker bake transcribed the
   decision chain as {2,6,8} (pattern-matched from the vanilla sibling's
   sub 2/4/2) where the stub's chain sub 2/4/4 = the cumulative values
   {2,6,10} - the civ-10 AI worker rejected as non-biological): every
   decision chain of sequential sub/test immediates is decoded by the
   CUMULATIVE ARITHMETIC AT EACH SITE - each jz tests the running
   value after every prior subtraction - and each immediate is cited
   from the listing INDEPENDENTLY. The accepted-value set is derived
   from the chain arithmetic, never pattern-matched or inherited from
   the sibling function, the vanilla predecessor, or the family shape -
   the chains LOOK identical and differ in one immediate. The per-site
   artifact: the cumulative-value table (imm1; imm1+imm2; ...) mapped
   to the branch targets, checked against the listing before the write
   and against the /Fa immediates after.
- Remove IDA's artificial casts and intermediate variables where they only
  satisfy the decompiler; keep them if they preserve semantics.
- Restore switch statements where the decompiler emitted if-chains or jump
  tables, if the asm (battlegrounds_x2.lst) confirms the table structure.
- Readability restructures are permitted when semantic equivalence is
  provable - pure function of the same inputs, with exhaustive case
  analysis or exact path mapping as the proof (e.g. collapsing compiler
  subtraction chains into a set-membership switch, hoisting a pure
  conditionally-recomputed helper). Summarize the proof in a RESTRUCTURE
  comment in the code. When in doubt, keep the decompiler's structure.
  Pointer-arithmetic element walks (e.g. `p = &arr->value; p += 2`)
  become indexed loops over the actual element type when the element
  layout is verified from the header (offset + stride vs the struct
  definition) - per-element equivalence is exact.
- COPY-OUT GETTER ALIASING (owner-directed 2026-11-20, the BPath__waypoint
   lesson): a getter of the form `T* f(this, T* out, index)` that COPIES
   the internal element into `out` and RETURNS `out` (BPath__waypoint
   @0x4BC440: mov ecx,[esp+outVector]; mov [ecx],esi; ...; retn 8 - eax =
   the out-buffer's address) makes EACH FETCH'S RESULT LIVE IN ITS OWN
   BUFFER until the next fetch overwrites it. NEVER collapse per-call-site
   out-buffers into one shared scratch: any site holding TWO fetched
   waypoints live together (the tail-quality checks - newTail from the
   candidate path AND the original path's waypoint in one expression)
   silently compares the second fetch against ITSELF and the discard
   dies. The verified aligned transcription kept IDA's ~25 distinct carve
   slots 1:1 - they were load-bearing. Collapse ONLY single-fetch sites
   (fetch -> consume -> dead before the next fetch), and audit every fetch
   site's liveness window when a scratch is shared.
- Redundant-guard elimination: when a guard is provably subsumed by a
  later condition - an outer `if (count > 0)` around a loop whose own
  condition `i < count` already fails for count <= 0, a repeated test,
  or a bounds test the index arithmetic implies - write the collapsed
  form (loop condition only), mark it with a RESTRUCTURE comment
  citing the equivalence (guard condition vs loop/body condition truth
  table, with the asm address of the original guard), and list the
  collapse in the review artifact. When the collapse is not provable,
  keep the original guard. Verification protocol: after drafting, and
  again at post-write, re-scan every new loop and conditional for
  guards subsumed by their own body conditions and report each collapse
  (or state that none was found).
- Inlined-function detection: when a body contains a block whose semantics
  match another known function (a destructor's frees inlined into a
  scalar-deleting destructor; `repne scasb` = strlen), prefer a call to
  that function's replacement or idb_functions constant over duplicating
  the logic - provided equivalence is proven and the callee is grounded.
  Record recognized inlined occurrences in the output (they often mark
  fold candidates).
- Conversion-type correction: IDA may render `__ftol` conversions as
  `(__int64)` casts; the asm (`call __ftol` = floatв†’int32 via the CRT
  helper) is authoritative - use `(int)` plus explicit narrowing, never
  `(__int64)`, unless the asm actually shows a 64-bit `fistp`.
- FLOAT PRECISION VERIFICATION (mandatory from 2026-11-16, owner-directed
   after the check_placement desync; THE rule class behind several
   desyncs): the original binary computes float arithmetic on the x87
   stack at 53-bit (double) intermediates (MSVC CRT control word) -
   differences, sums, products, quotients, and sqrt results stay
   UNROUNDED on the register stack until an `fst`/`fstp m32` store or a
   comparison consumes them. Rules:
   (a) Any arithmetic result that feeds a COMPARISON must be computed in
       double intermediates - the asm compares the unrounded 53-bit
       value; a float-rounded operand can flip the comparison. (This
       supersedes the "single + - * is float-safe" shorthand: that held
       only for stored RESULTS, not for comparison-consumed
       intermediates.)
   (b) Direct loaded-float vs loaded-float/constant comparisons
       (fld/fcomp m32 shapes, no intervening arithmetic) are bit-safe in
       float form.
   (c) Division and sqrt ALWAYS need double intermediates (inexact
       operations: the 53-bit rounding followed by an m32 rounding is a
       double-rounding vs the single SSE rounding).
   (d) A single + - * whose result is only STORED (fstp m32) is
       float-safe (two float operands produce an exact 53-bit
       product/sum/difference; the store rounding is the only effective
       one).
   (e) REPLICATE STORE-ROUNDS: when the original rounds an intermediate
       to float via an m32 store and later consumes the rounded value
       (e.g. the check_placement/incrementWaypoint arg_24 |dy|:
       0x5C94E6/0x5C9658 fst, compared at 0x5C952D/0x5C9688), the
       replacement must keep that value float - writing double there is
       a NEW divergence. Read the operand PRECISION per side before
       writing a comparison.
   (f) (int)/__ftol conversions consume the 53-bit operand: the feeding
       arithmetic must be double, e.g. (int)((double)x - 8.0).
   (g) The project compiles /arch:SSE2 + /fp:fast: float expressions
       emit SSE (24-bit rounding per op), double expressions emit
       double ops (bit-identical to x87 PC53). /fp:fast licenses
       reassociation - keep expression trees small and explicit;
       contractually pinned association requires /fp:precise (an
       owner-level project decision: changes all shipped codegen).
   (h) FLOAT-RETURNING REPLACEMENTS ARE DOUBLE-RETURNING (owner-directed
       2026-11-16, the st0 call-boundary corollary): the original game
       consumes game-float-function returns DIRECTLY off st0 at full
       x87 precision - frequently with NO intermediate store (chains
       like call; fsub range; fsub 0.1; fstp - one rounding at the
       end, or a pure passthrough: call; retn). A float-typed return
       in a replacement forces an fstp m32 at the call boundary - a
       24-bit truncation the original never performed; ULP deltas
       flip downstream gates (the incrementWaypoint desync class).
       ALL float-returning game-function prototypes are
       double-returning in idb_functions.h (86 defs, verified
       2026-11-16); every replacement with a float return declares
       double. float and double both return in st0: the declaration
       change is binary-equivalent for the untouched callee binaries;
       it removes the compiler-inserted rounding in OUR callees and
       callers. Per-site discipline: capture 53-bit where the
       original consumed st0 in a chain; round to float immediately
       (explicit (float)) where the original did fstp m32 - cite the
       fstp address at the cast. IDB RESIDUAL: the vtbl slot
       declarations in idb_types.h still type these slots float
       (getSpeed/getTurnRadius/maximumSpeed/handle_teleport_z_
       correction/calculateFutureVelocity across the runtime vtbls);
       no owned code dispatches them today - any future replacement
       calling one of those slots must request the slot re-typing
       from the owner first (a stale float slot would reintroduce the
       call-boundary rounding).
   Post-write sweep: for every float comparison and every (int)
   conversion in the written function, trace the asm operand - if the
   operand is an x87 stack value with arithmetic upstream, the written
   form must be double; if it is a direct memory load, float is
   bit-safe. Store-and-read diff blindness note: this class is
   invisible to the store diff and the compile gate (check_placement
   desynced with a faithful control flow); only this operand-precision
   trace catches it.
   (i) X87 COMPARE-BRANCH UNORDERED POLARITY (owner-directed
       2026-11-18, after the calculateYawAngle desync - NaN newOF made
       result.z NaN and the C <= took the wrong turn direction,
       +/-pi/2): the x87 idiom "fcomp; fnstsw ax; test ah,41h; jnz"
       (the C0|C3 <= / >= shapes) is UNORDERED-TRUE - NaN takes the
       branch - because unordered sets C0=C2=C3=1. The same holds for
       the C0-only "test ah,1" shapes (the taken set includes
       unordered whenever the jcc fires on C0 alone). MSVC's SSE
       codegen for C's <= / >= / < / > is UNORDERED-FALSE (the IEEE
       predicate), so a literal transcription of those branches
       DIVERGES on NaN inputs. THE FAITHFUL FORMS: for an x87
       C0|C3-taken branch write the NEGATED OPPOSITE, !(x > c) /
       !(x < c) (compiles comiss/comisd + jna/jbe = unordered-taken);
       for a C0-only-taken branch write !(x >= c) / !(x <= c)
       (jb/ja). Verify the emitted jcc at the gate (jna/jbe/jb/ja -
       NOT setcc+boolean folding). POLARITY TABLE: when the x87
       jnz/jz targets the POSITIVE branch (<= / >= taken), the literal
       C form diverges - use the negated form; when it targets the
       NEGATIVE branch (the > / < skip, e.g. maximumSpeed's
       base_speed > 0 cap gate whose jnz leads to the plain-speed
       path), the literal C form (NaN-false -> the skip) already
       matches - keep it. Every owned x87 compare branch is swept
       against this table (the sweep found calculateYawAngle's three
       sites divergent; maximumSpeed/calculateMaximumSpeed's cap gates
       match; moveUnit's fabs >= 0.5 pair and incrementWaypoint/
       checkRange's 1e-7 gates are per-site polarity-checked at their
       decode). MACRO MANDATE (owner-approved 2026-11-18): the
       unordered-inclusive compares are written ONLY via the
       X87_LE_NAN / X87_LT_NAN / X87_GE_NAN / X87_GT_NAN /
       X87_EQ_NAN / X87_NE_ORD macros (cheatdll/x87_nan.h, included
       from stdafx.h); the literal operators are reserved for the
       polarity-table MATCH rows (the x87 jnz/jz targeting the
       negative/skip path). Each macro call still carries its asm
       citation; the /Fa gate check verifies the emitted jcc per
       macro-using function (the expansion must not fold).
       PROBE-VERIFIED COMPLETE TABLE (owner-directed 2026-11-18; a
       compiled-and-EXECUTED probe under the project's real Release
       flags /O2 /arch:SSE2 /fp:fast - and /Od, results identical -
       qNaN vs constant): x <= c FALSE; x < c FALSE; x > c FALSE;
       x >= c FALSE; x == c FALSE; x != c **TRUE** (the ONE literal
       that is unordered-TRUE); !(x > c) TRUE; !(x >= c) TRUE;
       !(x < c) TRUE; !(x <= c) TRUE; double-typed forms and fabsf
       forms identical. RULES DERIVED: (1) every literal ordered
       predicate (<, <=, >, >=, ==) is unordered-FALSE in compiled
       MSVC - NEVER assume an x87 unordered-true idiom survives a
       literal transcription; (2) `!=` is unordered-TRUE - the x87
       "test ah,40h; jnz -> SKIP" gates (equality-with-skip, e.g.
       setForwardVelocity/Acceleration's lazy-create gate) must be
       written as the ORDERED-NONZERO disjunction
       ((v < c) || (v > c)), not `v != c`; (3) x87 branch-FALL-THROUGH
       update idioms ("fcom mem; test ah,1; jz -> discard", e.g. the
       min-scoring updates in precalcDistToTarget/find_evacuate_area)
       fire on unordered - write the negated >= (the score is NaN ->
       the update happens in the original); (4) value-return equality
       (`return a == b`, compiled sete: unordered -> ZF=1 -> 1)
       MATCHES the x87 test ah,40h idiom - safe (missile_move);
       (5) branch equality (`if (a == b)`) is IEEE-false on NaN and
       DIVERGES from the x87 C3-taken set - use the composed form
       (!(x < c) && !(x > c)) when a x87 ah,40h branch is taken-set
       {=, NaN}. PROBE PROTOCOL (mandatory for NaN-form decisions):
       the probe is compiled AND EXECUTED under the project's real
       flags (the vcxproj Release: /O2 /arch:SSE2 /fp:fast + /GL) with
       a runtime-seeded NaN (unfolding-able), both /O2 and /Od; asm
       listings (/Fa) verify the emitted jcc per form. The probe
       source is the reference implementation of this table.
        TEST MASK IMMEDIATE (owner-directed 2026-11-22, the
        checkAcceleration desync class): the x87 compare-branch
        decode requires reading the TEST MASK IMMEDIATE from the
        listing byte - NOT inferring it from the idiom shape. THE
        MASK IS THE PARTITION: `test ah,1` = C0-only = the taken
        set {<, NaN} (the C3/equality flag is IGNORED - the ==
        case takes the opposite branch); `test ah,41h` = C0|C3 =
        the taken set {<=, NaN} (the == case falls the OTHER way).
        A pattern-match on the fcomp+fnstsw+test+jz SHAPE without
        reading the immediate byte produces the WRONG macro
        (X87_LE_NAN vs X87_LT_NAN - the checkAcceleration desync
        class). At /Fa verification the literal-row scan must
        include the JCC FORM at every x87 compare-branch site
        (jbe vs ja vs jz - not just the compare instruction's
        width and the pool constant): the jcc form is the runtime
        proof of the partition.
   (j) WIDEN-BEFORE-OP /Fa SIGNATURE (owner-approved 2026-11-18; the
       /Fa check that caught angle_to_object's second desync class):
       rule (a) is not satisfied by a double-DECLARED variable - the
       written form `double d = floatA - floatB;` compiles under
       /fp:fast to subss/addss/mulss + cvtps2pd AFTERWARD, a float
       rounding the x87 original never performed (~6e-8 relative on
       far-apart game coordinates, where the 53-bit exact difference
       spans > 24 mantissa bits). The faithful x87 fsub/fadd/fmul of
       two m32 floats feeding a 53-bit consumer (atan2/sqrt/cos
       arguments, comparison operands, chains) must emit
       cvtps2pd/cvtps2pd + subsd/addsd/mulsd. Every function's /Fa
       gate check now includes this pattern scan: any ss op whose
       result is cvtps2pd'd afterward and consumed at double is a
       DIVERGENCE - write the operands with explicit (double) casts.
       Owed retroactive sweep: every owned function consuming a
       float-float arithmetic result at 53-bit (incrementWaypoint,
       calculateYawAngle, missile_move's norm chains, the doIntelligent
       MovementUpdate decode; angle_to_object fixed 2026-11-18).
   (k) RECIPROCAL-MULTIPLY /Fa SCAN + THE float_control(precise)
        (k-2) FLOAT-LOCAL SQUARE AUDIT (owner-directed 2026-11-27; the
        distance_to_position desync found via the A/B harness - the raw
        %a rows diverging by exactly ~1 float ULP from the first call):
        a FLOAT local multiplied by itself (`xa * xa` with xa declared
        float) compiles to MULSS - the 24-bit square - even under
        float_control(precise), because the precise bracket widens the
        OPERANDS of +,-,/ but leaves float*float in float. The original's
        x87 `fld m32; fmulp` squares the m32-rounded value at the 53-BIT
        register precision. THE WRITTEN FORM: every squared operand
        carries the explicit (double) cast (`(double)xa * (double)xa` ->
        cvtps2pd + mulsd), matching the register square bit-exactly.
        The /Fa census per function: the mulss count over the squared
        locals must be 0 (the asymmetry check: the mulsd side vs the
        mulss side of the same formula). Origin: `float xa` fed to
        `sqrt(v7*v7 + xa*xa)` - the v7 side (double) was clean, the xa
        side diverged by ~1 float ULP on every call.
       FUNCTION BRACKET (owner-directed 2026-11-18; the /Fa check that
       caught canLinePath's step divisions): under /fp:fast MSVC
       transforms `(double)a / (double)t` into (1.0/t)*a - the
       reciprocal pre-rounded (rounding 1), the product re-rounded
       (rounding 2) - diverging from the original's single-rounding
       fdiv + fstp m32 whenever the reciprocal is inexact. EVERY owned
       function containing a division on precision-relevant operands is
       /Fa-scanned for the reciprocal form (a 1.0-constant + divsd +
       mulsd chain instead of a plain divsd); when the transform
       appears AND the divided value feeds a boundary-sensitive
       consumer (tile truncations, compares, the rule-(e) store-
       rounds), the function is bracketed at file scope:
       #pragma float_control(precise, on, push) before it and
       #pragma float_control(pop) after - pinning the divisions as
       divisions (divsd). The project's first use: canLinePath_new,
       2026-11-18 (the /Fa re-gate showed divsd x2 and
       __libm_sse2_sqrt_precise replacing the inline sqrtsd -
       bit-identical results: IEEE sqrt is correctly-rounded in both,
       the CRT wrapper only adds a negative-input/errno branch
       unreachable for sums-of-squares inputs; first-use performance:
       two direct divsd + one precise-sqrt call per invocation -
       immeasurable at pathing call rates). The /Fa gate check for
       every bracketed function on every re-gate: verify divsd (no
       reciprocal chain). The owed retroactive division sweep:
       incrementWaypoint, findAvoidancePath (pre-write), the
       doIntelligentMovementUpdate decode.
    (l) NO LONG DOUBLE CASTS (owner-directed 2026-12-02, the BD11
        radius-sum round): the long double type is NEVER used as a
        precision pin - under /fp:fast it folds to the identical shrunk
        form (the BD11 radius sums: the (double) AND long-double sources
        both emitted addss + cvttss2si). The mechanism is the rule-(k)
        precise bracket: when the rule-(j) /Fa scan shows a shrunk form
        (an ss-op chain where the source cast demanded pd), bracket the
        function and re-gate (the BD11 explore/unexplore form: the
        bracket turned the fold into cvtps2pd x2 + addsd + cvttsd2si).
- Allocation size verification (hard stop): every operator_new /
  operator_new_internal literal size must be mechanically verified as
  sizeof(allocated type) - recursive struct walk over idb_types.h with
  pack-capped x86 rules (member align = min(natural, pack); struct
  align = max member align, capped; size rounded to struct align).
  A mismatch, or an unverifiable allocation (unresolved embedded types),
  is a HARD STOP: Information Request, no code - keeping the unverified
  literal is not permitted. Runtime-size allocations (arrays sized by
  parameters) are exempt from sizeof but must match the original's
  allocation expression. THE WRITTEN FORM is sizeof(allocated type)
  - a verified literal with a walked-comment justification is still a
  violation (owner ruling 2026-11-18, the addCurrentPath/
  findAvoidancePath allocations); sizeof lets the compiler maintain
  the verification across IDB struct changes.
 - STRUCT-WALKER BRACE RULE (owner-directed 2026-11-27; the S2a
   groundings round - a phantom +4 drift on outline_type/game_mode/prog_
   mode/world that cost three verification rounds before the byte-level
   anchor check (world @0x420, prog_mode @+0x1DC) exposed it): the
   mechanical struct walkers MUST skip the opening brace line of the
   struct - counting it as a member shifts every subsequent offset by
   the pointer size and manufactures phantom drifts that read as IDB
   corruption. The walker validates against the asm-pinned anchors
   BEFORE any conclusion (one known field offset re-derivable from the
   .lst at every walk); a walk that disagrees with a pinned anchor is
   a walker bug, not an IDB defect.
- Structured-I/O size verification (hard stop): every rge_read /
  rge_write / fread / fwrite-style size argument (the 3rd parameter)
  must be written as sizeof(target) - sizeof of the exact destination
  expression, never a numeric literal - so the transferred width is
  mechanically type-checked against the target (single-element arrays
  use the element expression, e.g. arr[0], not the whole-array sizeof).
  Format-driven readers (fscanf) carry widths in the conversion string
  instead - audit every conversion against its target. Value-sized
  transfers (length-prefixed strings) pass the length variable, not a
  size. A width that intentionally differs from the target's sizeof
  (partial-field or deliberate-overwrite transfers) is a DEVIATION and
  follows the deviation protocol (see its bullet below): the literal
  stays, an asm-cited comment goes at the call, and the deviation must
  be presented as a clearly-flagged item in the review artifact -
  target expression, literal width, the sizeof it replaces, and the
  asm evidence - with explicit owner approval obtained BEFORE the code
  is written. Writing a deviation into a file without that approval is
  a gate violation. An unverified width - a bare literal without the
  asm citation and approval, or a sizeof that disagrees with the
  asm-pushed size - is a HARD STOP: Information Request, no code.
- Cross-class base calls (explicit casts required): the flattened
  derived structs are unrelated C++ types - no declared inheritance -
  so a call through a base-class idb constant rejects the implicit
  derived-to-base pointer conversion (MSVC C2664) - for EVERY
  derived-typed argument, not just this_: forwarded pointers such as
  other_object need the same treatment (caught at Action setup, line
  23: the second argument other_object is Action-typed where the
  constant declares Moving-typed). Every cross-class
  base call must carry an explicit C-style cast of each derived-typed
  argument to the constant's parameter pointer type; static_cast would
  reject unrelated types, so the C-style form is required. The rule
  binds EVERY cross-type pointer site, not only call arguments:
  (a) RESULT ASSIGNMENTS and initializations of a base-typed variable
  from a derived-typed value are the same conversion and need the same
  explicit cast (MSVC C2440 - caught at the Animated/Moving factory
  trios' `result = new_master` / runtime-ctor returns, 2026-11-14);
  (b) vtable-slot calls cast the explicit `this` argument to the slot's
  declared first-parameter type, and any argument wider than the base
  type (e.g. a Master_Static_Object* parameter fed from a derived
  this_) exactly like idb-constant calls.
  Compatibility:
  cast only to types whose accessed fields lie within the real
  object's layout prefix - each flattened struct mirrors its base
  prefix exactly (walker-calibrated), so a derived-to-ancestor cast is
  layout-safe for the ancestor's fields. Deeper casts (base ->
  derived, or sideways) require the access-offset proof per the
  base-pointer rule. Floating literals beyond the type range (e.g.
  3.4028235e38 > FLT_MAX) are rejected by MSVC (C2177) - use FLT_MAX
  or an exactly-representable literal.
- VIRTUAL-DISPATCH FIDELITY (owner-directed 2026-11-19): when the asm
   dispatches a call through a vtable slot (the vfptr load + `call
   dword ptr [reg+disp]` shape), the replacement MUST use the NAMED
   VIRTUAL DISPATCH `obj->vfptr->member(args)` through the matching
   Vtbl struct member - NEVER a direct call to the idb-constant
   function or to the `_new` replacement at that site. The
   hook-routing ruling's "calling through an idb constant is
   behaviorally identical" applies ONLY where the original asm itself
   calls the constant directly (the base-class-call case in derived
   replacements); a virtual site written as a direct call hard-codes
   one implementation where the original resolved dynamically (a
   derived override - present or future - would be bypassed) and the
   /Fa record desyncs from the original's dispatch shape. The member
   must be the struct member whose line-arithmetic index (member line
   - first-member line) equals the slot index; the /Fa gate check
   verifies the emitted offset ([reg+slot_offset]) per function.
   Converting a virtual site to a direct call is a gate violation.
   (Origin case: the passableTile2 probe sites in canLinePath /
   canLinePath2 / firstTileAlongLine - the direct idb-constant calls
   converted to the named dispatch, 2026-11-19.)
- CAST-FORM VTABLE DISPATCH FORBIDDEN (owner-directed 2026-11-19):
   NEVER call a vtbl member through a function-pointer cast of the
   member pointer - the IDA .c rendering's
   `((ret (__thiscall *)(T *, args...))obj->vfptr->member)(...)` form -
   even when it compiles and the /Fa shows the right slot offset. If
   the member's declaration does not match the call shape the asm
   shows (argument count/types), the member naming is WRONG: that is a
   type-definition suspicion - HARD STOP, Information Request, the
   owner corrects the IDB and regenerates, and the decode/conversion
   restarts from the regenerated files. (Origin case: the displaced
   passableTile/passableTile2 vtbl member naming in all ten runtime
   Vtbl structs - the cast-form interim was probed, emitted the right
   offset, and REJECTED; the owner's IDB correction restored the clean
   named form.)
- CRT calls via *_internal wrappers (hard stop for bare CRT): the
  common.h/cpp wrapper family (malloc/calloc/operator_new/operator_
  delete/free/read/write/fopen/fscanf/fread/fwrite/fgets_internal/
  rand_internal...)
  routes CRT through the GAME's runtime - required because game code
  frees what replacements allocate (heap pairing; e.g. the Combat
  destructor frees the Armor/Weapon tables with the game's _free) and
  because FILE* handles carry the game's stdio state. Bare calloc/
  fscanf/malloc/free calls in replacements are violations. memcpy is
  the documented exception: no _internal wrapper exists and a copy is
  heap-neutral (safe on game-heap memory). rand calls use rand_internal
  (common.h:154, bound to the game's binary rand 0x00632BDD - the game's
  CRT state; the DLL CRT rand would desync); the RAND_MAX bound is
  written as the consts.h RAND_MAX_INTERNAL define - never the bare
  32767 / 0x7FFF literal (owner-directed 2026-11-23; the owned-tree
  sweep is mandatory whenever the idiom appears). Post-write sweep: bare
  calloc(/fscanf(/malloc(/free( must be 0.
- base_game double-pointer deref: the base_game global is declared
  RGE_Base_Game** const (common.cpp:7); IDB types it TRIBE_Game*. The
  canonical access form is (*base_game)->field - a bare
  base_game->field is a double-pointer bug (reads the pointer-slot
  region of the Game struct as if it were the Game pointer). Verified
  ground: (*base_game)->world @0x420, world->map @0x34, world->tasks
  @0x18C. Post-write sweep: grep for base_game-> not preceded by *)
  (lookbehind `(?<!\*\))base_game->`) - any hit is a violation.
- .C-GLOBAL TRANSCRIPTION = THE POINTER-LEVEL RE-DERIVATION (owner-directed
   2026-12-05, the Update_Unit_Info corruption class): IDA renders .c
   global accesses BY VALUE - `glob[idx]` in the .c means "load the slot,
   then index the array it points at" (the two-load form). The project's
   pointer-to-slot bindings (`T*** const glob = (T***)ADDR`) make the
   SAME text compile to indexing the SLOT REGION (`[ADDR + idx*scale]`) -
   a different address with the identical (offset,width) multiset,
   invisible to the width diff (the base-blindness family). THE RULE:
   every .c global access is re-derived against the binding's POINTER
   LEVEL before transcription - count the loads in the .lst chain and
   write the matching deref depth (`(*glob)[idx]`); a binding declared
   one star short scales the deref wrong even with the deref written
   (sizeof(T) vs 4). The /Fa census: the holder load must be followed by
   the deref load(s) before any scaled index (the base-identity check
   below). Origin: Update_Unit_Info's `VIS_UNIT_objects[Obj_Id]`
   (battlegrounds_x2.c:448606) transcribed verbatim -> indexed the .data
   globals block (id 0 = the array base, 1 = the manager slot, 2 =
   unified_map_offsets) and back-patched through garbage - the
   hook-alone memory corruption three static passes missed.
- Numeric conversion verification: every hex-to-decimal (and reverse)
  conversion cited in output or ledger must be recomputed mechanically
  before use - an arithmetic slip here can manufacture phantom blockers
  or hide real ones. Prefer scripted conversion over mental arithmetic
  for any constant that gates a decision.
- Pointer arithmetic elimination (hard stop): `pointer += constant`,
  `pointer -= constant`, and `pointer + constant` expressions in the
  decompilation must be converted to indexed array access, with every
  byte offset verified against the element size and the containing
  struct layout. `pointer += constant` statements must never appear in
  output code. This binds the replacement code too: output must not
  introduce walked pointers - no `++p` / `p += n` / saved-and-
  incremented pointer variables; all array iteration is by index over
  the verified element type (`arr[index]`). An offset that cannot be
  verified against the layout is a hard stop: Information Request, no
  code. Post-write verification includes a pointer-walk pattern check
  (increments and constant-arithmetic on pointer variables) alongside
  the defs/refs count.
- Deviation presentation protocol: whenever a reconstruction must
  deviate from a mechanical form this template mandates (sizeof widths,
  indexed access, faithful operator order, any literal the rules would
  otherwise rewrite), the deviation is not an implementation detail -
  it is a review item. Present each deviation explicitly in the review
  artifact: what the mechanical form would be, what the binary actually
  does, the asm evidence, and why the deviation is required. Explicit
  owner approval must be obtained before the deviating code is written.
  Silent deviations - however well-commented in the code - are gate
  violations.
   Owner clarification 2026-11-15 (dopple ctor_read 4-byte span round):
   decode-record flags and batch-level write orders do NOT constitute
   that approval - every deviation needs explicit per-item owner sign-off
   in the conversation, even when pre-flagged in a decode record; future
   discrepancies are presented and approved individually, never by
   inheritance.
   OWNER DIRECTIVE 2026-11-27 (the save_new width-literal round): A BATCH
   APPROVAL IS NOT A DEVIATION APPROVAL. Every deviation from a mandated
   mechanical form (a literal width where sizeof is ruled, a restructure,
   a binding, a cast the rules would forbid) is presented as a NUMBERED
   APPROVAL ITEM AT THE HEAD OF THE BATCH PRESENTATION - never folded
   into the batch body as a table, a code comment, or an aside. The
   presenter bears the burden even when the owner misses the item: the
   batch write proceeds ONLY on the per-item sign-off, and a blanket
   "approve" covers the batch bodies alone. Folding a deviation into
   batch content and shipping it under the batch approval is a gate
   violation. When in doubt whether a choice is a deviation, present it
   as an item.
   OWNER DIRECTIVE 2026-11-27 (the S7 scope clarification - amends the
   paragraph above): the numbered-item gate exists to catch PROTOCOL
   VIOLATIONS, not to tax choices the rules expressly permit. THE TEST:
   blanket approval must never constitute approval of something done in
   violation of the protocol. A choice that VIOLATES a mandated form (a
   literal width where sizeof is ruled, a forbidden cast, a restructure
   the equivalence rules do not cover, a rule bypassed) = a numbered
   item - it is the confession mechanism. A choice the rules PERMIT (the
   inlined-function fold, the redundant-guard collapse, the pure-call
   hoist, the mandated bake disposition, the mandated precise bracket,
   a readability restructure with the documented equivalence proof) is
   NOT an approval item: it ships under the batch approval, documented
   where the rules require it (the RESTRUCTURE comment + the review
   artifact listing). Never manufacture per-item gates for compliant
   work; never bury a violation in the batch body. The presenter's
   burden is unchanged: do not violate the protocol, and number
   everything that would need forgiveness if seen after the fact.
- Base-pointer derived-field correction (the v6[1].field pattern): IDA
  pseudocode that indexes a base-typed pointer (v6[N].field) is its
  rendering of an access to a field of a DERIVED class - IDA lacks the
  class hierarchy and falls back to stepping the pointer by the base
  size. Never transcribe the expression literally (it computes
  v6 + N*sizeof(base) + offsetof(field), an address in the derived
  extension region the base type cannot name). Instead: compute the
  target byte offset (N * sizeof(base) + offsetof(field within the
  base)), locate the matching field in the derived struct via the
  mechanical walker over idb_types.h, and rewrite the access as that
  named field. Present the mapping (original pseudocode expression ->
  byte offset -> derived field name) in the review artifact. If the
  offset cannot be matched to a named field of a known derived struct
  at the right width - i.e., no sane expression can be deduced - it is
  a HARD STOP: Information Request, no code. Do not guess names the
  walker does not confirm, and do not accept a field on semantic
  plausibility alone. When the correction chain is non-trivial
  (multiple interacting mis-typed expressions), prefer the re-typed
  pseudocode request (see its rule) over manual rewriting.
- Re-typed pseudocode requests: IDA recalibrates pseudocode well when
  variable types are set manually. When a case is tricky - ambiguous
  base-pointer corrections, interacting mis-typed variables, artifact
  chains (param slots reused as unrelated locals, pointers typed as
  integers driving arithmetic, byte fields indexed with word reads) -
  do not fight the rendering: issue an Information Request asking the
  owner for an updated pseudocode dump, stating the suspicions
  concretely: which variables are incorrectly typed, their current IDA
  types, and the deduced real types, each with its evidence. Prefer
  this over manual reinterpretation whenever the manual chain runs
  longer than a couple of steps or its result gates a semantic
  decision. A manual reinterpretation may still be used when it is
  short, mechanical, and walker-confirmed - it must be presented in
  the review artifact either way.
- DIAGNOSTIC LOGGER PROCESS (owner-directed 2026-11-18, after the
   calculateYawAngle A/B harness): on owner request, ANY owned function
   gets the A/B harness - three pieces, appended to the class file:
   (1) THE ORIG TRAMPOLINE: `__declspec(naked) <rettype> __fastcall
   <Class>__<method>_orig(...same params...)` - read the original's
   prologue from the .lst, REPLAY in inline asm enough instructions to
   pass the 5-byte setHook E9 (adjust every [esp+X] operand for the
   trampoline's own frame: the trampoline is entered via a CALL, so its
   esp = the original's entry esp - 4 - the trampoline's own pushes;
   the replayed instructions' stack reads must resolve to the SAME
   slots the original's did), then `mov eax, <original entry + replayed
   length>; jmp eax` (enter PAST the E9 - calling the hooked entry
   would recurse). Verified exemplar: RGE_Moving_Object__calculateYaw
   Angle_orig (replays sub esp,0Ch / push ebx / mov ebx,[esp+18h]=newOF,
   enters 0x4A6358). (2) THE LOGGER WRAPPER:
   `<rettype> __fastcall <Class>__<method>_logger(...)` - sprintf the
   inputs, call _orig, sprintf the outputs + the updated out-params,
   append to val_log.txt ("at" mode, lazy fopen, one handle per
   session). (3) THE INSTALLER SWAP: setHook(<addr>, _logger) - the
   _new stays compiled but unhooked; flipping the line back restores
   the fix. THE CRT NOTE: the logger's bare sprintf/fopen/fputs are
   the APPROVED DIAGNOSTIC EXCEPTION to the CRT-wrapper rule
   (owner-supervised, removed before final ship). VERIFICATION: the
   trampoline's replayed instructions must cover EVERY byte the E9
   overwrote; the register/stack lifecycle must balance (the exemplar's
   retn 10h pops the logger's arg block and returns to the logger).
   A/B OUTPUT: run both the hooked build and the unhooked build, diff
   val_log.txt - the first diverging value names the exact stage.
   THE LOGGER RECOVERY RULE (owner-directed 2026-11-24, after the
   RGE_Static_Object::update harness was written from scratch in a
   poor-performing shape - multi-line pre/post dumps, %.9g bit
   formats, pointer fields, a per-line flush - and the loggers called
   the _new replacement instead of the _orig trampoline, which would
   have made the A/B diff vacuous): BEFORE writing any new logger,
   RECOVER the established harness shape from the history - commit
   2fc06f1 (RGE_Moving_Object.cpp: the getMaximumYawPerSecondMoving_
   logger / RGE_Moving_Object__calculateYawAngle_orig exemplar,
   git show 2fc06f1:cheatdll/src/engine/object/RGE_Moving_Object.cpp):
   ONE incrementally-built line per call (sprintf(b, inputs...) ->
   the traced call -> sprintf(b + strlen(b), the outputs + the
   result + the trailing newline)), %f floats, NAMED field keys -
   inputs/outputs only, never a field dump and never pointers - a
   static file handle lazy-opened on val_log.txt ("at", fputs, no
   flusher), the naked _orig trampoline with the byte-exact replay,
   the traced side flipped via ONE switch (a #ifndef-guarded #define,
   e.g. RSO_UPDATE_LOG_NEW) so the installer stays on the logger for
   both runs. A new logger shape is a review item, not a default.
   THE ESCALATION LADDER + THE MULTI-TRACE PAIRED CAPTURE (owner-directed
   2026-11-20, from the updateMovement hunt): when the val_log diff
   localizes a stage but the stage has multiple internal decisions,
   escalate INWARD - hook the functions the stage calls (the pathfinder
   loggers: the args, the return, the resulting rPath content) and the
   world-object lifecycle (createPath/destroyPath2/path-resolve with the
   resulting BPath characteristics). ALL TRACE PAIRS (val + arm +
   lifecycle + pathfinder) diff line-by-line; the first divergent line
   names the call. A matched OUTCOME does not prove a matched internal
   call history (stateful callees - the tile/low-level pathfinders -
   evolve per call), so the stateful callees' own logs are the evidence.
   THE TRAMPOLINE BYTE-BOUNDARY LESSON (0x4BCDA8-vs-0x4BCDA7): the jump
   target = the entry + THE REPLAYED BYTE LENGTH derived from the .lst
   INSTRUCTION BOUNDARIES - an eyeballed instruction count is not a byte
   count (mov eax,[esp+10h] is 4 bytes, not 5); a one-byte slip
   mid-prologue resumes execution INSIDE a broken instruction and
   corrupts the call. Verify the emitted replay + the jump address in the
   /Fa. THE FASTCALL LIVENESS RULE: the jump-address register must be
   DEAD at the jump target - if the convention puts a live arg in edx
   (findLowLevelPath's start), use the esp-neutral push/ret pair instead
   of mov edx/jmp. THE SHIP REMOVAL: at ship, delete the harness pieces
   and hook the replacement directly (the updateMovement precedent);
   re-run the suite once on the ship build - only the observer I/O
   differs, but the project standard is one confirming pass.
   THE CONVERSION-ERA FLIP MODEL (owner-directed 2026-11-28, the
   C++-ABI class conversion; the full model in DECOMP_CPP_MIGRATION.md
   section 14): the setHook-target flip is valid ONLY while the class
   is C-style. Once a class converts, the flip moves INTO the member
   bodies: the setHook targets are FIXED (one stable qualified-call
   trampoline per hooked address), each member body opens with the leg
   check (g_orig<Class> || g_orig<Class><Method>) -> the per-method
   _orig replay+jmp form. REASON (measured in the PoC analysis): the
   converted class creates hook-bypassing paths - our emitted vftable's
   dispatches and the qualified internal calls - that the installer
   flip cannot rewire; the installer flip would leave those on the new
   implementation and void the A/B attribution (a mixed call graph).
   Both the direct-call paths (the idb constants, the game vftables ->
   E9 -> the trampolines) and the virtual-dispatch paths (our vftable
   -> the members; the ORIG leg's internal virtual dispatches re-enter
   the members) funnel through the members, so the member flip covers
   every path and the legs stay atomic. THE TWO-LEVEL HIERARCHY: the
   class global for the coarse legs, the per-method globals added ON
   DEMAND during a hunt (all previous desyncs were found with
   per-method switches - the per-method apparatus is never pre-built);
   the globals are startup constants fixed before any installer runs
   (the bake gating depends on it); the ship removal per the standing
   protocol.
   THE TRAMPOLINE CONSTRUCTION PROCEDURE (owner-directed 2026-11-28;
   the mandatory form for every _orig/replay trampoline, closing the
   two recurring mistake classes - the insufficient replay and the
   register trash. The scattered incident lessons below remain the
   record; THIS is the construction form):
   THE REPLAY SET (mistake 1 - structurally impossible by
   construction): the replay span is DERIVED FROM THE .LST, never from
   encoding tables, never eyeballed, never computed from instruction
   encodings. Walk the .lst instruction lines from the entry address;
   each line's byte length = THE NEXT LINE'S ADDRESS minus the line's
   own address (the .lst states the boundaries). The replayed set =
   the minimal instruction prefix whose accumulated END is >= entry+5
   (the E9 patch covers exactly [entry, entry+5); an instruction
   STARTING below entry+5 and straddling it is replayed IN FULL).
   THE RESUME ADDRESS = the first .lst instruction boundary at or
   after entry+5, taken VERBATIM from the listing - never computed as
   entry + replayed_length. THE CONSISTENCY CHECK: the walk's
   accumulated end and the resume boundary must be the same address;
   if they are not, the walk is wrong - stop and re-derive. The
   resume address must exist in the .lst as an instruction start.
   THE REPLAY BYTES are the original bytes [entry, resume), verified
   against the raw binary (the PE-walk script) before use - the .lst
   renders are previews.
   THE RESUME TRANSFER (mistake 2 - eliminated by idiom): the jump to
   the original body is ALWAYS the esp-neutral, register-neutral,
   flag-neutral pair:
       push imm32      ; the resume address
       ret
   No mov reg / jmp reg forms (the mov clobbers a live register - the
   EAX-held-wpIndex and the EDX-first-arg incidents); no register-held
   jump targets at all; push/ret touches no register and no flag, and
   reaches any target unconditionally.
   THE REPLAYED INSTRUCTIONS are copied VERBATIM in their original
   order (including mid-prologue register setups like the ebx=0
   idiom); the trampoline's own code never interleaves them and never
   writes a register the original body reads. Any [esp+X] operand in
   the replayed instructions is re-based for the trampoline's own
   frame (each form's adjustment derived once, /Fa-verified per the
   M6b lesson).
   THE /Fa VERIFICATION (mandatory per form): the emitted replay =
   step 1's instruction list byte-for-byte; the transfer = push/ret to
   step 2's address; every re-based [esp+X] operand matches the frame
   arithmetic.
   THE CONVERSION-ERA FORM: the _orig trampolines are CALLED FROM the
   member bodies (the flip lives in the members - see
   DECOMP_CPP_MIGRATION.md section 14), taking (this_, args...)
   explicitly; their replayed-prologue esp adjustments are derived for
   that calling depth (the logger-calls-_orig precedent).
- SEMANTIC COMMENT HEADER (owner-directed 2026-11-17, style per
   check_placement_new / alignment_new / get_string_id_new): every
   replacement's decode comment OPENS with a short semantic summary -
   what the function DOES in gameplay terms (its role, then the
   narrative: what is read, what is decided, what side effects land) -
   before the address-by-address decode mechanics. The semantic
   paragraph justifies identifier choices and comments; the asm
   citations remain the grounding. COMMENT PLACEMENT (owner-directed
   2026-11-18): SEMANTIC comments go ABOVE the code they explain, in
   natural statement groups separated by blank lines; the asm CITATIONS
   trail on the statement lines (the "// asm 0x..." form) - never the
   reverse, and never a semantic novel appended after a statement.
   Retrofits: batches written before
   this rule carry the semantic headers too (comment-only edits,
   re-gated).
- Do not "improve" the algorithm. Faithful reconstruction, not refactoring.
- Residual judgment calls that are legal under the gate (naming choices,
  comment placement, whether an equivalence is trivial) are marked
  `// ??? <reason>` and listed in the output - but these must never touch
  semantics.
- Post-write verification: after every batch write, re-scan the written
  file - every installer reference must resolve to a definition in the
  same file, and vice versa; report the counts. Also re-run the
  pointer-walk pattern check (type-checked: pointer-typed increments are
  violations, int loop counters are fine), the redundant-guard scan (see
  their rules), and the return-type inventory sweep - every
  replacement's declared return compared against its idb prototype's
  return (setups = int, ctors = the owning class pointer, destructors =
  void, make_new_obj = RGE_Static_Object*, make_new_master =
  RGE_Master_Static_Object*) - and report the results. Also re-run the
  cross-class cast sweep (every base-class call carries an explicit
  cast) - re-run it after EVERY batch insert, including destructor
  batches (the Animated destructor insertion postdated the original
  cast sweep and shipped one uncased base call, caught by the owner).
  For constructor replacements: the structural audit - each ctor
  carries its class vfptr store, the do_setup guard, and the do_setup
  body sequenced after the guard (script: per-ctor body extraction +
  membership checks; a first-version probe that searched 'setup'
  matched the guard's own 'do_setup' substring - probe after the
  guard text). A WRITTEN ledger
  status may only be recorded after this check passes.
- Compile gate (hard requirement): after every batch write, each
   touched translation unit must pass a syntax-only compile (vcvars +
   `cl /c /std:c++17`, 0 errors) before the WRITTEN status is recorded
   THE CONCRETE INVOCATION (owner-directed 2026-11-18 - the practiced
   form, reproduce exactly; AMENDED 2026-11-28 - /GR- and the real
   include root): cmd /c '"<VS>\VC\Auxiliary\Build\
   vcvarsall.bat" x86 -vcvars_ver=14.16 && cl /c /nologo /std:c++17
   /O2 /GR- /arch:SSE2 /fp:fast /EHsc /DWIN32 /D_CRT_SECURE_NO_WARNINGS
   /DEFPATCH_CURRENT_CONFIG=Release /DNDEBUG /D_WINDOWS /D_USRDLL
   /DCHEATDLL_EXPORTS /I"<repo>\DoctorDumpSDK\include" /I"C:\Users\Vasya\source\libs\zlib" /I"C:\Users\Vasya\source\libs\CImg" /I"C:\Users\Vasya\source\libs\zlib\contrib\minizip" /I"<repo>\cheatdll" /Fa<temp>\<TU>.asm
   /Fo<temp>\<TU>.obj <TU>.cpp' (<VS> = the vswhere-located install;
   -vcvars_ver=14.16 = the project's v141_xp toolset; non-/GL per the
   known LTG gap; the "%Cpp libs%" env var expands to
   C:\Users\Vasya\source\libs - THE LITERAL PLACEHOLDER FORM IS A BUG:
   read as a real path it silently C1083-masked seven+ TUs at the
   conversion gate (2026-11-28); /GR- = the RTTI off - THE LAYOUT GATE:
   with /GR the emitted vftable carries the ??_R4 COL at the head and
   the slot layout shifts - the conversion vtable gate structurally
   fails; the vcxproj sets RuntimeTypeInfo=false in all four configs
   to match). The /Fa
   listing is NOT optional: it feeds the rule-(j) widen-before-op
   check, the X87 macro /Fa gate check, the dd-constant pool check
   (rule C), the vtbl slot-offset verification, and the reciprocal-
   form scan (rule (k)) - and THE SWITCH-TABLE BYTE COMPARISON
   (owner-directed 2026-11-25, the RGE_Action_Enter__update_new desync
   class): every switch-bearing replacement's emitted case-indirection
   table ($LNxx: DB ...) is diffed BYTE-FOR-BYTE against the original's
   byte_XXXX table - a mislabeled case arm compiles 0-errors with every
   arm body correct while the dispatch partition itself is inverted
   (the enter-driver arm ran for the wrong state; the emitted table
   must equal the original's byte table exactly).
   - THE LINK GATE (owner-directed 2026-11-28, the conversion commit):
   the /c-only compile STRUCTURALLY CANNOT see the unresolved-external
   class - three real defects passed every per-TU compile and surfaced
   only at link: (1) the vtable referencing a member with no
   definition (the naked debug slot emitted `EXTRN ?debug@...:PROC`
   while the definition was missing), (2) the four ICF-fold virtuals
   declared in the header with no bodies (the folded procs the game
   never had as separate functions), (3) the operator-delete tripwire
   referenced by the compiler-generated scalar-deleting-destructor
   COMDAT. THE MANDATORY FORM: after the per-TU compile gate, BUILD
   THE REAL PROJECT CONFIGURATION (msbuild cheatdll.sln
   /p:Configuration=Release /p:Platform=Win32) - the link resolves
   every EXTRN against the real CRT/GDI/lib set (the ad-hoc
   link-with-partial-libs drowns the signal in CRT noise). A LNK2019
   from the class TU = a stop-and-fix before the WRITTEN status.
   - the defs/refs sweep does not catch type errors (the Animated/
   Moving factory trios shipped 7 latent C2664/C2440 sites on
   2026-11-14, caught by the gate).
- BRACE-DEPTH STAGE WALK (mandatory for restructured bodies, owner-
   directed 2026-11-20): after any multi-stage rewrite, mechanically walk
   the brace depth from the function open through the end and assert the
   depth at EVERY stage boundary comment (the dispatch loop body, each
   sequential stage, each nested arm). "0 errors" proves the braces
   BALANCE, not that they close the right blocks - a missing stage close
   silently nests the following stage inside the previous one's gate (the
   walk arm compiled inside the state-2 stage: state-3 units skipped the
   walk, the loop spun to the tries guard, ret=0 - caught only by the
   replay).
- POINTER-TO-SLOT GLOBAL DEREF SWEEP (mandatory, owner-directed
   2026-11-20): globals declared as pointer-to-slot (int*
   numberObSystemCollisions etc.) must be DEREFERENCED in every guard and
   condition - a bare pointer compare (`ptr <= 0` / `!ptr`) never fires
   and silently disables the branch (the OB-pass guard ran the collision
   loop once over the stale obSystemCollisions[0] on every zero-count
   query - the phantom fresh-blocker successor swap). Sweep: grep the
   global bare inside a condition; every hit is a stop-and-fix.
- /Fa OFFSETS ARE DECIMAL in MSVC listings ([ecx+1056] = +0x420,
   [eax+780] = +0x30C; small offsets render without any suffix): the
   vtbl-slot and struct-offset verifications must convert before
   comparing.
- THE MASK-FOLD DOCUMENTATION (the C1/C2 class, owner-directed
   2026-11-20): where the asm narrows a raw return (and eax, 0FFh at
   0x49D3BF / 0x49D8CA) and the idb prototype's narrow return (u8/bool)
   already reads AL, the source-level mask compiles as a FOLDED NO-OP -
   cite the asm address, state the equivalence (the AL read IS the mask's
   result: and eax,0FFh keeps exactly bits 0-7), and do not force
   machinery to make the mask literally appear in the listing.
- Store-and-read diff (mandatory for construction/teardown and store-heavy
   replacements): after drafting and again post-write, mechanically
   enumerate every memory store in the asm range - `mov [reg+disp]`
   forms with object-pointer bases (esi/edi in these frames),
   excluding [esp] locals - and extract each target offset and width.
   Diff against the written function's field-write set (field name ->
   offset via the struct; dword fields cover 4 bytes, byte fields 1).
   Every asm store must have a written counterpart covering the same
   bytes, and every written store must trace to an asm store or a
   cited bake-in (patch dword-stores count at their dword width).
   EVERY READ OFFSET ON OBJECT-POINTER BASES (fld/cmp/mov reads like
   `[eax+44h]`) must be mapped to its census-verified field name and
   the mapping cited - a read whose offset-vs-name mapping cannot be
   cited from the census is a stop-and-fix before the write. (Shipped
   lesson: the runtime destructor's `[master+44h]` read was labeled
   `hp` instead of `radius_z` - a hex/decimal census slip that four
   reviews confirmed via a plausible narrative and that caused a
   shipped desync.) Report the diff table. Rationale: the runtime
   Static ctor batch shipped with a dropped `mov [esi+8Ch], al`
   (mROOAlreadyCalled) despite a full-asm pass - the writeData patch
   store interleaving with original stores anchored attention on the
   patch region, and the following original store fell out of the
   transcription. Manual reading is insufficient; this diff is
   scripted.
   - STORE-AND-READ WIDTH VERIFICATION (owner-directed 2026-11-28;
     the Gather update_new desync — the invented __int16 locals for
     the int-typed targetID/target2ID fields produced 16-bit loads
     where the original reads 32-bit dwords; the offset-multiset
     diff keyed on offsets only and missed the width mismatch
     entirely). The store-and-read diff MUST verify the access
     WIDTH per reference, not just the offset: extract (offset,
     width) PAIRS from both the .lst original and the /Fa compiled
     emission and diff the multisets keyed on the PAIR — a width
     mismatch at a matching offset = the desync (the offset match
     masks it). The offset-only multiset is NECESSARY BUT NOT
     SUFFICIENT. THE SOURCE-LEVEL RULE: intermediate locals must
     carry the idb field's declared type exactly — never truncate
     a field to a narrower local (the idb struct line IS the type
     authority; the 15.7 amendment in DECOMP_CPP_MIGRATION.md
     extends this to the type-identity asserts; this rule covers
     the pre-assert transcription). The mechanical script:
     src/tools/store_read_width_diff.ps1 — RUN IT ON EVERY BATCH
      (owner-directed 2026-11-30; it was NEVER able to fail before
      2026-11-30 — the diff counters incremented a dead variable, so
      every prior "width-verified pass" printed vacuously). The
      2026-11-30 semantics: the verdict classes CRITICAL (the same
      offset at different widths = the truncation class), SUSPICIOUS
      (the offset on ONE side only = the wrong-field class — the
      canAttackUnit ObjectDeleteLock@15 vs TileObject_Count@13
      signature), benign-CSE (the count delta at a matching
      (offset,width) — the pure-load dedup class, not a divergence);
      exit 1 on CRITICAL/SUSPICIOUS only. Usage: -Lst <lst> -LstStart
      <line> -LstEnd <line> -AsmNew <compiled.fa> -AsmOrig
      <baseline.fa> -Proc <name> (the .lst auto-finds the proc by
      name when the range is omitted). Validated 2026-11-30: the
      synthesized canAttackUnit +15 signature → SUSPICIOUS ×2
      exit 1; the fixed tree → PASS (benign-CSE 2 = the world_x/y
      fld-twice CSE); the Gather update_new fold → PASS (benign-CSE
      14, the .lst-vs-/Fa merge/duplication counts enumerated per
      offset).
    - STREAM WIDTH VERIFICATION (owner-directed 2026-11-30; the
      init_ai desync — TRIBE_Combat_Object__setup_read_new's scratch
      local declared u8 where the original reads 4 bytes: the
      sizeof-form width rule faithfully preserved the wrong
      DECLARATION, so the read consumed 1 byte per object = the
      3-byte-per-object stream shift = the save-load issue). The
      rge_read/rge_write transfer widths are CALL ARGUMENTS —
      invisible to the memory-operand (offset,width) diff above.
      THE SCRIPT: src/tools/stream_width_diff.ps1 — extracts the
      ordered (call#, type, size) sequence from the .lst original
      (the `push N ; size` immediates) and the compiled /Fa (the
      folded `mov reg, <imm> ; <addr>H` loads: rge_read = 0x4D5550,
      rge_write = 0x4D5790 per common.h/cpp) and diffs element-wise.
      Usage: -Lst <lst> -LstStart <line> -LstEnd <line> -FaNew
      <compiled.fa> -Proc <name>. RUN IT on every batch that touches
      a save/load-side function (any body with rge_read/rge_write
      calls: the setup_read/save/ctor_read families and the
      loaders). Validated 2026-11-30: the setup_read pair → 20/20
      calls PASS; the synthesized push-1 signature → `MISMATCH at
      call 10: lst=4 fa=1` exit 1 — the exact shipped bug, caught
      at the exact call index.
   - THE BASE-IDENTITY / LOAD-CHAIN CHECK (owner-directed 2026-12-05;
     the second base-blind desync - unload_object's tasks source and
     Update_Unit_Info's registry slot): the (offset,width) multiset is
     keyed WITHOUT the base - a wrong BASE OBJECT or a missing pointer
     DEREFERENCE reads the same keys. The census adds the load-chain
     check per /Fa site: every access through a global-holder binding
     or a re-loaded base must show the .lst's chain DEPTH (the holder
     load -> the deref load(s) -> the scaled index). A scaled index
     reached with one load fewer = the missing-deref class
     (Update_Unit_Info's restored `mov eax,[eax]` between the holder
     load and the [eax+ecx*4]); a base re-load present in the .lst and
     absent in the /Fa = the wrong-base class (unload_object's
     0x556D3F [esi+14h]-unit-master vs [edi+14h]-target-master).
     Mechanically checked in the /Fa quote of every global-access and
     two-base site; the scripted sweep rides the store_read backlog.
   - INTERLEAVED CALL-STORE-CALL ENUMERATION (owner-directed 2026-11-27;
     the set_sleep_flag_new crash - the store dropped between the
     removeObject/addObject re-registration pair, the object re-registered
     awake while its own sleep_flag stayed set -> the later crash): the
     diff must ENUMERATE THE ASM STORES BETWEEN CALL PAIRS - the
     interleaved `mov [reg+disp]` sites sandwiched between two call
     instructions are where transcription drops happen (the call anchors
     attention on the call pair; the store between them falls out). The
     per-function diff table lists every store WITH its position relative
     to the calls (before/between/after); a call-pair span with an asm
     store but no written counterpart = a stop-and-fix before the write.
     Origin: the re-registration arm `call removeObject; mov [esi+59h],0;
     call addObject` - the write transcribed both calls, dropped the
     store.
 - MULTI-JCC COMPOUND CONDITIONS (the logic-operator rule, owner-directed
   2026-11-25 after the Gather dedup-loop desync - the SECOND uncaught
   logic-operator transcription error, both invisible to every prior
   gate): when the asm encodes a branch or a loop exit as MULTIPLE
   conditional jumps sharing one target, each jump is an INDEPENDENT
   OR-term of that target's condition (the branch fires when its own
   comparison fires). The written compound is derived by the explicit
   De Morgan transformation of the CONTINUATION condition - never by
   intuition, never by the "plausible merge" of the two tests. THE
   CONNECTIVE FOLLOWS THE JUMP TARGET: the jumps to the same EXIT or
   break = exit when `c1 || c2`; the jumps to the same CONTINUE/SKIP =
   the proceed `!c1 && !c2` (the membership-test form); mixed targets =
   the separate arms, never a compound. MANDATORY PER-SITE ARTIFACT:
   the 2^N-row truth table (N = the jumps) mapping every operand
   combination to the asm's taken/fall-through path AND the written
   form's branch - the mismatch is a stop-and-fix BEFORE the write
   (the Gather case: `jnz exit` after cmp new_x/lastStopX + `jnz exit`
   after cmp new_y/lastStopY = exit when EITHER differs; the written
   `!= && !=` break kept redrawing while one coordinate matched,
   consuming +2 rand draws per extra iteration, shifting the global
   rand stream and desyncing every downstream consumer). POST-WRITE:
   the truth table re-verified against the /Fa emission (the jcc
   targets per term). The spread-block class note: the SAME two-jnz
   shape appears as the loop CONTINUATION guard elsewhere - the target
   check is what decides the connective, never the surface similarity
   to a previously verified compound.
   - BAKED SIDE-CALL T** ARGUMENTS (owner-directed 2026-11-27; the
     explore_terrain_new game-state corruption): a baked side-call's T**
     out-slot argument carries the ORIGINAL'S slot address (the value the
     stub pushed from its own arg area) - never the address of the
     replacement's local holding the same value: the &local form redirects
     the callee's out-write into a dead local AND hands the written object
     to the downstream game consumer in place of the real record. The /Fa
     check: the argument push must carry the original's slot lea
     ([esi+144] = &ei in the origin case), not _local$.
- Exit-path inventory (mandatory from 2026-11-16, owner-directed after
   the missile_move desync): after drafting and again post-write,
   enumerate the asm range's return sites (address + returned
   value/register) and diff against the written function's return
   statements — every asm return site must be accounted for by a
   written return, and every written return must trace to at least
   one asm return site (mapping, not counting: a single C return
   legitimately compiles to multiple asm sites — missile_move's one
   written return maps to the 0x49C015/0x49C01E value-split pair). Covers the control-flow class the
   store-and-read diff cannot see: an invented early-return on an
   unexercised branch (missile_move shipped `return 0` on the OOB
   path where the original fell through to the shared teleport tail -
   asm loc_49BFE7 joins loc_49BFF1, exactly two return sites, both
   after the teleport). Script it alongside the store diff.
- Join-convergence inventory (mandatory from 2026-11-18, owner-directed
   after the angle_to_object desync): before drafting, mechanically
   enumerate inbound edges per label from the asm range's own
   instructions: every jcc/jmp instruction whose operand is a label
   contributes one inbound edge to that label, and each label
   additionally has one fall-through inbound edge if its immediately
   preceding line is not an unconditional control transfer (jmp / ret /
   retn / jmp reg). Any label with >= 2 inbound edges is a JOIN. The
   .lst's CODE XREF annotations are hints only - NEVER the count (they
   do not list all xrefs; owner ruling 2026-11-18). Every instruction
   in a joined block is attributed to EVERY reaching path, and a value
   produced before a join and consumed after it appears in the written
   code once, positioned so all paths pass through it (duplicated only
   with a path-exact proof). The join table (label -> inbound sites ->
   the shared instructions -> the written statement covering them) goes
   in the review artifact. The failure this closes: angle_to_object's
   to-object path jmp'd over the fallback path into the shared
   fsub [ecx+4Ch] tail @0x4A1146 - the fld was transcribed, the
   converged fsub was not, and atan2 received the absolute y.
- Total-instruction citation coverage (mandatory from 2026-11-18, the
   same desync): upgrades the store-and-read diff's read-mapping to a
   scripted, bidirectional ADDRESS-COVERAGE check: (1) enumerate every
   memory-operand instruction address in the asm range (mov/cmp/fld/
   fadd/fsub/fcom/... [reg+disp] and the [esp+...] parameter reads);
   (2) every such address must be CITED in >= 1 written-code comment;
   (3) every written-code citation must resolve to an address in the
   range. An address in (1) absent from (2) is a stop-and-fix before
   the write; a citation that resolves to nothing is removed. Scripted
   alongside the store-and-read diff and the exit-path inventory.

## Deliverable (file layout and installers)
1. Cleaned function(s) go to `cheatdll/src/engine/<subsystem>/<class_name>.cpp`.
   One file per engine class; it contains every replaced function of that
   class and nothing else. The subsystem is a high-level grouping invented
   for convenience - it does not exist in the binary and carries no
   behavioral meaning. Selection order: (i) reuse an existing directory
   under `src/engine/` whose scope already covers the class - consistency
   beats novelty; (ii) if none fits, propose a new one derived from the
   class family's domain word (e.g. RGE_Action_* в†’ `actions`,
   *World в†’ `world`, panels/screens/dialogs в†’ `ui` - examples of the
   derivation, not an authoritative mapping), state the one-line
   reasoning, and the owner approves it together with the first function
   placed there (constraint 9). One class lives in exactly one subsystem,
   so the question only arises once per class.
2. Every replaced function is named `<Class>__<method>_new`
   (`RGE_Master_Static_Object__get_sprite_new`). This is MANDATORY, not
   cosmetic: the canonical `<Class>__<method>` names are `const` function-
   pointer variables in `idb_functions.h`, included in every translation
   unit via stdafx.h, and C++ has a single identifier space - even a
   `static` function cannot reuse them. The suffix is always required
   because protocol step 1 guarantees the canonical name exists (it is
   where the address came from). Precedent: land.cpp:4, mousewheel.cpp:14,
   aiactions.cpp:20. The no-suffix cases in the repo (mpsetupscreen.cpp,
   overlay.cpp) are project-invented classes that never existed in the
   IDB, not replacements.
   Safety clause: `X_new` itself can be an original engine name
   (e.g. `TRIBE_Screen_Sed__command_new`, `decoder_input_new` -
   idb_functions.h:3561, :6129). The final chosen identifier must have
   zero matches across idb_functions.h / idb_types.h / common.h - one
   grep, cite it; escalate to `X_new2`, `X_new3`, ... to the first free
   name. COLLISION WITH PROJECT PATCH HANDLERS (owner-directed
   2026-11-23, the get_weapon precedent): when the occupant of the
   `X_new` name is a project patch handler (not an IDB name), the OWNED
   replacement takes the canonical `X_new` and the old handler is
   REMOVED (tombstoned; rename `X_new_legacy` only if a copy must
   remain) with every reference retired - consistency across owned
   function names; never escalate to `X_new2` in this case.
3. Each class file ends with an installer:
   `void install_<class_name>()` which calls
   `setHook(<original_address>, <new_function>)` once per replaced function.
   Addresses are the verified originals from `idb_functions.h`.
4. Each subsystem directory has `install_<subsystem>.cpp` with
   `void install_<subsystem>()` that calls every class installer in it.
5. `cheatdll/src/engine/install_engine.cpp` with
   `void install_engine()` that calls every subsystem installer. It is
   wired into the dllmain.cpp init sequence alongside the existing
   `setXxxHooks` calls (precedent: dllmain.cpp:365, :371, :531). Leave the
   actual dllmain edit to the owner unless asked.
6. Naming: use `install_*` consistently in the new tree (do not mix with
   the legacy `setXxxHooks` style). Verified collision-free: the only
   existing match is a parameter named `install_func` (common.h:90).
   Update `cheatdll.vcxproj` so new files compile; that edit is likewise
   subject to constraint 9.
7. All build configurations target the same game binary; whether
   WriteProcessMemory or the Voobly interface runs is a load-context
   implementation detail only. Install addresses are config-independent;
   installers contain no version conditioning.

## Collision audit (mandatory, part of the deliverable)
Before presenting code, verify that no existing patch writes into the
replaced function's bytes. Grounded mechanics:

Function byte range: from `battlegrounds_x2.lst`, find
`.text:00XXXXXX <Class>__<name> proc near` (start) and the matching
`endp` line (end). Range = \[start, end\). Verified example:
`RGE_Master_Static_Object__get_sprite` = \[0x0048B8B0, 0x0048B910\).
If no `proc near`/`endp` pair is found в†’ the range cannot be proven в†’
escalate as a blocking item; do not install.

Patch writers - two layers, one high-level logic: patch bytes at an
absolute VA. Which mechanism runs (WriteProcessMemory vs the Voobly
interface) is a build-config implementation detail; all configurations
target the same game binary, so addresses are config-independent.

Layer 1 - canonical API (grounded: common.h:51-60, common.cpp:23-130):
| primitive                 | bytes written | effective target     |
|---------------------------|---------------|----------------------|
| setHook(addr, new)        | 5 (E9 rel32)  | addr                 |
| setHookCall(addr, new)    | 5 (E8 rel32)  | addr                 |
| writeByte(addr, val)      | 1             | addr                 |
| writeWord(addr, val)      | 2             | addr                 |
| writeDword(addr, val)     | 4             | addr                 |
| writeByteF(addr, val)     | 1             | addr + 0x400000      |
| writeDwordF(addr, val)    | 4             | addr + 0x400000      |
| writeData(addr, p, len)   | len           | addr                 |
| write_nop_seq / writeNops | len           | addr                 |

Layer 2 - direct writers bypassing the API. Census below documents the
current state; the greps in the protocol are the authority.
| writer / site                                          | extent | scope                       |
|--------------------------------------------------------|--------|-----------------------------|
| reloc(src, dst) - conditions.cpp:871 (rel32 disp)      | 4      | call/jmp retarget at src    |
|   conditions.cpp:995,1000                              |        | .text @0x005F207E           |
|   conditions.cpp:974-986                               |        | trampoline copies only      |
| g_pVoobly->WriteJump - iuserpatch.cpp:306,307,339,340, | 5      | .text, 8 literal hooks      |
|   342,344,345,352                                      |        |                             |
| g_pVoobly->Write(DWORD val) - wndproc.cpp:42           | 4      | .text @0x00426509           |
| g_pVoobly->Write(hex string) - iuserpatch.cpp:303      | 6      | data @0x689BA4              |
| WriteProcessMemory - chatcommand.cpp:753,761           | 1      | data @0x00651BC0            |
| dsoundhook.cpp (14 sites)                              | var    | dsound.dll / COM vtables    |
| test.cpp:399,419,440                                   | var    | user32.dll (DrawTextA)      |
| effects.cpp:623                                        | -      | commented out (inactive)    |
| functionlist.cpp:71,96 (WriteProcessMemory)            | -      | commented out (inactive)    |
| FUNCTION_HOOK ctor/before_call/after_call -            | 6      | .text entry (push/retn      |
|   functionlist.cpp:21-43,72,97 - bare memcpy of a      |        | trampoline) at any          |
|   push/retn trampoline over the function entry;        |        | function_addresses[] entry; |
|   table includes get_sprite @ :2111                    |        | DEAD CODE: install loop is  |
|                                                        |        | block-commented (:9199-9216)|
|                                                        |        | and call site dllmain.cpp   |
|                                                        |        | :363 is commented           |

Scope facts: game .text = \[0x00401000, 0x00648000\) (functionlist.cpp:9210).
Only .text targets can collide with replaced functions. External-module
targets (dsound.dll via GetProcAddress, COM vtable slots, user32.dll) and
data-segment writes cannot. Trampoline patches (conditions.cpp:974-991)
write into allocated copies, never into original bytes.

Protocol:
1. Compute the function byte range from `battlegrounds_x2.lst`:
   `.text:00XXXXXX <Class>__<name> proc near` (start) through the matching
   `endp` line (end). Range = \[start, end\). Verified example:
   `RGE_Master_Static_Object__get_sprite` = \[0x0048B8B0, 0x0048B910\).
   If no `proc near`/`endp` pair is found в†’ the range cannot be proven в†’
   escalate as a blocking item; do not install.
2. Grep all `cheatdll/**/*.cpp` for every writer in both layers: the nine
   Layer-1 names, `reloc(`, `WriteProcessMemory`, `g_pVoobly->Write`,
   `g_pVoobly->WriteJump`, and the FUNCTION_HOOK mechanism (~2,550 active
   call sites as of 2026-11-14). Extract the target address (apply the
   +0x400000 shift for F-variants) and keep only overlaps with
   \[start, end\).
3. Whole-repo address grep - the decisive complement: search ALL `*.cpp`
   and `*.h` in the repository for the function's address bytes (e.g.
   `48B8|48B9` for get_sprite). This catches table-driven patches,
   macro-hidden targets, and mechanisms the per-site writer greps miss.
   Every hit outside the IDB exports must be individually dispositioned.
   3b. Writer-target enumeration against FULL ranges (mandatory, scripted): extract the target address from EVERY writer call site in the repository - all Layer-1/2 names AND this project's __declspec(naked) mid-function hook stubs (the patch style hooks function INTERIORS, e.g. bldg_heal_rate_save.cpp) - and test each target against EVERY owned \[proc, endp\) range. Entry-address literal greps DO NOT catch interior targets: the 2026-11-15 Building batch shipped two such misses (0x005C750D inside small_save, 0x005C72AF inside setup4 - the bldg_heal_rate save-format hooks) that silently reverted a shipped stream-format extension and crashed master reading. A colliding patch's behavior must be BAKED into the replacement (owner-approved) and the patch call site retired - a replacement silently reverts the patch and desyncs whatever state the patch changed. Bake-in is the DEFAULT disposition for every colliding patch; the only waiver is owner-directed, and the affected replacement lines then carry a // <PATCH_ID> marker comment (e.g. // MAP_SIZE in RGE_Visible_Map__get_visible_new) so the revert stays visible at the code site. The scan is scripted: src/tools/collision_scan.ps1 (+ the sidecar collision_dispositions.txt) - RUN THE TOOL, never the inline one-liners (the BD14-era inline scans failed silently and shipped five missed interior collisions in one range): it parses the owned inventory from the installer setHook targets in src/engine, resolves every target to its [proc, endp) extent via the .lst BY THE ENTRY ADDRESS (the naming never matters), extracts every hex literal from every writer call site repo-wide, classifies the hits (SELF = the own installer line; SELF-ENTRY = a literal equal to an owned entry address - the transparent re-point; CITATION = the trailing-comment mention; DISPOSITIONED = the sidecar rows - the owner-ruled/documented classes; GATED = the if (g_orig...) leg-gated conversion interiors; PATCH = THE ACTIONABLE), exit 0 = clean / exit 1 = the actionable hits table. RUN IT PER BATCH over ALL owned + pending ranges (a clean verdict is never inherited; the dispositions file re-verifies per the class notes). MAP_SIZE EXCEPTION (owner-directed 2026-11-15): mapsize.cpp patches are NEVER baked regardless of the default rule - the replacement keeps the original's table/address access (e.g. unified_map_offsets), the affected replacement lines carry the // MAP_SIZE marker documenting the intentional divergence when the big-map mod re-points the patched locations, and the colliding mapsize.cpp call sites are retired in place (commented, dead-after-hook) with the not-baked reason.
    SCAN MECHANICS AMENDMENT (owner-directed 2026-11-24; the
    0x0054EF00/processUnitHook miss - a prefix pattern matching
    54F[0-1]xx silently could not produce the 54EFxx literals INSIDE
    the owned RGE_Static_Object::update range, repeating the
    prohibited-pattern failure class above): the extraction is
    BINDINGLY total - from every writer line, EVERY hex literal is
    taken (0x optional, case-insensitive, leading zeros normalized),
    parsed to an integer, and range-tested; no address-prefix or
    shape guesses of any kind. The owned-range inventory comes from
    the installer files themselves (every setHook/setHookCall target
    repo-wide, parsed) - never from session notes. The scan result is
    presented IN the review artifact with the counts stated
    explicitly (extracted N writer targets, M in range - an 0 in
    range verdict is written out, never implied). The scan also
    catches the ENTRY FIGHTS: an owned setHook target and a patch
    setHook target on the SAME address - the last installer to run
    owns the entry and the other replacement is silently dead (or the
    patch silently stops running); the disposition is the bake-in at
    the patched call point + the in-place retirement. Origin case:
    casts.cpp:892 setHook(0x0054EF00, processUnitHook) - the
    UNIT_EXTRA per-frame processor on the exact entry of the owned
    RGE_Static_Object::update; the bake (the processUnitExtra call at
    the top of update_new, the // UNIT_EXTRA marker) + the in-place
    retirement closed it.
   PER-BATCH SCAN RE-RUN (owner-directed 2026-11-17, after the missed
   on_evac_area collision): the scripted writer-target scan re-runs for
   EVERY batch, over ALL owned ranges PLUS every pending batch range -
   a clean verdict from a previous batch is NEVER inherited, and any
   "covered by an earlier scan" claim is void. The scan is the
   MECHANICAL FORM ONLY: extract every literal .text target from every
   writer call site repo-wide (Layer-1 names, reloc, Voobly
   Write*/WriteJump, WriteProcessMemory, and every __declspec(naked)
   stub's setHook/Write*), then range-test each target against every
   \[proc,endp\) range. Hand-built per-range address patterns are
   PROHIBITED - they are how the M6b miss happened (the hand pattern
   covered 4A6C/4A6F but not the 4A6D/4A6E interior, missing
   playeroptions.cpp:206 setHook(0x004A6E95, on_evac_area) inside
   find_evacuate_area). Every presentation carries its own
   "Collision audit" section with the scan output quoted; a
   presentation without it is incomplete and must not be acted on.
  STORE-AND-READ DIFF LIMITATION (owner-reported desync 2026-11-15,
  Animated setup bootstrap): the offset-level diff cannot catch an
  INVENTED store that targets an offset the asm also legitimately
  stores - the offsets match while the VALUE/SOURCE diverges. For
  bootstrap/registration blocks (create-X + select-Y + register-Y
  sequences), diff the written block against the asm at INSTRUCTION
  level before writing: determine per call result whether it is
  STORED to a field or PASSED to the next call. Pattern-matching
  familiar idioms across similar-looking blocks without the asm pass
  is prohibited - the Animated setup/ctor bootstrap invented
  `sprite = get_sprite(...)` where the asm passes the result directly
  to new_sprite (the field stays 0).
  BAKE MANDATORY PER FAMILY (owner directive 2026-11-15): every
  colliding patch EXCEPT mapsize.cpp patches MUST be baked into the
  replacement - there is no waiver for non-mapsize families. Entry-form
  mid-function hooks fold the handler semantics (the naked stub is read,
  its replayed instructions and resume targets are transcribed into the
  written gate/flow) and the setHook call site retires; constant/NOP
  patches fold the constant or the altered statement. mapsize.cpp
  patches remain never-baked per the exception above.
4. Literal-address overlaps are verdicts. Dynamic/computed targets
   (variables, trampoline bases, GetProcAddress results) cannot be proven
   disjoint в†’ list them for manual review instead of clearing them.
5. Report per collision: file:line, writer, byte extent, what the patch
   does (from surrounding code), and a bake-in suggestion per the rules
   below.
6. State the limitation explicitly in the output: this scan covers this
   repository only; external patchers (userpatch engine internals, Voobly
   server-side, third-party DLLs) are invisible to it.

Bake-in rules (constraint 7: report, never apply without owner
confirmation / OVERRIDE):
A bake-in is suggested only if the patched bytes can be mapped through
grounded links: patch address в†’ instruction line(s) in
`battlegrounds_x2.lst` в†’ the pseudocode construct that emitted them. If
no such mapping exists (compiler-internal code, alignment padding), do
not invent one: suggest keeping the old patch active instead - after
replacement it writes into dead code - and state why no bake-in exists.
* Constant/immediate patch (writeByte/Word/Dword/Data on operand bytes):
  name the constant to change in the cleaned source and the statement it
  belongs to. Mark the changed line `// baked: <patch file:line> @ <addr>`.
* NOP patch over instructions: name the statement(s) to remove or alter,
  same citation standard.
* Call/jmp redirect (setHookCall, reloc): replace the callee with the
  redirect target in the cleaned source. Read the target's source first -
  it is project C++ in cheatdll, no IDA work needed - and adapt arguments;
  cite the handler file:line.
* Entry hook (setHook / WriteJump at [start, start+5)): genuine conflict,
  never bakeable in place. Present exactly two options - never "keep
  both", the last writer wins and the hook chain breaks:
  (i) fold the old hook handler's behavior into the cleaned function
      (requires reading the naked thunk + handler source; most faithful),
  (ii) remove the old patch call site so the replacement owns the entry.
  (iii) VERBATIM ADOPTION (owner-directed 2026-11-23, the get_weapon
      precedent): when the old handler is itself a FULL REIMPLEMENTATION
      of the function (an entry hook whose body reimplements the whole
      original - no trampoline, no original-body call), OFFER TAKING THE
      HANDLER'S CODE VERBATIM as the replacement body, and prefer it
      when it applies: our replacement keeps the canonical
      <Class>__<method>_new name; the handler's code is adopted
      statement-for-statement (its parameter names and statement order
      kept verbatim; asm/baked citations added as trailing comments per
      the citation-coverage rule); the old copy is removed with a
      tombstone comment and its call site retired with the standard
      reason line. The verification burden shifts: the adopted code was
      the LIVE behavior (last writer), so the review proves the
      ADOPTION MAPPING (handler statement -> asm-region coverage, the
      deliberate deltas flagged as baked) instead of re-deriving the
      body from asm. (i) remains for partial handlers, (ii) for
      abandoned fixes.
  All three require owner confirmation.
Every applied bake-in is listed in the output as a table row: patch site в†’
bytes в†’ lst line в†’ mapped statement в†’ transformed statement в†’ status.

Retirement of folded patches: when a patch is baked into a replacement,
the original patch call site is COMMENTED OUT in place - never deleted -
with a reason line: `// retired <date>: baked into <replacement function>
(<source path>), see <original address>`. Already-dead comment lines stay
as they are. Thunk definitions whose references are all retired remain
defined (unreferenced is harmless); only their call sites are retired.
Patches that do not overlap replaced functions stay untouched and active.
   CONVERSION-ERA AMENDMENT (owner-directed 2026-11-28, the C++-ABI
   class conversion; the full model in DECOMP_CPP_MIGRATION.md
   section 14): the retired call sites are UN-RETIRED as LEG-GATED
   sites when their owning function converts. THE THREE CLASSES:
   (1) the INTERIOR/BYTE patch forms become
       `if (g_orig<Class> || g_orig<Class><Method>) <original call>;`
       evaluated at install time - the ORIG run installs the patches
       (the replayed originals execute them; the interior stubs' esp
       adjustments are upstream-transparent to the conversion's entry
       E9); the NEW run does not install them (the interior code is
       dead under the conversion; the bodies' bakes carry the
       behavior - no double-apply).
   (2) the ENTRY-FIGHT and verbatim-adoption sites STAY RETIRED
       permanently (re-enabling overwrites the conversion's stable E9,
       breaking the conversion and the flip) - their behavior reaches
       the ORIG leg via the FOLD-BEFORE-REPLAY in the member's ORIG
       path (the bake-side call, then the orig replay; both legs apply
       the patch effect exactly once; the fold follows the method's
       own switch - no external gate).
   (3) the MAP_SIZE sites stay live in both legs unchanged (the
       never-bake exception).
   THE COHERENCE REQUIREMENT: the flip globals (g_orig<Class>,
   g_orig<Class><Method>) are startup constants fixed before any
   installer runs. THE RE-ENABLE AUDIT: each un-retired interior site
   is range-checked against the conversion's entry E9 span (a site
   inside the first 5 bytes = the entry-fight class = stays retired).
   THE SITE->METHOD GATE TABLE: a conversion-audit deliverable - per
   retired site: the address, the owning method (the [proc, endp)
   mapping the collision audits already produce), the patch form, the
   gate expression.

## Required output when the gate passes
All of the following is delivered in the conversation for review - nothing
is written to the repository without approval (constraint 9):

THE PRESENTATION CHECKLIST (owner-directed 2026-12-05; the BN1 violation
record): a batch presentation carries, COMPLETE, before any write -
(1) the FULL code of every hook in the batch, (2) the pre-write
collision scan output quoted, (3) the compile status of the presented
code. A presentation missing any of the three is incomplete and must
not be acted on; writing before all three exist is a gate violation
(the BN1 class: the batch written before the presentation, the scan,
and the compile).

1. The cleaned function(s), ready to paste into the project, with the
   installer per the Deliverable section.
2. "Collision audit": range checked, number of call sites scanned, every
   collision with its bake-in suggestion (or "no collisions" verdict, plus
   non-literal targets left for manual review).
3. "Judgment calls": residual cosmetic decisions, ranked by risk. If this
   list contains anything that affects semantics, the gate failed - the
   function must not be here.
4. "Suspicion": any provided type/prototype that looks inconsistent with
   the code - flagged, not changed.
5. "Follow-ups": callees revealed as important to decompile next, or types
   that appear incomplete.

## Input
### Prototype (fixed, do not change)
{{PROTOTYPE - e.g. `void __thiscall CPlayer::Update(float dt)` or
`int __usercall foo@<eax>(int a@<ecx>, float b@<st0>)`. The original
address is NOT required in the input: the agent resolves it from
idb_functions.h by exact `Class__method` name match, which simultaneously
corroborates the signature and calling convention.}}

### Relevant type definitions (verbatim from project headers)
{{TYPES - anything NOT pasted here AND NOT found verbatim in the reference
files below is treated as unknown and will trigger a refusal, not an
assumption.}}

### Known names referenced by this function
{{NAMES - usually unnecessary: functions resolve from idb_functions.h,
structs from idb_types.h, globals from common.h/common.cpp. Paste only
symbols that exist in none of the reference files.}}

### Project reference files (agent-resolvable)
The repository contains six authoritative files the agent MUST consult
before declaring anything unknown. Verbatim content found in them has the
same grounding status as pasted input - category (a) of the gate:

* `cheatdll/src/idb/idb_types.h` (37k lines) - all struct definitions and
  typedefs
* `cheatdll/src/idb/idb_functions.h` (6.4k lines) - all known function
  prototypes, keyed by original address
* `cheatdll/common.h` - declarations of engine data-global slots
  (extern pointer-to-T constants) and project helper prototypes
* `cheatdll/common.cpp` - the concrete engine addresses bound to those
  data globals
* `cheatdll/src/idb/battlegrounds_x2.c` (15 MB, 465k lines) - full IDA
  pseudocode dump, address-keyed
* `cheatdll/src/idb/battlegrounds_x2.lst` (64 MB, 1.1M lines) - full IDA
  disassembly listing, address-keyed

Lookup protocol:

0. Never read the four large files wholesale. Exact-match search first,
   then read only the matched range. `common.h` and `common.cpp` are small
   and may be read in full.
1. Target function's own address and signature corroboration: match the
   prototype's `Class__method` name EXACTLY in `idb_functions.h`. Numbered
   IDA dedup variants (`...__get_sprite2`, `...3`) are distinct entries;
   an unsuffixed pasted name never matches a suffixed variant, and a
   suffixed pasted name matches only that entry. The hit supplies the
   original address and corroborates the calling convention. No match в†’
   unknown в†’ refusal trigger.
2. Internal call targets (`sub_XXXX` / `off_XXXX`): search
   `idb_functions.h` for the address literal `0x00XXXXXX`. A hit yields
   the canonical name AND the full prototype on one line; use both
   verbatim. Zero matches в†’ still unknown в†’ refusal trigger. More than
   one entry at the same address в†’ ambiguous в†’ report under "Suspicion",
   do not pick one without asm evidence.
3. Structs: search `idb_types.h` for `struct Name` as a definition line
   (followed by `{`). Forward declarations (`struct Name;`) are NOT
   definitions. Read the definition through its closing `};` and use
   field names, offsets implied by order, and types exactly as written.
4. Data globals (`dword_XXXX` / `byte_XXXX` / `unk_XXXX`, engine globals):
   resolve via `common.h` (declaration/type) + `common.cpp` (bound
   address). A data symbol absent from both is still a refusal trigger.
   The project's pointer-to-slot convention means IDA's `glob->field`
   translates to `(*glob)->field` - that single explicit deref is the
   approved equivalence; note it in the output.
5. Transitive closure: every type named in a field you actually access
   must itself be resolved the same way, unless it is only used as an
   unexercised pointer target. Gate check 1 applies per-access, not
   per-name.
6. Pseudocode: if {{PSEUDOCODE}} was not pasted, pull the function body
   from `battlegrounds_x2.c` - search for the `//----- (00XXXXXX) ------`
   marker of the resolved address and read until the next marker. Cite
   line numbers.
7. Assembly: pull evidence from `battlegrounds_x2.lst` - search
   `.text:00XXXXXX` prefixed lines between the function's `proc near` and
   `endp` lines. This is the source for gate checks 4вЂ“6, switch-table
   restoration, and the collision range. Cite line numbers.
   A function whose decode record flags its asm pass as OWED is
   decode-incomplete: it may not be presented as ready nor recorded
   WRITTEN (owner-directed 2026-11-16 after the missile_move desync).
   Batch entries record per-function asm-pass status.
   DESYNC REPORT SEMANTICS (owner-directed 2026-11-16): "function X
   desyncs" is a BISECTION VERDICT - the owner has already proven that
   uninstalling X's hook eliminates the desync. It is NOT an invitation
   to investigate callers, dependencies, or the patch ecosystem: the
   divergence is inside X's replacement. The workflow is a strict
   instruction-level re-verification of X alone against its own asm
   range (gates, operand order, float precision forms, exit paths,
   store/read sets, ABI), treating every prior verification pass of X
   as suspect.
8. Citation: every name, prototype, field, or global taken from these
   files must be cited by its ADDRESS (and the enclosing function name) —
   e.g. `setPosition @ 0x4A3C00`, `the store at 0x54F98F`. Line numbers
   into battlegrounds_x2.c/.lst are NOT stable citations: the owner
   regenerates both files (line numbers shift, pseudocode re-renders with
   corrected type names), so line-only citations rot (owner-directed
   2026-11-16). Pull function bodies by NAME/address; cite addresses.
9. The functions file writes `this_` explicitly as the first parameter
   of __thiscall pointers; when emitting C++ member-syntax or thiscall
   calls, that parameter is the hidden `this` - do not treat it as an
   extra argument.
10. Enum values appear in none of the reference files. Any enum constant
   in the pseudocode is a refusal trigger unless pasted into {{TYPES}}.
11. Cast-compatibility protocol: for every cast between distinct struct
   pointer types, establish the relationship before accepting it:
   * Check the hierarchy store (DECOMP_HIERARCHY.md) for the pair; a
     stored verified relation - or a stored verified-unrelated verdict -
     applies directly.
   * Otherwise verify by layout prefix: the narrower struct's field
     sequence (name, type, order - normalize the vfptr field, whose named
     vtable type legitimately differs per class) must be an exact prefix
     of the wider struct's. Cross-check the vtbl structs: slot names in
     order must match as a prefix. Cite both line ranges.
   * Record newly verified relations in DECOMP_HIERARCHY.md (proposed in
     the conversation, written on owner approval). Entries rot if the
     headers regenerate; keep the re-verify hint.
   * Baseв†’derived casts additionally require runtime-type evidence that
     the instance really is the derived type (IDA's own typing of the
     object, a constructor's vfptr assignment in battlegrounds_x2.lst,
     or an established store entry) - without it: Suspicion or refusal.
   * No prefix relationship and no store entry в†’ unrelated types в†’ hard
     stop: Information Request, no code.
12. Absence claims are prohibited from truncated searches: to claim a
   type or name is undefined, run the definition-pattern search
   (e.g. `^struct Name\s*\{`) over the whole file, untruncated, and cite
   the pattern used. A partial mention sample is never evidence of
   absence.
13. Call-site context: when a parameter's purpose is unclear - or naming
   would otherwise stay mechanical (a2, v3) - examine the function's call
   sites (lst XREFs, surrounding caller asm, or project-source callers)
   to infer semantics before settling names. Cite the call sites. The
   inferred meaning is reported in the output and proposed for the state
   file as verified context - never invented beyond what the sites show.

### Session state file
`cheatdll/src/idb/DECOMP_STATE.md` - read it FIRST, at session start. It
holds verified environment facts, owner rulings, the verified type
hierarchy, open suspicions, and the function ledger. Rules:
* State entries are LEADS, never grounding. Anything used in code must
  still be re-verified against the reference files and cited as if the
  state file did not exist. The greps remain the authority.
* When something durable is learned during work (a ruling, a verified
  fact, a suspicion, an approval), output the proposed state-file entry
  in the conversation; it is written only on owner approval
  (constraint 9).
* Every entry must carry its citation and a re-verify hint - entries rot;
  the hint is the invalidation mechanism.
* STATE-ENTRY CONCISION (owner-directed 2026-11-25/26): an entry is a
  LEDGER LINE, not a report. One compact bullet per unit of work - what
  shipped or was decided, the load-bearing addresses/counts inline, the
  verification verdicts as verdicts ("scan 0; gate 2/2 0/0"), the next
  step, the re-verify hint. The details (decode narratives, the /Fa
  censuses, diff tables, sweep enumerations, function walkthroughs) live
  in the conversation and the code comments - the state file carries
  only what a FRESH SESSION needs to resume. If an entry reads longer
  than roughly a dozen lines, it is a rewrite, not an append.
* Companion: `cheatdll/src/idb/DECOMP_GAME_FACTS.md` - owner-supplied
  game-level semantics (object_group registry, magic-constant findings
  registry). Context for naming/comments only; never grounding.

### IDA pseudocode
{{PSEUDOCODE - optional: if omitted, the agent pulls the body from
battlegrounds_x2.c by the resolved address (protocol step 6).}}

### (Optional) IDA disassembly of the function
{{ASM - optional: the agent pulls it from battlegrounds_x2.lst (protocol
step 7). Strongly recommended in practice for anything touching floats,
width/sign ambiguity, switches, or calling conventions; several gate
checks effectively require it and will refuse without it.}}

### Overrides (rare, explicit, per-item)
{{OVERRIDE lines, if any - e.g. `OVERRIDE: accept low confidence on
field +0x1C width` or `OVERRIDE: apply bake-in of patch at <file:line>`.
Everything not explicitly overridden stays gated.}}

## Session continuity (owner-directed 2026-11-15)

Assume sufficient context for every task, always. Work autonomously
through decodes, verification passes, gates, and ledgers without
stopping at internal checkpoints; the only stop is a protocol gate
(batch approval before writing, deviation sign-offs, hard stops).
The owner will explicitly request a session close when the context is
running out - never preemptively wrap up, truncate a batch, or defer
work citing context. CONTEXT-WINDOW SIZE IS NEVER A STOPPING REASON OR
A SCOPE-REDUCTION ARGUMENT (owner-directed 2026-11-17): never cite
remaining context, token budgets, or output length when deciding what
to decode, verify, present, or write - every session point has
sufficient context for the full protocol; deferrals must be justified
by protocol gates or decode blockers only, never by size.

## MAP COL/ROW/X/Y CONVENTION (owner-directed 2026-11-22, the C2 get_visibility verify round)

The map-indexed getters take **(map_col, map_row)** in that stack order -
map_col = ftol(world_x), map_row = ftol(world_y), and the 2-D lookup is
`unified_map_offsets[map_row][map_col]` (the row = the OUTER dimension).
The IDA push comments (`; map_row` on a push) are ARTIFACTS - the
FIRST-pushed argument is the LAST parameter (the right-to-left push
order). When decoding a caller of a map-indexed function: trace the ftol
sources to world_x/world_y, then map the stack-slot order through the
owned replacement's SIGNATURE - never through the push comments. The
verify anchor: the owned get_visible_new signature (map_col, map_row) at
RGE_Visible_Map.cpp:13 and its `unified_map_offsets[map_row][map_col]`
body. The Combat get_visibility caller: push ftol(y) first, push ftol(x)
second, so [esp+4] = world_x = map_col and [esp+8] = world_y = map_row -
matching the owned signature. This applies to EVERY map-indexed
function (get_visible, get_terrain, any unified_map_offsets consumer).
