/* nav_probe.c - Passive movement and collision logger. See access/nav_probe.h
 * and docs/accessibility/navigation-probe.md.
 *
 * Why these hook points: the frame row is written after
 * Actor_info_call_actor (src/game/m_play.c), when every actor including the
 * player has moved for this frame. Stage positions and local geometry come
 * from inside the player's background collision check
 * (src/game/m_collision_bg.c), so pushes from moving ground, from walls and
 * columns, and from ground correction can be told apart, together with the
 * exact walls and columns the game used. Field item writes are reported by
 * the three writers in src/game/m_field_info.c. Nothing here writes to game
 * state. */

#include "access/nav_probe.h"

#include "m_actor.h"
#include "m_camera2.h"
#include "m_common_data.h"
#include "m_collision_obj.h"
#include "m_field_info.h"
#include "m_field_make.h"
#include "m_play.h"
#include "m_player.h"
#include "m_player_lib.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Actors within this horizontal distance of the player are listed. 480 is
 * twelve tiles: further than the largest collision scan and talk ranges. */
#define NAV_PROBE_ACTOR_RADIUS 480.0f
/* Nearby actors are listed every this many frames (and on the first frame). */
#define NAV_PROBE_ACTOR_INTERVAL 10

typedef struct {
    float x, y, z;
} NavProbeVec;

static FILE* s_file;   /* per-frame CSV */
static FILE* s_events; /* JSON lines */
static int s_checked_env;
static int s_judge_on; /* ACC_NAV_JUDGE set: replay each frame through the judge */
static unsigned s_rows;
static unsigned s_frame; /* game_frame of the last written row */

static NavProbeVec s_stage[ACC_NAV_BG_STAGE_NUM];
static int s_stage_seen[ACC_NAV_BG_STAGE_NUM];
static int s_bg_calls;
/* Push from other characters' cylinders, read at the collision entry stage:
 * Actor_position_move has already added it, and it is cleared after the
 * player's update, so this is the only point where it is visible. */
static float s_push_x, s_push_z;

static unsigned long long s_geom_hash;
static unsigned long long s_move_bg_hash;
static int s_geom_events;
static int s_fg_map_written;
static int s_fg_map_scene;

static FILE* open_write(const char* path) {
    FILE* f = NULL;
#ifdef _MSC_VER
    if (fopen_s(&f, path, "w") != 0) {
        f = NULL;
    }
#else
    f = fopen(path, "w");
#endif
    return f;
}

static void probe_close(void) {
    if (s_file) {
        fclose(s_file);
        s_file = NULL;
    }
    if (s_events) {
        fclose(s_events);
        s_events = NULL;
    }
}

static int probe_enabled(void) {
    if (!s_checked_env) {
        const char* path = getenv("ACC_NAV_PROBE");
        s_checked_env = 1;
        const char* judge = getenv("ACC_NAV_JUDGE");
        s_judge_on = judge != NULL && judge[0] != '\0' && judge[0] != '0';
        if (path && path[0]) {
            char events_path[1024];
            s_file = open_write(path);
            snprintf(events_path, sizeof(events_path), "%s.events.jsonl", path);
            s_events = open_write(events_path);
            if (s_file) {
                fputs("frame,dt,scene,block_x,block_z,wade_disabled,time_sec,camera_angle,dash_held,push_x,push_z,"
                      "stick_x,stick_y,stick_r,stick_angle,action,item_in_front,"
                      "x,y,z,last_x,last_y,last_z,heading,facing,speed,"
                      "vel_x,vel_y,vel_z,ground_y,on_ground,in_water,on_move_bg,"
                      "hit_wall,hit_wall_count,hit_attr_wall,unit_attr,"
                      "wall0_angle,wall0_type,wall1_angle,wall1_type,bg_calls,"
                      "entry_x,entry_z,carry_x,carry_z,wall_x,wall_z,exit_x,exit_y,exit_z,"
                      "judge_x,judge_y,judge_z,judge_clamp_x,judge_clamp_y,judge_clamp_z\n",
                      s_file);
            }
            atexit(probe_close);
        }
    }
    return s_file != NULL;
}

int acc_nav_probe_active(void) {
    if (!s_file && s_checked_env) {
        return 0;
    }
    return probe_enabled();
}

