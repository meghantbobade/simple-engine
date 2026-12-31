#include "se/engine.h"
#include <raymath.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARENA_HALF 22.0f
#define MAX_ENEMIES 10
#define MAX_TANKS 6
#define MAX_CRATES 14
#define MAX_LOOTBOXES 6
#define MAX_DYN_CRATES 6
#define MAX_TRACERS 32
#define MAX_PICKUPS 6
#define TOTAL_WAVES 4

#define PATH_RIFLE_ANIM   "assets/fps/rifle_anim.glb"
#define PATH_SHOTGUN_ANIM "assets/fps/shotgun_anim.glb"
#define PATH_PISTOL_ANIM  "assets/fps/pistol_anim.glb"
#define PATH_RIFLE_STATIC "assets/fps/rifle_scifi.glb"
#define PATH_ROBOT_GLB    "assets/fps/robot_enemy.glb"
#define PATH_MECH_GLB     "assets/fps/mech_boss.glb"
#define PATH_CRATE_GLB    "assets/fps/crate.glb"
#define PATH_TANK_GLB     "assets/fps/propane_tank.glb"
#define PATH_COMP_GLB     "assets/fps/computer.glb"
#define PATH_TURRET_GLB   "assets/fps/turret.glb"
#define PATH_LAMP_GLB     "assets/fps/street_lamp.glb"
#define PATH_DOOR_GLB     "assets/fps/blast_door.glb"
#define PATH_SIGN_GLB     "assets/fps/neon_sign1.glb"
#define PATH_LOOT_GLB     "assets/fps/lootbox.glb"
#define PATH_HP_GLB       "assets/fps/pickup_hp.glb"
#define PATH_AC_GLB       "assets/fps/ac_stacked.glb"
#define PATH_ANTENNA_GLB  "assets/fps/antenna.glb"
#define PATH_TILE_TEX     "assets/tile.png"
#define PATH_TILE_NRM     "assets/tile_normal.png"
#define PATH_SKY_PNG      "build/ironcore_sky.png"
#define PATH_SKY_IBL      "build/ironcore_sky.seibl"
#define PATH_REACTOR_SHD  "assets/shaders/reactor_core.glsl"
#define PATH_GRADE_SHD    "assets/shaders/screen_warm_grade.glsl"
#define PATH_COMBAT_SHD   "assets/shaders/screen_combat_fx.glsl"

typedef enum { WEP_RIFLE = 0, WEP_SHOTGUN = 1, WEP_PISTOL = 2, WEP_COUNT = 3 } WeaponID;

typedef struct {
    const char *name;
    SEHumanRuntime *rig;
    unsigned clipFire, clipEmpty, clipReload;
    int magSize, ammo;
    float fireRate, reloadTime, damage, spread, recoilKick;
    int pellets;
    float scale;
    Color tracerColor;
} Weapon;

typedef enum { ENEMY_CHASE_PLAYER, ENEMY_CHASE_CORE, ENEMY_DEAD } EnemyState;

typedef struct {
    bool active;
    bool isBoss;
    EnemyState state;
    Entity body;
    SEHumanRuntime *rig;
    unsigned clipIdle, clipWalk, clipRun, clipAttack, clipHit, clipDeath;
    float hp, maxHp;
    float yaw;
    float attackCooldown;
    float deathTimer;
    float hitTimer;
    Vector3 pos;
} Enemy;

typedef struct { bool alive; Entity body; Vector3 pos; float blastTimer; } Tank;
typedef struct { Vector3 start, end; float life; Color color; } Tracer;
typedef struct { bool active, isHealth; Vector3 pos; float respawn; } Pickup;

typedef struct {
    World *world;
    Renderer *renderer;

    /* 12 static GLB asset handles */
    GLBAssetID crateGlb, tankGlb, compGlb, turretGlb, riflePickGlb;
    GLBAssetID lampGlb, doorGlb, signGlb, lootGlb, hpGlb, acGlb, antennaGlb;
    SETexture tileTex, tileNrm;

    SESurfaceShader reactorShader;
    SEScreenShader gradeShader, combatShader;
    SEEnvironment env;
    SEProbe coreProbe;
    SEMaterial floorMat, wallMat, metalMat, trimMat, reactorMat;

    /* 14 dynamic scene light handles */
    SELight coreLight;
    SELight lampLights[4];
    SELight pylonLights[4];
    SELight consoleLights[2];
    SELight muzzleLight, blastLight, flashLight;

    Weapon weapons[WEP_COUNT];
    int curWeapon;
    bool reloading;
    float reloadTimer, fireCooldown, muzzleTimer, blastLightTimer;
    Vector3 blastPos;

    Entity player, reactorCore;
    Entity dynCrates[MAX_DYN_CRATES];
    Vector3 crateInitPos[MAX_CRATES];
    Vector3 lootPos[MAX_LOOTBOXES];

    Enemy enemies[MAX_ENEMIES];
    Tank tanks[MAX_TANKS];
    Tracer tracers[MAX_TRACERS];
    Pickup pickups[MAX_PICKUPS];
    int nextTracer;

    float yaw, pitch, fov, bobPhase, recoil, swayX, swayY, adsBlend;
    float hp, coreHp, damageFlash, hitMarkerTimer, waveBannerTimer, elapsed;
    int score, kills, wave, waveRemaining;
    bool gameOver, victory, cursorLocked, flashlightOn, showStats, screenFxOn, isShotMode;
} IronCoreGame;

static BodySpec NoBody(void) { return ObjectDefaults().body; }

static unsigned FindClip(SEHumanRuntime *h, const char *name) {
    if (!h) return UINT32_MAX;
    for (unsigned i = 0; i < se_human_runtime_clip_count(h); i++) {
        if (strcmp(se_human_runtime_clip_name(h, i), name) == 0) return i;
    }
    return UINT32_MAX;
}

static Entity MakeBox(World *w, const char *name, Vector3 pos, Vector3 scale, Color col, BodySpec body) {
    ObjectSpec s = ObjectDefaults();
    s.name = name;
    s.transform.position = pos;
    s.transform.scale = scale;
    s.color = col;
    s.body = body;
    return create.cube(w, s);
}

static Entity MakeCyl(World *w, const char *name, Vector3 pos, Vector3 scale, Color col, BodySpec body) {
    ObjectSpec s = ObjectDefaults();
    s.name = name;
    s.transform.position = pos;
    s.transform.scale = scale;
    s.color = col;
    s.body = body;
    return create.cylinder(w, s);
}

static void EnsureSkyPanorama(void) {
    if (FileExists(PATH_SKY_PNG)) return;
    int w = 256, h = 128;
    Image img = GenImageColor(w, h, BLACK);
    for (int y = 0; y < h; y++) {
        float t = (float)y / (float)(h - 1);
        Color c;
        if (t < 0.52f) {
            float k = t / 0.52f;
            float r = 14.0f + k * 54.0f;
            float g = 22.0f + k * 42.0f;
            float b = 46.0f + k * 34.0f;
            c = (Color){(unsigned char)Clamp(r, 0, 160), (unsigned char)Clamp(g, 0, 160), (unsigned char)Clamp(b, 0, 175), 255};
        } else {
            float k = (t - 0.52f) / 0.48f;
            c = (Color){(unsigned char)Clamp(46*(1-k)+12,0,160), (unsigned char)Clamp(38*(1-k)+16,0,160), (unsigned char)Clamp(52*(1-k)+24,0,160), 255};
        }
        for (int x = 0; x < w; x++) {
            float sunDist = fabsf((float)x / w - 0.25f) + fabsf(t - 0.44f) * 1.6f;
            if (sunDist < 0.16f) {
                float glow = powf(1.0f - sunDist / 0.16f, 2.0f);
                c.r = (unsigned char)Clamp(c.r + glow * 68.0f, 0, 175);
                c.g = (unsigned char)Clamp(c.g + glow * 46.0f, 0, 155);
                c.b = (unsigned char)Clamp(c.b + glow * 26.0f, 0, 155);
            }
            ImageDrawPixel(&img, x, y, c);
        }
    }
    ExportImage(img, PATH_SKY_PNG);
    UnloadImage(img);
}

static void AddTracer(IronCoreGame *g, Vector3 start, Vector3 end, Color col) {
    Tracer *t = &g->tracers[g->nextTracer];
    g->nextTracer = (g->nextTracer + 1) % MAX_TRACERS;
    t->start = start;
    t->end = end;
    t->life = 0.095f;
    t->color = col;
}

static Vector3 PlayerForward(IronCoreGame *g) {
    float yr = g->yaw * DEG2RAD, pr = g->pitch * DEG2RAD;
    return (Vector3){sinf(yr) * cosf(pr), sinf(pr), -cosf(yr) * cosf(pr)};
}

static Vector3 PlayerEye(IronCoreGame *g) {
    Vector3 feet = {0};
    character.feet_position(g->world, g->player, &feet);
    return (Vector3){feet.x, feet.y + 1.56f, feet.z};
}

