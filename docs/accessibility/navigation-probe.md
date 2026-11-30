# Navigation probe: passive movement log

Added 2026-11-30. A research tool, not a player feature. It records what
the game does to the player every frame so navigation can be designed from
measured behaviour instead of assumptions. It only reads game state; it
never sends input or changes anything.

## Turning it on

Off by default. Set the environment variable `ACC_NAV_PROBE` to a file path
before starting the game; the game writes a CSV log there (one row per
simulation frame, flushed every 60 rows and on exit).

```powershell
$env:ACC_NAV_PROBE = "C:\temp\nav_probe.csv"
.\Nookery.exe
```

A second file, `<path>.events.jsonl`, holds the events described below.

`ACC_FIXED_DT=1` (research only) fixes the frame time at one 60 fps frame,
so repeated title-demo runs are identical and can be compared frame by
frame.

Logs can contain positions from a real town. Treat them as private test
output: keep them out of the repository.

## Where it hooks in

- `pc/src/access/nav_probe.c`, `pc/include/access/nav_probe.h`: the logger.
- `src/game/m_play.c`: one row per frame, right after
  `Actor_info_call_actor`, when every actor has moved. Rows are only written
  while the game's ordinary update runs (no submenu open).
- `src/game/m_collision_bg.c`,
  `mCoBG_BgCheckControll_RemoveDirectedUnitColumn`: the player's position at
  four stages of the background collision check, and right after the wall
  check a copy of the local geometry the game built (`acc_nav_probe_dump_geometry`,
  because those arrays are file statics). Other actors are ignored.
- `src/game/m_field_info.c`: the three field item writers
  (`mFI_BlockUtNumtoFGSet`, `mFI_UtNumtoFGSet_common`, `mFI_UtNum2FGSet_layer`)
  report each write with the old and new item.

## Columns

| Column | Meaning |
|---|---|
| frame | `play->game_frame` |
| dt | frame-time factor (`dt_num_60fps_frames`; 1.0 = one 60 fps frame) |
| scene | `Save_Get(scene_no)` |
| block_x, block_z | acre worked out from the player's position (-1 if outside) |
| wade_disabled | `mPlib_IsWadeDisabled()`: 1 when borderless acres is active |
| stick_x, stick_y, stick_r, stick_angle | game controller state `mcon.move_*` |
| time_sec | game clock, seconds since midnight (`time.now_sec`) |
| camera_angle | `getCamera2AngleY` (0-65535); the stick-to-world mapping uses it |
| dash_held | 1 while the dash button is held (`mPlib_CheckButtonOnly_forDush`) |
| push_x, push_z | push from other characters' cylinders this frame (`status_data.collision_vec`, read at the collision entry stage) |
| action | player main action index (`now_main_index`) |
| item_in_front | field item the game considers in front of the player |
| x, y, z / last_x, last_y, last_z | position now and at the start of the frame |
| heading, facing | movement angle `world.angle.y` and body facing `shape_info.rotation.y` (0-65535) |
| speed, vel_x/y/z | `speed` and `position_speed` |
| ground_y, on_ground, in_water, on_move_bg | ground result |
| hit_wall, hit_wall_count, hit_attr_wall, unit_attr | wall and tile result bits |
| wall0/1_angle, wall0/1_type | the two wall-contact slots |
| bg_calls | how many player collision checks ran this frame |
| judge_x/y/z, judge_clamp_x/y/z | with `ACC_NAV_JUDGE=1`: the judge's replay of this frame's check, without and with the per-acre clamp (see navigation-research.md) |
| entry, carry, wall, exit | player position at the four collision stages: handed in, after moving ground or furniture carried it, after walls and columns, after ground correction (exit has Y too). Empty when no check ran |

## Events file

One JSON object per line; `t` is the type, `frame` the CSV row it belongs to.

- `geom`: the player's local collision data, written only when it differs
  from the last one. `scan` is the tile scan width (3, 5 or 7). `units`: per
  scanned tile `[ut_x, ut_z, attribute, item, left_up, left_down,
  right_down, right_up, base, slate, centre_raw]` (`centre_raw`: the raw
  tile centre height field, needed for the slope normal; added 2026-11-30). `walls`, in the game's build order:
  `[start_x, start_z, end_x, end_z, start_top, start_bottom, end_top,
  end_bottom, normal_angle, side_name, attribute_wall, moving]`.
  `column_count` and all 16 `columns` slots, empty ones included:
  `[x, y, z, height, radius, attribute_wall, ut_x, ut_z]`. `circles`: the
  three temporary circle slots, same layout.