/* FNV-1a over raw bytes; used only to notice when data changed. */
static unsigned long long hash_bytes(unsigned long long h, const void* data, size_t size) {
    const unsigned char* p = (const unsigned char*)data;
    size_t i;
    for (i = 0; i < size; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

void acc_nav_probe_bg_stage(struct actor_s* actor, int stage) {
    if (!acc_nav_probe_active()) {
        return;
    }
    if (!actor || actor->id != mAc_PROFILE_PLAYER || stage < 0 || stage >= ACC_NAV_BG_STAGE_NUM) {
        return;
    }
    if (stage == ACC_NAV_BG_ENTRY) {
        s_bg_calls++;
        memset(s_stage_seen, 0, sizeof(s_stage_seen));
        s_push_x = actor->status_data.collision_vec.x;
        s_push_z = actor->status_data.collision_vec.z;
    }
    s_stage[stage].x = actor->world.position.x;
    s_stage[stage].y = actor->world.position.y;
    s_stage[stage].z = actor->world.position.z;
    s_stage_seen[stage] = 1;
}

static void put_column_list(const AccNavColumn* cols, int count) {
    int i;
    fputc('[', s_events);
    for (i = 0; i < count; i++) {
        const AccNavColumn* c = &cols[i];
        fprintf(s_events, "%s[%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d]", i ? "," : "", c->x, c->y, c->z, c->height,
                c->radius, c->attribute_wall, c->ut_x, c->ut_z);
    }
    fputc(']', s_events);
}

void acc_nav_probe_geometry(int scan_size, const AccNavUnit* units, int unit_count, const AccNavWall* walls,
                            int wall_count, const AccNavColumn* columns, int column_slots, int column_count,
                            const AccNavColumn* circles, int circle_count) {
    unsigned long long h = 14695981039346656037ULL;
    int i;

    if (!acc_nav_probe_active() || !s_events) {
        return;
    }
    h = hash_bytes(h, &scan_size, sizeof(scan_size));
    h = hash_bytes(h, units, sizeof(*units) * (size_t)unit_count);
    h = hash_bytes(h, walls, sizeof(*walls) * (size_t)wall_count);
    h = hash_bytes(h, &column_count, sizeof(column_count));
    h = hash_bytes(h, columns, sizeof(*columns) * (size_t)column_slots);
    h = hash_bytes(h, circles, sizeof(*circles) * (size_t)circle_count);
    if (s_geom_events > 0 && h == s_geom_hash) {
        return;
    }
    s_geom_hash = h;
    s_geom_events++;

    /* frame: the row about to be written is s_frame + 1 */
    fprintf(s_events, "{\"t\":\"geom\",\"frame\":%u,\"scan\":%d,\"units\":[", s_frame + 1, scan_size);
    for (i = 0; i < unit_count; i++) {
        const AccNavUnit* u = &units[i];
        fprintf(s_events, "%s[%d,%d,%d,%u,%.2f,%.2f,%.2f,%.2f,%.2f,%u,%d]", i ? "," : "", u->ut_x, u->ut_z,
                u->attribute, u->item, u->left_up, u->left_down, u->right_down, u->right_up, u->base, u->slate,
                u->centre_raw);
    }
    fputs("],\"walls\":[", s_events);
    for (i = 0; i < wall_count; i++) {
        const AccNavWall* w = &walls[i];
        fprintf(s_events, "%s[%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d]", i ? "," : "", w->start_x,
                w->start_z, w->end_x, w->end_z, w->start_top, w->start_bottom, w->end_top, w->end_bottom,
                w->normal_angle, w->name, w->attribute_wall, w->moving);
    }
    fprintf(s_events, "],\"column_count\":%d,\"columns\":", column_count);
    put_column_list(columns, column_slots);
    fputs(",\"circles\":", s_events);
    put_column_list(circles, circle_count);
    fputs("}\n", s_events);
}

void acc_nav_probe_move_bg(const AccNavMoveBg* regs, int count) {
    unsigned long long h = 14695981039346656037ULL;
    static int s_written;
    int i;

    if (!acc_nav_probe_active() || !s_events) {
        return;
    }
    h = hash_bytes(h, &count, sizeof(count));
    h = hash_bytes(h, regs, sizeof(*regs) * (size_t)count);
    if (s_written && h == s_move_bg_hash) {
        return;
    }
    s_move_bg_hash = h;
    s_written = 1;
    fprintf(s_events, "{\"t\":\"move_bg\",\"frame\":%u,\"regs\":[", s_frame + 1);
    for (i = 0; i < count; i++) {
        const AccNavMoveBg* r = &regs[i];
        fprintf(s_events, "%s[%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%u]",
                i ? "," : "", r->x, r->y, r->z, r->last_x, r->last_z, r->angle, r->right, r->left, r->up, r->down,
                r->base_x, r->base_z, r->height, r->active_dist, r->scale_percent, r->attribute);
    }
    fputs("]}\n", s_events);
}

void acc_nav_probe_fg_write(int ut_x, int ut_z, int layer, unsigned old_item, unsigned new_item, int update,
                            const char* path) {
    if (!acc_nav_probe_active() || !s_events) {
        return;
    }
    fprintf(s_events,
            "{\"t\":\"fg\",\"frame\":%u,\"ut_x\":%d,\"ut_z\":%d,\"layer\":%d,\"old\":%u,\"new\":%u,"
            "\"update\":%d,\"path\":\"%s\"}\n",
            s_frame + 1, ut_x, ut_z, layer, old_item, new_item, update, path ? path : "");
}

/* Lists every actor near the player: part, profile, NPC id, position,
 * angles, speed, and whether it was drawn or is being deleted. */
static void write_actors(GAME_PLAY* play, const ACTOR* player) {
    int part;
    int first = 1;

    fprintf(s_events, "{\"t\":\"actors\",\"frame\":%u,\"list\":[", s_frame);
    for (part = 0; part < ACTOR_PART_NUM; part++) {
        ACTOR* a;
        for (a = play->actor_info.list[part].actor; a != NULL; a = a->next_actor) {
            float dx;
            float dz;
            if (a == player) {
                continue;
            }
            dx = a->world.position.x - player->world.position.x;
            dz = a->world.position.z - player->world.position.z;
            if (dx * dx + dz * dz > NAV_PROBE_ACTOR_RADIUS * NAV_PROBE_ACTOR_RADIUS) {
                continue;
            }
            fprintf(s_events, "%s[%d,%d,%u,%.2f,%.2f,%.2f,%d,%d,%.3f,%d,%d,%d,%d,%d,%d]", first ? "" : ",", part,
                    (int)a->id, (unsigned)a->npc_id, a->world.position.x, a->world.position.y, a->world.position.z,
                    (int)(u16)a->world.angle.y, (int)(u16)a->shape_info.rotation.y, a->speed, (int)a->drawn,
                    a->mv_proc == NULL ? 1 : 0, (int)a->status_data.radius, (int)a->status_data.height,
                    (int)a->status_data.offset, (int)a->status_data.weight);
            first = 0;
        }
    }
    fputs("]}\n", s_events);
}

/* Lists the object colliders registered this frame (cleared before actor
 * updates in m_play.c, so at this hook they are exactly this frame's).
 * Pipes (upright cylinders) carry their size; other shapes only their type. */
static void write_colliders(GAME_PLAY* play) {
    const CollisionCheck_c* cc = &play->collision_check;
    int n = cc->collider_num;
    int i;

    if (n > Cl_COLLIDER_NUM) {
        n = Cl_COLLIDER_NUM;
    }
    fprintf(s_events, "{\"t\":\"colliders\",\"frame\":%u,\"list\":[", s_frame);
    for (i = 0; i < n; i++) {
        const ClObj_c* o = cc->collider_table[i];
        int owner = -1;
        int hit = -1;
        if (o == NULL) {
            continue;
        }
        if (o->owner_actor) {
            owner = o->owner_actor->id;
        }
        if (o->collided_actor) {
            hit = o->collided_actor->id;
        }
        fprintf(s_events, "%s[%d,%d,%d,%d,%d", i ? "," : "", owner, (int)o->collision_type,
                (int)o->collision_flags0, (int)o->collision_flags1, hit);
        if (o->collision_type == ClObj_TYPE_PIPE) {
            const ClObjPipe_c* p = (const ClObjPipe_c*)o;
            const Math3D_pipe_c* pipe = &p->attribute.pipe;
            fprintf(s_events, ",%d,%d,%d,%d,%d,%d", (int)pipe->radius, (int)pipe->height, (int)pipe->offset,
                    (int)pipe->center.x, (int)pipe->center.y, (int)pipe->center.z);
        }
        fputc(']', s_events);
    }
    fputs("]}\n", s_events);
}

/* Writes every field item of every loaded block. Done once per scene: the
 * fg events then record every later change, so the state at any frame is
 * this map plus the writes after it. */
static void write_fg_map(int scene) {
    int bx_max = mFI_GetBlockXMax();
    int bz_max = mFI_GetBlockZMax();
    int bx;
    int bz;
    int first = 1;

    fprintf(s_events, "{\"t\":\"fg_map\",\"frame\":%u,\"scene\":%d,\"block_x_max\":%d,\"block_z_max\":%d,"
            "\"blocks\":[", s_frame, scene, bx_max, bz_max);
    for (bz = 0; bz < bz_max; bz++) {
        for (bx = 0; bx < bx_max; bx++) {
            const mActor_name_t* items = mFI_BkNumtoUtFGTop(bx, bz);
            int i;
            if (items == NULL) {
                continue;
            }
            fprintf(s_events, "%s[%d,%d,[", first ? "" : ",", bx, bz);
            for (i = 0; i < UT_TOTAL_NUM; i++) {
                fprintf(s_events, "%s%u", i ? "," : "", (unsigned)items[i]);
            }
            fputs("]]", s_events);
            first = 0;
        }
    }
    fputs("]}\n", s_events);
}

/* Prints a stage coordinate, or empty fields when that stage did not run. */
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
    int bx = -1;
    int bz = -1;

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
    /* The player's own block_x/z fields stay -1 (seen in the first capture),
     * so the acre is worked out from the position. */
    if (!mFI_Wpos2BlockNum(&bx, &bz, a->world.position)) {
        bx = -1;
        bz = -1;
    }
    s_frame = (unsigned)play->game_frame;

    fprintf(s_file, "%u,%.6f,%d,%d,%d,%d,%d,%d,%d,%.4f,%.4f,", s_frame, dt, (int)Save_Get(scene_no), bx, bz,
            (int)mPlib_IsWadeDisabled(), (int)Common_Get(time.now_sec), (int)(u16)getCamera2AngleY(play),
            mPlib_CheckButtonOnly_forDush() ? 1 : 0, s_bg_calls ? s_push_x : 0.0f, s_bg_calls ? s_push_z : 0.0f);
    fprintf(s_file, "%.4f,%.4f,%.4f,%d,%d,%u,", mcon->move_pX, mcon->move_pY, mcon->move_pR,
            (int)(u16)mcon->move_angle, player->now_main_index, (unsigned)player->item_in_front);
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
    {
        /* Judge replay: without and with the per-acre clamp. Empty when off
         * or when no player collision check ran this frame. */
        float j[3];
        float jc[3];
        if (s_judge_on && acc_nav_judge_replay(0, j) && acc_nav_judge_replay(1, jc)) {
            fprintf(s_file, ",%.3f,%.3f,%.3f,%.3f,%.3f,%.3f", j[0], j[1], j[2], jc[0], jc[1], jc[2]);
        } else {
            fputs(",,,,,,", s_file);
        }
        acc_nav_judge_frame_done();
    }
    fputc('\n', s_file);

    if (s_events) {
        int scene = (int)Save_Get(scene_no);
        if (!s_fg_map_written || scene != s_fg_map_scene) {
            write_fg_map(scene);
            s_fg_map_written = 1;
            s_fg_map_scene = scene;
        }
        if (s_rows % NAV_PROBE_ACTOR_INTERVAL == 0) {
            write_actors(play, a);
            write_colliders(play);
        }
    }
    if (++s_rows % 60 == 0) {
        fflush(s_file);
        if (s_events) {
            fflush(s_events);
        }
    }
    s_bg_calls = 0;
    memset(s_stage_seen, 0, sizeof(s_stage_seen));
}
