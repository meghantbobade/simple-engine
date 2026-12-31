#include "se/engine.h"
#include <raymath.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIELD_HALF 38.0f
#define GRAVITY_Y -14.0f
#define MAX_ENEMY_TANKS 4
#define MAX_SOLDIERS 6
#define MAX_SHELLS 24
#define MAX_DEBRIS 14
#define MAX_BLASTS 10
#define MAX_QUEUE 48

#define PATH_TANK_PLAYER "assets/ww2/tank2.glb"
#define PATH_TANK_ENEMY  "assets/ww2/tank3.glb"
#define PATH_TANK_ALLY   "assets/ww2/tank1.glb"
#define PATH_SOLDIER     "assets/ww2/soldier.glb"
#define PATH_SOLDIER_REF "assets/animation/showcase/quaternius_casual.glb"
#define PATH_BLDG1       "assets/ww2/building1.glb"
#define PATH_BLDG2       "assets/ww2/building2.glb"
#define PATH_TENT        "assets/ww2/tent.glb"
#define PATH_BARREL      "assets/ww2/barrel.glb"
#define PATH_LOG         "assets/ww2/wood_log.glb"
#define PATH_TILE_TEX    "assets/tile.png"
#define PATH_TILE_NRM    "assets/tile_normal.png"
#define PATH_SKY_PNG     "build/ww2_sky.png"
#define PATH_SKY_IBL     "build/ww2_sky.seibl"
#define PATH_GRADE_SHD   "assets/shaders/screen_warm_grade.glsl"

typedef enum { TAG_NONE=0, TAG_PLAYER, TAG_ENEMY_TANK, TAG_SOLDIER, TAG_SHELL, TAG_DEBRIS, TAG_TENT_ZONE, TAG_BUILDING } TagKind;
typedef struct { int kind, idx; } ObjTag;
typedef struct { EventType type; Entity a, b; } QueuedEv;
typedef struct { QueuedEv items[MAX_QUEUE]; int count; } EvQueue;

typedef struct {
    bool alive;
    Entity entity;
    SEHumanRuntime *rig;
    unsigned clipFwd, clipBack, clipLeft, clipRight;
    float hp, maxHp;
    float yaw;
    float fireTimer;
    Vector3 pos;
} EnemyTank;

typedef struct {
    bool alive, dying;
    Entity entity;
    SEHumanRuntime *rig;
    SEHumanGraph *graph;
    unsigned clipIdle, clipWalk, clipRun, clipDeath;
    float hp, yaw, deathTimer, fireTimer;
    Vector3 pos;
} Soldier;

typedef struct {
    bool active, isArtillery, fromEnemy;
    Entity entity;
    float life, radius, damage;
    Vector3 lastPos;
} Shell;

typedef struct { Vector3 pos; float timer, maxRadius; Color color; } Blast;

typedef struct {
    World *world;
    Renderer *renderer;
    uint32_t tagComp;
    EvQueue events;

    GLBAssetID bldg1Glb, bldg2Glb, tentGlb, barrelGlb, logGlb;
    SETexture tileTex, tileNrm;
    SEEnvironment env;
    SEScreenShader gradeShader;
    SEMaterial groundMat, wallMat, crateMat;
    SELight campLight, flashLight, blastLight, enemyLights[4];

    Entity ground, tentZone;
    Entity playerTank;
    SEHumanRuntime *playerRig;
    unsigned pClipFwd, pClipBack, pClipLeft, pClipRight;
    SEHumanRuntime *allyRig;
    unsigned allyClipFwd;
    unsigned retargetMapped, retargetUnmapped;

    Entity debris[MAX_DEBRIS];
    Vector3 bldgPos[4];
    float bldgYaw[4];
    Vector3 logPos[6];
    float logYaw[6];

    EnemyTank enemyTanks[MAX_ENEMY_TANKS];
    Soldier soldiers[MAX_SOLDIERS];
    Shell shells[MAX_SHELLS];
    Blast blasts[MAX_BLASTS];
    int nextShell, nextBlast;

    float tankYaw, turretYaw, elevDeg;
    float hp, fireCooldown, artyCooldown, muzzleTimer, blastLightTimer;
    Vector3 blastPos;
    float camDist, elapsed;
    int score, kills, collisionCount, shellHits, enemyTanksLeft, soldiersLeft;
    bool victory, gameOver, showDebug, isShotMode;
    char banner[96];
    float bannerTimer;
} WW2Game;

static void OnContact(World *w, ContactEvent ev, void *user) {
    (void)w;
    EvQueue *q = (EvQueue *)user;
    if (q && q->count < MAX_QUEUE) q->items[q->count++] = (QueuedEv){ev.type, ev.a, ev.b};
}

static void SetTag(World *w, uint32_t comp, Entity e, int kind, int idx) {
    ObjTag *t = (ObjTag *)component.add(w, e, comp);
    if (t) { t->kind = kind; t->idx = idx; }
}

static ObjTag *GetTag(World *w, uint32_t comp, Entity e) {
    return (ObjTag *)component.get(w, e, comp);
}

static unsigned FindClip(SEHumanRuntime *h, const char *name) {
    if (!h) return UINT32_MAX;
    for (unsigned i = 0; i < se_human_runtime_clip_count(h); i++)
        if (strcmp(se_human_runtime_clip_name(h, i), name) == 0) return i;
    return UINT32_MAX;
}

static Entity MakeBox(World *w, const char *name, Vector3 pos, Vector3 scale, Color col, BodySpec body) {
    ObjectSpec s = ObjectDefaults();
    s.name = name; s.transform.position = pos; s.transform.scale = scale; s.color = col; s.body = body;
    return create.cube(w, s);
}

static void EnsureDawnSky(void) {
    if (FileExists(PATH_SKY_PNG)) return;
    int w = 256, h = 128;
    Image img = GenImageColor(w, h, BLACK);
    for (int y = 0; y < h; y++) {
        float t = (float)y / (float)(h - 1);
        Color c;
        if (t < 0.52f) {
            float k = t / 0.52f;
            float r = 56.0f + k * 78.0f;
            float g = 74.0f + k * 58.0f;
            float b = 104.0f + k * 28.0f;
            c = (Color){(unsigned char)Clamp(r,0,175),(unsigned char)Clamp(g,0,165),(unsigned char)Clamp(b,0,165),255};
        } else {
            float k = (t - 0.52f) / 0.48f;
            c = (Color){(unsigned char)Clamp(68*(1-k)+28,0,140),(unsigned char)Clamp(62*(1-k)+26,0,130),(unsigned char)Clamp(50*(1-k)+22,0,120),255};
        }
        for (int x = 0; x < w; x++) ImageDrawPixel(&img, x, y, c);
    }
    ExportImage(img, PATH_SKY_PNG);
    UnloadImage(img);
}