static void ReleaseEnemies(IronCoreGame *g) {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (g->enemies[i].rig) { se_human_runtime_release(g->enemies[i].rig); g->enemies[i].rig = NULL; }
        g->enemies[i].active = false;
    }
}

static bool LoadEnemyRig(Enemy *e, bool isBoss) {
    if (e->rig) { se_human_runtime_release(e->rig); e->rig = NULL; }
    SEHumanReport rep = {0};
    e->rig = se_human_runtime_load(isBoss ? PATH_MECH_GLB : PATH_ROBOT_GLB, &rep);
    if (!e->rig) return false;
    if (isBoss) {
        e->clipIdle   = FindClip(e->rig, "Idle");
        e->clipWalk   = FindClip(e->rig, "Walk");
        e->clipRun    = FindClip(e->rig, "Run");
        e->clipAttack = FindClip(e->rig, "Shoot");
        e->clipHit    = FindClip(e->rig, "HitRecieve_1");
        e->clipDeath  = FindClip(e->rig, "Death");
    } else {
        e->clipIdle   = FindClip(e->rig, "Robot_Idle");
        e->clipWalk   = FindClip(e->rig, "Robot_Walking");
        e->clipRun    = FindClip(e->rig, "Robot_Running");
        e->clipAttack = FindClip(e->rig, "Robot_Punch");
        e->clipHit    = UINT32_MAX;
        e->clipDeath  = FindClip(e->rig, "Robot_Death");
    }
    return e->clipRun != UINT32_MAX && e->clipDeath != UINT32_MAX;
}

static void SpawnWave(IronCoreGame *g, int wave) {
    static const Vector3 spawns[8] = {
        {-13.5f, 0.95f, -15.5f}, { 13.5f, 0.95f, -15.5f},
        {  0.0f, 0.95f, -17.5f}, {-16.5f, 0.95f,   0.0f},
        { 16.5f, 0.95f,   0.0f}, { -9.5f, 0.95f, -16.5f},
        {  9.5f, 0.95f, -16.5f}, {-13.5f, 0.95f,  10.5f}
    };
    g->wave = wave;
    g->waveBannerTimer = 3.2f;

    int count = (wave == 4) ? 5 : (3 + wave * 2);
    if (count > 8) count = 8;
    g->waveRemaining = count;

    for (int i = 0; i < count; i++) {
        Enemy *e = &g->enemies[i];
        bool isBoss = (wave == 4 && i == 0);
        if (!e->rig || e->isBoss != isBoss) {
            if (!LoadEnemyRig(e, isBoss)) continue;
        }
        if (e->body && entity.alive(g->world, e->body)) entity.destroy(g->world, e->body);
        e->isBoss = isBoss;
        e->pos = isBoss ? (Vector3){0.0f, 1.4f, -16.5f} : spawns[i % 8];
        Vector3 bSize = isBoss ? (Vector3){1.8f, 3.0f, 1.8f} : (Vector3){0.95f, 1.95f, 0.95f};
        char name[32];
        snprintf(name, sizeof(name), isBoss ? "TITAN_09_BOSS" : "Bot_%d", i);
        e->body = MakeBox(g->world, name, e->pos, bSize, BLANK, KinematicBody(SE_CUBE));
        EntitySetVisible(g->world, e->body, false);
        e->active = true;
        e->state = (!isBoss && i % 2 == 0) ? ENEMY_CHASE_CORE : ENEMY_CHASE_PLAYER;
        e->maxHp = isBoss ? 680.0f : (75.0f + (wave - 1) * 20.0f);
        e->hp = e->maxHp;
        e->attackCooldown = 0.8f;
        e->deathTimer = 0.0f;
        e->hitTimer = 0.0f;
        se_human_runtime_play(e->rig, (wave >= 2) ? e->clipRun : e->clipWalk, true, isBoss ? 0.9f : 1.0f);
    }
}

static void DetonateTank(IronCoreGame *g, int idx) {
    Tank *tk = &g->tanks[idx];
    if (!tk->alive) return;
    tk->alive = false;
    tk->blastTimer = 0.45f;
    g->blastPos = tk->pos;
    g->blastLightTimer = 0.36f;
    if (tk->body && entity.alive(g->world, tk->body)) { entity.destroy(g->world, tk->body); tk->body = 0; }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g->enemies[i];
        if (!e->active || e->state == ENEMY_DEAD) continue;
        float dist = Vector3Distance(tk->pos, e->pos);
        if (dist < 8.5f) {
            e->hp -= (1.0f - dist / 8.5f) * 220.0f;
            if (e->hp <= 0.0f) {
                e->state = ENEMY_DEAD;
                e->deathTimer = e->isBoss ? 1.5f : 1.15f;
                g->kills++;
                g->score += e->isBoss ? 1000 : 200;
                g->waveRemaining--;
                se_human_runtime_crossfade(e->rig, e->clipDeath, 0.08f, false, 1.0f);
            }
        }
    }
    for (int i = 0; i < MAX_DYN_CRATES; i++) {
        Entity dc = g->dynCrates[i];
        if (!dc || !entity.alive(g->world, dc)) continue;
        Vector3 d = Vector3Subtract(transform.position(g->world, dc), tk->pos);
        float len = Vector3Length(d);
        if (len < 8.5f && len > 0.01f) {
            physics.impulse(g->world, dc, Vector3Add(Vector3Scale(d, 28.0f / len), (Vector3){0, 12.0f, 0}));
        }
    }
    for (int a = 0; a < 12; a++) {
        float ang = a * (2.0f * PI / 12.0f);
        AddTracer(g, Vector3Add(tk->pos, (Vector3){0, 0.7f, 0}),
                  Vector3Add(tk->pos, (Vector3){cosf(ang) * 5.8f, 1.4f, sinf(ang) * 5.8f}), ORANGE);
    }
}

static void SetupWeapons(IronCoreGame *g) {
    SEHumanReport rep = {0};
    Weapon *r = &g->weapons[WEP_RIFLE];
    r->name = "PULSE RIFLE";
    r->rig = se_human_runtime_load(PATH_RIFLE_ANIM, &rep);
    r->clipFire = FindClip(r->rig, "FireWBullet");
    r->clipEmpty = FindClip(r->rig, "FireWOBullet");
    r->clipReload = FindClip(r->rig, "Reload");
    r->magSize = 28; r->ammo = 28; r->fireRate = 0.12f; r->reloadTime = 1.0f;
    r->damage = 34.0f; r->spread = 0.012f; r->recoilKick = 0.07f; r->pellets = 1;
    r->scale = 0.15f; r->tracerColor = (Color){115, 235, 255, 255};

    Weapon *s = &g->weapons[WEP_SHOTGUN];
    s->name = "BREACH SHOTGUN";
    s->rig = se_human_runtime_load(PATH_SHOTGUN_ANIM, &rep);
    s->clipFire = FindClip(s->rig, "FireWBullet");
    s->clipEmpty = FindClip(s->rig, "FireWOBullet");
    s->clipReload = FindClip(s->rig, "Reload");
    s->magSize = 6; s->ammo = 6; s->fireRate = 0.68f; s->reloadTime = 1.15f;
    s->damage = 22.0f; s->spread = 0.075f; s->recoilKick = 0.14f; s->pellets = 7;
    s->scale = 0.17f; s->tracerColor = (Color){255, 195, 85, 255};

    Weapon *p = &g->weapons[WEP_PISTOL];
    p->name = "TACTICAL PISTOL";
    p->rig = se_human_runtime_load(PATH_PISTOL_ANIM, &rep);
    p->clipFire = FindClip(p->rig, "Fire");
    p->clipEmpty = FindClip(p->rig, "Slide");
    p->clipReload = FindClip(p->rig, "Reload");
    p->magSize = 12; p->ammo = 12; p->fireRate = 0.22f; p->reloadTime = 0.72f;
    p->damage = 46.0f; p->spread = 0.008f; p->recoilKick = 0.06f; p->pellets = 1;
    p->scale = 0.12f; p->tracerColor = (Color){145, 255, 175, 255};

    for (int i = 0; i < WEP_COUNT; i++) {
        if (g->weapons[i].rig && g->weapons[i].clipFire != UINT32_MAX) {
            se_human_runtime_play(g->weapons[i].rig, g->weapons[i].clipFire, false, 4.0f);
        }
    }
    g->curWeapon = WEP_RIFLE;
}

