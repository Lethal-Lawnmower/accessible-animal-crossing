# Navigation research carried over from the previous project

Written 2026-11-07. This is an index and summary of the previous project's
navigation, movement, physics and collision research. It is the starting
point for the navigation rewrite. Nothing here is implemented yet.

## How to treat this material

- The old research is **leads, not truth**. It was done against an older
  copy of the decompilation and the old port (0.9.3 plus a diagnostic
  build). Every claim we rely on must be checked again against this
  repository's source before it shapes code.
- Spot check, 2026-11-07: the key functions are at the same places in this
  source. `mCoBG_AdjustActorY` is at `src/game/m_collision_bg.c:381`,
  `mCoBG_GetWallPriority` at `:1076` with the same `flag |= 1 << (u64)unit`
  at `:1112`. The walk and dash speed constants 4.875 and 7.5 are in
  `src/game/m_player_main_walk.c_inc:160-162`. Furniture collision
  registration `aMR_RegistMoveBg` is at `src/actor/ac_my_room.c:1015`.
- The old pathfinder, obstacle grid and their conclusions are not ported
  (scope decision, 2026-11-06). The research below is what the old project
  learned about *why* that design failed and how the engine really works.
- The old research folder also holds harnesses: `navigation-tests/`
  (Python) and `portable-tests/` (Node models that compile original game
  functions and compare them). They may be reused as ideas; their licences
  and provenance must be checked before copying any into this repository.
  The old folder contains a ROM and saves; never copy those.

## Where the documents are

In the previous project, under `research/`. Read in this order:

1. `NAVIGATION_RESEARCH_STATUS.md` (latest status, 2026-09-29): what was
   established, its limits, and "continue here".
2. `LEGACY_DOCUMENTATION_AUDIT.md`: 12 older claims shown to be wrong.
3. `ENGINE_NAVIGATION_DEEP_DIVE.md`: movement, ground, walls, acre
   crossing, NPCs, world changes, furniture, entrances, proposed contracts.
4. `NAVIGATION_BRAINSTORM_AND_AUDIO_CONTRACT.md`: the user's requirements,
   and what the old navigation click actually meant.
5. `BUILDING_ENTRANCE_AND_NAVIGATION_CONTRACTS.md`: per-building entry
   conditions, and proven targeting errors in the old navigator.
6. `NAVIGATION_WORLD_DATA_AUDIT.md`: what world data exists in RAM before
   the first save, and eight proven defects in the old navigator.

Topic documents, same folder: `MOVEMENT_STATES_AND_COLLISION_FLAGS.md`,
`MOVEMENT_ENGINE_TRACE_AUDIT.md`, `COLLISION_AND_APPROACH_RESEARCH.md`,
`COLLISION_RESPONSE_AND_REPLAY.md`, `REGISTERED_DENSE_AND_TERRAIN_RESEARCH.md`,
`WALL_CROSSING_AND_CONTACT_VALIDATION.md`, `WALL_ENDPOINT_VALIDATION.md`,
`STATIC_WALL_PREDICTION.md`, `GROUND_PREDICTION_VALIDATION.md`,
`BG_STAGE_VALIDATION.md`, `LIVE_*` (live captures: tree collision, house
round trip, input, geometry, acre crossing), `PUBLIC_BUILDING_APPROACH_GAP.md`,
`NEXT_DOORWAY_TESTS.md`, `NAVIGATION_FIXTURE_READINESS.md`.

Older material (May 2026, several parts corrected by the audit above):
`source/docs/RESEARCH_nav_mod_internals.md`, `REFERENCE_system_map.md`,
`RESEARCH_door_and_river.txt`, `RESEARCH_building_entrances.txt`,
`CHANGES_pathfinder_terrain.txt`, `ANALYSIS_nav_rewrite_drift.md`,
`LINUX_BUILD_AND_NAVIGATION_RESEARCH.md`.

## What the engine actually does (summary of the old findings)

This is the old project's picture. Where the 2026-11-30 re-check below
found a difference, the re-check wins; the main ones are marked here.

Labels: *source* means read in the code; *tested* means original functions
compiled in a small test with supplied inputs; *live* means seen in a running
game. None of it was checked against this repository's build yet, apart from
the spot check above.

