# Open items, in order

This is the current open backlog. Closed, superseded and settled items are indexed in
[`fixed-issues.md`](fixed-issues.md); their full histories are in
[`archive/open-items-history.md`](archive/open-items-history.md).

> **No online functionality is planned.** The two co-op items (0ze, 0zb) are kept as a
> record, not as work to do. `final-state.md` §3 has the short player-facing list;
> `CHANGELOG.md` records the fixes shipped in each release.

**Open**

| item | what | state | record |
|---|---|---|---|
| 0zk(b) | macOS frame rate on an M1 (~40 fps at 1440x900, MSAA 2x) | never re-measured on an M1; the M4 Pro runs the crowd at ~8 ms | `macos-build-setup.md`, issue #7 |
| 0zj | the "LAS VEGAS 46" sign shows holes while the camera moves | parked; next step a draw-ID F9 of a bad frame | `las-vegas-sign-holes.md`, issue #6 |
| 0zl | the shipped `prewarm.keys` was remade on 2026-12-31 from the old list, a player's saved list and unattended play at two routes and all 14 DebugJump destinations (2,006 keys). Those runs need 1,079, and it holds them all; the old list held 584. Areas not played since culling came in may still miss some | add a saved list from a later playthrough. Append it: with the needed keys moved to the front, twice as many draws were skipped on a cold start | gotcha 655 |
| 0zi | props and sign lettering pop at streaming boundaries | props follow WORLD DETAIL since 2027-01-02; the lettering vanishing is not reproduced | `lod-and-quality-options.md` §5, issue #5 |
| 0ze | co-op guest arrives unloaded; the repair is a backstop, nothing upstream asks for his files | cure open | `coop-plan.md` Part 13, issue #11 |
| 0zc | highlights measure ~half the brightness the engine expects | open | `lighting-plan-part120.md`, `phase5-notes.md` §6fc/§6fe, issue #9 |
| 0za #5 | loud audio near the gas station after ~40 min (one report) | parked, needs a live capture | 0za below, issue #14 |
| 0zb | joining a friend through the title's own path | parked, two title bugs deep | `coop-plan.md` Part 7, issue #12 |
| 0z(b) | a killed zombie's torso drawn as a black faceted mesh | never investigated | "Item 0z" below |
| 0v | RT shadows | parked (menu hidden, `CZ_VK_RT_MENU=1`) | `rt-remix-plan.md`, `phase5-notes.md` §6cv-§6cy, issue #17 |
| 0u | DoF composite: two bounded residues | parked | 0u below |
| 00d | Vulkan validation: `topology-08773` remains | open | 00d below |
| 3c | pause menu sheared in Still Creek only | never re-tested | 3c below |
| 4b | snapshots served at the surface pitch, not the fetch size | never re-measured | 4b below |
| 6 | colour flat and green-shifted (grading LUT) | open | 6 below, `phase5-notes.md` §6ad |
| 0af | AMD in-game black square, clears on a compositor event | AMD only | "Item 0af" below |
| 0aa #4 | audio off in the last cutscenes (one report) | parked, awaiting a player log | "Item 0aa" below |
| 0aa #5 | chainsaw dismemberment "not working properly" | engine-side, also in Case West | "Item 0aa" below |

Items 0zj and 0z(b) were last seen while both sides of every polygon were drawn (gotcha 655). Look at them again
before working on either.