static Vector3 TurretDir(WW2Game *g) {
    float yr = g->turretYaw * DEG2RAD;
    float er = g->elevDeg * DEG2RAD;
    return (Vector3){sinf(yr) * cosf(er), sinf(er), -cosf(yr) * cosf(er)};
}

static Vector3 TankMuzzlePos(WW2Game *g) {
    Vector3 tp = transform.position(g->world, g->playerTank);
    float yr = g->turretYaw * DEG2RAD;
    return (Vector3){tp.x + sinf(yr) * 2.4f, tp.y + 1.55f, tp.z - cosf(yr) * 2.4f};
}

static void SpawnBlast(WW2Game *g, Vector3 pos, float radius, Color col) {
    Blast *b = &g->blasts[g->nextBlast];
    g->nextBlast = (g->nextBlast + 1) % MAX_BLASTS;
    b->pos = pos; b->timer = 0.55f; b->maxRadius = radius; b->color = col;
    g->blastPos = pos; g->blastLightTimer = 0.42f;
}

static void ExplodeAt(WW2Game *g, Vector3 pos, float radius, float maxDmg, bool fromEnemy) {
    SpawnBlast(g, pos, radius, fromEnemy ? ORANGE : (Color){255, 200, 90, 255});

    /* Radial damage + impulse to enemy tanks */
    for (int i = 0; i < MAX_ENEMY_TANKS; i++) {
        EnemyTank *et = &g->enemyTanks[i];
        if (!et->alive) continue;
        float d = Vector3Distance(pos, et->pos);
        if (d < radius && !fromEnemy) {
            float dmg = (1.0f - d / radius) * maxDmg;
            et->hp -= dmg;
            if (et->hp <= 0.0f) {
                et->alive = false; g->enemyTanksLeft--; g->kills++; g->score += 350;
                if (et->entity && entity.alive(g->world, et->entity)) { entity.destroy(g->world, et->entity); et->entity = 0; }
                SpawnBlast(g, et->pos, 6.5f, RED);
                snprintf(g->banner, sizeof(g->banner), "PANZER DESTROYED! +350"); g->bannerTimer = 2.0f;
            }
        }
    }

    /* Radial damage to animated soldiers */
    for (int i = 0; i < MAX_SOLDIERS; i++) {
        Soldier *s = &g->soldiers[i];
        if (!s->alive || s->dying) continue;
        float d = Vector3Distance(pos, s->pos);
        if (d < radius + 1.5f && !fromEnemy) {
            s->hp -= (1.0f - d / (radius + 1.5f)) * maxDmg * 1.4f;
            if (s->hp <= 0.0f) {
                s->dying = true; s->deathTimer = 2.0f; g->soldiersLeft--; g->kills++; g->score += 120;
                if (s->entity && entity.alive(g->world, s->entity)) { entity.destroy(g->world, s->entity); s->entity = 0; }
                se_human_runtime_crossfade(s->rig, s->clipDeath, 0.08f, false, 1.0f);
            }
        }
    }

    /* Damage player tank if enemy shell lands near */
    if (fromEnemy && entity.alive(g->world, g->playerTank)) {
        Vector3 pp = transform.position(g->world, g->playerTank);
        float d = Vector3Distance(pos, pp);
        if (d < radius) {
            g->hp = fmaxf(0.0f, g->hp - (1.0f - d / radius) * 24.0f);
            if (g->hp <= 0.0f) g->gameOver = true;
        }
    }

    /* Blast dynamic debris crates/barrels with Box3D impulse! */
    for (int i = 0; i < MAX_DEBRIS; i++) {
        Entity de = g->debris[i];
        if (!de || !entity.alive(g->world, de)) continue;
        Vector3 dp = transform.position(g->world, de);
        Vector3 diff = Vector3Subtract(dp, pos);
        float len = Vector3Length(diff);
        if (len < radius * 1.25f && len > 0.01f) {
            float push = (1.0f - len / (radius * 1.25f)) * 42.0f;
            physics.impulse(g->world, de, Vector3Add(Vector3Scale(diff, push / len), (Vector3){0, push * 0.45f, 0}));
        }
    }
}

static void FireShell(WW2Game *g, Vector3 start, Vector3 vel, bool isArtillery, bool fromEnemy) {
    Shell *sh = &g->shells[g->nextShell];
    g->nextShell = (g->nextShell + 1) % MAX_SHELLS;
    if (sh->entity && entity.alive(g->world, sh->entity)) entity.destroy(g->world, sh->entity);

    char name[24];
    snprintf(name, sizeof(name), "Shell_%d", g->nextShell);
    ObjectSpec os = ObjectDefaults();
    os.name = name;
    os.transform.position = start;
    float sc = isArtillery ? 0.44f : 0.30f;
    os.transform.scale = (Vector3){sc, sc, sc};
    os.color = fromEnemy ? (Color){255,90,65,255} : (isArtillery ? (Color){255,205,70,255} : (Color){255,240,160,255});
    os.body = DynamicBody(SE_SPHERE, isArtillery ? 2.8f : 1.6f);
    sh->entity = create.sphere(g->world, os);
    PhysicsSetCCD(g->world, sh->entity, true); /* Prevent high-speed tunneling! */
    physics.velocity(g->world, sh->entity, vel);
    SetTag(g->world, g->tagComp, sh->entity, TAG_SHELL, (int)(sh - g->shells));

    sh->active = true; sh->isArtillery = isArtillery; sh->fromEnemy = fromEnemy;
    sh->life = 6.0f; sh->radius = isArtillery ? 9.5f : 5.2f;
    sh->damage = isArtillery ? 140.0f : 95.0f;
    sh->lastPos = start;
    if (!fromEnemy) g->muzzleTimer = 0.09f;
}

static void ReleaseRigs(WW2Game *g) {
    se_human_runtime_release(g->playerRig); g->playerRig = NULL;
    se_human_runtime_release(g->allyRig); g->allyRig = NULL;
    for (int i = 0; i < MAX_ENEMY_TANKS; i++) { se_human_runtime_release(g->enemyTanks[i].rig); g->enemyTanks[i].rig = NULL; }
    for (int i = 0; i < MAX_SOLDIERS; i++) {
        se_human_graph_release(g->soldiers[i].graph); g->soldiers[i].graph = NULL;
        se_human_runtime_release(g->soldiers[i].rig); g->soldiers[i].rig = NULL;
    }
}