**Movement is continuous and history-dependent, not tile steps** (source).
The player turns gradually toward the stick direction, accelerates by about
0.609 and brakes by about 0.326 per update, with target speed 4.875 (walk) or
7.5 (dash) times stick strength, divided by a slope factor that uses *squared*
length. Speed is cut by the cosine of the heading error. Heading, visual
facing, speed and animation are separate values. Zero speed does not mean
no movement: collision push and outside forces (for example the postman's
wings) still move the player.

**Ground contact depends on the previous frame** (source, tested). Walking
downhill keeps contact only if the player was grounded and the drop is no
more than the horizontal move. Water is handled separately. A tile is not one
surface: a tile can be split into triangles with different materials (bridge
and river within one tile), and height comes from four triangles, not a
smooth blend.

**Walls are ordered** (source, tested on 22,028 cases). The player's wall
check runs a distance pass, an ordered endpoint pass and a crossing pass,
using height bounds, previous position and approach side. A contact can be
recorded without any push. Only two contact slots exist, so they are not a
list of nearby obstacles.

**Trees, rocks and other column items make extra walls between neighbours**
(source, tested). A gap between two circles is not proof the player fits
through. Player collision radius is 18 world units.

**A known ordering bug in the wall-priority code** (tested). With 33 or more
equally distant walls it repeats or skips walls. Live captures never had more
than 7 walls, so it does not explain old failures. Track it; do not "fix"
game behaviour.

**Acre crossing is a scripted transition** (source; *corrected 2026-11-30*:
the 0.65 is per stick axis, the 40 degrees is body facing, and with the
port's borderless acres setting, on by default, there is no scripted
crossing at all). It needs stick strength
above 0.65, facing within about 40 degrees of the edge, an eligible boundary,
and no NPC within 6 units; then the game moves the player itself over 36
updates. Gentle steering may never trigger it.

**World data exists before the first save** (source, live). `Save_Get` reads
RAM, not the memory card. The town, foreground items and resident identities
are in RAM after generation; resident homes are assigned later in start-up.
Navigation must use live RAM, never a card file, and must not need a save.

**The world changes during play** (source). Chopping a tree writes a stump
and changes collision data. Dashing can erase flowers. Some writes do not set
the field-changed flag, and reading the item table clears that flag, so it is
not a reliable change counter. Actors unloading can put items back into the
field.

**Buildings have separate entry rules** (source, tested). Each building has a
different position offset, entry circle, required facing and action:
shops need the player still walking into the door; the post office and Able
Sisters need facing plus A (*facing added 2026-11-30*); the museum and police station need the player to accept a
door request; resident houses check the item in front plus A; player houses
depend on which of the four slots it is. The old navigator aimed at wrong
points for three shop stages and then rounded targets to tile centres, which
can move a point further than the entry circle's size.

**NPCs move on their own schedules** (source). A villager is a moving target
whose actor can unload and reload; identity must use the game's own
comparison, not a pointer or roster slot.

**Furniture is moving collision** (source). Registered furniture uses live
position, rotation and uneven extents; rotating or pushing it changes
collision without re-registering. Indoor navigation was never tested live.

**Collision queries have side effects** (source). They use shared scratch
memory and write to actors, so the game's own collision functions cannot be
called freely to test a planned route.

## Why the old navigator failed (proven, from the audits)

- A yes/no tile grid stood in for real movement and collision.
- The grid was first built before resident homes and final items existed.
- Villager house footprints were placed one tile south of the real house.
- Shop entrances used wrong offsets; targets were rounded to tile centres.
- "Nearest walkable tile" snapping could pick a tile up to eight away and
  unconnected, and the pathfinder cleared blocked start and goal tiles.
- "Arrived" was announced from tile counts, without checking facing, the door
  action or the scene change.
- The tick sound meant only "crossed a tile boundary", not progress.
- Pathfinder limits (non-optimal heuristic, a full heap dropping entries,
  64-segment cap) could truncate routes silently.

## Re-check against this source (2026-11-30)

Source reading only, by three read-only subagents at the user's request,
reviewed here; surprising points were re-read by hand (marked *checked*).
Nothing was built or run for this pass. Line numbers are this repository's.

**Which files count.** `CMakeLists.txt:164` drops every `src/AUS/` file, so the
PC build uses the non-AUS copies. The old research sometimes cited the AUS
copy (*checked*). `BUGFIXES` is defined globally (`CMakeLists.txt:110`), so
`#ifdef BUGFIXES` branches are what runs.