- `move_bg`: all registered moving collision (furniture, boats), written
  when it changes: `[x, y, z, last_x, last_z, angle, right, left, up, down,
  base_x, base_z, height, active_dist, scale_percent, attribute]`.
- `actors`: every 10 frames, every actor within 480 units of the player:
  `[part, profile, npc_id, x, y, z, heading, facing, speed, drawn,
  being_deleted, status_radius, status_height, status_offset, weight]`.
- `colliders`: every 10 frames, the object colliders registered that frame
  (actor-to-actor collision): `[owner_profile, type, flags0, flags1,
  collided_profile]`, and for upright cylinders (type 1) also `radius,
  height, offset, center_x, center_y, center_z`.
- `fg_map`: once per scene, every field item of every block that has items:
  `blocks: [[block_x, block_z, [256 items]], ...]`. The state at any later
  frame is this map plus the `fg` writes after it. This answers the concern
  that items change constantly (falling fruit, shaken trees, drops): the map
  is only the starting point; every change is logged as it happens.
- `fg`: a field item write: world tile `ut_x, ut_z`, `layer` (-1 main),
  `old`, `new`, `update` (whether the game's change flag was requested; -1
  when that writer has no such argument), and `path` (writer name).

## First captures (2026-11-30)

Build: this repository at the commit that adds the probe, Windows MSVC
RelWithDebInfo. Throwaway profiles, no save, no input sent. The title-screen
demo walks the player through a demo town on its own.

- Run 1: 90 seconds, 4,971 rows. Run 2 (after the acre fix): 75 seconds,
  4,139 rows. Commands: `launch.ps1 -Probe`, wait, `finish.ps1`; analysis
  with a short Python script (scratch, not kept).
- Every row had exactly one player collision check. The player moved in
  about 86-89% of rows. Speed peaked at 7.39 to 7.40 (dash target 7.5).
- Frame-time factor ranged 0.17 to 1.41, median 1.00: frames are not
  uniform, as the source predicted.
- The demo crossed six acres (for example 3,1 then 2,1 then 1,2 to 1,5).
  Borderless acres reports 0 here because it is always off in the title demo
  (`mPlib_IsWadeDisabled`).
- Wall contact was reported in 45 and 20 rows, yet **no stage ever moved
  the player sideways**: every contact was touch-without-push (sliding along
  a wall). This matches the source reading that a contact need not push.
- The player's `block_x/z` fields stay -1; the probe now works the acre out
  from the position instead.
- Stick values are zero throughout: the title demo drives the player through
  its own controller path, as the old research said. Input-to-movement
  measurement therefore needs normal play.

### Third capture, with geometry and events

Same setup, 90 seconds: 5,036 rows; 210 geometry snapshots, 504 actor
lists, 130 field item writes, one (empty) moving-collision list.

- Every player geometry snapshot was a 3x3 tile scan with a column count of
  9: the count is tiles scanned, not trees, as the source said. At most 2
  real columns were near the player. So the 16-slot limit never touches the
  player (see navigation-research.md).
- 0 to 7 walls per snapshot. No moving walls (outdoors, no furniture) and no
  temporary circles (nobody dug).
- This time 8 frames had a real wall or column push, up to 1.14 units;
  earlier runs had none. Contacts without push were again far more common.
- Up to 15 actors were within 480 units of the player.
- Field writes: 108 through the common writer with the change flag off, 20
  with it on, 2 through the direct writer that never sets it. This confirms
  in a running game that the change flag misses most writes.

### Fourth capture, with collision shapes and the item map

Same setup, 90 seconds. One `fg_map` at the first frame: 56 blocks (the
7x8 block table, border included), 887 non-empty item tiles. 504 collider
snapshots, at most 5 colliders at once, all upright cylinders:

- The player's cylinder: radius 20, height 60 (separate from the radius 18
  used for wall checks).
- Other characters: radius 20 to 25, height 35 to 60, depending on the
  character and its pose (`status` radius 20, height 30, weight 0 for the
  same profile).
- No collider reported hitting another during the demo.

### Fifth capture: a new game with keyboard input (2026-11-30)