static void SetupWorld(WW2Game *g) {
    if (g->world) WorldDestroy(g->world);
    g->world = WorldCreate();
    WorldGravity(g->world, (Vector3){0, GRAVITY_Y, 0});
    WorldEvents(g->world, OnContact, &g->events);
    g->tagComp = component.registerType(g->world, "WW2Tag", sizeof(ObjTag));
    memset(&g->events, 0, sizeof(g->events));
    memset(g->shells, 0, sizeof(g->shells));
    memset(g->blasts, 0, sizeof(g->blasts));

    /* Battlefield ground */
    g->ground = MakeBox(g->world, "Ground", (Vector3){0,-0.5f,0}, (Vector3){FIELD_HALF*2+4,1.0f,FIELD_HALF*2+4}, WHITE, StaticBody(SE_CUBE));
    RenderBindMaterialInstance(g->renderer, g->world, g->ground, g->groundMat);

    /* Perimeter berms */
    MakeBox(g->world, "WallN", (Vector3){0,1.5f,-FIELD_HALF}, (Vector3){FIELD_HALF*2,3.0f,1.5f}, (Color){92,86,74,255}, StaticBody(SE_CUBE));
    MakeBox(g->world, "WallS", (Vector3){0,1.5f, FIELD_HALF}, (Vector3){FIELD_HALF*2,3.0f,1.5f}, (Color){92,86,74,255}, StaticBody(SE_CUBE));
    MakeBox(g->world, "WallW", (Vector3){-FIELD_HALF,1.5f,0}, (Vector3){1.5f,3.0f,FIELD_HALF*2}, (Color){92,86,74,255}, StaticBody(SE_CUBE));
    MakeBox(g->world, "WallE", (Vector3){ FIELD_HALF,1.5f,0}, (Vector3){1.5f,3.0f,FIELD_HALF*2}, (Color){92,86,74,255}, StaticBody(SE_CUBE));

    /* European town building colliders (visuals use building1.glb / building2.glb) */
    static const Vector3 bp[4] = {{-16.0f,0,-10.0f},{16.0f,0,-10.0f},{-18.0f,0,10.0f},{18.0f,0,10.0f}};
    static const float by[4] = {15.0f, -15.0f, 8.0f, -8.0f};
    for (int i = 0; i < 4; i++) {
        g->bldgPos[i] = bp[i]; g->bldgYaw[i] = by[i];
        char n[24]; snprintf(n, sizeof(n), "Building_%d", i);
        Entity b = MakeBox(g->world, n, (Vector3){bp[i].x, 3.6f, bp[i].z}, (Vector3){5.6f,7.2f,4.4f}, BLANK, StaticBody(SE_CUBE));
        EntitySetVisible(g->world, b, false);
        SetTag(g->world, g->tagComp, b, TAG_BUILDING, i);
    }

    /* Defensive log barricades */
    static const Vector3 lp[6] = {{-7.5f,0,12.0f},{7.5f,0,12.0f},{-9.0f,0,-2.0f},{9.0f,0,-2.0f},{-6.5f,0,-20.0f},{6.5f,0,-20.0f}};
    static const float ly[6] = {12, -12, 90, -90, 0, 0};
    for (int i = 0; i < 6; i++) {
        g->logPos[i] = lp[i]; g->logYaw[i] = ly[i];
        char n[24]; snprintf(n, sizeof(n), "Log_%d", i);
        EntitySetVisible(g->world, MakeBox(g->world, n, (Vector3){lp[i].x,0.6f,lp[i].z}, (Vector3){4.2f,1.2f,1.0f}, BLANK, StaticBody(SE_CUBE)), false);
    }

    /* Enemy Command Tent objective trigger zone */
    BodySpec trig = StaticBody(SE_CUBE); trig.trigger = true;
    g->tentZone = MakeBox(g->world, "TentObjective", (Vector3){0,2.0f,-28.5f}, (Vector3){7.5f,4.0f,9.5f}, BLANK, trig);
    EntitySetVisible(g->world, g->tentZone, false);
    SetTag(g->world, g->tagComp, g->tentZone, TAG_TENT_ZONE, 0);

    /* Dynamic physics supply crates & barrels smashed by tanks/artillery */
    for (int i = 0; i < MAX_DEBRIS; i++) {
        char n[24]; snprintf(n, sizeof(n), "Debris_%d", i);
        float x = -12.0f + (float)(i % 7) * 4.0f;
        float z = (i < 7) ? 5.5f : -15.5f;
        g->debris[i] = MakeBox(g->world, n, (Vector3){x, 0.55f, z}, (Vector3){1.0f,1.1f,1.0f}, (Color){165,120,70,255}, DynamicBody(SE_CUBE, 2.5f));
        RenderBindMaterialInstance(g->renderer, g->world, g->debris[i], g->crateMat);
        SetTag(g->world, g->tagComp, g->debris[i], TAG_DEBRIS, i);
    }

    /* Player Tank with COMPOUND Box3D collider (hull + turret) */
    g->playerTank = MakeBox(g->world, "PlayerTank", (Vector3){0, 0.85f, 22.0f}, (Vector3){3.1f,1.3f,4.4f}, BLANK, DynamicBody(SE_CUBE, 120.0f));
    EntitySetVisible(g->world, g->playerTank, false);
    if (PhysicsSupportsExtended()) {
        PhysicsAddBoxCollider(g->world, g->playerTank, (Vector3){1.0f, 0.55f, 1.1f}, (Vector3){0, 0.9f, -0.1f}, (Vector3){0,0,0});
    }
    SetTag(g->world, g->tagComp, g->playerTank, TAG_PLAYER, 0);

    /* Enemy Panzer Tanks (tank3.glb) */
    static const Vector3 etPos[MAX_ENEMY_TANKS] = {{-11.0f,0.85f,-13.0f},{11.0f,0.85f,-13.0f},{0.0f,0.85f,-18.5f},{-20.0f,0.85f,-22.0f}};
    g->enemyTanksLeft = MAX_ENEMY_TANKS;
    for (int i = 0; i < MAX_ENEMY_TANKS; i++) {
        EnemyTank *et = &g->enemyTanks[i];
        char n[24]; snprintf(n, sizeof(n), "Panzer_%d", i);
        et->pos = etPos[i]; et->alive = true; et->maxHp = 180.0f; et->hp = 180.0f;
        et->yaw = 180.0f; et->fireTimer = 2.5f + (float)i * 1.1f;
        et->entity = MakeBox(g->world, n, et->pos, (Vector3){3.0f,1.9f,4.2f}, BLANK, KinematicBody(SE_CUBE));
        EntitySetVisible(g->world, et->entity, false);
        SetTag(g->world, g->tagComp, et->entity, TAG_ENEMY_TANK, i);
        if (et->rig) se_human_runtime_play(et->rig, et->clipFwd, true, 1.0f);
    }

    /* Animated Human Soldier Squad (31/31 exact name-based mapping verified!) */
    static const Vector3 sp[MAX_SOLDIERS] = {
        {-5.5f,0.95f,-6.0f},{5.5f,0.95f,-6.0f},{-13.0f,0.95f,-16.0f},{13.0f,0.95f,-16.0f},{-4.0f,0.95f,-23.0f},{4.0f,0.95f,-23.0f}
    };
    g->soldiersLeft = MAX_SOLDIERS;
    for (int i = 0; i < MAX_SOLDIERS; i++) {
        Soldier *s = &g->soldiers[i];
        char n[24]; snprintf(n, sizeof(n), "Soldier_%d", i);
        s->pos = sp[i]; s->alive = true; s->dying = false; s->hp = 55.0f; s->yaw = 180.0f; s->fireTimer = 1.5f + i * 0.4f;
        s->entity = MakeBox(g->world, n, s->pos, (Vector3){0.8f,1.85f,0.8f}, BLANK, KinematicBody(SE_CUBE));
        EntitySetVisible(g->world, s->entity, false);
        SetTag(g->world, g->tagComp, s->entity, TAG_SOLDIER, i);
        if (s->graph) { se_human_graph_start(s->graph, "patrol", 0.0f); }
    }

    g->tankYaw = 0.0f; g->turretYaw = 0.0f; g->elevDeg = 18.0f;
    g->hp = 100.0f; g->fireCooldown = 0.0f; g->artyCooldown = 0.0f;
    g->muzzleTimer = 0.0f; g->blastLightTimer = 0.0f; g->camDist = 11.5f;
    g->score = 0; g->kills = 0; g->collisionCount = 0; g->shellHits = 0;
    g->victory = false; g->gameOver = false; g->bannerTimer = 3.0f;
    snprintf(g->banner, sizeof(g->banner), "DESTROY THE PANZERS & CAPTURE COMMAND TENT");
}