### Ground and wall collision

| Old claim | Result | Where |
|---|---|---|
| Ground correction and downhill-follow rule | Confirmed | `src/game/m_collision_bg.c:381-419` |
| "old ground height" is actor height plus offset, not terrain | Confirmed | `m_collision_bg.c:1829-1830` |
| Per-triangle materials in one tile | Partly: wood bridge and river bank split by triangle; **stone bridge does not** (always stone) | `m_collision_bg.c:1498-1606` |
| Height from four triangles, not a smooth blend | Confirmed | `m_collision_bg.c:232-252, 1284-1376` |
| Three height queries with different tie rules | Confirmed; general and ground-pass break ties differently, water uses a third | `m_collision_bg_info.c_inc:21-44`, `m_collision_bg_water.c_inc:1-33`, `m_collision_bg.c:1689-1712` |
| Player wall passes: distance, ordered endpoints, crossing | Confirmed; non-player order differs | `m_collision_bg.c:1120-1220` |
| Touch without push; two contact slots | Confirmed (touch band 2.7 units; a third direction is dropped) | `m_collision_bg.c:503-527, 844-851`; `include/m_collision_bg.h:324` |
| Wall-priority shift bug | Confirmed, and earlier than thought: the shift is 32-bit, so it breaks from 31 walls | `m_collision_bg.c:1076-1118` |
| Connecting walls between neighbouring trees and rocks | Confirmed, includes diagonals, only when on the ground | `m_collision_bg_wall.c_inc:599-662` |
| Collision code uses shared scratch and moves actors | Confirmed; `mCoBG_ScrollCheck` tests one endpoint in a 3x3 area, not a route | `m_collision_bg.c:60-62, 1224-1282`; `m_collision_bg_info.c_inc:116-186` |
| Temporary growing circles (digging, signs) | Confirmed; three slots | `m_collision_bg_column.c_inc:1-134` |
| Chopping changes collision | Confirmed; the stump itself blocks as a column (radius 10 or 18) | `m_collision_bg_rewrite.c_inc:42-74`, `m_collision_bg_column.c_inc:207-224` |

New findings that the old research missed:

- **Only 16 column slots, filled by every tile scanned** (*checked*,
  `m_collision_bg_column.c_inc:290-304`, array at `m_collision_bg.c:49`).
  The slot counter advances for every tile, empty or not. With a 5x5 or 7x7
  scan, trees and rocks after the 16th tile are not checked at all. The AUS
  copy counts only real columns, but the PC build doesn't use it. When the
  larger scan is used (it depends on the check range,
  `m_collision_bg.c:1803`) and whether it matters for the player in practice
  is not yet known. Either way, our model must follow the game as built, not
  an idealised version.
  *Settled for the player, 2026-11-30:* the scan size comes from the check
  range (3x3 for a range of 40 or less, `m_collision_bg.c:1808`), and the
  player always checks with range 18 (`m_player_common.c_inc:2578-2584`),
  so the player uses 9 slots and never reaches 16. The live capture agrees:
  210 geometry snapshots, all 3x3, column count always 9. The limit can
  still matter for actors with a larger range.
- **The player skips all wall checks above 100 units of movement per frame**
  (*checked*, `m_collision_bg.c:1233`).
- Columns are ignored when the previous position was already inside them,
  and short columns (top less than 3 above the feet) are ignored.
  Column sizes: trees +30 to +80 high; rock +31.5; mailbox radius 15; placed
  signboards radius 19 and only the reserved signboard spot radius 10
  (*corrected 2026-11-30*, `m_collision_bg_column.c_inc:236-262`) (`m_collision_bg_column.c_inc:207-310`).
- `mCoBG_VirtualBGCheck` (`m_collision_bg.c:1954`) runs a full check on a
  dummy actor. It could test one step ahead, but shares the scratch memory.

### Player movement, acre crossing and town data

