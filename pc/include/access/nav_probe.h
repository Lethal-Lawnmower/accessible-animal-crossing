/* nav_probe.h - Passive movement and collision logger for navigation research.
 *
 * Records, once per simulation frame, what happened to the player: input,
 * position before and after each stage of the background collision check,
 * speed, heading, facing, ground and wall results. It never changes game
 * state and never sends input.
 *
 * Off by default. Set the environment variable ACC_NAV_PROBE to a file path
 * before starting the game to write a CSV log there. The columns are
 * described in docs/accessibility/navigation-probe.md. */
#ifndef ACCESS_NAV_PROBE_H
#define ACCESS_NAV_PROBE_H

#ifdef __cplusplus
extern "C" {
#endif

struct actor_s;
struct game_play_s;

/* Stages of one background collision check (mCoBG_BgCheckControll). */
enum {
    ACC_NAV_BG_ENTRY,      /* position handed to the check */
    ACC_NAV_BG_AFTER_CARRY,/* after being carried by moving furniture or ground */
    ACC_NAV_BG_AFTER_WALL, /* after walls and columns pushed */
    ACC_NAV_BG_EXIT,       /* after ground correction, final */
    ACC_NAV_BG_STAGE_NUM
};

/* Called from the collision code at each stage. Ignores every actor except
 * the player. Cheap when the probe is off. */
void acc_nav_probe_bg_stage(struct actor_s* actor, int stage);

/* Called once per simulation frame after all actors have moved. Writes one
 * row when the probe is on and a player exists. */
void acc_nav_probe_frame(struct game_play_s* play);

#ifdef __cplusplus
}
#endif

#endif /* ACCESS_NAV_PROBE_H */