static void SetupMaterialsAndLights(IronCoreGame *g) {
    RenderSettings rs = RenderSettingsDefaults();
    rs.lighting = true;
    rs.shadows = true;
    rs.shadowResolution = 1024;
    rs.shadowDistance = 72.0f;
    rs.shadowDepthBias = 0.0008f;
    rs.shadowSlopeBias = 0.002f;
    rs.shadowSoftness = 2.0f;
    rs.shadowOpacity = 0.92f;
    rs.ssao = true;
    rs.ssaoSampleCount = 8;
    rs.ssaoRadius = 0.9f;
    rs.ssaoIntensity = 1.15f;
    rs.ssaoPower = 1.1f;
    rs.ibl = true;
    rs.tonemap = RENDER_TONEMAP_ACES;
    rs.exposure = 0.96f;
    rs.tonemapWhite = 1.0f;
    rs.bloom = false; /* Opt-in via F5; avoids Intel HD 620 bloom mip tile artifacts */
    rs.bloomMode = RENDER_BLOOM_MIX;
    rs.bloomThreshold = 1.65f;
    rs.bloomSoftThreshold = 0.35f;
    rs.bloomIntensity = 0.08f;
    rs.bloomLevels = 0.35f;
    rs.bloomFilterRadius = 1.0f;
    RenderSetSettings(g->renderer, rs);

    RenderAmbient(g->renderer, (Color){110, 130, 165, 255}, 0.42f);
    RenderSun(g->renderer, (SunSpec){{-0.48f, -0.82f, -0.35f}, {255, 205, 155, 255}, 2.4f});
    RenderFog(g->renderer, (Color){20, 28, 44, 255}, 24.0f, 68.0f);

    EnsureSkyPanorama();
    RenderReport rep = {0};
    g->env = RenderLoadEnvironment(g->renderer, PATH_SKY_PNG, PATH_SKY_IBL, &rep);
    if (g->env) {
        RenderSaveEnvironmentCache(g->renderer, g->env, PATH_SKY_IBL, &rep);
        RenderSetEnvironment(g->renderer, g->env, 0.85f, 0.35f);
    }

    g->coreProbe = RenderProbeCreate(g->renderer, (Vector3){0, 2.2f, 0}, 14.0f, true, true);
    if (g->coreProbe) { RenderProbeSetFalloff(g->renderer, g->coreProbe, 1.8f); RenderProbeRefresh(g->renderer, g->coreProbe); }

    g->reactorShader = RenderLoadSurfaceShader(g->renderer, PATH_REACTOR_SHD, &rep);
    g->gradeShader = RenderLoadScreenShader(g->renderer, PATH_GRADE_SHD, RENDER_SCREEN_STAGE_OUTPUT, 10, &rep);
    if (g->gradeShader) {
        RenderScreenShaderSetFloat(g->renderer, g->gradeShader, "u_strength", 0.32f);
        RenderScreenShaderSetEnabled(g->renderer, g->gradeShader, true);
    }
    g->combatShader = RenderLoadScreenShader(g->renderer, PATH_COMBAT_SHD, RENDER_SCREEN_STAGE_OUTPUT, 20, &rep);
    if (g->combatShader) {
        RenderScreenShaderSetFloat(g->renderer, g->combatShader, "u_vignette", 0.40f);
        RenderScreenShaderSetFloat(g->renderer, g->combatShader, "u_damage", 0.0f);
        RenderScreenShaderSetFloat(g->renderer, g->combatShader, "u_ads", 0.0f);
        RenderScreenShaderSetEnabled(g->renderer, g->combatShader, true);
    }

    MaterialSpec fSpec = MaterialMatte((Color){142, 154, 168, 255});
    fSpec.texture = g->tileTex; fSpec.normalTexture = g->tileNrm; fSpec.roughness = 0.62f; fSpec.metallic = 0.18f;
    g->floorMat = RenderMaterialCreate(g->renderer, fSpec);
    g->wallMat = RenderMaterialCreate(g->renderer, MaterialMatte((Color){96, 110, 128, 255}));
    MaterialSpec mSpec = MaterialMetal((Color){135, 152, 174, 255});
    mSpec.metallic = 0.52f; mSpec.roughness = 0.44f;
    g->metalMat = RenderMaterialCreate(g->renderer, mSpec);
    MaterialSpec tSpec = MaterialDefault((Color){255, 165, 55, 255});
    tSpec.emission = 1.65f;
    g->trimMat = RenderMaterialCreate(g->renderer, tSpec);
    MaterialSpec rSpec = MaterialDefault((Color){60, 220, 255, 255});
    rSpec.shader = g->reactorShader; rSpec.roughness = 0.15f; rSpec.metallic = 0.4f;
    g->reactorMat = RenderMaterialCreate(g->renderer, rSpec);

    /* 14 live SELight handles across the bigger citadel courtyard */
    g->coreLight = RenderLightCreate(g->renderer, false, (LocalLightSpec){{0,2.5f,0},{0,-1,0},{65,225,255,255},6.5f,15.0f,0,0}, 1);
    static const Vector3 lampPos[4] = {{-9.5f,4.9f,-9.5f},{9.5f,4.9f,-9.5f},{-9.5f,4.9f,9.5f},{9.5f,4.9f,9.5f}};
    for (int i = 0; i < 4; i++)
        g->lampLights[i] = RenderLightCreate(g->renderer, false, (LocalLightSpec){lampPos[i],{0,-1,0},{255,195,120,255},4.2f,13.0f,0,0}, 3 + i);
    static const Vector3 pylonPos[4] = {{-17.5f,3.6f,-17.5f},{17.5f,3.6f,-17.5f},{-17.5f,3.6f,17.5f},{17.5f,3.6f,17.5f}};
    for (int i = 0; i < 4; i++)
        g->pylonLights[i] = RenderLightCreate(g->renderer, false, (LocalLightSpec){pylonPos[i],{0,-1,0},{255,120,65,255},3.2f,11.0f,0,0}, 8 + i);
    g->consoleLights[0] = RenderLightCreate(g->renderer, false, (LocalLightSpec){{0,3.2f,-20.2f},{0,-1,0},{85,205,255,255},4.0f,11.0f,0,0}, 12);
    g->consoleLights[1] = RenderLightCreate(g->renderer, false, (LocalLightSpec){{0,3.2f, 20.2f},{0,-1,0},{95,255,165,255},3.5f,11.0f,0,0}, 13);
    g->muzzleLight = RenderLightCreate(g->renderer, false, (LocalLightSpec){{0,1.5f,0},{0,-1,0},{255,220,130,255},12.0f,10.0f,0,0}, 0);
    RenderLightSetEnabled(g->renderer, g->muzzleLight, false);
    g->blastLight = RenderLightCreate(g->renderer, false, (LocalLightSpec){{0,1.5f,0},{0,-1,0},{255,120,35,255},24.0f,18.0f,0,0}, 0);
    RenderLightSetEnabled(g->renderer, g->blastLight, false);
    g->flashLight = RenderLightCreate(g->renderer, true, (LocalLightSpec){{0,1.6f,14},{0,0,-1},{225,240,255,255},5.5f,20.0f,18.0f,34.0f}, 2);
}