| Old claim | Result | Where |
|---|---|---|
| Frame order: frame count, object collision, clear, actor updates | Confirmed; only while no menu is open, and some actors move only when not culled | `src/game/m_play.c:526-535`, `src/game/m_actor.c:496-572` |
| Actor deletion is staged; items can return to the field | Confirmed; the return write does not set the change flag | `m_actor.c:171-178, 867-923` |
| Walk turning, target speed 4.875/7.5, squared slope factor, cosine cut | Confirmed | `src/game/m_player_main_walk.c_inc:131-221` |
| Accelerate 0.609, brake 0.32625 per update | **Differs on PC**: both are multiplied by the frame-time factor | `m_player_main_walk.c_inc:184, 189` (*checked*) |
| Position update adds half of speed plus collision push | **Differs on PC**: also multiplied by the frame-time factor | `m_actor.c:103-112` |
| Postman wings push within 60 units | Confirmed; NPCs are eligible too, not only the player | `src/actor/npc/ac_npc_post_man_move.c_inc:158-175` |
| Run and dash reuse walking; dashing can erase flowers | Confirmed (1 in 4 chance per footstep on a flower) | `src/bg_item/bg_item_common.c_inc:87-114` |
| Acre crossing: stick above 0.65, facing within 40 degrees, no NPC within 6 units | **Differs**: 0.65 is per stick axis; the 40 degrees is the player's facing, not the stick | `src/game/m_player_common.c_inc:1526-1736, 3671-3723` |
| Town and items exist in RAM before the first save | Confirmed | `include/m_common_data.h:345`, `src/game/m_field_make.c:1434-1528` |
| Villager house one tile north of its recorded home tile | Confirmed | `src/game/m_npc.c:2752-2754` |
| Player-house ownership set during house selection | **Differs**: set after the guide leaves, at the end of the intro | `src/actor/ac_intro_demo_move.c_inc:172` |
| Some field writes skip the change flag; reading clears it | Confirmed | `src/game/m_field_info.c:1309-1321, 1567-1571` |
| Tile 40 units, acre 16 by 16 tiles, 7x10 table, 5x6 playable | Confirmed | `include/m_field_info.h`, `include/m_field_make.h` |

New findings that the old research missed (the old project used port
0.9.3, before these features):

- **Borderless acres** (*checked*, `src/game/m_player_lib.c:16-28`,
  `pc/src/acgc_settings.cpp:343-362`). A port setting, **on by default**
  (`gameplay.borderlessAcres`, `pc/src/acgc_settings.cpp:241`). When it is
  on (outside the first intro and title demo), there is no scripted acre
  crossing: the player just walks over, crossing is detected by the acre
  number changing, walking uses a different collision variant, and actors
  stay loaded further away. The new navigation must handle both settings.
- **Variable frame time** (*checked*, `src/graph.c:424-440`). Movement is
  scaled by real elapsed time (capped at 4 frames' worth; the speed-up
  option multiplies it). Some braking constants are not scaled, so stopping
  distance depends on frame rate. Navigation must work from positions, never
  from frame counts.

### Buildings, villagers and furniture

The build is the USA version (`CMakeLists.txt:107`). Offsets are from the
building actor's position; facing is the player's body facing. All checks
were read in source; none were tried in a running game.

| Building | Entry rule in this source | Change from old notes |
|---|---|---|
| Nook's Cranny | Within r²<550 of (-38,+42), facing 90-180°, walking with heading 90-180° and speed above 0, shop open | Confirmed; when closed, the same spot starts a "closed" talk |
| Nook 'n' Go | r²<260 of (-14,+76) plus facing; r²<800 only opens the door | **Outer band was missing** (*checked*, `src/actor/ac_conveni_move.c_inc:56-79`) |
| Nookway, Nookington's | r²<240 of (-38,+96) plus facing; r²<820 opens the door | Outer band was missing |
| Post Office | r²<360 of (-40,+50), **facing 90-180°**, A pressed | **Facing was missing** (*checked*, `src/actor/ac_post_office_move.c_inc:89-96`) |
| Able Sisters | As the Post Office, and **closed from 2:00 to 7:00** (A then gives a talk) | **Facing and hours were missing** (*checked*, `src/actor/ac_needlework_shop_move.c_inc:208-211`) |
| Police Station | r²<1100 of (+24,+40), facing 180-270°, accept the door request | Confirmed |
| Museum | r²<1100 of (0,+100), facing 135-225°, accept the door request | Confirmed |
| Player house | Side from house number; r²<1600, a half-plane test, facing by side, A | **More conditions than recorded** (`src/actor/ac_my_house_move.c_inc:157-193`) |
| Villager house | The tile in front must be that villager's house, plus A; if they are out, a talk instead | Confirmed (`src/actor/ac_house_move.c_inc:258-288`) |