static bool LoadAllRigs(WW2Game *g) {
    SEHumanReport rep = {0};
    g->playerRig = se_human_runtime_load(PATH_TANK_PLAYER, &rep);
    if (!g->playerRig) { fprintf(stderr, "Player tank load failed: %s\n", rep.message); return false; }
    g->pClipFwd = FindClip(g->playerRig, "Tank_Forward");
    g->pClipBack = FindClip(g->playerRig, "Tank_Backwards");
    g->pClipLeft = FindClip(g->playerRig, "Tank_TurningLeft");
    g->pClipRight = FindClip(g->playerRig, "Tank_TurningRight");
    se_human_runtime_play(g->playerRig, g->pClipFwd, true, 0.0f);

    g->allyRig = se_human_runtime_load(PATH_TANK_ALLY, &rep);
    if (g->allyRig) { g->allyClipFwd = FindClip(g->allyRig, "Forward"); se_human_runtime_play(g->allyRig, g->allyClipFwd, true, 0.6f); }

    for (int i = 0; i < MAX_ENEMY_TANKS; i++) {
        EnemyTank *et = &g->enemyTanks[i];
        et->rig = se_human_runtime_load(PATH_TANK_ENEMY, &rep);
        if (!et->rig) return false;
        et->clipFwd = FindClip(et->rig, "Tank_Forward");
        et->clipBack = FindClip(et->rig, "Tank_Backwards");
        et->clipLeft = FindClip(et->rig, "Tank_TurningLeft");
        et->clipRight = FindClip(et->rig, "Tank_TurningRight");
        se_human_runtime_play(et->rig, et->clipFwd, true, 1.0f);
    }

    /* Cross-retarget soldier.glb against quaternius_casual.glb using exact name-based mapping! */
    for (int i = 0; i < MAX_SOLDIERS; i++) {
        Soldier *s = &g->soldiers[i];
        s->rig = se_human_runtime_load_retargeted(PATH_SOLDIER, PATH_SOLDIER_REF, NULL, 0, &rep);
        if (!s->rig) { fprintf(stderr, "Soldier retarget failed: %s\n", rep.message); return false; }
        g->retargetMapped = rep.mappedJoints;
        g->retargetUnmapped = rep.unmappedJoints;
        s->clipIdle = FindClip(s->rig, "Man_Idle");
        s->clipWalk = FindClip(s->rig, "Man_Walk");
        s->clipRun = FindClip(s->rig, "Man_Run");
        s->clipDeath = FindClip(s->rig, "Man_Death");
        s->graph = se_human_graph_create(s->rig);
        unsigned moves[2] = {s->clipWalk, s->clipRun};
        float speeds[2] = {0.0f, 1.0f};
        se_human_graph_add_clip_state(s->graph, "idle", s->clipIdle, true, 1.0f);
        se_human_graph_add_blend1d_state(s->graph, "patrol", "speed", moves, speeds, 2, true, 1.0f);
        se_human_graph_add_transition(s->graph, "idle", "patrol", "speed", SE_ANIM_PARAM_GREATER, 0.1f, 0.18f);
        se_human_graph_add_transition(s->graph, "patrol", "idle", "speed", SE_ANIM_PARAM_LESS, 0.1f, 0.18f);
        se_human_graph_start(s->graph, "patrol", 0.0f);
    }
    return true;
}