Open items with no entry in this file (macOS notarisation, issues #3, #4, #13, #15, #16,
#18, the performance to-do, the texture-memo soak) are listed in `final-state.md` §3.

0zk(b). **macOS frame rate on an M1 (~40 fps at 1440x900, MSAA 2x).** Never re-measured;
    the fork's M4 Pro numbers are in `macos-build-setup.md`. The idle-freeze half, 0zk(a),
    is fixed and listed in `fixed-issues.md`.

0zj. **[STILL OPEN 2026-12-19 audit: parked; next step a draw-ID F9 of a bad frame]** **THE "LAS VEGAS 46" HIGHWAY SIGN LOSES PIECES WHILE THE CAMERA MOVES — OPEN,
    PARKED 2026-10-08 (operator: "will come back to it later").** Ours, since real hardware
    is clean. Long-standing and minor. From ~70 m, while moving, about 1 frame in 7 shows
    straight- or torn-edged holes in the panel with the mound, haze and poles visible
    through them. Never standing still, never up close. **`docs/las-vegas-sign-holes.md`
    is the whole record.** What is established:
    - the draw, its state, its textures and its vertex/index bytes are identical in bad
      frames;
    - the hole is in the scene before post;
    - full-precision depth puts the hole's writer ON the panel's plane (to about 5 mm).

    Eleven arms are refuted, among them clears, guards, WORLD DETAIL, the exact stream
    guard, the mirror, float depth, the pump split, 30 fps, the constant caches and MSAA.
    **Next:** a draw-ID F9 on a BAD frame, to name the draw that owns the hole pixels. Check
    the draw-ID ↔ census numbering above ~2,000 first: an unexplained 68k-pixel "horizon
    band" reads as a crowd zombie there.


0zi. **[PARTLY CLOSED 2027-01-02: props follow WORLD DETAIL; the lettering is not reproduced]** **BUILDINGS AND PROPS SWITCH TO THEIR DETAILED VERSION TOO CLOSE — WORLD DETAIL
    SHIPPED 2026-10-08, OPERATOR-VERIFIED BY A LIVE POKE ("way better").** The title's own
    behaviour. Every zone's static-geometry volume switches by distance, and the vote
    (`sub_82175040`) boosts each switch distance by a per-level table. Dead Rising 2's
    levels boost short distances 2-2.5x; Case Zero's level boosts none. WORLD DETAIL
    (`runtime/cpu/world_lod.cpp`) scales every switch distance:
    - range 1.0..4.0, step 0.5; default 1.0 (the title's own) on every build;
    - a settings-panel row (the eleventh) that applies live;
    - `CZ_WORLD_LOD=0` is the control.

    `docs/lod-and-quality-options.md` §5 is the derivation.
    **Owed:**
    - the operator's look at the BUILT setting (the verification was a live poke of the
      title's own debug pair, the same arithmetic);
    - **the pop/flicker at streaming boundaries** (rooftop props and sign lettering
      vanishing and coming back as Chuck walks). Seen at 2.0 and still there under DR2's
      narrower rule (only distances under 25 m, x2). Not yet shown at 1.0 on a matched walk,
      so whether 2.0 makes it more frequent is unmeasured. **2027-01-02: the props are
      explained and scaled** (each has its own LoadDistance, which WORLD DETAIL did not
      reach). The lettering did not vanish on a matched walk from the west, at 1.0 or 2.0:
      it needs a new sighting, with the place and the direction;
    - a frame-time number at 2.0 and 4.0;
    - a ceiling: whether a large scale overruns the zone streamer's memory. **Partly answered
      2026-12-26.** The SW Texture heap is what a large scale fills. Lowest free on the Case 0-2
      load (`CZ_HEAP_WATCH=1`): 27.7 MB at 1.0; at 4.0, 4.0 MB (720p) and 0.4 MB (1440p, one run
      each). The 16 MiB that `zombie_heap.cpp` took from it is back by default, and 4.0 then
      leaves 18.5 MB in two runs of two. A session at 2.5 (4.0 for its first ten minutes) had
      faulted in the allocator on the async loader thread; its heap was not named. **The
      texture heap is probably not the cause:** made 64 MiB smaller it fell to 0.4 MB free at
      4.0 and the title played on for the rest of an 80 s run. The likelier one is heap 65,
      the "Streaming world heap" (27.0 MB), with 1.3 MB free on the same load at 1.0 and at
      4.0. Made 3 MB smaller, it faulted at the same guest 0x1C, on the main thread.
      `[gameheap]` in the log names the heap next time. Heap 65 now takes
      8 MiB from the texture heap (`runtime/cpu/stream_heap.cpp`): 7.0 and 9.7 MB free in two
      runs at 4.0, with 9.4 MB of the texture heap free. **Owed:** a play session of an hour
      or more with it.


0ze. **[STILL OPEN 2026-12-19 audit: the cure is open; the repair is a backstop]** **THE GUEST WHO ARRIVES DRESSED AND RENDERS INVISIBLE OR WITHOUT A TORSO —
    REPAIRED AND OPERATOR-VERIFIED ON TWO MACHINES (2026-09-29), BOTH HALVES ON BY DEFAULT
    AND PERMANENT.** `coop-plan.md` §13 is the record. **What remains is not the symptom:**
    (a) the CONTROL, `CZ_COOP_OUTFIT_REPAIR=0` on a join that also reports him missing — he
    should stay missing and stay invisible; (b) **the CURE** — his names arrive and are
    recorded and NOTHING ASKS FOR THE FILES, so the join's own per-part change-part posts
    are being dropped and only a re-post takes; (c) **a guest with NO SAVE is dressed onto
    the HOST's Chuck**, a separate open defect the repair cannot touch (no name to re-post).
    ~~**THE CHECK AND THE REPAIR ARE IN, NEITHER HAS SEEN A TWO-MACHINE SESSION.**~~ Co-op part 13
    (`coop-plan.md` §13, `runtime/kernel/coop_outfit_verify.cpp`). Both ship ON;
    `CZ_COOP_OUTFIT_REPAIR=0` is the control and the one-word rollback. What is owed, in
    order: (1) a join with the default arms, and the host log's `[outfit]` lines —
    either `player 1 (the other machine) has all N of the pieces he is wearing` or
    `PLAYER 1 ... IS MISSING CLOTHING` naming the parts, their LIVE budgets and up to
    three repair attempts; (2) the same join with `CZ_COOP_OUTFIT_REPAIR=0`, same
    evening, same two machines, as the control; (3) **if a piece still fails after three
    attempts the repair is not the answer and the BUDGET is the next suspect** — the
    per-part table at `0x829D42F0` is halved for two players (chest 2006 -> 1003 KB) and
    the check prints both numbers, so that log decides it without another experiment.
    **Housekeeping that will otherwise bury the evidence:** czwin's `C:\cz\play.bat`
    still carries `CZ_COOP_OBJTRACE=1` / `CZ_COOP_MISSIONWATCH=500` from issue #9.


0zc. **[STILL OPEN 2026-12-19 audit: highlights measure ~half the expected brightness]** **"INTERIORS ARE TOO DARK" (operator, 2026-09-15) — THE TRANSFER CURVE IS MEASURED
    AND IT GOES THE OTHER WAY; THE DECIDING NUMBER IS THE OPERATOR'S.** Part 119 ran
    `docs/archive/lighting-plan-part119.md` §2 (`phase5-notes.md` §6fb): the front buffer is
    plain 8_8_8_8 (no GAMMA encode anywhere in the frame); Xenia's screenshots are
    exactly hardware's front buffer through the display ramp (closed to ±1-6 levels on
    the eight R4 frames, `tools/xtr_frame_extract.py`); the ramp is Direct3D's
    `rec709_encode(srgb_decode(x))` for the type-2 answer to `VdGetCurrentDisplayGamma`
    (identity for type 1) and it DARKENS — median −14 outdoors, x0.5 in the three R2
    interiors. The ramp is now captured off the ring and applied at present under
    `CZ_VK_GAMMA_RAMP=1` (OFF: it can only darken). What decides whether any renderer
    defect exists: **the operator's F9 with `CZ_VK_SNAP_DUMP` at w4 (Uncle Bill's
    bathroom), w7 (Barnyard Bonanza) and R4 spot 03**, compared with hardware's front
    buffer medians 30.2 / 29.3 / 74.0 — and the answers to two questions: which
    reference ("Xbox 360") they compared against (Xenia, or a console — and on which
    display), and whether their console profile has the Visuals GAMMA meter raised.
    **The gamma meter is measured INERT here** (the constant `gFinalGammaParameters`
    from global `0x829EDCF4`, poked 2.0/0.5/1.0 live: mean luma 26.0/25.1/25.3) — a
    player who raised it on the console sees lifted interiors this port cannot follow,
    twice over (part 60 removed the screen; the constant does nothing). Finding the
    pass that consumes it (which draw, which shader, does it run at 1.0) is the first
    §3 item if the F9s say our front buffer is darker than hardware's.
    **The reference, from the operator (2026-09-15 evening): an Xbox SERIES X running
    the title through BACKWARD COMPATIBILITY, Gamma meter at default.** So the meter is
    ruled out, and "the 360" is the Xbox One/Series BC emulator's presentation on a TV —
    whether that emulator honours the DC_LUT ramp (and what the TV then does with a
    Rec.709-encoded signal) is unknown and not measurable from here. The F9s are still
    the number: they say whether our FRONT BUFFER differs from hardware's; everything
    after the front buffer is the display chain, on both sides.
    **"Especially at NIGHT" (operator, later that evening) — and OUR NIGHT INTERIORS ARE
    BLACK, reproducibly and headlessly:** `CZ_DEBUG_FLAGS="DISABLE TIME OF DAY"` pins the
    lighting hour to the guest float `0x82A578D0` (hours; the flag was part 27's "night"
    because that float is 0.0 = midnight), and `tools/guest_poke.py` sets any hour without
    touching the mission clock (poking the clock object past 19:00 ends the game — Katey's
    deadline — found the hard way). The safehouse garage: mean luma 24.7 at 8h, 28.2 at
    13h, **2.8 at 19h, 5.8 at 22h**, exposure at its 0.10 floor from 19h; x8 amplified,
    Chuck carries a blue ambient and a rim, the walls nothing, and the lamp over the
    door lights nothing (`~/DR2CZ-troubleshooting/part119/safehouse_*`). Every hardware
    interior on disk is daytime, so **the capture that decides is a NIGHT one on both
    sides** — `docs/xenia-capture-requests.md` "Round N — NIGHT interiors". Candidates
    if hardware is brighter, in order: a night lightmap set (`w_day_night`,
    `DayNightTransition`, `w_daynight_slate` in the image) we do not bind or blend; the
    local-light term (constants or a light texture) the sun-lit day hides; the exposure
    floor (`gLumRangeLow`) being reached where hardware's scene is brighter.
    **THE NIGHT SESSION (2026-09-16, §6fb.1, `R7_night/R7_NOTES.md`): HARDWARE(XENIA)'S
    REAL NIGHT IS AS BLACK AS OURS — fb 6.4 mean / 0 median, exposure at the 0.100
    floor through dusk — AND A 360 ON YOUTUBE PLUS THE SERIES X SHOW A READABLE ROOM.
    The mechanism is something both emulators share; `docs/lighting-plan-part120.md`
    is the plan: the exposure controller's night keyframes and its luminance readback
    first, a dropped float16 term second, and — whatever they find — the title's own
    Gamma meter made to work and put back in the options (§4 there).**
    **PART 120 (2026-09-16) FOUND IT AND FIXED IT IN-TREE (`phase5-notes.md` §6fc): the
    title's auto-exposure READS ITS 1x1 LUMINANCE RESOLVE BACK ON THE CPU, this renderer
    never wrote a resolve into guest memory (a stated gap since phase 5), and the
    operator's Xenia canary runs `readback_resolve = "none"` — so both emulators handed
    the controller its `lum == 0 -> 1.0` sentinel and it sat on the table's MINIMUM at
    every hour (night 0.10, day 0.35). Tiny colour resolves are written back now
    (`CZ_VK_NO_RESOLVE_WRITEBACK=1` the control): midnight garage 5.8 -> 32.1 mean luma
    at exposure 1.5 (the table's ceiling), 8h garage 24.7 -> 52.5, outdoors converged at
    0.33 against a 0.24 floor. **THE NIGHT IS OPERATOR-VERIFIED the same night (19:00
    pinned in the safehouse: "Yeah this is it").** OWED: their eye on the DAY garage
    against the Series X, and the Xenia oracle (`readback_resolve = "fast"`, capture
    request Round O). The Gamma meter (§4) waits on that verdict.**


0za #5. **Loud audio near the gas station after ~40 min (one player report; issue #14).**
    Parked, awaiting a live capture. When it happens, set `CZ_XMA_DECODE_LOG=1` and
    `CZ_AUDIO_TRACE`; the XMA loop mechanism itself measured sane (`7a922f5`). The other
    reports in 0za (#1-#4, #6) are fixed and listed in `fixed-issues.md`.

0zb. **[STILL OPEN 2026-12-19 audit: parked, two title bugs deep]** **JOIN A FRIEND: the title's own path is two title bugs deep and PARKED (2026-09-14).**
   The operator asked for Case West logs to "properly implement" it; none exist (Xenia
   has no Live layer, Case West has no friend-join of its own). The native path
   (friends screen X → search-by-id → the invite machine → the PressStart screen's
   GameInvites handler) was run on a same-box pair (`tools/coop_pair_friends.sh
   NATIVE=1`): the invite record's xuids are the wrong way round and the handler's
   fallback is a null dereference (worked around under `CZ_COOP_FRIENDS_INVITEINFO=1`),
   and the machine's second GameInvites is posted when no screen takes it (unread:
   what the PressStart handler's second handling should start). Shipped behaviour
   unchanged: the part-5 filtered search, which LOOKS like a random search. Cheapest
   improvement: rename the search dialog's text for a friend join. `coop-plan.md` Part 7.


0v. **[STILL OPEN 2026-12-19 audit: parked; the menu rows are hidden (`CZ_VK_RT_MENU=1`)]** **RT SHADOWS — ROUTE (a) IS CLOSED AS UNWORKABLE; ROUTE (b) IS BUILT, AND
   PART 67 FOUND AND FIXED THE REASON IT PRODUCED NOTHING. ONE OPERATOR SESSION
   IS OWED AND IT IS SCRIPTED.** The records are `phase5-notes.md` §6cv (route
   (a), §7j is the verdict), §6cw (route (b) built, part 65), §6cx (part 66 —
   the ordering finding and the primary-ray receiver) and **§6cy (part 67 — the
   position streams are OBJECT-SPACE, which is the whole of "the TLAS is a
   ground plane")**; the hand-off is `docs/archive/part68-kickoff.md`; the arms are in
   `instruments.md`; the lessons are gotchas 381-386, 387-390, 391-397 and
   **398-400**.

   **PART 67'S FINDING, which supersedes the part-67 kickoff's §1 entirely: no
   filter is eating the buildings — every one of them is collected and every one
   of them is at the WORLD ORIGIN.** `Collect` gates on
   `SceneXformForm(c0..c3) == 2` and §6cs read that as "so the position stream
   is world-space"; c0..c3 is the CAMERA's view-projection and is the same
   matrix whether the shader feeds it a world position or an object position it
   transformed one line earlier, which is what this title's world shaders do
   (a row-major 4x3 at `vc(8..10)`). Over the twenty `.xtr` traces and 46,820
   accepted draws, the fraction whose box intersects the frustum it was drawn
   into is **11.7% untransformed and 98.6% placed**, and 100% of them carry a
   non-identity world translation. The `tlasInst=216..722` three parts read as
   "the collector is dropping the buildings" was the DISTINCT MESH count.

   **Shipped**: every TLAS instance now carries the draw's own object->world
   matrix, from the constant rows `config/rt_world_xform.json` names for that
   shader (read out of the microcode by `tools/rt_world_xform_census.py`, which
   is also a coverage gate). `CZ_VK_RT_OBJ_XFORM=0` is the same-binary control.

   **PART 68 RAN THAT SESSION AND TWO MORE.** Every pre-registered prediction was
   met — the hemisphere probe 0.987 -> 0.650, the shipped path 0.8% -> 14.6%
   shadowed, with the `CZ_VK_RT_OBJ_XFORM=0` controls reproducing part 66 exactly
   — and the placement was then EXONERATED offline against hardware
   (`tools/rt_placement_render.py` lands 2.9M placed vertices on Chuck, the
   zombies, the lamp posts and the kerb of hardware's own frame).

   **The remaining defect is the POPULATION, and it has two halves.** The ray
   structure rendered from the player's camera is a flat plain with distant
   buildings — the primary ray sails past the foreground and the factor computed
   behind it is painted onto near pixels ("misaligned", "seen through walls").
   `dyn` costs 17-41% depending on where the camera is (`CZ_VK_RT_DYN_SETTLE=N`
   admits the settled ones: `tlasInst` 2586 -> 3006, zero flushes), and the actors
   are misplaced by the palette approximation — measured on the factor image at
   **100.5 edge pixels per 1000 in the crowd against 10.6 on open road**.
   `CZ_VK_RT_NO_PALETTE=1` removes that artifact and **60% of the world's
   occluders** with it, so exclusion is a diagnostic and the blend is required.

   **THE PLAN IS `docs/rt-remix-plan.md`**, taken from `docs/rtx-remix-prior-art.md`:
   five items in the order they enable each other — bind the BLAS to the persist
   store (one usage flag), an identity that survives a content change, BLAS refit,
   the palette blend, then retire the workarounds AND re-ask part 67's
   exonerations against the new structure (gotcha 172: the sun, ray length and
   bias were all cleared against a pile at the origin, which is no test).

   **PART 69 BUILT ITEMS 0-3, RAN THE SESSION, AND THE ANSWER CHANGES THE SUBJECT:
   THE OCCLUDER SET IS NO LONGER THE DEFECT.** The records are `phase5-notes.md`
   §6da (what was built) and **§6db (the session and the two findings)**; the
   document to execute is **`docs/archive/part69-night-plan.md`, §3**; the hand-off is
   `docs/archive/part70-kickoff.md`; the lessons are gotchas 403-410.

   **THE PRIMARY RAY RESOLVES THE REAL WORLD.** `CZ_VK_RT_FACTOR_DEBUG=18` renders
   the primary ray's hit distance, and at `CZ_VK_RT_DYN_SETTLE=0` (`tlasInst=3366`,
   `flushes=0`) it is a recognisable depth image — Chuck's silhouette, both lamp
   posts with their arms, the power lines, the gantry, the fence, the hills behind,
   octiles spread across the range. Part 68 read the same instrument class as *"a
   flat plain with distant buildings — no vans, no wrecked cars, no fence, no
   Chuck"*. The population work fixed exactly that.

   **AND THE SHADOWS ARE STILL WRONG.** The operator, on the shipped pair: *"the
   shadows was under them not placed in the right way and passing through thing it
   shouldn't"*. The settle-0 arm — the first time the ACTORS were in the structure —
   doubled the shadowed share (18.5% -> 39.7%) and produced a flat slab with a hard
   straight boundary across a container, tyres, cars, a fence and the ground,
   bending at none of them. **Four rounds of occluder work have not moved that
   signature** (gotcha 409).

   ~~**THE LIVE LEAD IS THE SUN**, censused rather than argued: windowed runs latch
   `(-0.364 0.546 -0.755)` and headless runs `(-0.371 0.557 +0.743)`...~~
   **CLOSED IN PART 70 AND IT WAS A CONFOUND** (`phase5-notes.md` §6dc, gotchas
   411-413). The partition was not windowed-vs-headless: **zero of the 36 archived
   RT logs contain a DebugJump request or synthetic input**, so every one is an
   operator run from THEIR save while every run on the other side spawns at a fixed
   story point — two different places and times in a game with a day cycle.
   `tools/xtr_sun_oracle.py` then asked hardware, which states the sun twice in the
   same draw's constant file (`pc(23)` and its own cascade matrix's depth row) and
   agrees with the runtime's own decomposition to **0.00 degrees in twenty of twenty
   traces**. The runtime now reads `c23` directly (`CZ_VK_RT_SUN_SRC=cascade` is the
   control arm) and the two readings agree to 0.0 degrees over 33,332 latches with
   zero rejections. **A DebugJump destination sweep then reproduced the operator's own
   negative-Z sun HEADLESSLY** (destination 3, `(-0.347 +0.520 -0.780)`), so the sun
   depends on where you are in the story and not on whether there is a window.
   **This is an architectural simplification, not a picture fix.**

   **Items 1 and 2 are PROVEN on the operator's machine**: `tlasInst=5001
   blas=8029 (148.6 MB) built=8058 flushes=0` at settle 0, the configuration that
   before them climbed to the 1 GB cap. Item 4 (the settle default, and re-asking
   part 67's exonerations) is still open.

   **Two errors are recorded in place**: the pre-registered edge-density gate is
   RETRACTED — its SIGN was wrong, since several separate actor shadows produce more
   boundary than one smear — and `tools/part69_menu_flicker.sh` shipped a control
   arm that never engaged (gotcha 408).

   **The palette approximation was not an approximation.** The plan's item 3 began
   with an offline census rather than a build (`tools/rt_palette_census.py`), and
   over 2,786 palette draws in the gas-station trace **ZERO reference a single
   matrix** — median 19 distinct entries, maximum 28, in steps of three. §6cx's
   "right for the static world and wrong for a skinned actor" is wrong for both.
   Entry 0 applies a RIGID transform, so it preserves shape and only position can
   be wrong; measured, it collapses the median draw's extent to **1.51 units where
   the blend assembles it at 8.75**, and moves 22.4% of draws by more than a world
   unit (90th percentile 15.46). The blend is now baked into the BLAS vertices with
   the instance carrying only the outer stage. `CZ_VK_RT_NO_BAKE=1` is the arm.

   **And the frustum oracle could not judge it.** The test that carried part 67
   (what fraction of vertices lands in the frustum the draw was issued into) reads
   **96.55% for entry 0 and 96.38% for the blend** — a saturated statistic, because
   collapsing a batch onto one of its own members moves a vertex by metres against
   a hundreds-of-metres test. The width and displacement statistics above are the
   ones with range, and `tools/rt_placement_render.py --blend` is the visual oracle.

   **Items 0-2 shipped with the identity fix the counters demanded.** A counter
   added only to make a suspected case visible (`palConflict`) read **2,364,245
   against 4,718,587 placements**: half of every palette draw is the SAME vertex
   buffer redrawn in the same frame under a DIFFERENT palette, which is the
   batching mechanism itself. A baked mesh's identity therefore includes its
   occurrence ordinal within the frame, and at a matched 4,097 RT passes on the
   headless outdoor route that took **`tlasInst` 682 -> 3,356** with `conflict`
   falling to 2,227. The structure is stable at `CZ_VK_RT_DYN_SETTLE=0` — the
   configuration that used to climb to the cap — with `blas=4493 (78.6 MB,
   built=4509, flushes=0)`, which is item 2's own gate met headlessly.

   **PART 66'S FINDING, which supersedes the part-66 kickoff's §0 entirely:
   THIS TITLE HAS NO SCENE Z PREPASS.** The factor pass reconstructed the
   receiver from the scene depth buffer and fired at the title's own first
   atlas-sampling draw, on the strength of §6u's "233,155 depth-only draws over
   a boot". Walked in ORDER across all twenty `.xtr` world traces
   (`tools/rt_depth_order_census.py`), those depth-only draws are the SHADOW
   CASCADE — a different EDRAM depth surface, its own pitch, edram_mode 5,
   colour mask 0, ~969 a frame — and the scene pass has no prepass at all: its
   **first draw already samples the cascade atlas**, with 0 depth-writing draws
   before it and ~5,200 (2.0M verts) after it. So the depth buffer was at its
   CLEAR VALUE every time the pass ran, which is exactly what ladder modes 8
   and 9 measured. The part-66 kickoff's "the live suspect is the pass's
   texture bindings" is **refuted**, and its mode 12/13 colour evidence is
   **retracted** — `g_colour` was never bound (a three-element write array
   passed with a count of two, which the validation layer reported on the first
   draw of every RT run).

   **The fix, shipped**: the receiver is now the closest hit of a PRIMARY RAY
   from the camera into the same TLAS the shadow ray uses. The TLAS is built
   from the PREVIOUS frame's draws, so it is populated whatever the title's
   draw order is — impossible by construction rather than timed around. It also
   removes the per-resolve invalidation (3.01 passes a frame become 1). Its
   known cost: pixels covered by skinned actors or alpha-tested foliage take the
   factor of the surface behind them, because those meshes are not in the TLAS —
   the same hole that already makes them cast no shadow, and buying them back
   fixes both halves at once. `CZ_VK_RT_FACTOR_SOURCE=depth` is the control arm
   and **its expected result is no shadows at all**.

   **THE FIVE OPERATOR SESSIONS RAN, AND THEY LOCATED THE DEFECT.** §6cx §7-8.
   In order: the operator found a **427-pixel vertical misalignment** in one
   sentence on the first arm (fixed; part 65's spatial control was a horizontal
   stripe and structurally blind to it, gotcha 394); `CZ_VK_RT_FACTOR_READBACK`
   then read our own factor image directly and settled four links in ninety
   minutes — poison 100.0% shadowed (the instrument's own control), the stripe
   pair a clean transpose in both axes, the primary ray finding a receiver on
   **85.2%** of the screen with a mask matching the captured frame's skyline, and
   the real path at **0.9%**; four arms on the shadow ray exonerated its length,
   its bias and its direction; and mode 20 — hemisphere occlusion from eight
   FIXED directions, the sun not involved — read **97.3% fully open, mean 0.987**.

   **THE ANSWER: no direction above a receiver is occluded, so no sun vector
   could ever have produced a shadow. The TLAS is effectively a ground plane.**
   The sun, the ray, the bias, the length, the world reconstruction (mode 2's
   checker is perspective-correct and world-locked), the alignment and the
   injection are all exonerated by measurement.

   **Two retractions from those sessions, both mine**: "the ray length is the
   biggest effect yet" was read off a frame-1228 partial file and reads 0.9%
   complete (gotcha 384, quoted at the operator earlier in the same session);
   and session 3's skyline silhouette was read as proof the TLAS contains the
   world — **a bare ground plane produces the identical silhouette** (gotcha 395).

   **PART 67'S FIRST MOVE IS A CENSUS, NOT A BUILD, and both halves are
   offline**: what the ~700 accepted instances ARE (a histogram of their vertical
   extents says in one pass whether the structure is a flat sheet), and which
   filter eats the buildings — `collected=10.9M skips: dyn=19.0M alpha=3.2M
   bounds=5026`, i.e. `dyn` is 57% of every draw the collector sees and `alpha`
   10%. `tools/rt_depth_order_census.py` is the model: the `.xtr` traces say what
   hardware draws for the scene, and our own counters say what we did with each
   class.

   **WHAT PART 65 SHIPPED.** Route (b) is complete end to end: the census (126 pixel shaders, 140
   fetch slots, measured against hardware's own register file in twenty `.xtr`
   world traces — the plan guessed "a dozen"), the shader substitution
   (`tools/patch_rt_shadow_hlsl.py`, a second SPIR-V cache, exactly 126 of 449
   modules differ), the factor pass (`runtime/gpu/rt_factor.hlsl`) and the tier
   ladder (LOW half-res 1 ray / MEDIUM full-res 1 ray / HIGH four rays over the
   sun's disc). **What is owed is one operator session**,
   `tools/part65_operator_session.sh` — arm 1 is the poison positive control and
   GATES the other two, arm 2 is the live panel toggle on one scene. The
   questions are about SHAPE (do lit surfaces stay lit, do shadows sit under
   their casters, is there acne, do shadows detach), because that is the class
   part 64 proved a headless statistic cannot answer.

   **Proven and not to be re-derived**: the shadow ATLAS SNAPSHOT is where the
   title's shadow term reads and needs NO shader patch (`CZ_VK_SHADOW_FILL=0.0`
   → outdoor median luma 80.61 → 61.43, `=1.0` → 81.46); the convention is
   STANDARD (near = occluder); the whole BLAS/TLAS/ray-query path reaches that
   term (`CZ_VK_RT_POISON=1` → 61.18 against the fill's 61.43); and the plumbing
   engages and holds (~1,400 BLASes, ~33 MB, zero flushes/collisions).

   **Closed as unworkable**: route (a) SELF-SHADOWS by construction — writing
   the map means every receiver in it is compared against itself, with no
   receiver-side offset available. Five independent knobs (occluder set, union
   vs replace, the light-matrix binding, a bounds gate, a 6.7x bias sweep) all
   land at 64-66 median luma against OG's 80.61. Stills show every LIT surface
   greyed. Do not re-open this by tuning.

   **Real defects found and FIXED along the way, each on a count that does not
   drift, none of which moved the picture** — keep them, re-buy none:
   junk ±6.3M-unit geometry entering the BLAS (gated); the title's cascade being
   52.8% EMPTY because it draws casters not receivers (`CZ_VK_RT_CASTERS`, now
   the default); and the light matrix bound by RECENCY when the cascade pass
   carries several distinct c0-3 per slice (0 slices with one against 28,704
   with several) — now bound by DATAFLOW with the scene pass as oracle
   (`CZ_VK_RT_ANY_MATRIX=1` is the control).

   **The one untested hypothesis**, kept as the sole reason to revisit route (a):
   a slice's content written to the right atlas QUARTER but paired with another
   cascade's matrix. The distinctness counter cannot catch it — it verifies one
   matrix per slice, not that the matrix belongs to that slice. The test is a
   per-cascade-index content comparison between our traced quarter and the
   raster quarter it replaced.

   **Route (b), BUILT in part 65** (§6cw): compute the factor per RECEIVING
   PIXEL in screen space and patch the atlas-sampling pixel shaders to read it.
   The defect is impossible by construction, and it is the only route that can
   do soft or per-pixel shadows. Everything part 64 built is reused unchanged,
   and three of that part's hardest problems do not exist here — the
   slice<->matrix pairing (only the sun's DIRECTION is used), the depth
   convention (nothing is written to a depth buffer) and the occluder set (the
   reason to prefer the title's own casters was a property of writing the map).
   `CZ_VK_RT_ROUTE=a` restores part 64's atlas trace as the control arm.


0u. **[STILL OPEN (2026-12-19 audit): two bounded residues, parked]** **THE DoF COMPOSITE — DOWNGRADED IN PART 42: the "hardware contradiction"
   mostly dissolved, and what remains is two bounded residues.** Part 41's
   framing ("hardware runs the same shader/constants yet its 40-60 m storefront
   is legible — a compensating term is unlocated") was measured in part 42 and
   came apart: (a) OUR constants match hardware's on every recoverable register
   to the printed digit (`CZ_VK_PSBIND_PC` — the instrument already existed;
   pc81 differs only as the focus-dependent placement of the same 80-wide
   band); (b) the worked alpha math gives ~95% blur at 50 m on BOTH platforms
   (`saturate(2×(viewZ−pc81.z)/80)`); (c) the gather's tap radius is ~ZERO on
   both sides (s1 measures neutral 0.5, so blur640 ≈ the half-res downsample);
   (d) **hardware's own R4 PNGs are soft at range** — the "legible storefront"
   was high-contrast signage surviving a 95% half-res lerp, read against OUR
   patternless flat-textured walls, i.e. item 00i wearing this item's clothes.
   `docs/phase5-notes.md` §6bv. What stays open, at reduced priority:
   * the fmt6 byte-split depth serving (the gather's 8 depth-edge taps read
     depth AS 8_8_8_8 bytes and we serve the float image — part 36's
     231-fetch class). Shapes edge weights/halos, not the field-wide blur.
     Still the right fix to build, with its own arm and counter.
   * pc255.x at the gather (the taps' depth-compare threshold) is 0 on our
     side and UNRECOVERABLE from the traces (loads from CPU-written
     `032B6000` — NOT a resolve destination, that theory is refuted; the
     provenance-printing `xtr_draw_constants.py` now names such addresses).
   Do not clamp CoC or hack constants; the composite is behaving as designed
   on both platforms.


00d. **[STILL OPEN (2026-12-19 audit): `topology-08773` still appears under validation (seen again in the fork's 2026-12-16 validation run, `macos-build-setup.md`)]** **THREE OF THE FIVE VULKAN VALIDATION DEFECTS ARE CLOSED (part 26); TWO REMAIN.**
   The tally on the outdoor route is now **20 `VkGraphicsPipelineCreateInfo-Input-08733`
   and 6 `VkGraphicsPipelineCreateInfo-topology-08773`, and nothing else** — quote that as
   the standing gate.

   * `VkImageMemoryBarrier-image-03320` (20) and `VkImageViewCreateInfo-subResourceRange-01021`
     (4) were both found by READING once the layer named them, and both went to 0:
     `Barrier` now names DEPTH and STENCIL together on a depth/stencil format, and
     `CreateImage` takes the image type from the VIEW type instead of from the depth extent.
   * `vkCmdDraw-None-09600` (14) needed a run, and it needed OBJECT NAMES to be readable at
     all — `VkImage 0x2350000000235` names none of the five places this renderer creates
     images. `VK_EXT_debug_utils` now comes in with the layer and the next run printed
     `[resolve snapshot 14A7A000 96x45 slot 32]`, with the other thirteen a halving chain
     (64x22, 32x11, 32x5, 32x2, 32x1) — one bloom pyramid, every snapshot created
     mid-frame. **The defect was the PUBLISH ORDER**: a snapshot's descriptor was written
     before the fill-and-transition recorded into the frame's command buffer, so between
     the two there was a descriptor claiming `SHADER_READ_ONLY` on an image still in
     `UNDEFINED` — undefined content for anything indexing it, and with a bindless heap
     "nothing indexes it" is an argument rather than a guarantee (gotchas 255, 256).
     Transitioning in an immediate submit before publishing takes it to 0.
   * **Still open, and both are pipeline-creation rather than per-draw:** `Input-08733`
     (a vertex attribute at Location 15 declared `R32_UINT` where the shader input is a
     float `vec4`) is very likely the deliberate `USCALED`/`SSCALED` decision seen from the
     layer's side — read it against gotcha 122 and MEASURE before changing it.
     `topology-08773` is a `POINT_LIST` pipeline whose vertex shader never writes
     `PointSize`, i.e. point size is undefined for those draws; 6 pipelines.

3c. **[STILL OPEN (2026-12-19 audit): never re-tested]** **The pause menu is sheared and broken in STILL CREEK and perfect in the
   SAFEHOUSE.** Same menu, same shaders, different world state — so it arrives with its
   own control, which is rare. The paper becomes a trapezoid with stray white polygons
   and thin black lines, i.e. garbage GEOMETRY rather than a texture fault. Part 13
   established that this title sub-allocates its whole UI out of ONE dynamic vertex
   buffer via `VGT_INDX_OFFSET`, so a busier scene sharing that buffer is the obvious
   place to look: an offset that drifts, or a buffer that wraps.

4b. **[STILL OPEN (2026-12-19 audit): never re-measured]** **A KNOWN-WRONG TEXTURE PATH FIRES 1,337,658 TIMES IN ONE OUTDOOR RUN, and it has been
   counting quietly the whole time.** The counter names its own defect:
   `texture: snapshot served at the surface PITCH, not the fetch's declared size — texture
   coordinates would be scaled wrong`. Found incidentally while running
   `CZ_VK_TEX_CENSUS` for 0a-i; nobody had looked at it because the census needs
   `CZ_VK_STATS=N` as well and so had effectively never been read.
   Same run: `texture: colour fetch served by a DEPTH resolve snapshot` 10,956, and
   `texture: uploaded entirely BLACK (the guest has not written it)` 250.
   None of these is diagnosed. All three are cheap to start on because the counter already
   says which fetch and the census's per-address table prints the extent and format —
   and a wrongly scaled texture coordinate is exactly the kind of defect that reads as
   "the art looks a bit off" rather than as a bug. **Read this before working 3, 4 or 6**:
   it may be the mechanism behind one of them rather than a fourth separate thing.

6. **[STILL OPEN (2026-12-19 audit): the grading LUT colour difference was never closed]** **The last picture difference: colour is flat and green-shifted** (§6ad item 2).

   **PART 27: THE GRADING LUT IS REAL, IT IS APPLIED, AND THE INDEX RESPONDS TO THE
   CLOCK.** The whole chain was walked end to end for the first time.

   * The 15 grades ship as `cc_01..cc_15.bct` inside `data/streamedassets.big`, LZX
     compressed. `tools/big_list.py --extract` plus `tools/big_decompress` recovers them;
     each is **131,120 bytes = a 48-byte header + a 32-cubed RGBA LUT unrolled into a
     1024x32 strip**, and TILED (see `docs/big-archive-format.md`).
   * **They are not 15 distinct grades.** By content: `cc_01 == cc_04`, and
     `cc_07..cc_13` are one grade — roughly five distinct looks across the fifteen slots.
   * **The runtime binds one**, `1024x32` at slot 4, to `ps_114c4965eaabd54c`, exactly one
     draw a frame. The title renders its live LUT into three surfaces (`14338000`,
     `14359000`, `1437A000`) which hold identical bytes while no transition is running.
   * **The content served is an EXACT byte match to a disc LUT — mean |delta| 0.00** —
     against a field where the runner-up is 16 away and the furthest is 110, so the match
     is a measurement and not a coincidence.
   * **And the index tracks the clock**: with `DISABLE TIME OF DAY` the bound LUT is
     **`cc_03`**; with the clock running it is **`cc_01`**, stable over five samples across
     two minutes. Freezing the clock changes the chosen grade, which is what says the
     selection is driven by time-of-day state rather than being a constant.

   **WHAT IS STILL NOT ESTABLISHED, and the capture cannot settle it.** Whether the index
   we pick is the index HARDWARE picks at the same in-game time. `w1_spawn` (7:53 am)
   binds its LUT at `180CC000`, which is a RESOLVE DESTINATION there as well — so the
   trace's `MemoryRead` carries whatever the allocator left, not the resolved pixels
   (gotcha 113). Read tiled it is 16 of 31 monotone on the neutral diagonal; read linear,
   15-18 of 31. **A LUT is monotone in every channel under the right layout, and this is
   monotone under none, so those bytes are not a LUT** and the best disc match is a
   meaningless 55.6. The capture is not omniscient — the same lesson as gotcha 263, in a
   different subsystem.

   **One thread worth stating without over-reading it:** our served LUT matches a disc LUT
   EXACTLY, i.e. we snap to one grade with no blending, and the title keeps THREE LUT
   surfaces, which is the shape of a cross-fade. If hardware blends between adjacent
   grades and we snap, colour would be right at the endpoints of each time band and wrong
   in between — which is the sort of thing "colour is flat" describes. **There is no
   evidence either way yet**; establishing it needs a capture taken during a transition,
   or the guest code that writes those three surfaces.

   Much improved by part 14 and not closed. The tone map's LUT is what §6s proved this
   frame depends on completely.

## Item 0z(b) — a killed zombie's body drawn as a BLACK, FACETED mesh (operator, 2026-09-09; NOT the mirror)

**[STILL OPEN: never investigated]**

Reported during part 106's mirror eye test: after a dismemberment kill (katana) or a kill
by Bob, the corpse on the ground renders its torso as a black, faceted blob while the
arm, hand and shoes are lit normally, for as long as it lies there
(`~/DR2CZ-troubleshooting/play/p106_mirror_on/burst03_*`, frames 46909-46921; the F9 at
47442 is a normal corpse for contrast). **Reproduced with `CZ_VK_NO_STORE_MIRROR=1`
(`p106_mirror_off2`), so it predates the mirror** and is its own item. Shape: per-triangle
shading differences on a black surface, i.e. wrong or flat normals, or a material/
texture the corpse switches to on death that we render black — not a placement or
stale-stream defect (the mesh is where it should be and moves with the ragdoll). Not
every corpse: burst 2's body by the wall is normal. First instrument: the draw-ID pass
(`CZ_VK_DRAW_ID`, F9) on a black corpse to name the draw, then its shader pair and
textures against a capture of the same material in Xenia (gotcha: ask the oracle first —
does Xenia draw the corpse black too?).

## Item 0af — the AMD in-game BLACK SQUARE survives v1.0.2, and it CLEARS ON A COMPOSITOR EVENT (operator, 2026-09-09)

**[STILL OPEN (2026-12-19 audit): AMD only, never reproduced elsewhere]**

The operator's verdict on the v1.0.2 cold run on czamd was "everything is perfect... no
longer any stutter", then, asked specifically: **"The in game black square is still
there but no one talked about it in their issues only happened to me"**. So it survives
part 106's store mirror, part 107's fence park and the cold-cache rebuild, and it is
still a population of ONE machine and one reporter.

**THE NEW EVIDENCE, and it is the most useful thing anyone has said about this defect:
the operator clears it by ALT-TAB or Win+PrintScreen.** Neither of those touches our
rendering — they are window-manager and compositor events that force the surface to be
re-acquired and repainted. That points at the PRESENT path (swapchain image reuse, a
stale acquired image, or the compositor's own copy) and AWAY from the rendered image,
which is where every earlier guess on this item has looked. **Design the next arm on
that**: `CZ_VK_NO_SWAPCHAIN=1` (the blit-through-SDL control) is the first bisection,
then the present mode — czamd ran **MAILBOX** on the laptop and **FIFO** on czamd
tonight, and mailbox's "newest finished frame wins" is exactly the mechanism that can
leave a stale image on screen.

**The driver hypothesis is REFUTED by the log, and cheaply.** The operator wondered
whether it was "just because I didn't do the driver update for probably more than a
year". Tonight's run prints
`[vk] driver: AMD proprietary driver — 26.8.1 (AMD proprietary shader compiler)
(driver id 1), conformance 1.4.0.0` with `Vulkan 1.4.315`. A driver a year old could not
report Vulkan 1.4 at all — 26.8.1 is roughly a month old. **Do not spend an operator
sitting on a driver update for this.**

**Shipping decision for v1.0.2** (the operator's): keep it in the notes as a known issue
and give players the workaround they use themselves — alt-tab out and back, or
Win+PrintScreen — while it is fixed. It has never appeared in a public issue.

Related: the main-menu zombie flicker on the same box (item 00's carry-over, and
`tools/part69_menu_flicker.sh` still has never run with a working control) — the two may
be one thing, and a present-path cause would explain why a MENU is affected at all.


## Item 0aa — open public player reports

The fixed reports from this list (#1-#3 and #6) are in `fixed-issues.md`.

4. **"Audio during the last few cutscenes is turned off"** — **PARKED, awaiting a
   player's log (operator decision, 2026-09-09: *"we will not be able to reproduce;
   we'll just say to players that if they get that, to send their logs"*).** One
   player, no specs; the v1.0.2 notes ask for `cz_runtime.log` from anyone who hits
   it; read `CZ_XMA_DECODE_LOG`'s REFUSED counter and the `[audio]` lines first when
   one arrives. Was: **"Audio during the last few cutscenes is turned off"** (one finished playthrough,
   no specs given; the operator never saw it). Not the prologue sync-point silence above
   (that one is downstream of a stall and the scene there does not advance). A
   late-game cinematic that PLAYS silently is either the XMA context running dry (the
   `CZ_XMA_DECODE_LOG=1` REFUSED counter, or a loop the hardware-loop import from Case
   West mishandles) or the mixer dropping a voice. Ask the reporter for `cz_runtime.log`
   from a v1.0.2 build first — that file exists now for exactly this.
5. **Chainsaw dismemberment "not working properly"** — KNOWN, engine-side, also in Case
   West; the operator is on it and has said so publicly. Related: item 0z(b) (black corpse).