static void ResetMatch(IronCoreGame *g) {
    if (g->world) WorldDestroy(g->world);
    g->world = WorldCreate();
    WorldGravity(g->world, (Vector3){0, -14.0f, 0});

    Entity fl = MakeBox(g->world, "Floor", (Vector3){0,-0.5f,0}, (Vector3){ARENA_HALF*2+2,1.0f,ARENA_HALF*2+2}, WHITE, StaticBody(SE_CUBE));
    RenderBindMaterialInstance(g->renderer, g->world, fl, g->floorMat);

    Entity wn = MakeBox(g->world, "WallN", (Vector3){0,2.5f,-ARENA_HALF}, (Vector3){ARENA_HALF*2,5.0f,1.0f}, WHITE, StaticBody(SE_CUBE));
    Entity ws = MakeBox(g->world, "WallS", (Vector3){0,2.5f, ARENA_HALF}, (Vector3){ARENA_HALF*2,5.0f,1.0f}, WHITE, StaticBody(SE_CUBE));
    Entity ww = MakeBox(g->world, "WallW", (Vector3){-ARENA_HALF,2.5f,0}, (Vector3){1.0f,5.0f,ARENA_HALF*2}, WHITE, StaticBody(SE_CUBE));
    Entity we = MakeBox(g->world, "WallE", (Vector3){ ARENA_HALF,2.5f,0}, (Vector3){1.0f,5.0f,ARENA_HALF*2}, WHITE, StaticBody(SE_CUBE));
    RenderBindMaterialInstance(g->renderer, g->world, wn, g->wallMat);
    RenderBindMaterialInstance(g->renderer, g->world, ws, g->wallMat);
    RenderBindMaterialInstance(g->renderer, g->world, ww, g->wallMat);
    RenderBindMaterialInstance(g->renderer, g->world, we, g->wallMat);

    Entity tn = MakeBox(g->world, "TrimN", (Vector3){0,5.05f,-ARENA_HALF}, (Vector3){ARENA_HALF*2,0.24f,1.2f}, WHITE, NoBody());
    Entity ts = MakeBox(g->world, "TrimS", (Vector3){0,5.05f, ARENA_HALF}, (Vector3){ARENA_HALF*2,0.24f,1.2f}, WHITE, NoBody());
    RenderBindMaterialInstance(g->renderer, g->world, tn, g->trimMat);
    RenderBindMaterialInstance(g->renderer, g->world, ts, g->trimMat);

    /* Central deck + pulsing custom-shader Reactor Core */
    Entity deck = MakeBox(g->world, "CenterDeck", (Vector3){0,0.35f,0}, (Vector3){6.4f,0.7f,6.4f}, WHITE, StaticBody(SE_CUBE));
    RenderBindMaterialInstance(g->renderer, g->world, deck, g->metalMat);
    MakeBox(g->world, "StepN", (Vector3){0,0.17f,-3.7f}, (Vector3){2.8f,0.34f,1.2f}, (Color){92,102,114,255}, StaticBody(SE_CUBE));
    MakeBox(g->world, "StepS", (Vector3){0,0.17f, 3.7f}, (Vector3){2.8f,0.34f,1.2f}, (Color){92,102,114,255}, StaticBody(SE_CUBE));
    g->reactorCore = MakeCyl(g->world, "ReactorCore", (Vector3){0,2.25f,0}, (Vector3){1.3f,2.6f,1.3f}, WHITE, StaticBody(SE_CYLINDER));
    RenderBindMaterialInstance(g->renderer, g->world, g->reactorCore, g->reactorMat);

    /* Pillars */
    static const Vector3 pillars[4] = {{-11.5f,2.5f,-8.0f},{11.5f,2.5f,-8.0f},{-11.5f,2.5f,8.0f},{11.5f,2.5f,8.0f}};
    for (int i = 0; i < 4; i++) {
        char pn[24]; snprintf(pn, sizeof(pn), "Pillar_%d", i);
        RenderBindMaterialInstance(g->renderer, g->world, MakeBox(g->world, pn, pillars[i], (Vector3){1.5f,5.0f,1.5f}, WHITE, StaticBody(SE_CUBE)), g->metalMat);
    }

    /* Crate cover colliders */
    static const Vector3 crates[MAX_CRATES] = {
        {-5.2f,0.65f, 7.2f},{-3.8f,0.65f, 7.2f},{5.2f,0.65f, 7.2f},{3.8f,0.65f, 7.2f},
        {-5.2f,0.65f,-7.2f},{-3.8f,0.65f,-7.2f},{5.2f,0.65f,-7.2f},{3.8f,0.65f,-7.2f},
        {-15.2f,0.65f, 0.0f},{15.2f,0.65f, 0.0f},{-4.5f,1.96f, 7.2f},{4.5f,1.96f,-7.2f},
        {-14.2f,0.65f, 9.8f},{14.2f,0.65f,-9.8f}
    };
    for (int i = 0; i < MAX_CRATES; i++) {
        char cn[24]; snprintf(cn, sizeof(cn), "Crate_%d", i);
        g->crateInitPos[i] = crates[i];
        EntitySetVisible(g->world, MakeBox(g->world, cn, crates[i], (Vector3){1.3f,1.3f,1.3f}, BLANK, StaticBody(SE_CUBE)), false);
    }

    /* Decorative lootboxes */
    static const Vector3 lPos[MAX_LOOTBOXES] = {
        {-7.8f,0.0f,12.5f},{7.8f,0.0f,12.5f},{-7.8f,0.0f,-12.5f},{7.8f,0.0f,-12.5f},{-18.5f,0.0f,-5.5f},{18.5f,0.0f,5.5f}
    };
    for (int i = 0; i < MAX_LOOTBOXES; i++) g->lootPos[i] = lPos[i];

    /* Dynamic physics crates */
    static const Vector3 dPos[MAX_DYN_CRATES] = {
        {-7.8f,0.55f,2.4f},{7.8f,0.55f,2.4f},{-7.8f,0.55f,-2.4f},{7.8f,0.55f,-2.4f},{-1.5f,0.55f,11.5f},{1.5f,0.55f,11.5f}
    };
    for (int i = 0; i < MAX_DYN_CRATES; i++) {
        char dn[24]; snprintf(dn, sizeof(dn), "DynCrate_%d", i);
        g->dynCrates[i] = MakeBox(g->world, dn, dPos[i], (Vector3){0.95f,0.95f,0.95f}, WHITE, DynamicBody(SE_CUBE, 3.0f));
        RenderBindMaterialInstance(g->renderer, g->world, g->dynCrates[i], g->metalMat);
    }

    /* 6 explosive propane tanks */
    static const Vector3 tankPos[MAX_TANKS] = {
        {-7.2f,0.65f,-10.5f},{7.2f,0.65f,-10.5f},{-12.8f,0.65f,4.2f},{12.8f,0.65f,4.2f},{-13.2f,0.65f,-4.2f},{13.2f,0.65f,-4.2f}
    };
    for (int i = 0; i < MAX_TANKS; i++) {
        char tn[24]; snprintf(tn, sizeof(tn), "Tank_%d", i);
        g->tanks[i].pos = tankPos[i]; g->tanks[i].alive = true; g->tanks[i].blastTimer = 0.0f;
        g->tanks[i].body = MakeBox(g->world, tn, tankPos[i], (Vector3){0.95f,1.3f,0.95f}, BLANK, StaticBody(SE_CUBE));
        EntitySetVisible(g->world, g->tanks[i].body, false);
    }

    /* Pickups */
    static const Vector3 pPos[MAX_PICKUPS] = {
        {-16.5f,0.55f,14.5f},{16.5f,0.55f,14.5f},{-16.5f,0.55f,-14.5f},{16.5f,0.55f,-14.5f},{-5.5f,0.55f,0.0f},{5.5f,0.55f,0.0f}
    };
    for (int i = 0; i < MAX_PICKUPS; i++) {
        g->pickups[i].pos = pPos[i]; g->pickups[i].isHealth = (i % 2 == 0);
        g->pickups[i].active = true; g->pickups[i].respawn = 0.0f;
    }

    /* Feet-origin character controller (v5.14 API) */
    g->player = character.create_at_feet(g->world, (Vector3){0.0f, 0.02f, 15.2f}, (CharacterSpec){0.35f,1.8f,8.0f,6.8f,0.44f,50.0f});
    EntitySetVisible(g->world, g->player, false);

    for (int i = 0; i < WEP_COUNT; i++) g->weapons[i].ammo = g->weapons[i].magSize;
    g->curWeapon = WEP_RIFLE; g->reloading = false; g->reloadTimer = 0.0f;
    g->yaw = 0.0f; g->pitch = -3.0f; g->fov = 72.0f; g->adsBlend = 0.0f;
    g->fireCooldown = 0.0f; g->muzzleTimer = 0.0f; g->blastLightTimer = 0.0f;
    g->hp = 100.0f; g->coreHp = 100.0f; g->damageFlash = 0.0f; g->hitMarkerTimer = 0.0f;
    g->score = 0; g->kills = 0; g->gameOver = false; g->victory = false; g->elapsed = 0.0f;
    memset(g->tracers, 0, sizeof(g->tracers));

    for (int i = 0; i < MAX_ENEMIES; i++) { g->enemies[i].body = 0; g->enemies[i].active = false; }
    SpawnWave(g, 1);
    if (g->coreProbe) RenderProbeRefresh(g->renderer, g->coreProbe);
}

static void SwitchWeapon(IronCoreGame *g, int idx) {
    if (idx < 0 || idx >= WEP_COUNT || idx == g->curWeapon) return;
    g->curWeapon = idx;
    g->reloading = false;
    g->reloadTimer = 0.0f;
    g->fireCooldown = 0.16f;
}

static void StartReload(IronCoreGame *g) {
    Weapon *w = &g->weapons[g->curWeapon];
    if (g->reloading || w->ammo == w->magSize) return;
    g->reloading = true;
    g->reloadTimer = w->reloadTime;
    if (w->rig && w->clipReload != UINT32_MAX) se_human_runtime_play(w->rig, w->clipReload, false, 1.1f);
}