The first capture of real play. Throwaway profile, no save loaded, nothing
saved. Input was sent as keyboard presses to the game window: Enter at the
title, Space to advance dialogue (first choice each time), typed names
("jake", town "lake"), then W/A/S/D held for 2 to 4 seconds at a time on the
station platform, out of the station, and around the four prologue houses,
including walking into fences and past Tom Nook's boundary. About 9 minutes,
32,470 rows; 123 geometry snapshots, 3,247 actor and collider lists, 4 item
maps (one per scene), 118 item writes.

Scenes in order: 33 (title), 19, 15, 7 (the town). Every dialogue line and
choice was spoken (checked in the speech log).

Measured, and matching the source reading:

- Keyboard movement is always full stick strength (1.0), so walking
  reaches 4.875 and stays there; no dash was used.
- Acceleration per update divided by the frame-time factor: median
  **0.6090** (78 samples). Braking: median **-0.3262** (217 samples). Both
  match `0.609 * dt` and `0.32625 * dt` in `m_player_main_walk.c_inc`.
- Distance moved per frame divided by (speed x frame-time factor): median
  **0.5000** (253 samples), matching the half-speed position update.
- Frame-time factor ranged 0.04 to 3.82: long frames happen during scene
  loads, so per-frame movement really does vary.
- Borderless acres (`wade_disabled`) was on in scenes 19 and 15 and off in
  the town during the prologue, matching the rule that it is disabled
  during the first intro.
- The player's collision scan was 3x3 tiles in all 123 snapshots.

New observations (the first one is corrected below):

- *Superseded, see "Where walls stop the player".* Walking into fences
  produced wall contact in 2,081 rows, yet the wall stage never moved the
  player (0 pushes). In 995 rows with input and wall
  contact the player did not move at all, while `speed` stayed at 4.875.
  In 236 rows the player slid along the wall. So the game stops the player
  at walls without a push at the stage the probe measures. Hypothesis, to
  check next: the player's own movement code uses the previous frame's
  wall contact to cancel or redirect velocity before the collision check.
  Either way, **speed is not a sign of progress**: a navigator must compare
  positions.
- 3,447 rows had input but no movement during action 65 (a scripted
  conversation, for example Tom Nook stopping the player at the prologue
  boundary). Input during scripted moments is ignored, which a navigator
  must treat as "not in control", not "blocked".

### Where walls stop the player (2026-11-30)

The earlier "no push" reading was a mistake in how the probe's stages were
compared. Source (read by a subagent, checked here) and data now agree:

- The player's walk code never looks at walls when setting velocity. Every
  frame it rebuilds full velocity from speed and heading
  (`Actor_position_speed_set`, `src/game/m_actor.c:117-118`) and moves the
  player into the wall (`Player_actor_main_Walk`,
  `src/game/m_player_main_walk.c_inc:277-291`, then the collision check at
  line 288). Wall contact only slows the walking animation (lines 85-101).
  That is why `speed` stays 4.875 while blocked.
- In `mCoBG_WallCheck`, trees and temporary circles push the position
  directly (`src/game/m_collision_bg.c`, around lines 1259-1274), which is
  what the probe's "wall" stage sees. Ordinary walls (fences, cliffs,
  buildings) are resolved by `mCoBG_GetWallReverse` into a correction that
  is only applied later by `mCoBG_CarryOutReverse`, after the "wall" stage
  and before "exit". So the wall push shows as **exit minus wall**.
- Fifth-capture data, measured that way: 1,257 frames had an exit-minus-wall
  push, every one of them with wall contact; median push 2.37 units. The
  player moved before the collision check in 3,824 frames (entry differs
  from the start-of-frame position), as the order above says.
- So: the game moves the player into the wall, then pushes them back out
  along the wall normal.
- Per-angle check of the same capture (second subagent, scripts kept in
  scratch only): of 547 single-wall frames with full stick, all 328 full
  stops were within 5 degrees of walking straight into the wall, and the
  push exactly cancelled the step (push / step = 1.000; exit equals the
  start-of-frame position). Of the 219 frames that kept moving, 170 were
  80-95 degrees off (walking along the wall) and the rest in between, with
  a partial push. Corners split the push between the two wall slots.
- `hit_wall` is a bit field (contact plus direction bits), so test it for
  non-zero, not for 1. It is also **not the only contact signal**: river
  banks and cliff edges report contact in `hit_attr_wall` with `hit_wall`
  at 0 (seventh capture). Wall contact occurred only in actions 7, 8 and 9
  (not yet named).

### Sixth capture: indoors (2026-11-30, recording subagent)