Also confirmed:

- Buildings write their placeholder items into the field when they load
  (`src/game/m_field_info.c:1323-1361`), without setting the change flag.
- NPCs have collision check modes, can skip collision in cutscenes, and
  arrive within 72 units by default. Identity uses the game's comparison of
  four IDs (`src/game/m_npc.c:225-234`).
- Furniture registers live position, rotation and uneven size; height for
  standing on it is taken from the last matching registration, not the
  highest; at most 5 contacts (`src/actor/ac_my_room.c:1015-1041`,
  `src/game/m_collision_bg_move.c_inc`). In shops, furniture without collision
  is still registered.
- Each building sets its own ground height table, and the museum raises the
  ground by 35, so the walkable ground around buildings comes from those
  tables, not only from the field items.
- Not yet checked: the Cranny's opening hours (`mSP_ShopOpen`).

## Using the game's own collision as the judge (2026-11-30)

Source study by a read-only subagent; the key facts were re-read here
(*checked*). Nothing built or measured yet.

**Recommendation: a hybrid.** Let the game's own collision code decide
where one step ends, through a small wrapper, and model only what happens
before collision (turning, speed, frame time, slope, villager pushes). Do
not re-implement the collision resolver: it is thousands of lines of
order-dependent code, and the old project's independent models never became
a full predictor.

Why `mCoBG_VirtualBGCheck` cannot be used as it is
(`src/game/m_collision_bg.c:2090`, *checked*):

- It shares the file's scratch memory (`l_ActorInf`, `l_VecInf`,
  `l_crtutInf`) with the real checks, and some later game calls read that
  scratch without rebuilding it.
- It writes contact records into registered furniture; the room code uses
  those to decide when the player is pushing or pulling furniture.
- It zeroes a dummy actor, whose profile number 0 is the player's
  (`include/m_actor.h:790`, *checked*), so it runs the player branches,
  including our probe's (the existing item-drop caller,
  `src/game/m_tag_ovl.c:2624`, therefore also appears in probe logs when it
  runs in the inventory).
- It returns only the wall part of the correction; tree pushes are written
  straight into the dummy's position, so the wrapper must read that.
- It leaves out the player's previous-frame state, which changes the result:
  previous ground and water flags, previous height, moving-platform state.

What a safe wrapper needs (all inside `m_collision_bg.c`, PC only, marked):
save and restore `l_ActorInf`, `l_VecInf`, `l_crtutInf` and each registered
furniture contact record; seed the dummy from a copy of the real player;
run the player check (and the per-acre edge clamp when borderless acres is
off); read the dummy's final position; keep the probe from logging it; call
it only at the end of a frame. Collision runs only on the game thread.
Estimated cost a few microseconds per call (not measured).

Proof planned: (1) at the end of each frame, re-run the frame's real step
through the judge and require an exact match with what the game did, on
every frame, including walls, corners, trees, furniture and acre edges; and
run the same input with the judge on and off to show it disturbs nothing.
(2) Then predict the next frame from the next input and compare.

**Real play (2026-11-30, ninth capture):** exact in all 79,865 judged
frames of a new-game session with walls, corners, trees, river banks,
furniture pushing and pulling, and acre crossings.

**Non-interference proven (2026-11-30).** A research switch,
`ACC_FIXED_DT=1` (`src/graph.c`, PC only, off by default), makes every
frame exactly one 60 fps frame, which makes the title demo repeat exactly.
Three 95-second title-demo runs: two with the judge off were identical in
all 5,324 matched frames (position, speed, heading, facing, wall results,
action, scene), and a third with the judge on was identical to them in all
5,324 as well, while the judge again matched the real check in all 5,334
of its frames. The judge therefore does not change the game. Limit: the
title demo has no furniture and few walls; the save-and-restore covers
furniture contacts by design, but that path was not part of this repeat
test.

