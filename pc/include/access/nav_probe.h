/* nav_probe.h - Passive movement and collision logger for navigation research.
 *
 * Records what the game does around the player. It never changes game state
 * and never sends input. Off by default: set the environment variable
 * ACC_NAV_PROBE to a file path before starting the game.
 *
 * Two files are written:
 *  - <path>: CSV, one row per simulation frame (player input, position,
 *    heading, facing, speed, ground and wall results, collision stages).
 *  - <path>.events.jsonl: one JSON object per line for things that are not
 *    per-frame: the local collision geometry the game built for the player
 *    (written only when it changes), nearby actors (every few frames),
 *    moving collision such as furniture, and field item writes.
 * Formats are described in docs/accessibility/navigation-probe.md. */
#ifndef ACCESS_NAV_PROBE_H
#define ACCESS_NAV_PROBE_H

#ifdef __cplusplus
extern "C" {
#endif

struct actor_s;
struct game_play_s;

/* Stages of one background collision check (mCoBG_BgCheckControll). */
enum {
    ACC_NAV_BG_ENTRY,       /* position handed to the check */
    ACC_NAV_BG_AFTER_CARRY, /* after being carried by moving furniture or ground */
    ACC_NAV_BG_AFTER_WALL,  /* after walls and columns pushed */
    ACC_NAV_BG_EXIT,        /* after ground correction, final */
    ACC_NAV_BG_STAGE_NUM
};

/* One terrain tile the collision check looked at. Heights are the tile's
 * corner offsets and base height as the game stores them. */
typedef struct {
    int ut_x, ut_z;      /* world tile numbers */
    int attribute;       /* raw tile attribute */
    unsigned item;       /* field item on the tile */
    float left_up, left_down, right_down, right_up, base;
    unsigned slate;      /* slate (slope) flag */
    int centre_raw;      /* raw tile centre height field (collision data.center), -1 if unknown;
                            needed for the slope normal, not the average of the corners */
} AccNavUnit;

/* One wall segment in the order the game built it. */
typedef struct {
    float start_x, start_z, end_x, end_z;
    float start_top, start_bottom, end_top, end_bottom;
    int normal_angle;    /* 0-65535 */
    int name;            /* wall side name (up, left, down, right, slate) */
    int attribute_wall;
    int moving;          /* 1 when the wall belongs to moving collision (furniture) */
} AccNavWall;

/* One column (tree, rock, sign...) or temporary circle slot. Empty slots are
 * kept: the game fills its 16 column slots per tile scanned, not per column. */
typedef struct {
    float x, y, z, height, radius;
    int attribute_wall, ut_x, ut_z;
} AccNavColumn;

/* One registered piece of moving collision (furniture, boat...). */
typedef struct {
    float x, y, z, last_x, last_z;
    int angle;
    float right, left, up, down; /* extents before scaling */
    float base_x, base_z;
    float height, active_dist, scale_percent;
    unsigned attribute;
} AccNavMoveBg;

/* 1 when the probe is writing; callers use it to skip building data. */
int acc_nav_probe_active(void);

/* Called from the collision code at each stage. Ignores every actor except
 * the player. Cheap when the probe is off. */
void acc_nav_probe_bg_stage(struct actor_s* actor, int stage);

/* The player's local collision geometry, captured right after the wall
 * check. Written to the events file only when it differs from the last one. */
void acc_nav_probe_geometry(int scan_size, const AccNavUnit* units, int unit_count, const AccNavWall* walls,
                            int wall_count, const AccNavColumn* columns, int column_slots, int column_count,
                            const AccNavColumn* circles, int circle_count);

/* All registered moving collision. Written only when it changes. */
void acc_nav_probe_move_bg(const AccNavMoveBg* regs, int count);

/* A field item write. layer is -1 for the main layer. update is the
 * argument that decides whether the game's change flag is raised (-1 when
 * the path has no such argument). path names the writing function. */
void acc_nav_probe_fg_write(int ut_x, int ut_z, int layer, unsigned old_item, unsigned new_item, int update,
                            const char* path);

/* Navigation judge (implemented in src/game/m_collision_bg.c): re-runs this
 * frame's player collision check on a saved copy of the player and writes
 * the resulting position to out. with_acre_clamp adds the per-acre clamp the
 * player uses when borderless acres is off or while standing. Returns 0 when
 * no player check ran this frame. Leaves the game's state unchanged. */
int acc_nav_judge_replay(int with_acre_clamp, float out[3]);
void acc_nav_judge_frame_done(void);

/* Called once per simulation frame after all actors have moved. */
void acc_nav_probe_frame(struct game_play_s* play);

#ifdef __cplusplus
}
#endif

#endif /* ACCESS_NAV_PROBE_H */