static void SetupRendering(WW2Game *g) {
    RenderSettings rs = RenderSettingsDefaults();
    rs.lighting = true; rs.shadows = true; rs.shadowResolution = 1024; rs.shadowDistance = 95.0f;
    rs.shadowDepthBias = 0.0008f; rs.shadowSlopeBias = 0.002f; rs.shadowSoftness = 2.0f; rs.shadowOpacity = 0.9f;
    rs.ssao = true; rs.ssaoSampleCount = 8; rs.ssaoRadius = 1.0f; rs.ssaoIntensity = 1.1f; rs.ssaoPower = 1.05f;
    rs.ibl = true; rs.tonemap = RENDER_TONEMAP_ACES; rs.exposure = 1.0f; rs.tonemapWhite = 1.0f;
    rs.bloom = false; /* Keep Intel HD 620 clean; toggleable with F5 */
    RenderSetSettings(g->renderer, rs);

    RenderAmbient(g->renderer, (Color){155,160,170,255}, 0.55f);
    RenderSun(g->renderer, (SunSpec){{-0.55f,-0.78f,-0.32f},{255,228,188,255},2.35f});
    RenderFog(g->renderer, (Color){120,124,132,255}, 38.0f, 98.0f);

    EnsureDawnSky();
    RenderReport rep = {0};
    g->env = RenderLoadEnvironment(g->renderer, PATH_SKY_PNG, PATH_SKY_IBL, &rep);
    if (g->env) { RenderSaveEnvironmentCache(g->renderer, g->env, PATH_SKY_IBL, &rep); RenderSetEnvironment(g->renderer, g->env, 0.72f, 0.0f); }

    g->gradeShader = RenderLoadScreenShader(g->renderer, PATH_GRADE_SHD, RENDER_SCREEN_STAGE_OUTPUT, 10, &rep);
    if (g->gradeShader) { RenderScreenShaderSetFloat(g->renderer, g->gradeShader, "u_strength", 0.35f); RenderScreenShaderSetEnabled(g->renderer, g->gradeShader, true); }

    MaterialSpec gs = MaterialMatte((Color){108, 102, 82, 255});
    gs.texture = g->tileTex; gs.normalTexture = g->tileNrm; gs.roughness = 0.92f;
    g->groundMat = RenderMaterialCreate(g->renderer, gs);
    g->crateMat = RenderMaterialCreate(g->renderer, MaterialMatte((Color){158,118,70,255}));
    g->wallMat = RenderMaterialCreate(g->renderer, MaterialMatte((Color){98,92,80,255}));

    g->campLight = RenderLightCreate(g->renderer, false, (LocalLightSpec){{0,3.2f,-28.0f},{0,-1,0},{255,180,95,255},5.5f,16.0f,0,0}, 2);
    g->flashLight = RenderLightCreate(g->renderer, false, (LocalLightSpec){{0,2.0f,20},{0,-1,0},{255,220,130,255},14.0f,12.0f,0,0}, 0);
    RenderLightSetEnabled(g->renderer, g->flashLight, false);
    g->blastLight = RenderLightCreate(g->renderer, false, (LocalLightSpec){{0,2.0f,0},{0,-1,0},{255,135,45,255},24.0f,20.0f,0,0}, 0);
    RenderLightSetEnabled(g->renderer, g->blastLight, false);
}