**Built and first result (2026-11-30).** The wrapper is
`acc_nav_judge_replay` in `src/game/m_collision_bg.c` (PC only, marked),
driven by the probe when `ACC_NAV_JUDGE=1` is set; it copies the player as
handed to the real check, re-runs the check (with and without the per-acre
clamp) and restores all scratch and furniture contact records. The probe's
stage logging now also ignores the game's own dummy actor, so the item-drop
search no longer pollutes logs. Title-demo run, 100 seconds: the judge's
result equalled the real check's final stage **exactly in 5,631 of 5,631
frames**, and one of the two variants equalled the player's end-of-frame
position in all 5,631, including all 37 wall-contact frames and all 13
wall-push frames. Not yet shown: real play with furniture, corners and
acre edges, and the "judge on versus off" non-interference test (the title
demo is not deterministic, so it needs a repeatable input recording).

## What the game knows about the whole town (2026-11-30)

Source study by a read-only subagent; key points re-read here (*checked*).
Not yet confirmed in a running game.

- **Terrain and items for every acre are in memory at once**, border acres
  included: per-tile corner heights, slope flag and attribute
  (`bg_info.collision`, copied from built-in templates at each scene load,
  `src/game/m_field_make.c:121-133, 1216-1238`), and the field items
  (`fg_info.items_p`, pointing into the save data in RAM). So routes can be
  planned to far-away acres from data, not only near the player.
- **Walls can be rebuilt from tile data.** The player's walls come from a
  3x3 window: an edge wall wherever two neighbouring tiles' shared corner
  heights differ, a crease wall inside slope tiles, one-way walls for
  bridge and bank attributes (27-62) when on the ground, plus columns,
  connecting walls, moving collision and temporary circles
  (`m_collision_bg_wall.c_inc:76-560`). Edges with equal heights and no
  one-way wall are crossable. The exact ordered wall pass should be reused,
  not approximated.
- **What blocks:** trees (radius 19, 30 to 80 high), stumps (10 or 18),
  rocks (19), mailboxes (15), placed signboards (19), flags (19), holes
  (19, only when on the ground), and raised tiles under fences, message
  boards, the map board and music boards (40 to 70 units high). Flowers,
  weeds, saplings, fruit, dropped items, buried items and shells do not
  block (no collision code for them).
- **Main hazard: buildings far away look like open ground.** A building's
  raised footprint is written into the terrain only when its actor is
  built (`aSHOP_set_bgOffset` in the shop constructor, `ac_shop.c:96`,
  *checked*), actors exist only in the player's acre and nearby ones, and
  the footprint is never removed afterwards (the shop's destructor only
  undoes the position shift, `ac_shop.c:126-133`, *checked*). So live
  terrain is a mix of "loaded at some point" and "still flat". A planner
  must apply each building's static footprint table itself, found from
  the building's field item. Player-house size and event-stall type choose
  the table.
- **Changes have no signal.** Item heights, stumps, building footprints and
  structure placement all rewrite the terrain in place without any change
  counter. Hook the writers or compare snapshots.
- **Borderless acres:** with it on, only terrain and the town edge stop the
  player. But standing still always uses the per-acre clamp
  (`m_player_main_wait.c_inc:72-74`, *checked*), so stopping just past an
  acre edge might push the player back; to confirm live.
- **Indoors:** room terrain is a template; the player's own house items are
  readable without entering; furniture collision exists only after
  entering; villager-house furniture may be randomised on entry
  (`m_field_make.c:549-553`, not confirmed).

Live checks suggested: dump the whole-town terrain at scene start and after
passing each building (differences should equal the footprint tables);
compare rebuilt footprints and walls with the live ones; try the town
edge, ocean, rails and station; stop exactly on an acre edge; enter the
same villager house twice.

## Predicting the step before collision (2026-11-30)

Offline model by a subagent (Python, scratch only), validated against
52,021 walk, run and dash frames from four real-play captures; the two
key source lines were re-read here (*checked*).

The rules, all from source:

1. World stick angle = 270 degrees + stick angle + camera angle
   (`Player_actor_Get_ControllerAngle`, `src/game/m_player_common.c_inc:2261`,
   *checked*). The camera angle was a constant 180 degrees in every scene
   captured, but scripted cameras could change it.
2. Turning: an eased step toward that angle whose strength depends on
   stick strength (`src/game/m_player_main_walk.c_inc:143-153`, *checked*),
   limited per frame and scaled by frame time (`add_calc_short_angle2`,
   `src/game/m_lib.c:579-617`).