static void FireWeapon(IronCoreGame *g) {
    Weapon *w = &g->weapons[g->curWeapon];
    if (g->reloading || g->fireCooldown > 0.0f || g->gameOver || g->victory) return;
    if (w->ammo <= 0) { StartReload(g); return; }

    w->ammo--;
    g->fireCooldown = w->fireRate;
    g->muzzleTimer = 0.06f;
    g->recoil = fminf(g->recoil + w->recoilKick, 0.18f);
    g->pitch = Clamp(g->pitch + (w->pellets > 1 ? 2.2f : 0.7f), -80.0f, 80.0f);
    if (w->rig) {
        unsigned c = (w->ammo > 0) ? w->clipFire : w->clipEmpty;
        if (c != UINT32_MAX) se_human_runtime_play(w->rig, c, false, w->pellets > 1 ? 1.6f : 2.8f);
    }

    Vector3 eye = PlayerEye(g);
    Vector3 fwd = PlayerForward(g);
    Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, (Vector3){0,1,0}));
    Vector3 up = Vector3Normalize(Vector3CrossProduct(right, fwd));
    Vector3 muzzleWorld = Vector3Add(Vector3Add(eye, Vector3Scale(fwd, 0.78f)), Vector3Add(Vector3Scale(right, 0.22f), (Vector3){0,-0.14f,0}));

    for (int pel = 0; pel < w->pellets; pel++) {
        float sx = ((float)GetRandomValue(-100, 100) / 100.0f) * w->spread;
        float sy = ((float)GetRandomValue(-100, 100) / 100.0f) * w->spread;
        Vector3 dir = Vector3Normalize(Vector3Add(fwd, Vector3Add(Vector3Scale(right, sx), Vector3Scale(up, sy))));
        RayHit hit = {0};
        bool didHit = physics.raycast(g->world, eye, dir, 75.0f, 0xFFFFFFFFu, &hit);
        AddTracer(g, muzzleWorld, didHit ? hit.point : Vector3Add(eye, Vector3Scale(dir, 50.0f)), w->tracerColor);
        if (!didHit) continue;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            Enemy *e = &g->enemies[i];
            if (!e->active || e->state == ENEMY_DEAD || hit.entity != e->body) continue;
            float headThresh = e->isBoss ? 2.15f : 1.38f;
            bool head = (hit.point.y - (e->pos.y - (e->isBoss ? 1.4f : 0.95f))) > headThresh;
            e->hp -= head ? w->damage * 1.9f : w->damage;
            e->hitTimer = 0.22f;
            g->hitMarkerTimer = 0.16f;
            if (e->isBoss && e->clipHit != UINT32_MAX && e->hp > 0.0f) {
                se_human_runtime_play(e->rig, e->clipHit, false, 1.4f);
            }
            if (e->hp <= 0.0f) {
                e->state = ENEMY_DEAD; e->deathTimer = e->isBoss ? 1.5f : 1.15f;
                g->kills++; g->score += e->isBoss ? 1000 : (head ? 150 : 100); g->waveRemaining--;
                se_human_runtime_crossfade(e->rig, e->clipDeath, 0.08f, false, 1.0f);
            }
            break;
        }
        for (int i = 0; i < MAX_TANKS; i++) {
            if (g->tanks[i].alive && hit.entity == g->tanks[i].body) { g->hitMarkerTimer = 0.2f; DetonateTank(g, i); break; }
        }
        for (int i = 0; i < MAX_DYN_CRATES; i++) {
            if (hit.entity == g->dynCrates[i]) { physics.impulse(g->world, g->dynCrates[i], Vector3Scale(dir, 18.0f)); break; }
        }
    }
    if (w->ammo == 0) StartReload(g);
}

static void HandleInputExtras(IronCoreGame *g) {
    if (g->isShotMode) return;
    if (IsKeyPressed(KEY_ONE)) SwitchWeapon(g, WEP_RIFLE);
    if (IsKeyPressed(KEY_TWO)) SwitchWeapon(g, WEP_SHOTGUN);
    if (IsKeyPressed(KEY_THREE)) SwitchWeapon(g, WEP_PISTOL);
    float wheel = GetMouseWheelMove();
    if (wheel > 0.1f) SwitchWeapon(g, (g->curWeapon + WEP_COUNT - 1) % WEP_COUNT);
    if (wheel < -0.1f) SwitchWeapon(g, (g->curWeapon + 1) % WEP_COUNT);

    if (IsKeyPressed(KEY_F1)) g->showStats = !g->showStats;
    if (IsKeyPressed(KEY_F)) { g->flashlightOn = !g->flashlightOn; RenderLightSetEnabled(g->renderer, g->flashLight, g->flashlightOn); }
    RenderSettings rs = RenderGetSettings(g->renderer);
    bool chg = false;
    if (IsKeyPressed(KEY_F2)) { rs.tonemap = (RenderTonemap)(((int)rs.tonemap + 1) % 5); chg = true; }
    if (IsKeyPressed(KEY_F3)) { rs.shadows = !rs.shadows; chg = true; }
    if (IsKeyPressed(KEY_F4)) { rs.ssao = !rs.ssao; chg = true; }
    if (IsKeyPressed(KEY_F5)) { rs.bloom = !rs.bloom; chg = true; }
    if (chg) RenderSetSettings(g->renderer, rs);
    if (IsKeyPressed(KEY_F6)) {
        g->screenFxOn = !g->screenFxOn;
        if (g->gradeShader) RenderScreenShaderSetEnabled(g->renderer, g->gradeShader, g->screenFxOn);
        if (g->combatShader) RenderScreenShaderSetEnabled(g->renderer, g->combatShader, g->screenFxOn);
    }
}