static void UpdateGame(WW2Game *g, float dt) {
    if (dt > 0.05f) dt = 0.05f;
    g->elapsed += dt;
    if (g->fireCooldown > 0.0f) g->fireCooldown -= dt;
    if (g->artyCooldown > 0.0f) g->artyCooldown -= dt;
    if (g->muzzleTimer > 0.0f) g->muzzleTimer -= dt;
    if (g->blastLightTimer > 0.0f) g->blastLightTimer -= dt;
    if (g->bannerTimer > 0.0f) g->bannerTimer -= dt;

    if (g->gameOver || g->victory) {
        if (!g->isShotMode && (IsKeyPressed(KEY_R) || IsKeyPressed(KEY_ENTER))) SetupWorld(g);
        WorldStep(g->world, dt); return;
    }

    /* Driveable player tank controls */
    float throttle = 0.0f, steer = 0.0f;
    if (!g->isShotMode) {
        if (IsKeyDown(KEY_W)) throttle += 1.0f;
        if (IsKeyDown(KEY_S)) throttle -= 1.0f;
        if (IsKeyDown(KEY_A)) steer += 1.0f;
        if (IsKeyDown(KEY_D)) steer -= 1.0f;
        if (IsKeyDown(KEY_Q) || IsKeyDown(KEY_LEFT)) g->turretYaw -= 75.0f * dt;
        if (IsKeyDown(KEY_E) || IsKeyDown(KEY_RIGHT)) g->turretYaw += 75.0f * dt;
        if (IsKeyDown(KEY_UP)) g->elevDeg = Clamp(g->elevDeg + 28.0f * dt, 8.0f, 62.0f);
        if (IsKeyDown(KEY_DOWN)) g->elevDeg = Clamp(g->elevDeg - 28.0f * dt, 8.0f, 62.0f);
        float wheel = GetMouseWheelMove();
        g->elevDeg = Clamp(g->elevDeg + wheel * 4.0f, 8.0f, 62.0f);
        if (IsKeyPressed(KEY_F5)) {
            RenderSettings rs = RenderGetSettings(g->renderer); rs.bloom = !rs.bloom; RenderSetSettings(g->renderer, rs);
        }
    }

    g->tankYaw += steer * 58.0f * dt;
    if (g->turretYaw == g->tankYaw && steer != 0.0f) g->turretYaw += steer * 58.0f * dt;

    float rad = g->tankYaw * DEG2RAD;
    Vector3 fwd = {sinf(rad), 0.0f, -cosf(rad)};
    Vector3 vel = physics.getVelocity(g->world, g->playerTank);
    Vector3 targetXZ = Vector3Scale(fwd, throttle * 9.5f);
    physics.velocity(g->world, g->playerTank, (Vector3){targetXZ.x, vel.y, targetXZ.z});
    SETransform tt = transform.local(g->world, g->playerTank);
    tt.rotation = (Vector3){0.0f, g->tankYaw, 0.0f};
    transform.set(g->world, g->playerTank, tt);

    /* Switch player tank tread animation clip */
    if (fabsf(throttle) > 0.1f) se_human_runtime_update(g->playerRig, dt * 1.4f * fabsf(throttle));
    else if (fabsf(steer) > 0.1f) se_human_runtime_update(g->playerRig, dt * 1.1f);
    if (g->allyRig) se_human_runtime_update(g->allyRig, dt);

    /* Fire direct AP shell (Space/LMB) or high-arc Artillery shell (G/RMB) */
    if (!g->isShotMode) {
        if ((IsKeyDown(KEY_SPACE) || IsMouseButtonDown(MOUSE_BUTTON_LEFT)) && g->fireCooldown <= 0.0f) {
            g->fireCooldown = 0.65f;
            Vector3 m = TankMuzzlePos(g);
            Vector3 dir = TurretDir(g);
            FireShell(g, m, Vector3Scale(dir, 30.0f), false, false);
        }
        if ((IsKeyPressed(KEY_G) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) && g->artyCooldown <= 0.0f) {
            g->artyCooldown = 1.6f;
            Vector3 m = TankMuzzlePos(g);
            Vector3 dir = TurretDir(g);
            /* Boost elevation for steep parabolic artillery arc */
            float ar = Clamp(g->elevDeg + 20.0f, 32.0f, 68.0f) * DEG2RAD;
            float yr = g->turretYaw * DEG2RAD;
            Vector3 aDir = {sinf(yr) * cosf(ar), sinf(ar), -cosf(yr) * cosf(ar)};
            (void)dir;
            FireShell(g, m, Vector3Scale(aDir, 24.0f), true, false);
        }
    }

    Vector3 playerPos = transform.position(g->world, g->playerTank);
    /* Update Enemy Panzer Tanks */
    for (int i = 0; i < MAX_ENEMY_TANKS; i++) {
        EnemyTank *et = &g->enemyTanks[i];
        if (!et->alive) continue;
        Vector3 toP = {playerPos.x - et->pos.x, 0.0f, playerPos.z - et->pos.z};
        float dist = Vector3Length(toP);
        et->yaw = atan2f(toP.x, toP.z) * RAD2DEG;
        if (dist > 15.0f) {
            Vector3 d = Vector3Scale(toP, 1.0f / dist);
            et->pos.x = Clamp(et->pos.x + d.x * 2.1f * dt, -FIELD_HALF + 3, FIELD_HALF - 3);
            et->pos.z = Clamp(et->pos.z + d.z * 2.1f * dt, -FIELD_HALF + 3, FIELD_HALF - 3);
        }
        if (et->entity && entity.alive(g->world, et->entity)) {
            SETransform eT = TransformIdentity();
            eT.position = et->pos; eT.rotation.y = et->yaw; eT.scale = (Vector3){3.0f,1.9f,4.2f};
            transform.set(g->world, et->entity, eT);
        }
        et->fireTimer -= dt;
        if (et->fireTimer <= 0.0f && dist < 36.0f && !g->isShotMode) {
            et->fireTimer = 4.2f + (float)i * 0.7f;
            Vector3 dir = Vector3Normalize(Vector3Add(toP, (Vector3){0, dist * 0.25f, 0}));
            FireShell(g, Vector3Add(et->pos, (Vector3){0, 2.0f, 0}), Vector3Scale(dir, 20.0f), false, true);
        }
        se_human_runtime_update(et->rig, dt);
    }

    /* Update Retargeted Animated Soldiers */
    for (int i = 0; i < MAX_SOLDIERS; i++) {
        Soldier *s = &g->soldiers[i];
        if (!s->alive) continue;
        if (s->dying) {
            s->deathTimer -= dt; se_human_runtime_update(s->rig, dt);
            if (s->deathTimer <= 0.0f) s->alive = false;
            continue;
        }
        Vector3 toP = {playerPos.x - s->pos.x, 0.0f, playerPos.z - s->pos.z};
        float dist = Vector3Length(toP);
        s->yaw = atan2f(toP.x, toP.z) * RAD2DEG;
        float speedNorm = (dist < 22.0f && dist > 6.5f) ? 1.0f : 0.25f;
        if (dist < 22.0f && dist > 6.5f) {
            Vector3 d = Vector3Scale(toP, 1.0f / dist);
            s->pos.x = Clamp(s->pos.x + d.x * 2.3f * dt, -FIELD_HALF + 2, FIELD_HALF - 2);
            s->pos.z = Clamp(s->pos.z + d.z * 2.3f * dt, -FIELD_HALF + 2, FIELD_HALF - 2);
        }
        if (s->entity && entity.alive(g->world, s->entity)) {
            SETransform st = TransformIdentity();
            st.position = s->pos; st.rotation.y = s->yaw; st.scale = (Vector3){0.8f,1.85f,0.8f};
            transform.set(g->world, s->entity, st);
        }
        se_human_graph_set_float(s->graph, "speed", speedNorm);
        se_human_graph_update(s->graph);
        se_human_runtime_update(s->rig, dt);
    }

    /* Update dynamic muzzle/blast lights */
    RenderLightSetEnabled(g->renderer, g->flashLight, g->muzzleTimer > 0.0f);
    if (g->muzzleTimer > 0.0f) RenderLightUpdate(g->renderer, g->flashLight, (LocalLightSpec){TankMuzzlePos(g),{0,-1,0},{255,220,130,255},14.0f,12.0f,0,0}, 0);
    RenderLightSetEnabled(g->renderer, g->blastLight, g->blastLightTimer > 0.0f);
    if (g->blastLightTimer > 0.0f) RenderLightUpdate(g->renderer, g->blastLight, (LocalLightSpec){Vector3Add(g->blastPos,(Vector3){0,1.6f,0}),{0,-1,0},{255,135,45,255},24.0f*(g->blastLightTimer/0.42f),20.0f,0,0}, 0);

    WorldStep(g->world, dt);

    /* Process queued Box3D contact & trigger events */
    for (int i = 0; i < g->events.count; i++) {
        QueuedEv ev = g->events.items[i];
        if (ev.type == CONTACT_BEGIN) {
            g->collisionCount++;
            ObjTag *ta = GetTag(g->world, g->tagComp, ev.a);
            ObjTag *tb = GetTag(g->world, g->tagComp, ev.b);
            if (ta && ta->kind == TAG_SHELL && g->shells[ta->idx].active) {
                Shell *sh = &g->shells[ta->idx];
                Vector3 hitP = entity.alive(g->world, sh->entity) ? transform.position(g->world, sh->entity) : sh->lastPos;
                sh->active = false; g->shellHits++;
                if (entity.alive(g->world, sh->entity)) { entity.destroy(g->world, sh->entity); sh->entity = 0; }
                ExplodeAt(g, hitP, sh->radius, sh->damage, sh->fromEnemy);
            } else if (tb && tb->kind == TAG_SHELL && g->shells[tb->idx].active) {
                Shell *sh = &g->shells[tb->idx];
                Vector3 hitP = entity.alive(g->world, sh->entity) ? transform.position(g->world, sh->entity) : sh->lastPos;
                sh->active = false; g->shellHits++;
                if (entity.alive(g->world, sh->entity)) { entity.destroy(g->world, sh->entity); sh->entity = 0; }
                ExplodeAt(g, hitP, sh->radius, sh->damage, sh->fromEnemy);
            }
        } else if (ev.type == TRIGGER_BEGIN) {
            bool hitTent = (ev.a == g->tentZone || ev.b == g->tentZone);
            bool hitPlayer = (ev.a == g->playerTank || ev.b == g->playerTank);
            if (hitTent && hitPlayer && g->enemyTanksLeft == 0) {
                g->victory = true; g->score += 1000;
            }
        }
    }
    g->events.count = 0;

    for (int i = 0; i < MAX_SHELLS; i++) {
        Shell *sh = &g->shells[i];
        if (!sh->active) continue;
        sh->life -= dt;
        if (sh->entity && entity.alive(g->world, sh->entity)) {
            sh->lastPos = transform.position(g->world, sh->entity);
            if (sh->lastPos.y <= 0.1f || sh->life <= 0.0f) {
                sh->active = false;
                entity.destroy(g->world, sh->entity); sh->entity = 0;
                ExplodeAt(g, sh->lastPos, sh->radius, sh->damage, sh->fromEnemy);
            }
        }
    }
    for (int i = 0; i < MAX_BLASTS; i++) if (g->blasts[i].timer > 0.0f) g->blasts[i].timer -= dt;
}

