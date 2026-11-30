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

Logs can contain positions from a real town. Treat them as private test
output: keep them out of the repository.

## Where it hooks in

- `pc/src/access/nav_probe.c`, `pc/include/access/nav_probe.h`: the logger.
- `src/game/m_play.c`: one row per frame, right after
  `Actor_info_call_actor`, when every actor has moved. Rows are only written
  while the game's ordinary update runs (no submenu open).
- `src/game/m_collision_bg.c`,
  `mCoBG_BgCheckControll_RemoveDirectedUnitColumn`: the player's position at
  four stages of the background collision check. Other actors are ignored.

## Columns

| Column | Meaning |
|---|---|
| frame | `play->game_frame` |
| dt | frame-time factor (`dt_num_60fps_frames`; 1.0 = one 60 fps frame) |
| scene | `Save_Get(scene_no)` |
| block_x, block_z | acre worked out from the player's position (-1 if outside) |
| wade_disabled | `mPlib_IsWadeDisabled()`: 1 when borderless acres is active |
| stick_x, stick_y, stick_r, stick_angle | game controller state `mcon.move_*` |
| action | player main action index (`now_main_index`) |
| x, y, z / last_x, last_y, last_z | position now and at the start of the frame |
| heading, facing | movement angle `world.angle.y` and body facing `shape_info.rotation.y` (0-65535) |
| speed, vel_x/y/z | `speed` and `position_speed` |
| ground_y, on_ground, in_water, on_move_bg | ground result |
| hit_wall, hit_wall_count, hit_attr_wall, unit_attr | wall and tile result bits |
| wall0/1_angle, wall0/1_type | the two wall-contact slots |
| bg_calls | how many player collision checks ran this frame |
| entry, carry, wall, exit | player position at the four collision stages: handed in, after moving ground or furniture carried it, after walls and columns, after ground correction (exit has Y too). Empty when no check ran |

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

## Limits

- Title demo only so far: no player input, no furniture, no indoor scenes,
  no borderless acres.
- One row per frame records only the last collision check if there were
  several (none seen yet).
- It does not yet record the local walls and trees the game built for the
  check (the next addition), NPC positions, or field item changes.