New game in a throwaway profile, nothing saved, 73,685 rows. Reached the
chosen prologue house (scene 20, `SCENE_MY_ROOM_S`) and a villager's house
(scene 6, `SCENE_NPC_HOUSE`). Nook's shop (scene 9) was **not** reached: the
subagent mistook a villager's house for it and ran out of time.

- **Splitting runs:** `frame` restarts at 1 in each scene, and the `scene`
  column changes one row early. Split on the frame reset.
- **Action numbers** (from the enum in `include/m_player.h`): 7 wait,
  8 walk, 9 run (full keyboard stick reaches the run state at 4.875),
  16 door going in, 17 coming out, 18 stepping onto the indoor exit,
  65 talk, 74/75/79 demo wait/walk/train, 100 knock.
- **Indoor geometry:** 3x3 scan, walls on the 40-unit grid (top 310,
  bottom 40), no columns. The player's house spans x 98-142, z 58-262 for
  the player's centre; the villager house x 58-262, z 98-302 with a door
  alcove.
- **Furniture** (`move_bg`): registered once when the room loads. Each piece
  appears in the geometry as four "moving" walls. House: 2 pieces, 40x40.
  Villager house: 12 pieces, mostly 40x40, two 80 wide (one rotated), one
  a 32-high desk. **The old room's furniture stays registered for about 73
  frames after walking out**, during the come-out animation.
- **Indoor walls push the same way as outdoors** (measured here as exit
  minus wall, median 2.37-2.38 units: 761 frames in the house, 1,926 in the
  villager house, 2,098 in town). The subagent's own "0 pushes indoors"
  used the wrong stages and is not a finding.
- **Columns:** two radius-15 columns by the prologue houses (likely the
  mailboxes) pushed the player straight out from their centre, holding the
  player's centre at radius 15 + 18 from it.
- **Diagonal walls:** the prologue houses have 45-degree walls (normals
  8192 and 57344).
- **Entering a house (A):** the player stops on the mat facing the door,
  presses A, the knock action (100) plays, then a scripted walk (16) of
  about 150 frames moves the player in. Facing was about 135 degrees at the
  diagonal prologue house and exactly north at the villager house.
  Walking into a villager's door without A does nothing, as the source says
  (`ac_house_move.c_inc`: item in front plus A). Shops are different
  (walk-in), not yet tried.
- **Leaving:** walking toward the front wall switches to the exit action
  (18) as soon as the player's centre reaches the wall minus 18 units.
- **Blocked by a sign:** next to the villager's door the player was held by
  a wall with normal 16384 (the sign) in 223 of 240 input frames.

### Seventh capture: shop, dashing, acres, villagers (2026-11-30, recording subagent)

New game in a throwaway profile, nothing saved, 82,810 rows, about 27
minutes. Numbers below were measured by the subagent; the acre crossings,
the `hit_attr_wall` pushes and the dash cap were re-checked here.

- **Keyboard:** K, I, J and L are the D-pad, so they cannot be typed into
  names (the names came out "ja" and "la"). Left Shift is the B button
  (`pc/src/acgc_input_profiles.cpp`).