static void RenderFrame(WW2Game *g, const char *shotPath) {
    Vector3 tp = transform.position(g->world, g->playerTank);
    float yr = g->turretYaw * DEG2RAD;
    Camera3D cam = {
        {tp.x - sinf(yr) * 14.5f, tp.y + 6.8f, tp.z + cosf(yr) * 14.5f},
        {tp.x + sinf(yr) * 8.0f, tp.y + 1.4f, tp.z - cosf(yr) * 8.0f},
        {0, 1, 0}, 52.0f, CAMERA_PERSPECTIVE
    };

    RenderBackground(g->renderer, (Color){115, 122, 134, 255});
    BeginDrawing();
    ClearBackground((Color){115, 122, 134, 255});

    RenderBegin(g->renderer, cam);
    RenderWorld(g->renderer, g->world, cam);

    /* Battlefield buildings, command tent, log barricades, supply barrels */
    for (int i = 0; i < 4; i++) {
        GLBAssetID id = (i % 2 == 0) ? g->bldg1Glb : g->bldg2Glb;
        RenderDrawGLB(g->renderer, id, (SETransform){g->bldgPos[i], {0, g->bldgYaw[i], 0}, {1.6f,1.6f,1.6f}});
    }
    for (int i = 0; i < 6; i++) {
        RenderDrawGLB(g->renderer, g->logGlb, (SETransform){g->logPos[i], {0, g->logYaw[i], 0}, {0.9f,1.0f,0.35f}});
    }
    RenderDrawGLB(g->renderer, g->tentGlb, (SETransform){{0,0.0f,-28.5f},{0,0,0},{0.38f,0.38f,0.38f}});
    RenderDrawGLB(g->renderer, g->barrelGlb, (SETransform){{-4.5f,0,-23.0f},{0,0,0},{1.1f,1.1f,1.1f}});
    RenderDrawGLB(g->renderer, g->barrelGlb, (SETransform){{ 4.5f,0,-23.0f},{0,30,0},{1.1f,1.1f,1.1f}});

    /* Player Tank + Friendly Support Tank + Enemy Panzer Tanks (orient barrels downrange toward -Z) */
    se_human_runtime_draw(g->playerRig, (SETransform){{tp.x, 0.0f, tp.z}, {0, g->tankYaw - 90.0f, 0}, {0.46f,0.46f,0.46f}});
    if (g->allyRig) se_human_runtime_draw(g->allyRig, (SETransform){{-14.0f, 0.0f, 20.0f}, {0, -95.0f, 0}, {0.44f,0.44f,0.44f}});
    for (int i = 0; i < MAX_ENEMY_TANKS; i++) {
        EnemyTank *et = &g->enemyTanks[i];
        if (!et->alive || !et->rig) continue;
        se_human_runtime_draw(et->rig, (SETransform){{et->pos.x, 0.0f, et->pos.z}, {0, et->yaw - 90.0f, 0}, {0.48f,0.48f,0.48f}});
    }

    /* Animated Soldiers (retargeted 31/31 joints!) */
    for (int i = 0; i < MAX_SOLDIERS; i++) {
        Soldier *s = &g->soldiers[i];
        if (!s->alive || !s->rig) continue;
        se_human_runtime_draw(s->rig, (SETransform){{s->pos.x, 0.0f, s->pos.z}, {0, s->yaw, 0}, {0.98f,0.98f,0.98f}});
    }

    RenderEnd(g->renderer);

    /* Ballistic Artillery Trajectory Preview + Blast Spheres */
    BeginMode3D(cam);
    Vector3 mPos = TankMuzzlePos(g);
    float ar = Clamp(g->elevDeg + 20.0f, 32.0f, 68.0f) * DEG2RAD;
    Vector3 aVel = {sinf(yr) * cosf(ar) * 24.0f, sinf(ar) * 24.0f, -cosf(yr) * cosf(ar) * 24.0f};
    Vector3 prev = mPos;
    for (int step = 1; step <= 26; step++) {
        float t = (float)step * 0.12f;
        Vector3 cur = {mPos.x + aVel.x * t, mPos.y + aVel.y * t + 0.5f * GRAVITY_Y * t * t, mPos.z + aVel.z * t};
        if (cur.y < 0.05f) {
            cur.y = 0.08f;
            DrawLine3D(prev, cur, (Color){255, 220, 90, 220});
            DrawCircle3D(cur, 2.2f, (Vector3){1,0,0}, 90.0f, (Color){255, 190, 65, 240});
            break;
        }
        DrawLine3D(prev, cur, (step % 2 == 0) ? (Color){255,220,90,220} : (Color){255,140,45,180});
        prev = cur;
    }
    for (int i = 0; i < MAX_BLASTS; i++) {
        Blast *b = &g->blasts[i];
        if (b->timer > 0.0f) {
            float r = (1.0f - b->timer / 0.55f) * b->maxRadius;
            DrawSphere(b->pos, r * 0.72f, Fade(b->color, b->timer / 0.55f * 0.65f));
        }
    }
    EndMode3D();

    /* WW2 Tactical HUD */
    int sw = GetScreenWidth(), sh = GetScreenHeight(), cx = sw / 2, cy = sh / 2;
    DrawRectangle(12, 12, 345, 96, (Color){20, 22, 18, 200});
    DrawText("OPERATION IRON RIDGE — WW2", 22, 20, 16, (Color){245, 210, 115, 255});
    DrawText(TextFormat("Panzers: %d/%d   Infantry: %d/%d   Score: %d",
             g->enemyTanksLeft, MAX_ENEMY_TANKS, g->soldiersLeft, MAX_SOLDIERS, g->score), 22, 44, 15, RAYWHITE);
    DrawText(TextFormat("Elevation: %.0f deg  |  Collisions: %d  Hits: %d",
             g->elevDeg, g->collisionCount, g->shellHits), 22, 68, 14, (Color){205,225,185,255});
    DrawText(TextFormat("Armor HP: %.0f%%", g->hp), 22, 86, 14, g->hp > 35 ? (Color){120,235,130,255} : RED);

    if (g->bannerTimer > 0.0f) {
        DrawText(g->banner, cx - MeasureText(g->banner, 22)/2, 24, 22, Fade((Color){255,215,105,255}, Clamp(g->bannerTimer,0,1)));
    }
    if (g->victory || g->gameOver) {
        DrawRectangle(0, 0, sw, sh, (Color){12,14,10,185});
        DrawText(g->victory ? "SECTOR CAPTURED!" : "TANK DESTROYED", cx - 145, cy - 42, 30, g->victory ? (Color){120,255,140,255} : RED);
        DrawText(TextFormat("Kills %d  |  Score %d  |  Press R", g->kills, g->score), cx - 135, cy + 6, 20, RAYWHITE);
    }
    DrawRectangle(0, sh - 30, sw, 30, (Color){18, 20, 16, 200});
    DrawText("WASD Drive | Q/E Turret | Up/Down/Wheel Elevation | Space/LMB AP Shell | G/RMB Artillery Arc | F5 Bloom | R Restart",
             14, sh - 22, 14, (Color){230,230,210,255});

    if (shotPath) SEAgentCaptureScreenshot(shotPath);
    EndDrawing();
}

