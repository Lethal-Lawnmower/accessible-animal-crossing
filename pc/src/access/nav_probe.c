/* nav_probe.c - Passive movement and collision logger. See access/nav_probe.h
 * and docs/accessibility/navigation-probe.md.
 *
 * Why these hook points: the frame row is written after
 * Actor_info_call_actor (src/game/m_play.c), when every actor including the
 * player has moved for this frame. The stage positions come from inside the
 * player's background collision check (src/game/m_collision_bg.c), so the
 * push from moving ground, from walls and columns, and from ground correction
 * can be told apart. Nothing here writes to game state. */

#include "access/nav_probe.h"

#include "m_actor.h"
#include "m_common_data.h"
#include "m_field_info.h"
#include "m_play.h"
#include "m_player.h"
#include "m_player_lib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    float x, y, z;
} NavProbeVec;

static FILE* s_file;
static int s_checked_env;
static int s_rows;

/* Stage positions of the player's most recent background check this frame. */
static NavProbeVec s_stage[ACC_NAV_BG_STAGE_NUM];
static int s_stage_seen[ACC_NAV_BG_STAGE_NUM];
static int s_bg_calls; /* number of player background checks this frame */

static void probe_close(void) {
    if (s_file) {
        fclose(s_file);
        s_file = NULL;
    }
}

static int probe_enabled(void) {
    if (!s_checked_env) {
        const char* path = getenv("ACC_NAV_PROBE");
        s_checked_env = 1;
        if (path && path[0]) {
#ifdef _MSC_VER
            if (fopen_s(&s_file, path, "w") != 0) {
                s_file = NULL;
            }
#else
            s_file = fopen(path, "w");
#endif
            if (s_file) {
                fputs("frame,dt,scene,block_x,block_z,wade_disabled,"
                      "stick_x,stick_y,stick_r,stick_angle,action,"
                      "x,y,z,last_x,last_y,last_z,heading,facing,speed,"
                      "vel_x,vel_y,vel_z,ground_y,on_ground,in_water,on_move_bg,"
                      "hit_wall,hit_wall_count,hit_attr_wall,unit_attr,"
                      "wall0_angle,wall0_type,wall1_angle,wall1_type,bg_calls,"
                      "entry_x,entry_z,carry_x,carry_z,wall_x,wall_z,exit_x,exit_y,exit_z\n",
                      s_file);
                atexit(probe_close);
            }
        }
    }
    return s_file != NULL;
}

void acc_nav_probe_bg_stage(struct actor_s* actor, int stage) {
    if (!s_file && s_checked_env) {
        return; /* fast path: probe off */
    }
    if (!actor || actor->id != mAc_PROFILE_PLAYER || stage < 0 || stage >= ACC_NAV_BG_STAGE_NUM) {
        return;
    }
    if (!probe_enabled()) {
        return;
    }
    if (stage == ACC_NAV_BG_ENTRY) {
        s_bg_calls++;
        memset(s_stage_seen, 0, sizeof(s_stage_seen));
    }
    s_stage[stage].x = actor->world.position.x;
    s_stage[stage].y = actor->world.position.y;
    s_stage[stage].z = actor->world.position.z;
    s_stage_seen[stage] = 1;
}

/* Prints a stage coordinate, or an empty field when that stage did not run. */
static void put_stage(int stage, int with_y) {
    if (s_stage_seen[stage]) {
        if (with_y) {
            fprintf(s_file, ",%.3f,%.3f,%.3f", s_stage[stage].x, s_stage[stage].y, s_stage[stage].z);
        } else {
            fprintf(s_file, ",%.3f,%.3f", s_stage[stage].x, s_stage[stage].z);
        }
    } else {
        fputs(with_y ? ",,," : ",,", s_file);
    }
}

void acc_nav_probe_frame(struct game_play_s* play) {
    PLAYER_ACTOR* player;
    ACTOR* a;
    const mCoBG_Check_c* bg;
    const MCON* mcon;
    double dt = 0.0;

    if (!play || !probe_enabled()) {
        return;
    }
    player = GET_PLAYER_ACTOR(play);
    if (!player) {
        s_bg_calls = 0;
        return;
    }
    a = &player->actor_class;
    bg = &a->bg_collision_check;
    mcon = &play->game.mcon;
    if (play->game.graph) {
        dt = play->game.graph->dt_num_60fps_frames;
    }

    {
        /* The player's own block_x/z fields stay -1 (seen in the first
         * capture), so the acre is worked out from the position. */
        int bx = -1;
        int bz = -1;
        if (!mFI_Wpos2BlockNum(&bx, &bz, a->world.position)) {
            bx = -1;
            bz = -1;
        }
        fprintf(s_file, "%u,%.4f,%d,%d,%d,%d,", (unsigned)play->game_frame, dt, (int)Save_Get(scene_no), bx, bz,
                (int)mPlib_IsWadeDisabled());
    }
    fprintf(s_file, "%.4f,%.4f,%.4f,%d,%d,", mcon->move_pX, mcon->move_pY, mcon->move_pR,
            (int)(u16)mcon->move_angle, player->now_main_index);
    fprintf(s_file, "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%.4f,", a->world.position.x, a->world.position.y,
            a->world.position.z, a->last_world_position.x, a->last_world_position.y, a->last_world_position.z,
            (int)(u16)a->world.angle.y, (int)(u16)a->shape_info.rotation.y, a->speed);
    fprintf(s_file, "%.4f,%.4f,%.4f,%.3f,%d,%d,%d,", a->position_speed.x, a->position_speed.y,
            a->position_speed.z, bg->ground_y, (int)bg->result.on_ground, (int)bg->result.is_in_water,
            (int)bg->result.is_on_move_bg_obj);
    fprintf(s_file, "%d,%d,%d,%d,", (int)bg->result.hit_wall, (int)bg->result.hit_wall_count,
            (int)bg->result.hit_attribute_wall, (int)bg->result.unit_attribute);
    fprintf(s_file, "%d,%d,%d,%d,%d", (int)(u16)bg->wall_info[0].angleY, (int)bg->wall_info[0].type,
            (int)(u16)bg->wall_info[1].angleY, (int)bg->wall_info[1].type, s_bg_calls);
    put_stage(ACC_NAV_BG_ENTRY, 0);
    put_stage(ACC_NAV_BG_AFTER_CARRY, 0);
    put_stage(ACC_NAV_BG_AFTER_WALL, 0);
    put_stage(ACC_NAV_BG_EXIT, 1);
    fputc('\n', s_file);

    if (++s_rows % 60 == 0) {
        fflush(s_file);
    }
    s_bg_calls = 0;
    memset(s_stage_seen, 0, sizeof(s_stage_seen));
}