static void UpdateGame(IronCoreGame *g, float dt) {
    if (dt > 0.05f) dt = 0.05f;
    g->elapsed += dt;
    HandleInputExtras(g);

    if (g->fireCooldown > 0.0f) g->fireCooldown -= dt;
    if (g->muzzleTimer > 0.0f) g->muzzleTimer -= dt;
    if (g->blastLightTimer > 0.0f) g->blastLightTimer -= dt;
    if (g->damageFlash > 0.0f) g->damageFlash = fmaxf(0.0f, g->damageFlash - dt * 2.0f);
    if (g->hitMarkerTimer > 0.0f) g->hitMarkerTimer -= dt;
    if (g->waveBannerTimer > 0.0f) g->waveBannerTimer -= dt;
    g->recoil = fmaxf(0.0f, g->recoil - dt * 0.62f);

    if (g->reloading) {
        g->reloadTimer -= dt;
        if (g->reloadTimer <= 0.0f) { g->reloading = false; g->weapons[g->curWeapon].ammo = g->weapons[g->curWeapon].magSize; }
    }

    float alert = 1.0f - (g->coreHp / 100.0f);
    if (g->reactorMat) {
        RenderMaterialSetFloat(g->renderer, g->reactorMat, "u_time", g->elapsed);
        RenderMaterialSetFloat(g->renderer, g->reactorMat, "u_alert", alert);
    }
    if (g->combatShader) {
        RenderScreenShaderSetFloat(g->renderer, g->combatShader, "u_damage", g->damageFlash);
        RenderScreenShaderSetFloat(g->renderer, g->combatShader, "u_ads", g->adsBlend);
    }
    Color coreCol = {(unsigned char)Lerp(65,255,alert),(unsigned char)Lerp(225,65,alert),(unsigned char)Lerp(255,45,alert),255};
    RenderLightUpdate(g->renderer, g->coreLight, (LocalLightSpec){{0,2.5f,0},{0,-1,0},coreCol,6.4f+sinf(g->elapsed*3.5f)*1.1f,15.0f,0,0}, 1);

    if (g->gameOver || g->victory) {
        if (!g->isShotMode && (IsKeyPressed(KEY_R) || IsKeyPressed(KEY_ENTER))) ResetMatch(g);
        WorldStep(g->world, dt); return;
    }

    if (!g->isShotMode && g->cursorLocked) {
        Vector2 md = GetMouseDelta();
        g->yaw += md.x * 0.16f;
        g->pitch = Clamp(g->pitch - md.y * 0.14f, -80.0f, 80.0f);
        g->swayX = Lerp(g->swayX, Clamp(-md.x * 0.002f, -0.05f, 0.05f), dt * 10.0f);
        g->swayY = Lerp(g->swayY, Clamp( md.y * 0.002f, -0.04f, 0.04f), dt * 10.0f);
    }
    if (!g->isShotMode && IsKeyPressed(KEY_TAB)) {
        g->cursorLocked = !g->cursorLocked;
        if (g->cursorLocked) DisableCursor(); else EnableCursor();
    }

    bool ads = !g->isShotMode && IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
    g->adsBlend = Lerp(g->adsBlend, ads ? 1.0f : 0.0f, dt * 12.0f);
    g->fov = Lerp(g->fov, ads ? 50.0f : 72.0f, dt * 14.0f);

    float yr = g->yaw * DEG2RAD;
    Vector3 fwdXZ = {sinf(yr), 0.0f, -cosf(yr)};
    Vector3 rightXZ = {cosf(yr), 0.0f, sinf(yr)};
    Vector3 move = {0};
    if (!g->isShotMode) {
        if (IsKeyDown(KEY_W)) move = Vector3Add(move, fwdXZ);
        if (IsKeyDown(KEY_S)) move = Vector3Add(move, Vector3Negate(fwdXZ));
        if (IsKeyDown(KEY_D)) move = Vector3Add(move, rightXZ);
        if (IsKeyDown(KEY_A)) move = Vector3Add(move, Vector3Negate(rightXZ));
    }
    float moveLen = Vector3Length(move);
    bool sprinting = !g->isShotMode && IsKeyDown(KEY_LEFT_SHIFT);
    if (moveLen > 0.01f) { move = Vector3Scale(move, (sprinting ? 1.38f : 1.0f) / moveLen); g->bobPhase += dt * (sprinting ? 13.0f : 9.0f); }
    character.move(g->world, g->player, move, !g->isShotMode && IsKeyPressed(KEY_SPACE), dt);

    if (!g->isShotMode) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) FireWeapon(g);
        if (IsKeyPressed(KEY_R)) StartReload(g);
    }

    Vector3 eye = PlayerEye(g), fwd = PlayerForward(g);
    if (g->flashlightOn) RenderLightUpdate(g->renderer, g->flashLight, (LocalLightSpec){eye, fwd, {225,240,255,255}, 5.5f, 20.0f, 18.0f, 34.0f}, 2);
    RenderLightSetEnabled(g->renderer, g->muzzleLight, g->muzzleTimer > 0.0f);
    if (g->muzzleTimer > 0.0f) RenderLightUpdate(g->renderer, g->muzzleLight, (LocalLightSpec){Vector3Add(eye, Vector3Scale(fwd, 0.9f)),{0,-1,0},g->weapons[g->curWeapon].tracerColor,12.0f,10.0f,0,0}, 0);
    RenderLightSetEnabled(g->renderer, g->blastLight, g->blastLightTimer > 0.0f);
    if (g->blastLightTimer > 0.0f) RenderLightUpdate(g->renderer, g->blastLight, (LocalLightSpec){Vector3Add(g->blastPos,(Vector3){0,1.5f,0}),{0,-1,0},{255,130,35,255},24.0f*(g->blastLightTimer/0.36f),18.0f,0,0}, 0);

    if (g->weapons[g->curWeapon].rig) se_human_runtime_update(g->weapons[g->curWeapon].rig, dt);

    Vector3 playerPos = {0};
    character.feet_position(g->world, g->player, &playerPos);
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g->enemies[i];
        if (!e->active) continue;
        if (e->hitTimer > 0.0f) e->hitTimer -= dt;
        if (e->state == ENEMY_DEAD) {
            e->deathTimer -= dt; se_human_runtime_update(e->rig, dt);
            if (e->body && entity.alive(g->world, e->body)) { entity.destroy(g->world, e->body); e->body = 0; }
            if (e->deathTimer <= 0.0f) e->active = false;
            continue;
        }
        bool targetingCore = !e->isBoss && (e->state == ENEMY_CHASE_CORE);
        Vector3 goal = targetingCore ? (Vector3){0,0,0} : playerPos;
        Vector3 toG = {goal.x - e->pos.x, 0.0f, goal.z - e->pos.z};
        float dist = Vector3Length(toG);
        e->yaw = atan2f(toG.x, toG.z) * RAD2DEG;
        if (e->attackCooldown > 0.0f) e->attackCooldown -= dt;

        float reach = e->isBoss ? 6.5f : (targetingCore ? 2.4f : 2.0f);
        if (dist > reach) {
            float spd = e->isBoss ? 2.2f : (2.75f + (g->wave - 1) * 0.65f);
            Vector3 dir = Vector3Scale(toG, 1.0f / dist);
            e->pos.x = Clamp(e->pos.x + dir.x * spd * dt, -ARENA_HALF + 1.4f, ARENA_HALF - 1.4f);
            e->pos.z = Clamp(e->pos.z + dir.z * spd * dt, -ARENA_HALF + 1.4f, ARENA_HALF - 1.4f);
        } else if (e->attackCooldown <= 0.0f) {
            e->attackCooldown = e->isBoss ? 1.05f : 1.15f;
            se_human_runtime_crossfade(e->rig, e->clipAttack, 0.08f, true, 1.2f);
            if (e->isBoss) {
                AddTracer(g, Vector3Add(e->pos, (Vector3){0, 2.0f, 0}), Vector3Add(playerPos, (Vector3){0, 1.3f, 0}), RED);
                g->hp = fmaxf(0.0f, g->hp - 10.0f); g->damageFlash = 0.85f;
                if (g->hp <= 0.0f) g->gameOver = true;
            } else if (targetingCore) {
                g->coreHp = fmaxf(0.0f, g->coreHp - 4.5f); if (g->coreHp <= 0.0f) g->gameOver = true;
            } else {
                g->hp = fmaxf(0.0f, g->hp - 11.0f); g->damageFlash = 0.85f; if (g->hp <= 0.0f) g->gameOver = true;
            }
        }
        if (e->body && entity.alive(g->world, e->body)) {
            SETransform et = TransformIdentity();
            et.position = e->pos; et.rotation.y = e->yaw;
            et.scale = e->isBoss ? (Vector3){1.8f,3.0f,1.8f} : (Vector3){0.95f,1.95f,0.95f};
            transform.set(g->world, e->body, et);
        }
        se_human_runtime_update(e->rig, dt);
    }

    if (g->waveRemaining <= 0 && !g->gameOver) {
        if (g->wave >= TOTAL_WAVES) { g->victory = true; g->score += 1500; }
        else SpawnWave(g, g->wave + 1);
    }

    for (int i = 0; i < MAX_PICKUPS; i++) {
        Pickup *pk = &g->pickups[i];
        if (!pk->active) { pk->respawn -= dt; if (pk->respawn <= 0.0f) pk->active = true; continue; }
        if (Vector3Distance(playerPos, pk->pos) < 1.7f) {
            if (pk->isHealth && g->hp < 100.0f) { g->hp = fminf(100.0f, g->hp + 45.0f); pk->active = false; pk->respawn = 12.0f; }
            else if (!pk->isHealth) {
                for (int w = 0; w < WEP_COUNT; w++) g->weapons[w].ammo = g->weapons[w].magSize;
                g->reloading = false; pk->active = false; pk->respawn = 10.0f;
            }
        }
    }
    for (int i = 0; i < MAX_TRACERS; i++) if (g->tracers[i].life > 0.0f) g->tracers[i].life -= dt;
    for (int i = 0; i < MAX_TANKS; i++) if (g->tanks[i].blastTimer > 0.0f) g->tanks[i].blastTimer -= dt;
    WorldStep(g->world, dt);
}