static int RunSmokeTest(WW2Game *g) {
    printf("WW2 IRON RIDGE smoke test (physics=%s, render=%s)\n", PhysicsBackendName(), RenderBackendName());
    if (!g->bldg1Glb||!g->bldg2Glb||!g->tentGlb||!g->barrelGlb||!g->logGlb||!g->playerRig) return 1;
    if (g->retargetMapped != 31 || g->retargetUnmapped != 0) {
        fprintf(stderr, "Soldier skeleton mapping mismatch: mapped=%u unmapped=%u\n", g->retargetMapped, g->retargetUnmapped);
        return 2;
    }
    /* Fire a high-arc artillery shell and simulate 2.5s of projectile motion + impact */
    FireShell(g, TankMuzzlePos(g), (Vector3){0, 15.0f, -18.0f}, true, false);
    for (int i = 0; i < 150; i++) UpdateGame(g, 1.0f/60.0f);
    if (g->collisionCount == 0 && g->shellHits == 0) {
        fprintf(stderr, "Expected artillery collision/impact events\n");
        return 3;
    }
    printf("PASS: retarget=%u/%u mapped, 5 static GLBs, 3 tank rigs, collisions=%d shellHits=%d\n",
           g->retargetMapped, g->retargetMapped + g->retargetUnmapped, g->collisionCount, g->shellHits);
    return 0;
}

static void Cleanup(WW2Game *g) {
    ReleaseRigs(g);
    GLBAssetID *glbs[] = {&g->bldg1Glb,&g->bldg2Glb,&g->tentGlb,&g->barrelGlb,&g->logGlb};
    for (int i = 0; i < 5; i++) if (*glbs[i]) RenderReleaseGLB(g->renderer, *glbs[i]);
    if (g->world) WorldDestroy(g->world);
    if (g->groundMat) RenderMaterialRelease(g->renderer, g->groundMat);
    if (g->crateMat) RenderMaterialRelease(g->renderer, g->crateMat);
    if (g->wallMat) RenderMaterialRelease(g->renderer, g->wallMat);
    if (g->gradeShader) RenderScreenShaderRelease(g->renderer, g->gradeShader);
    if (g->env) RenderReleaseEnvironment(g->renderer, g->env);
    RenderDestroy(g->renderer);
}

int main(int argc, char **argv) {
    bool testMode = false;
    const char *shotPath = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--test") == 0) testMode = true;
        else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) shotPath = argv[++i];
    }

    SetConfigFlags(testMode ? FLAG_WINDOW_HIDDEN : FLAG_MSAA_4X_HINT);
    InitWindow(testMode ? 64 : 1280, testMode ? 64 : 720, "Operation Iron Ridge — WW2 (Simple Engine 5.14)");
    SetTargetFPS(60);

    WW2Game g = {0};
    g.isShotMode = (testMode || shotPath != NULL);
    g.renderer = RenderCreate(RenderDefaults());
    if (!g.renderer) { CloseWindow(); return 1; }
    RenderSetInstancing(g.renderer, RenderSupportsInstancing());

    g.tileTex = RenderLoadTexture(g.renderer, PATH_TILE_TEX);
    g.tileNrm = RenderLoadTexture(g.renderer, PATH_TILE_NRM);
    GLBReport rep = {0};
    g.bldg1Glb  = RenderLoadGLB(g.renderer, PATH_BLDG1, &rep);
    g.bldg2Glb  = RenderLoadGLB(g.renderer, PATH_BLDG2, &rep);
    g.tentGlb   = RenderLoadGLB(g.renderer, PATH_TENT, &rep);
    g.barrelGlb = RenderLoadGLB(g.renderer, PATH_BARREL, &rep);
    g.logGlb    = RenderLoadGLB(g.renderer, PATH_LOG, &rep);

    if (!LoadAllRigs(&g)) { Cleanup(&g); CloseWindow(); return 2; }
    SetupRendering(&g);
    SetupWorld(&g);

    int rc = 0;
    if (testMode) {
        rc = RunSmokeTest(&g);
    } else if (shotPath) {
        FireShell(&g, TankMuzzlePos(&g), (Vector3){0, 14.0f, -18.0f}, true, false);
        for (int i = 0; i < 45; i++) UpdateGame(&g, 1.0f / 60.0f);
        RenderFrame(&g, NULL);
        RenderFrame(&g, shotPath);
        printf("Captured WW2 screenshot to %s\n", shotPath);
    } else {
        while (!WindowShouldClose()) { UpdateGame(&g, GetFrameTime()); RenderFrame(&g, NULL); }
    }

    Cleanup(&g);
    CloseWindow();
    return rc;
}