- **Shop (Nook's Cranny) entry, walk-in:** entered twice by walking into
  the door, once straight (heading 172-177 degrees, speed 4.85) and once
  diagonally (heading 138, speed 4.52). Both fired on the first frame of
  contact with the door wall, 76-77 units from the shop actor. The game
  then takes control for 97 frames (action 16): speed 0, heading forced to
  135 degrees, scripted walk into the building.
- **Shop interior:** room x 40-280, z 40-280; the counter is static
  collision (x 120-200, z 160-200, 60 high), not furniture. Three furniture
  pieces: one 80x80 and two 40x40, 100 high. Furniture pushes leave the
  player exactly 18 units from the furniture edge. Leaving: walking onto
  the mat starts the exit action at about z 301.
- **Dash** (action 10, B held): accelerates at 0.6090 per frame-time unit
  from 4.875 to a cap of 7.5 (4-5 frames), brakes at -0.3262, moves
  0.5 x speed x dt per frame. Hitting a tree or wall drops the action to
  walk but `speed` stays 7.5.
- **Flowers:** no item write near the player while dashing; whether flowers
  were on the path was not checked, so flower removal is still unmeasured.
- **Trees:** 15 trees, all radius 19; pushes leave the player exactly 37
  units (19 + 18) from the trunk centre. Largest single push 4.07.
- **Acre crossings:** 15 crossings in normal play, all continuous (no
  scripted crossing, no action change), with borderless acres on
  (`wade_disabled` 1). Borderless switched on during Nook's house-sale
  dialogue, at the end of the first intro. Boundaries at multiples of 640.
  Three earlier block changes were scripted prologue moves (actions 79-80).
- **River banks and cliffs:** 1,701 push frames had `hit_wall` 0 and
  `hit_attr_wall` set (re-checked: all 1,701). These are attribute walls:
  river banks (zero height) and cliff edges (40 high), the player held
  exactly 18 units away.
- **Villagers:** the `collided_profile` field stayed -1, so it does not
  record these hits. Villager pushes show up as movement before the
  collision check that is not explained by velocity: up to 2.5 units per
  frame when walking into a villager, and 4.6 units over 28 frames when a
  villager walked into the standing player. Contact distance 35-42 units
  (two radius-20 cylinders). Same with Nook in the shop.
- **Unresolved:** 187 frames in the first shop visit, walking into a corner,
  moved in a way that matches neither velocity nor a known push.

### Eighth capture: bridges, slopes, beach (2026-11-30, recording subagent)

New game in a throwaway profile, nothing saved, 85,536 rows (56,563 in
town). Borderless acres on for most of it.

- **The CSV `unit_attr` is not the geometry attribute**: on stone-bridge
  tiles (geometry attributes 32 and 35) it read 7. Use the `geom` units.
- **Stone bridge**: two tiles wide, rising 20 units over one tile, flat,
  then down. Crossed six times walking and dashing, smoothly, never off the
  ground.
- **Ramps are ordinary grass tiles** whose corner heights differ (20 units
  per 40-unit tile, grade 0.5); slope flag 0. The beach step has the same
  grade.
- **Uphill speed is the normal target divided by 1.25**: 3.9 walking, 6.0
  dashing. That is the squared-length slope factor read in the source
  (1 + 0.5 x 0.5 = 1.25). Downhill and across: unchanged. Horizontal step
  stays 0.5 x speed x dt.
- **Cliffs** beside ramps are ordinary walls whose tops follow the ramp,
  paired with attribute walls; **river banks and the sea edge** are
  attribute walls. All hold the player 18 units from the tile line. Along
  a river or sea edge the remaining movement is about the sine of the
  approach angle (0 straight in, 0.71 at 45 degrees, 1.0 along it).
- Height levels seen: 280, 160, 40 (tiers), 20 (beach), 300 (bridge top).
  No falls, no jumps, never in water.
- Pushes in town: walls 3,740 frames (median 2.66), attribute walls only
  3,972 (median 2.27), columns 647 (median 2.22).
- **Flower trampling still unmeasured**: this town had no flowers.

### Ninth capture: furniture, acre edges, judge in real play (2026-11-30, recording subagent)

New game in a throwaway profile with `ACC_NAV_JUDGE=1`, nothing saved,
81,737 rows. The public buildings were **not** entered: the job and
uniform were never obtained (Nook's shop was across a river), and one try
at the post office door did nothing. So post office, museum, police station
and Able Sisters are still unrecorded.

- **Judge in real play (re-run here):** the replay equalled the real
  check's final stage in 79,865 of 79,865 frames, and one of the two
  variants equalled the end-of-frame position in all 79,865, including
  36,914 wall-contact frames, 6,308 wall-push frames, furniture pushing and
  pulling, room corners, trees, river banks and acre crossings. The clamp
  variant is the one that matched when the player was standing or in a
  scripted walk.
- **Owned house:** walking up and stopping facing the door goes straight to
  the door walk (no knock once the house is the player's). Entry position
  about 46 units from the house actor, facing 135 degrees (diagonal house).
- **Furniture:** hold A facing a piece, then move toward it to push or away
  to pull (actions 20 and 21, about 50 frames per step); hold A and move
  sideways to rotate (action 22). Each step moves the piece exactly 40
  units and the player moves with it; while holding, the player is snapped
  38 units (20 + 18) from the piece's centre. Walking into furniture
  without A does not move it.
- **Standing on an acre edge (borderless on):** stopping 4.7 to 10.9 units
  past a just-crossed edge did not push the player back. But once, standing
  at the post office mat, the standing clamp moved the player from z
  1263.13 to 1262.00, 18 units inside the acre's far edge. Which edges the
  standing clamp acts on is not settled yet.
- Pushes: town walls median 1.53 (4,812 frames), house walls 2.23, columns
  2.27.

### Tenth capture: public buildings (2026-11-30, recording subagent)

New game with `ACC_NAV_JUDGE=1`, nothing saved, 90,603 rows. Got the job
and uniform at Nook's Cranny first, then entered and left Able Sisters
(scene 46) and the museum (scene 35). The post office and police station
were not reached.

- **Judge (re-run here):** exact in 88,943 of 88,943 frames, including
  39,485 wall-contact and 4,226 wall-push frames.
- **Museum: walk-in.** It fired while running straight north, with no
  wall contact and no button, 126.7 units from the museum actor (offset
  -18, +125). The source reads as "the museum requests the door and the
  player must accept"; in practice walking into the zone was enough. The
  scripted walk (97 frames) pulled the player to the actor's x.
- **Nook's Cranny:** fired while running at heading 135, before any wall
  contact, 79 units from the shop actor: a trigger zone, as the source
  says.
- **Able Sisters:** walking into the door did nothing; after standing at
  the door, an A press (timing in the input log, not a logged button)
  started a 158-frame door walk without a knock. Entry about 76 units
  from the actor.
- **Houses:** knock (47-48 frames) then a 157-frame door walk.
- **Exits:** walking onto the mat starts the exit action (shop z 300.9,
  museum z 462, larger room); leaving Able Sisters goes into the goodbye
  talk first, with no exit action. Everyone appears outside with a 64-72
  frame come-out action.
- Building scene numbers seen: 6 villager house, 9 Nook's Cranny, 20
  player house, 35 museum, 46 Able Sisters. Structure actor profiles:
  42 shop, 182 museum, 143 Able Sisters (from screenshots, not yet matched
  in source).

### Eleventh capture: post office and acre edges (2026-11-30, recording subagent)

New game with `ACC_NAV_JUDGE=1`, nothing saved, 99,419 rows, with a key
log so button presses can be matched to frames.

- **Judge (re-run here):** exact in 98,156 of 98,156 frames. Where the two
  variants differ, the per-acre clamp applied only in the title demo and
  scripted prologue walks (borderless off); in town with borderless on the
  game never clamped.
- **Post office (scene 14): A at the door, no knock.** Walking in failed
  five times. The A press that worked was made standing 76 units from the
  post office actor at offset (-41.9, +63.5); one that failed was at
  (-31.8, +73.7). Checked here against the source rule (r squared < 360
  around (-40, +50), facing 90-180 degrees,
  `ac_post_office_move.c_inc:89-96`): the working spot gives 186, the
  failing one 629. The live result matches the source exactly. 157-frame
  door walk. No furniture registered inside.
- **Nook's Cranny again:** fired at 79 units out along the door axis, 3 to
  the side; a stop 40 units to the side did not fire.
- **Villager house:** five A presses at Bitty's door did nothing (one read
  the sign instead). Bitty was outside at the time; the source has an
  "out" check that should give a talk instead (`aHUS_odekake_check`), so
  this is not explained yet. No furniture comparison was possible.
- **Acre edges, standing still (borderless on):** 132 standing stops of a
  second or more, in all four directions, before and after the lines,
  as close as 1.12 units: the player never moved. The single 18-unit
  clamp seen in the ninth capture is not reproduced; borderless play does
  not seem to clamp while standing.
- **Police station** not reached (cliffs); **flowers** not found again.
- Field item writes: 507, none caused by the player moving; the ones near
  the player were building placeholder swaps during door walks.

### Predictor columns check (2026-11-30)

Title-demo run after adding `camera_angle`, `dash_held`, `push_x/z`,
`centre_raw` and six-decimal `dt`: all columns written (camera constant
at 32768, no dash or pushes in the demo as expected, centre heights
present in all 197 geometry snapshots); the judge stayed exact (4,429 of
4,429).

## Limits

- Title demo only so far: no player input, no furniture, no indoor scenes,
  no borderless acres.
- One row per frame records only the last collision check if there were
  several (none seen yet).
- Sphere and triangle colliders are logged by type only (none seen yet).
- The probe has no separate stage between the ground checks and the final
  correction, so a wall push and a ground change in the same frame are
  combined in exit minus wall (Y aside).
- Not captured yet: digging and holes, flower removal by dashing, bridges,
  slopes and ramps, the beach and water, furniture moved by the player,
  and the other buildings (post office, museum, police station, Able
  Sisters, upgraded shops).
- The `collided_profile` field does not report actor hits; actor pushes
  have to be inferred from movement.
- Profile numbers are logged raw; naming them is analysis work.