static void RenderFrame(IronCoreGame *g, const char *shotPath) {
    Vector3 eye = PlayerEye(g), fwd = PlayerForward(g);
    Camera3D cam = {eye, Vector3Add(eye, fwd), {0,1,0}, g->fov, CAMERA_PERSPECTIVE};

    RenderBackground(g->renderer, (Color){18, 26, 40, 255});
    BeginDrawing();
    ClearBackground((Color){18, 26, 40, 255});

    RenderBegin(g->renderer, cam);
    RenderWorld(g->renderer, g->world, cam);

    /* Static crates, tanks, lootboxes */
    for (int i = 0; i < MAX_CRATES; i++) {
        Vector3 cp = g->crateInitPos[i];
        RenderDrawGLB(g->renderer, g->crateGlb, (SETransform){{cp.x, cp.y - 0.65f, cp.z}, {0, (float)(i % 2) * 90.0f, 0}, {1,1,1}});
    }
    for (int i = 0; i < MAX_LOOTBOXES; i++) {
        Vector3 lp = g->lootPos[i];
        RenderDrawGLB(g->renderer, g->lootGlb, (SETransform){{lp.x, lp.y, lp.z}, {0, i * 45.0f, 0}, {1.6f,1.6f,1.6f}});
    }
    for (int i = 0; i < MAX_TANKS; i++) {
        if (!g->tanks[i].alive) continue;
        Vector3 tp = g->tanks[i].pos;
        RenderDrawGLB(g->renderer, g->tankGlb, (SETransform){{tp.x, tp.y, tp.z}, {0, i * 45.0f, 0}, {0.45f,0.45f,0.45f}});
    }

    /* Cyberpunk architecture: blast doors, neon signs, street lamps, AC units, antennas, consoles, turret */
    RenderDrawGLB(g->renderer, g->doorGlb, (SETransform){{0,0.0f,-21.45f},{0,0,0},{4.2f,3.6f,3.0f}});
    RenderDrawGLB(g->renderer, g->doorGlb, (SETransform){{0,0.0f, 21.45f},{0,180,0},{4.2f,3.6f,3.0f}});
    RenderDrawGLB(g->renderer, g->signGlb, (SETransform){{0,4.55f,-21.2f},{0,0,0},{3.0f,2.6f,2.0f}});
    RenderDrawGLB(g->renderer, g->signGlb, (SETransform){{0,4.55f, 21.2f},{0,180,0},{3.0f,2.6f,2.0f}});
    RenderDrawGLB(g->renderer, g->compGlb, (SETransform){{-4.5f,0.0f,-20.5f},{0,0,0},{1.0f,1.0f,1.0f}});
    RenderDrawGLB(g->renderer, g->compGlb, (SETransform){{ 4.5f,0.0f,-20.5f},{0,0,0},{1.0f,1.0f,1.0f}});
    RenderDrawGLB(g->renderer, g->turretGlb, (SETransform){{0,3.65f,0},{0,g->elapsed*42.0f,0},{1.3f,1.3f,1.3f}});

    static const Vector3 lampXZ[4] = {{-9.5f,0,-9.5f},{9.5f,0,-9.5f},{-9.5f,0,9.5f},{9.5f,0,9.5f}};
    for (int i = 0; i < 4; i++) {
        float lyaw = (i % 2 == 0) ? -45.0f : 45.0f;
        RenderDrawGLB(g->renderer, g->lampGlb, (SETransform){lampXZ[i], {0, lyaw, 0}, {1.8f,1.8f,1.8f}});
    }
    RenderDrawGLB(g->renderer, g->acGlb, (SETransform){{-19.5f,1.1f,-12.0f},{0,90,0},{2.2f,2.2f,2.2f}});
    RenderDrawGLB(g->renderer, g->acGlb, (SETransform){{ 19.5f,1.1f,-12.0f},{0,-90,0},{2.2f,2.2f,2.2f}});
    RenderDrawGLB(g->renderer, g->antennaGlb, (SETransform){{-18.0f,5.0f,-21.4f},{0,0,0},{2.8f,2.8f,2.8f}});
    RenderDrawGLB(g->renderer, g->antennaGlb, (SETransform){{ 18.0f,5.0f,-21.4f},{0,0,0},{2.8f,2.8f,2.8f}});

    /* 3D Health & Ammo Pickups */
    for (int i = 0; i < MAX_PICKUPS; i++) {
        Pickup *pk = &g->pickups[i];
        if (!pk->active) continue;
        float bob = sinf(g->elapsed * 3.0f + i) * 0.14f;
        if (pk->isHealth)
            RenderDrawGLB(g->renderer, g->hpGlb, (SETransform){{pk->pos.x,pk->pos.y+bob,pk->pos.z},{0,g->elapsed*75.0f,0},{2.4f,2.4f,2.4f}});
        else
            RenderDrawGLB(g->renderer, g->riflePickGlb, (SETransform){{pk->pos.x,pk->pos.y+bob+0.3f,pk->pos.z},{0,g->elapsed*85.0f,0},{0.14f,0.14f,0.14f}});
    }

    /* Animated Enemies & Mech Boss */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g->enemies[i];
        if (!e->active || !e->rig) continue;
        float sc = e->isBoss ? 1.12f : 0.78f;
        se_human_runtime_draw(e->rig, (SETransform){{e->pos.x, 0.0f, e->pos.z}, {0.0f, e->yaw, 0.0f}, {sc, sc, sc}});
    }

    /* Active animated weapon viewmodel */
    Weapon *w = &g->weapons[g->curWeapon];
    if (w->rig && !g->gameOver && !g->victory) {
        Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, (Vector3){0,1,0}));
        Vector3 up = Vector3Normalize(Vector3CrossProduct(right, fwd));
        float bobX = sinf(g->bobPhase) * Lerp(0.015f, 0.004f, g->adsBlend);
        float bobY = fabsf(cosf(g->bobPhase)) * Lerp(0.014f, 0.004f, g->adsBlend);
        float offR = Lerp(0.24f, 0.0f, g->adsBlend);
        float offU = Lerp(-0.21f, -0.15f, g->adsBlend);
        float offF = Lerp(0.56f, 0.48f, g->adsBlend) - g->recoil * 0.42f;
        Vector3 vmPos = Vector3Add(Vector3Add(eye, Vector3Scale(fwd, offF)),
                                   Vector3Add(Vector3Scale(right, offR + bobX + g->swayX), Vector3Scale(up, offU - bobY + g->swayY)));
        se_human_runtime_draw(w->rig, (SETransform){vmPos, {g->pitch + g->recoil * 22.0f, -g->yaw, 0.0f}, {w->scale, w->scale, w->scale}});
    }

    RenderEnd(g->renderer);

    BeginMode3D(cam);
    for (int i = 0; i < MAX_TRACERS; i++)
        if (g->tracers[i].life > 0.0f) DrawLine3D(g->tracers[i].start, g->tracers[i].end, g->tracers[i].color);
    if (g->muzzleTimer > 0.0f) {
        Vector3 r = Vector3Normalize(Vector3CrossProduct(fwd, (Vector3){0,1,0}));
        Vector3 mf = Vector3Add(Vector3Add(eye, Vector3Scale(fwd, 0.92f)), Vector3Add(Vector3Scale(r, 0.24f), (Vector3){0,-0.15f,0}));
        DrawSphere(mf, 0.044f, w->tracerColor);
    }
    for (int i = 0; i < MAX_TANKS; i++) {
        if (g->tanks[i].blastTimer > 0.0f) {
            float rad = (1.0f - g->tanks[i].blastTimer / 0.45f) * 6.5f;
            DrawSphere(g->tanks[i].pos, rad, Fade(ORANGE, g->tanks[i].blastTimer / 0.45f * 0.72f));
        }
    }
    EndMode3D();

    /* HUD */
    int sw = GetScreenWidth(), sh = GetScreenHeight(), cx = sw / 2, cy = sh / 2;
    int gap = 6 + (int)(g->recoil * 90.0f);
    DrawLine(cx-gap-8, cy, cx-gap, cy, w->tracerColor); DrawLine(cx+gap, cy, cx+gap+8, cy, w->tracerColor);
    DrawLine(cx, cy-gap-8, cx, cy-gap, w->tracerColor); DrawLine(cx, cy+gap, cx, cy+gap+8, w->tracerColor);
    if (g->hitMarkerTimer > 0.0f) {
        DrawLine(cx-10,cy-10,cx-4,cy-4,ORANGE); DrawLine(cx+10,cy-10,cx+4,cy-4,ORANGE);
        DrawLine(cx-10,cy+10,cx-4,cy+4,ORANGE); DrawLine(cx+10,cy+10,cx+4,cy+4,ORANGE);
    }

    DrawRectangle(cx-220, 12, 440, 58, (Color){10,16,26,200});
    DrawText(TextFormat("WAVE %d/%d   BOTS: %d   SCORE: %d", g->wave, TOTAL_WAVES, g->waveRemaining, g->score),
             cx-195, 18, 17, (Color){245,220,125,255});
    DrawText("REACTOR CORE", cx-195, 42, 13, (Color){120,225,255,255});
    DrawRectangle(cx-78, 43, 270, 12, (Color){32,40,52,255});
    DrawRectangle(cx-78, 43, (int)(270.0f*(g->coreHp/100.0f)), 12, g->coreHp>35?(Color){65,225,255,255}:RED);

    /* Boss HP bar when Wave 4 boss is alive */
    if (g->wave == 4 && g->enemies[0].active && g->enemies[0].isBoss && g->enemies[0].state != ENEMY_DEAD) {
        Enemy *b = &g->enemies[0];
        DrawRectangle(cx-200, 78, 400, 26, (Color){28,12,16,210});
        DrawRectangle(cx-196, 82, (int)(392.0f*(b->hp/b->maxHp)), 18, (Color){255,75,65,255});
        DrawText("TITAN-09 MECH BOSS", cx-88, 84, 14, RAYWHITE);
    }

    if (g->waveBannerTimer > 0.0f) {
        const char *msg = (g->wave == 4) ? "WARNING: TITAN-09 MECH INBOUND" : TextFormat("WAVE %d — DEFEND THE CORE", g->wave);
        DrawText(msg, cx - MeasureText(msg, 24)/2, cy - 100, 24, Fade(g->wave==4?RED:(Color){255,195,75,255}, Clamp(g->waveBannerTimer,0,1)));
    }

    DrawRectangle(18, sh-66, 230, 48, (Color){10,16,26,205});
    DrawText("HP", 30, sh-52, 20, RAYWHITE);
    DrawRectangle(68, sh-49, 160, 16, (Color){36,44,54,255});
    DrawRectangle(68, sh-49, (int)(160.0f*(g->hp/100.0f)), 16, g->hp>35?(Color){70,230,130,255}:RED);

    DrawRectangle(sw-260, sh-78, 242, 60, (Color){10,16,26,205});
    DrawText(TextFormat("[%d] %s", g->curWeapon+1, w->name), sw-246, sh-70, 13, w->tracerColor);
    if (g->reloading) DrawText("RELOADING...", sw-222, sh-48, 20, YELLOW);
    else DrawText(TextFormat("AMMO  %2d / %d", w->ammo, w->magSize), sw-246, sh-48, 20, w->ammo>(w->magSize/4)?RAYWHITE:ORANGE);

    if (g->showStats) {
        RenderDiagnostics d = RenderGetDiagnostics(g->renderer);
        RenderSettings s = RenderGetSettings(g->renderer);
        static const char *tm[5] = {"LINEAR","REINHARD","FILMIC","ACES","AGX"};
        DrawRectangle(18, 18, 300, 132, (Color){10,16,26,210});
        DrawText(TextFormat("FPS: %d  Lights: %u  Probes: %u", GetFPS(), d.activeLights, d.activeProbes), 28, 26, 14, SKYBLUE);
        DrawText(TextFormat("Shadows: %s (%u)  SSAO: %s", s.shadows?"ON":"OFF", s.shadowResolution, s.ssao?"ON":"OFF"), 28, 48, 14, RAYWHITE);
        DrawText(TextFormat("Tonemap: %s  Bloom: %s", tm[s.tonemap], s.bloom?"ON":"OFF"), 28, 70, 14, RAYWHITE);
        DrawText(TextFormat("ScreenFX: %u  Env: %u  GLBs: %u", d.activeScreenShaders, d.liveEnvironmentMaps, d.liveGlbAssets), 28, 92, 14, RAYWHITE);
        DrawText("1-3:Gun F:Flash F2-F6:RenderFX", 28, 116, 13, (Color){180,215,240,255});
    }

    if (g->gameOver || g->victory) {
        DrawRectangle(0, 0, sw, sh, (Color){8,12,18,190});
        DrawText(g->victory ? "CITADEL SECURED!" : "REACTOR LOST", cx-145, cy-48, 30, g->victory?(Color){90,255,165,255}:RED);
        DrawText(TextFormat("Kills %d  |  Core %.0f%%  |  Score %d", g->kills, g->coreHp, g->score), cx-160, cy, 20, RAYWHITE);
        DrawText("Press R or ENTER to redeploy", cx-135, cy+40, 18, (Color){160,235,255,255});
    }

    if (shotPath) SEAgentCaptureScreenshot(shotPath);
    EndDrawing();
}