3. Slope factor from the ground triangle under the player (uphill only),
   target speed 4.875 or 7.5 x stick / slope factor x cosine of the turn
   still to make, then accelerate 0.609 or brake 0.32625 per frame-time
   unit, with a look-ahead slope check half a step ahead.
4. Velocity from speed and heading (game's sine table), then position +=
   0.5 x frame time x velocity + the push from other characters.

Measured match, previous frame's state plus this frame's input:

| Quantity | Exact |
|---|---|
| Heading | 99.49% (nearly all misses are the 4-decimal frame time in the log) |
| Speed | 99.99% |
| Velocity | 99.97-99.98% |
| Position handed to collision | 97.4% exact, 97.8% within log precision |

Uphill frames: speed and position 100%. Almost every remaining position
error is a push from another character's cylinder (villagers, Tom Nook);
this also explains the "unexplained shop corner" in the seventh capture
(inferred from logged geometry). Combined with the judge, this gives a
complete one-step predictor apart from character pushes.

Missing from the log for a live predictor (to add to the probe): the tile
centre height (not equal to the average of the corners), whether the dash
button is held, the character push `status_data.collision_vec`, the
camera angle, and the frame time with more decimals.

## Where navigation research stands (2026-11-30)

Established, with the level of evidence:

- **Movement rules** (source and measured): turning, acceleration 0.609,
  braking 0.32625, walk 4.875, dash 7.5, uphill divided by 1.25, all scaled
  by real frame time; half-speed position update.
- **Collision** (source and measured): the game moves the player into
  walls and pushes them back out in the same frame; you end up 18 units
  from walls, river banks, cliffs and the sea edge, 37 from tree centres,
  18 from furniture edges; sliding keeps the along-wall part. Rivers and
  cliffs signal contact through `hit_attr_wall`, not `hit_wall`.
- **The game's own collision can be the judge** (measured): exact in every
  one of about 280,000 frames tested, including four real-play sessions,
  and proven not to change the game (fixed-frame-time repeat runs).
- **Whole-town data is in memory** (source): terrain and items for every
  acre; walls can be rebuilt from tile data; far buildings need their
  footprint applied by the planner.
- **Interaction rules per building** (source, and measured for houses,
  villager houses and Nook's Cranny).

Open, needing more work:

- Police station entry (post office, museum, Able Sisters and the shop
  are recorded; the post office matched the source rule exactly).
- Flower trampling (needs a town with flowers), digging and holes.
- Why A at a villager's door sometimes does nothing (resident outside?).
  The standing clamp and the shop-corner movement are explained (no clamp
  in borderless play; the corner was Tom Nook's push).
- Villager house furniture randomisation; rails and town edge.
- Then: the route planner's design, which is the user's decision (automatic walking,
  guidance while walking, or both; sounds and speech).

## Requirements from the user

2026-11-30, restated for the rewrite: the game must be fully playable by
blind players, with free choice of what to do, where and how. Not a guided
or on-rails experience. That needs navigation and routing that is flawless
or very near it, and the user is willing to spend a long time on research
to get there.

Recorded in the old project, 2026-09-28:

- Navigation must follow the live world: chopped trees, placed and removed
  items, moving villagers, shop upgrades, villagers moving in and out.
- Every normal town layout must work (two and three tiers, any building
  placement). No curated seed, no fixed coordinates.
- Trips from A to B, multi-stop trips, across acres, and into buildings.
- Both automatic walking and directional guidance during manual walking
  are wanted; how they are controlled and sound is not yet decided.
- Arrival, entrance-ready and entered must be separate, truthful states.
  A timeout is never success. The player can always take over.
- Later, indoor navigation and accessible furniture arrangement, sharing the
  same live-world understanding.

## Open design questions

The old project left these open, and they are still open:

- Route plan from collision geometry, or use isolated copies of the game's
  own collision checks, or a mix.
- How to detect world changes reliably (hooks on the writes, regular checks,
  checking the next stretch before moving).
- Audio and speech design for guidance, progress, obstruction and arrival.
- Whether to keep a movement click.

## Next steps for the rewrite

1. Done 2026-11-30 (source reading): see the re-check section. Still open:
   the Cranny's opening hours, and nothing has been tried in a running game.
2. Passive logging: per-frame player movement and collision stages done
   2026-11-30 ([navigation-probe.md](navigation-probe.md)); local collision
   geometry not yet.
3. Decide the architecture with the user before writing the planner.