static int RunSmokeTest(IronCoreGame *g) {
    RenderDiagnostics d = RenderGetDiagnostics(g->renderer);
    printf("IRONCORE 2.0 smoke test (backend=%s, physics=%s)\n", RenderGetCapabilities(g->renderer).backend, PhysicsBackendName());
    if (!g->crateGlb||!g->tankGlb||!g->compGlb||!g->turretGlb||!g->lampGlb||!g->doorGlb||!g->signGlb||!g->lootGlb||!g->hpGlb||!g->acGlb||!g->antennaGlb) {
        fprintf(stderr, "One or more static GLBs failed\n"); return 1;
    }
    for (int i = 0; i < WEP_COUNT; i++) if (!g->weapons[i].rig) { fprintf(stderr, "Weapon %d missing\n", i); return 2; }
    for (int i = 0; i < 60; i++) UpdateGame(g, 1.0f/60.0f);
    Vector3 feet = {0};
    if (!character.feet_position(g->world, g->player, &feet) || feet.y < -0.2f || !character.grounded(g->world, g->player)) {
        fprintf(stderr, "Player grounding failed: feet.y=%.3f\n", feet.y); return 3;
    }
    /* Test weapon switching & shotgun firing */
    SwitchWeapon(g, WEP_SHOTGUN);
    for (int i = 0; i < 12; i++) UpdateGame(g, 1.0f/60.0f);
    FireWeapon(g);
    if (g->weapons[WEP_SHOTGUN].ammo != 5) { fprintf(stderr, "Shotgun did not fire\n"); return 4; }
    /* Test Wave 4 Mech Boss spawn */
    SpawnWave(g, 4);
    if (!g->enemies[0].isBoss || !g->enemies[0].rig) { fprintf(stderr, "Mech boss failed to spawn\n"); return 5; }
    printf("PASS: 12 static GLBs, 3 animated weapons, mech boss, lights=%u, probes=%u, env=%u, screenFX=%u, feetY=%.3f\n",
           d.activeLights, d.activeProbes, d.liveEnvironmentMaps, d.activeScreenShaders, feet.y);
    return 0;
}

static void Cleanup(IronCoreGame *g) {
    ReleaseEnemies(g);
    for (int i = 0; i < WEP_COUNT; i++) if (g->weapons[i].rig) se_human_runtime_release(g->weapons[i].rig);
    GLBAssetID *glbs[] = {&g->crateGlb,&g->tankGlb,&g->compGlb,&g->turretGlb,&g->riflePickGlb,&g->lampGlb,&g->doorGlb,&g->signGlb,&g->lootGlb,&g->hpGlb,&g->acGlb,&g->antennaGlb};
    for (int i = 0; i < 12; i++) if (*glbs[i]) RenderReleaseGLB(g->renderer, *glbs[i]);
    if (g->world) WorldDestroy(g->world);
    if (g->floorMat) RenderMaterialRelease(g->renderer, g->floorMat);
    if (g->wallMat) RenderMaterialRelease(g->renderer, g->wallMat);
    if (g->metalMat) RenderMaterialRelease(g->renderer, g->metalMat);
    if (g->trimMat) RenderMaterialRelease(g->renderer, g->trimMat);
    if (g->reactorMat) RenderMaterialRelease(g->renderer, g->reactorMat);
    if (g->reactorShader) RenderReleaseSurfaceShader(g->renderer, g->reactorShader);
    if (g->gradeShader) RenderScreenShaderRelease(g->renderer, g->gradeShader);
    if (g->combatShader) RenderScreenShaderRelease(g->renderer, g->combatShader);
    if (g->coreProbe) RenderProbeRelease(g->renderer, g->coreProbe);
    if (g->env) RenderReleaseEnvironment(g->renderer, g->env);
    RenderDestroy(g->renderer);
}

int main(int argc, char **argv) {
    bool testMode = false, bossShot = false;
    const char *shotPath = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--test") == 0) testMode = true;
        else if (strcmp(argv[i], "--boss-shot") == 0) bossShot = true;
        else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) shotPath = argv[++i];
    }

    SetConfigFlags(testMode ? FLAG_WINDOW_HIDDEN : FLAG_MSAA_4X_HINT);
    InitWindow(testMode ? 64 : 1280, testMode ? 64 : 720, "IRONCORE 2.0: CITADEL — Simple Engine 5.14");
    SetTargetFPS(60);

    IronCoreGame g = {0};
    g.isShotMode = (testMode || shotPath != NULL);
    g.flashlightOn = true; g.screenFxOn = true;
    g.renderer = RenderCreate(RenderDefaults());
    if (!g.renderer) { CloseWindow(); return 1; }
    RenderSetInstancing(g.renderer, RenderSupportsInstancing());

    g.tileTex = RenderLoadTexture(g.renderer, PATH_TILE_TEX);
    g.tileNrm = RenderLoadTexture(g.renderer, PATH_TILE_NRM);
    GLBReport rep = {0};
    g.crateGlb     = RenderLoadGLB(g.renderer, PATH_CRATE_GLB, &rep);
    g.tankGlb      = RenderLoadGLB(g.renderer, PATH_TANK_GLB, &rep);
    g.compGlb      = RenderLoadGLB(g.renderer, PATH_COMP_GLB, &rep);
    g.turretGlb    = RenderLoadGLB(g.renderer, PATH_TURRET_GLB, &rep);
    g.riflePickGlb = RenderLoadGLB(g.renderer, PATH_RIFLE_STATIC, &rep);
    g.lampGlb      = RenderLoadGLB(g.renderer, PATH_LAMP_GLB, &rep);
    g.doorGlb      = RenderLoadGLB(g.renderer, PATH_DOOR_GLB, &rep);
    g.signGlb      = RenderLoadGLB(g.renderer, PATH_SIGN_GLB, &rep);
    g.lootGlb      = RenderLoadGLB(g.renderer, PATH_LOOT_GLB, &rep);
    g.hpGlb        = RenderLoadGLB(g.renderer, PATH_HP_GLB, &rep);
    g.acGlb        = RenderLoadGLB(g.renderer, PATH_AC_GLB, &rep);
    g.antennaGlb   = RenderLoadGLB(g.renderer, PATH_ANTENNA_GLB, &rep);

    SetupWeapons(&g);
    SetupMaterialsAndLights(&g);
    ResetMatch(&g);

    int rc = 0;
    if (testMode) {
        rc = RunSmokeTest(&g);
    } else if (shotPath) {
        if (bossShot) { SpawnWave(&g, 4); SwitchWeapon(&g, WEP_SHOTGUN); }
        for (int i = 0; i < 35; i++) UpdateGame(&g, 1.0f / 60.0f);
        RenderFrame(&g, NULL);
        FireWeapon(&g);
        RenderFrame(&g, shotPath);
        printf("Captured IRONCORE 2.0 screenshot to %s\n", shotPath);
    } else {
        g.cursorLocked = true; DisableCursor();
        while (!WindowShouldClose()) { UpdateGame(&g, GetFrameTime()); RenderFrame(&g, NULL); }
        EnableCursor();
    }

    Cleanup(&g);
    CloseWindow();
    return rc;
}
