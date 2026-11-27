// =============================================================================
//  enemy.c : bestiaire et IA.
//    Squelette  : fonce sur le joueur (champ de flux)
//    Archer     : garde ses distances, vise, tire (flèches déviables)
//    Chauve-souris : vol erratique + piqués
//    Slime      : avance par bonds, se divise à la mort
//    Brute      : charge télégraphiée, s'assomme contre les murs
//    Nécromancien : orbes à tête chercheuse, invocations, téléportation
//    Roi Squelette (boss) : 2 phases, anneaux d'os, charges, spirales
// =============================================================================
#include "game.h"
#include <math.h>
#include <string.h>

typedef struct { int hp; float speed; float radius; int damage; } EnemyStats;

static const EnemyStats STATS[E_TYPE_COUNT] = {
    [E_SKELETON]    = { 4,  62, 10, 1 },
    [E_ARCHER]      = { 3,  52, 10, 1 },
    [E_BAT]         = { 2, 100,  8, 1 },
    [E_SLIME]       = { 6,   0, 12, 1 },
    [E_SLIME_SMALL] = { 2,   0,  7, 1 },
    [E_BRUTE]       = { 16, 42, 14, 2 },
    [E_MAGE]        = { 7,  55, 10, 1 },
    [E_BOSS]        = { 150, 58, 24, 2 },
};

const char *EnemyName(EnemyType t)
{
    switch (t)
    {
        case E_SKELETON: return "Squelette";
        case E_ARCHER: return "Archer";
        case E_BAT: return "Chauve-souris";
        case E_SLIME: case E_SLIME_SMALL: return "Slime";
        case E_BRUTE: return "Brute";
        case E_MAGE: return "Necromancien";
        case E_BOSS: return "Roi Squelette";
        default: return "?";
    }
}

void EnemiesClear(void)
{
    memset(G.enemies, 0, sizeof(G.enemies));
    G.bossIndex = -1;
}

int EnemySpawn(EnemyType type, Vector2 pos, int roomId, bool elite)
{
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &G.enemies[i];
        if (e->active) continue;
        memset(e, 0, sizeof(*e));
        const EnemyStats *s = &STATS[type];
        float diff = GameDifficulty();
        e->active = true;
        e->type = type;
        e->pos = pos;
        e->roomId = roomId;
        e->elite = elite;
        e->radius = s->radius;
        e->speed = s->speed * (1.0f + (diff - 1.0f) * 0.15f);
        e->maxHp = (int)ceilf(s->hp * diff);
        e->damage = s->damage + (G.floor >= 4 ? 1 : 0) + (G.floor >= 9 ? 1 : 0);
        if (type == E_BOSS) e->maxHp = 300 + 160 * (G.floor / BOSS_EVERY - 1);
        if (elite)
        {
            e->maxHp *= 3;
            e->radius *= 1.25f;
            e->damage += 1;
            e->speed *= 1.1f;
        }
        e->hp = e->maxHp;
        e->spawnT = 0.5f;
        e->timer = RandF(0.5f, 2.0f);
        e->summoner = -1;
        e->lastSwing = -1;
        e->lastDash = -1;
        e->phase = 1;
        e->lastAttack = -1;
        e->anim = RandF(0, 10);
        if (type == E_BOSS) G.bossIndex = i;
        return i;
    }
    return -1;
}

int EnemiesAliveInRoom(int roomId)
{
    int n = 0;
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (G.enemies[i].active && G.enemies[i].roomId == roomId) n++;
    return n;
}

static Color EnemyBloodColor(EnemyType t)
{
    switch (t)
    {
        case E_SLIME: case E_SLIME_SMALL: return (Color){ 90, 220, 90, 255 };
        case E_BAT: return (Color){ 120, 40, 120, 255 };
        case E_MAGE: return (Color){ 180, 110, 255, 255 };
        default: return (Color){ 235, 230, 215, 255 };
    }
}

// ----------------------------------------------------------------------------
// Dégâts
// ----------------------------------------------------------------------------
void EnemyDamage(int idx, int amount, Vector2 knockDir, float knockForce, bool crit)
{
    Enemy *e = &G.enemies[idx];
    if (!e->active || e->spawnT > 0) return;
    if (e->type == E_BOSS && e->state == 6)
    {
        FxText(e->pos, "IMMUNE", LIGHTGRAY, 14);
        return;
    }
    e->hp -= amount;
    e->flash = 0.12f;
    e->awake = true;
    float resist = (e->type == E_BOSS) ? 0.0f : (e->type == E_BRUTE ? 0.25f : 1.0f);
    if (e->elite) resist *= 0.5f;
    if (e->type == E_BRUTE && e->state == 2) resist = 0;   // inarrêtable en charge
    e->knock = Vector2Add(e->knock, Vector2Scale(knockDir, knockForce * resist));

    Color blood = EnemyBloodColor(e->type);
    FxBurst(e->pos, crit ? 12 : 7, crit ? 200 : 140, 0.4f, 3, blood, FX_SQUARE);
    FxText(Vector2Add(e->pos, (Vector2){ 0, -e->radius - 4 }), crit ? TextFormat("%d!", amount) : TextFormat("%d", amount),
           crit ? (Color){ 255, 220, 60, 255 } : WHITE, crit ? 22 : 16);
    PlaySfxAt(SFX_HIT, e->pos, 0.8f, 0.2f);
    FxHitstop(crit ? 0.07f : 0.035f);
    FxShake(crit ? 3.0f : 1.5f);

    if (e->hp <= 0)
    {
        e->active = false;
        FxBurst(e->pos, 22, 220, 0.7f, 4, blood, FX_SQUARE);
        FxBurst(e->pos, 6, 60, 0.8f, 8, (Color){ 60, 60, 70, 255 }, FX_SMOKE);
        FxSpawn(e->pos, (Vector2){ 0 }, 0.35f, e->radius * 3, (Color){ 255, 255, 255, 200 }, FX_RING);
        PlaySfxAt(SFX_ENEMY_DIE, e->pos, 0.8f, 0.15f);
        if (e->type == E_SLIME)
        {
            int n = e->elite ? 3 : 2;
            for (int k = 0; k < n; k++)
            {
                int s = EnemySpawn(E_SLIME_SMALL, Vector2Add(e->pos, (Vector2){ RandF(-8, 8), RandF(-8, 8) }), e->roomId, false);
                if (s >= 0)
                {
                    G.enemies[s].spawnT = 0;
                    G.enemies[s].awake = true;
                    G.enemies[s].vel = Vector2Scale(V2Dir(RandF(0, 360)), 160);
                }
            }
        }
        GameOnEnemyKilled(idx);
    }
}

// ----------------------------------------------------------------------------
// Helpers IA
// ----------------------------------------------------------------------------
static Vector2 ChaseDir(Enemy *e)
{
    Vector2 to = Vector2Subtract(G.player.pos, e->pos);
    float d = Vector2Length(to);
    if (d < 1) return (Vector2){ 0 };
    if (d < 260 && WorldLOS(e->pos, G.player.pos)) return Vector2Scale(to, 1.0f / d);
    Vector2 f = WorldFlowDir(e->pos);
    if (Vector2Length(f) < 0.1f) return Vector2Scale(to, 1.0f / d);
    return f;
}

static void Shoot(Enemy *e, ProjType type, float angleDeg, float speed, int dmg)
{
    Projectile *p = ProjSpawn(type, false, e->pos, Vector2Scale(V2Dir(angleDeg), speed), dmg);
    (void)p;
}

static float AngleToPlayer(Enemy *e) { return V2Angle(Vector2Subtract(G.player.pos, e->pos)); }

static int CountSummons(int idx)
{
    int n = 0;
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (G.enemies[i].active && G.enemies[i].summoner == idx) n++;
    return n;
}

static void Summon(int idx, EnemyType type, int count)
{
    Enemy *e = &G.enemies[idx];
    for (int k = 0; k < count; k++)
    {
        Vector2 p = Vector2Add(e->pos, Vector2Scale(V2Dir(RandF(0, 360)), RandF(30, 60)));
        int tx = ToTile(p.x), ty = ToTile(p.y);
        if (WorldSolidAt(tx, ty) || (e->roomId >= 0 && !WorldInsideRoom(e->roomId, p, 12))) p = WorldRandomFloorInRoom(e->roomId >= 0 ? e->roomId : 0, 1);
        int s = EnemySpawn(type, p, e->roomId, false);
        if (s >= 0)
        {
            G.enemies[s].summoned = true;
            G.enemies[s].summoner = idx;
            G.enemies[s].awake = true;
            FxBurst(p, 14, 90, 0.5f, 3, (Color){ 170, 90, 255, 255 }, FX_CIRCLE);
        }
    }
}

// ----------------------------------------------------------------------------
// Comportements
// ----------------------------------------------------------------------------
static Vector2 UpdateSkeleton(Enemy *e, float dt)
{
    (void)dt;
    Vector2 d = ChaseDir(e);
    Vector2 perp = { -d.y, d.x };
    return Vector2Scale(Vector2Add(d, Vector2Scale(perp, sinf(e->anim * 3) * 0.25f)), e->speed);
}

static Vector2 UpdateArcher(Enemy *e, float dt)
{
    Vector2 to = Vector2Subtract(G.player.pos, e->pos);
    float d = Vector2Length(to);
    bool los = WorldLOS(e->pos, G.player.pos);
    Vector2 dir = d > 0.1f ? Vector2Scale(to, 1.0f / d) : (Vector2){ 1, 0 };
    if (e->state == 1)
    {
        e->stateTime -= dt;
        if (e->stateTime <= 0)
        {
            // vise légèrement en avance sur le joueur
            Vector2 lead = Vector2Add(G.player.pos, Vector2Scale(G.player.moveDir, G.player.speed * d / 260.0f * 0.5f));
            float ang = V2Angle(Vector2Subtract(lead, e->pos));
            Shoot(e, PR_ARROW, ang, 230, e->damage);
            if (e->elite) { Shoot(e, PR_ARROW, ang - 12, 230, e->damage); Shoot(e, PR_ARROW, ang + 12, 230, e->damage); }
            PlaySfxAt(SFX_SHOOT, e->pos, 0.7f, 0.1f);
            e->state = 0;
            e->timer = RandF(1.5f, 2.3f);
        }
        return (Vector2){ 0 };
    }
    e->timer -= dt;
    e->timer2 -= dt;
    if (e->timer2 <= 0) { e->timer2 = RandF(1.0f, 2.0f); e->sub = Chance(0.5f) ? 1 : -1; }
    if (e->timer <= 0 && los && d < 320)
    {
        e->state = 1;
        e->stateTime = 0.55f;
        return (Vector2){ 0 };
    }
    if (d < 95) return Vector2Scale(dir, -e->speed);
    if (d > 220 || !los) return Vector2Scale(ChaseDir(e), e->speed);
    Vector2 perp = { -dir.y * e->sub, dir.x * e->sub };
    return Vector2Scale(perp, e->speed * 0.6f);
}

static Vector2 UpdateBat(Enemy *e, float dt)
{
    Vector2 d = ChaseDir(e);
    if (e->state == 1)
    {
        e->stateTime -= dt;
        if (e->stateTime <= 0) { e->state = 0; e->timer = RandF(1.8f, 3.0f); }
        return Vector2Scale(e->dir, e->speed * 2.3f);
    }
    e->timer -= dt;
    if (e->timer <= 0 && Vector2Distance(e->pos, G.player.pos) < 170)
    {
        e->state = 1;
        e->stateTime = 0.35f;
        e->dir = d;
    }
    Vector2 perp = { -d.y, d.x };
    return Vector2Scale(Vector2Add(d, Vector2Scale(perp, sinf(e->anim * 7) * 1.1f)), e->speed);
}

static Vector2 UpdateSlime(Enemy *e, float dt)
{
    e->timer -= dt;
    if (e->timer <= 0)
    {
        float sp = (e->type == E_SLIME_SMALL) ? 200 : 165;
        e->vel = Vector2Scale(ChaseDir(e), sp);
        e->timer = RandF(0.8f, 1.3f) * (e->type == E_SLIME_SMALL ? 0.7f : 1.0f);
        e->stateTime = 0.35f;
    }
    e->stateTime = fmaxf(0, e->stateTime - dt);
    e->vel = Vector2Scale(e->vel, expf(-4.5f * dt));
    return e->vel;
}

static Vector2 UpdateBrute(Enemy *e, float dt)
{
    float d = Vector2Distance(e->pos, G.player.pos);
    switch (e->state)
    {
        case 0:
            e->timer -= dt;
            if (e->timer <= 0 && d < 180 && WorldLOS(e->pos, G.player.pos))
            {
                e->state = 1;
                e->stateTime = 0.7f;
                PlaySfxAt(SFX_ROAR, e->pos, 0.35f, 0.2f);
                return (Vector2){ 0 };
            }
            return Vector2Scale(ChaseDir(e), e->speed);
        case 1: // préparation (télégraphiée)
            e->stateTime -= dt;
            e->dir = Vector2Normalize(Vector2Subtract(G.player.pos, e->pos));
            if (e->stateTime <= 0) { e->state = 2; e->stateTime = 0.75f; e->hitWall = false; }
            return (Vector2){ 0 };
        case 2: // charge
            e->stateTime -= dt;
            if (Chance(dt * 30)) FxSpawnEx(e->pos, (Vector2){ RandF(-20, 20), RandF(-20, 0) }, 0.5f, 6, (Color){ 140, 130, 120, 255 }, FX_SMOKE, 3, 0);
            if (e->hitWall)
            {
                e->state = 3;
                e->stateTime = 1.1f;
                FxShake(6);
                PlaySfxAt(SFX_CRATE, e->pos, 1.0f, 0.1f);
                FxBurst(e->pos, 16, 160, 0.6f, 3, (Color){ 150, 140, 130, 255 }, FX_SQUARE);
                FxText(e->pos, "SONNE", (Color){ 255, 255, 140, 255 }, 14);
                return (Vector2){ 0 };
            }
            if (e->stateTime <= 0) { e->state = 0; e->timer = RandF(1.8f, 2.8f); }
            return Vector2Scale(e->dir, 290);
        case 3: // assommé
            e->stateTime -= dt;
            if (e->stateTime <= 0) { e->state = 0; e->timer = RandF(1.5f, 2.5f); }
            return (Vector2){ 0 };
    }
    return (Vector2){ 0 };
}

static Vector2 UpdateMage(int idx, Enemy *e, float dt)
{
    Vector2 to = Vector2Subtract(G.player.pos, e->pos);
    float d = Vector2Length(to);
    bool los = WorldLOS(e->pos, G.player.pos);
    Vector2 dir = d > 0.1f ? Vector2Scale(to, 1.0f / d) : (Vector2){ 1, 0 };
    e->timer2 -= dt;

    // téléportation défensive
    if (d < 70 && e->timer2 <= 0 && e->roomId >= 0)
    {
        e->timer2 = 4.0f;
        FxBurst(e->pos, 20, 120, 0.5f, 3, (Color){ 170, 90, 255, 255 }, FX_CIRCLE);
        for (int t = 0; t < 20; t++)
        {
            Vector2 p = WorldRandomFloorInRoom(e->roomId, 1);
            if (Vector2Distance(p, G.player.pos) > 130) { e->pos = p; break; }
        }
        FxBurst(e->pos, 20, 120, 0.5f, 3, (Color){ 170, 90, 255, 255 }, FX_CIRCLE);
        PlaySfxAt(SFX_TP, e->pos, 0.5f, 0.2f);
        return (Vector2){ 0 };
    }

    if (e->state == 1)
    {
        e->stateTime -= dt;
        if (e->stateTime <= 0)
        {
            if (e->sub == 1)
            {
                Summon(idx, Chance(0.3f) ? E_BAT : E_SKELETON, e->elite ? 3 : 2);
            }
            else
            {
                float a = AngleToPlayer(e);
                int n = e->elite ? 5 : 3;
                for (int k = 0; k < n; k++)
                {
                    Projectile *p = ProjSpawn(PR_ORB, false, e->pos, Vector2Scale(V2Dir(a + (k - (n - 1) / 2.0f) * 22), 115), e->damage);
                    if (p) { p->homing = true; p->life = 3.5f; }
                }
                PlaySfxAt(SFX_SHOOT, e->pos, 0.6f, 0.3f);
            }
            e->state = 0;
            e->timer = RandF(2.4f, 3.4f);
        }
        return (Vector2){ 0 };
    }
    e->timer -= dt;
    if (e->timer <= 0 && los)
    {
        e->state = 1;
        e->stateTime = 0.7f;
        e->sub = (CountSummons(idx) < 3 && Chance(0.4f)) ? 1 : 0;
        return (Vector2){ 0 };
    }
    if (d < 110) return Vector2Scale(dir, -e->speed);
    if (d > 210 || !los) return Vector2Scale(ChaseDir(e), e->speed);
    Vector2 perp = { -dir.y, dir.x };
    return Vector2Scale(perp, e->speed * 0.5f * sinf(e->anim));
}

// ----------------------------------------------------------------------------
// Boss
// ----------------------------------------------------------------------------
enum { B_CHASE = 0, B_RING, B_CHARGE, B_FAN, B_SUMMON, B_SPIRAL, B_PHASE, B_STUN };

static void BossPickAttack(Enemy *e)
{
    int options[8], n = 0;
    options[n++] = B_RING;
    options[n++] = B_CHARGE;
    options[n++] = B_FAN;
    if (e->phase == 2) { options[n++] = B_SPIRAL; options[n++] = B_SUMMON; options[n++] = B_CHARGE; }
    else if (Chance(0.25f)) options[n++] = B_SUMMON;
    int pick;
    do { pick = options[RandI(0, n - 1)]; } while (pick == e->lastAttack && n > 1);
    e->lastAttack = pick;
    e->state = pick;
    e->sub = 0;
    e->hitWall = false;
    switch (pick)
    {
        case B_RING:   e->stateTime = 0.7f; break;
        case B_CHARGE: e->stateTime = 0.85f; e->aux = 0; PlaySfxAt(SFX_ROAR, e->pos, 0.5f, 0.1f); break;
        case B_FAN:    e->stateTime = 0.5f; break;
        case B_SUMMON: e->stateTime = 1.0f; PlaySfx(SFX_ROAR, 0.8f, 0.05f); break;
        case B_SPIRAL: e->stateTime = 2.8f; e->aux = 0; e->timer2 = 0; break;
    }
}

static Vector2 UpdateBoss(int idx, Enemy *e, float dt)
{
    float spd = e->speed * (e->phase == 2 ? 1.25f : 1.0f);
    if (e->phase == 1 && e->hp <= e->maxHp / 2 && e->state != B_CHARGE)
    {
        e->phase = 2;
        e->state = B_PHASE;
        e->stateTime = 1.8f;
        PlaySfx(SFX_ROAR, 1.0f, 0);
        FxShake(12);
        GameBanner("LE ROI EST FURIEUX", "Phase 2");
        for (int k = 0; k < 32; k++) Shoot(e, PR_FIRE, k * 360.0f / 32, 150, e->damage);
    }
    switch (e->state)
    {
        case B_CHASE:
            e->stateTime -= dt;
            if (e->stateTime <= 0) BossPickAttack(e);
            return Vector2Scale(ChaseDir(e), spd);

        case B_RING:
            e->stateTime -= dt;
            if (e->stateTime <= 0)
            {
                int n = e->phase == 2 ? 24 : 16;
                float off = RandF(0, 360);
                for (int k = 0; k < n; k++) Shoot(e, PR_BONE, off + k * 360.0f / n, 140, e->damage);
                PlaySfxAt(SFX_SHOOT, e->pos, 1.0f, 0.1f);
                FxShake(3);
                e->sub++;
                if (e->sub < (e->phase == 2 ? 3 : 2)) e->stateTime = 0.55f;
                else { e->state = B_CHASE; e->stateTime = RandF(1.0f, 1.8f); }
            }
            return (Vector2){ 0 };

        case B_CHARGE:
            if (e->aux == 0)  // préparation
            {
                e->stateTime -= dt;
                e->dir = Vector2Normalize(Vector2Subtract(G.player.pos, e->pos));
                if (e->stateTime <= 0) { e->aux = 1; e->stateTime = 1.0f; e->hitWall = false; }
                return (Vector2){ 0 };
            }
            e->stateTime -= dt;
            if (Chance(dt * 40)) FxSpawnEx(e->pos, (Vector2){ RandF(-30, 30), RandF(-30, 0) }, 0.6f, 10, (Color){ 120, 100, 90, 255 }, FX_SMOKE, 3, 0);
            if (e->hitWall)
            {
                e->state = B_STUN;
                e->stateTime = 1.4f;
                FxShake(12);
                PlaySfx(SFX_BOOM, 0.6f, 0.1f);
                FxBurst(e->pos, 30, 220, 0.8f, 4, (Color){ 160, 140, 130, 255 }, FX_SQUARE);
                // débris qui tombent
                for (int k = 0; k < (e->phase == 2 ? 10 : 6); k++)
                    Shoot(e, PR_BONE, RandF(0, 360), RandF(80, 160), e->damage);
                return (Vector2){ 0 };
            }
            if (e->stateTime <= 0) { e->state = B_CHASE; e->stateTime = 1.0f; }
            return Vector2Scale(e->dir, e->phase == 2 ? 360 : 310);

        case B_STUN:
            e->stateTime -= dt;
            if (e->stateTime <= 0) { e->state = B_CHASE; e->stateTime = 0.8f; }
            return (Vector2){ 0 };

        case B_FAN:
            e->stateTime -= dt;
            if (e->stateTime <= 0)
            {
                float a = AngleToPlayer(e);
                int n = e->phase == 2 ? 7 : 5;
                for (int k = 0; k < n; k++) Shoot(e, PR_BONE, a + (k - (n - 1) / 2.0f) * 13, 210, e->damage);
                PlaySfxAt(SFX_SHOOT, e->pos, 1.0f, 0.1f);
                e->sub++;
                if (e->sub < 3) e->stateTime = 0.38f;
                else { e->state = B_CHASE; e->stateTime = RandF(1.0f, 1.6f); }
            }
            return Vector2Scale(ChaseDir(e), spd * 0.3f);

        case B_SUMMON:
            e->stateTime -= dt;
            if (e->stateTime <= 0)
            {
                if (CountSummons(idx) < 6)
                {
                    Summon(idx, E_SKELETON, e->phase == 2 ? 3 : 2);
                    Summon(idx, E_BAT, e->phase == 2 ? 2 : 1);
                    if (G.floor >= 10) Summon(idx, E_ARCHER, 1);
                }
                e->state = B_CHASE;
                e->stateTime = 1.2f;
            }
            return (Vector2){ 0 };

        case B_SPIRAL:
            e->stateTime -= dt;
            e->timer2 -= dt;
            e->aux += dt * 160;
            if (e->timer2 <= 0)
            {
                e->timer2 = 0.07f;
                for (int k = 0; k < 3; k++) Shoot(e, PR_FIRE, e->aux + k * 120, 130, e->damage);
            }
            if (e->stateTime <= 0) { e->state = B_CHASE; e->stateTime = 1.4f; }
            return (Vector2){ 0 };

        case B_PHASE:
            e->stateTime -= dt;
            if (Chance(dt * 20)) FxBurst(e->pos, 4, 200, 0.6f, 3, (Color){ 255, 80, 40, 255 }, FX_SPARK);
            if (e->stateTime <= 0)
            {
                Summon(idx, E_SKELETON, 3);
                e->state = B_CHASE;
                e->stateTime = 0.6f;
            }
            return (Vector2){ 0 };
    }
    return (Vector2){ 0 };
}

// ----------------------------------------------------------------------------
// Boucle principale des ennemis
// ----------------------------------------------------------------------------
static bool IsFlying(EnemyType t) { return t == E_BAT || t == E_BOSS; }

static void WakeCheck(Enemy *e)
{
    if (e->awake) return;
    World *w = &G.world;
    if (e->roomId >= 0)
    {
        Room *r = &w->rooms[e->roomId];
        if (r->locked) { e->awake = true; return; }
        if (r->noLock || r->type == ROOM_START || r->type == ROOM_TREASURE)
        {
            if (Vector2Distance(e->pos, G.player.pos) < 220 && WorldLOS(e->pos, G.player.pos)) e->awake = true;
        }
        return;
    }
    if (Vector2Distance(e->pos, G.player.pos) < 200 && WorldLOS(e->pos, G.player.pos)) e->awake = true;
}

void EnemiesUpdate(float dt)
{
    Player *pl = &G.player;
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &G.enemies[i];
        if (!e->active) continue;
        e->anim += dt;
        e->flash = fmaxf(0, e->flash - dt);
        if (e->spawnT > 0)
        {
            e->spawnT -= dt;
            if (Chance(dt * 30)) FxSpawnEx(Vector2Add(e->pos, (Vector2){ RandF(-8, 8), 8 }), (Vector2){ RandF(-20, 20), RandF(-40, -10) }, 0.4f, 3, (Color){ 120, 110, 100, 255 }, FX_SQUARE, 2, 60);
            continue;
        }

        WakeCheck(e);

        // recul
        if (Vector2LengthSqr(e->knock) > 1)
        {
            WorldMove(&e->pos, e->radius, Vector2Scale(e->knock, dt), IsFlying(e->type));
            e->knock = Vector2Scale(e->knock, expf(-12 * dt));
        }

        Vector2 want = { 0 };
        if (e->awake)
        {
            switch (e->type)
            {
                case E_SKELETON:    want = UpdateSkeleton(e, dt); break;
                case E_ARCHER:      want = UpdateArcher(e, dt); break;
                case E_BAT:         want = UpdateBat(e, dt); break;
                case E_SLIME:
                case E_SLIME_SMALL: want = UpdateSlime(e, dt); break;
                case E_BRUTE:       want = UpdateBrute(e, dt); break;
                case E_MAGE:        want = UpdateMage(i, e, dt); break;
                case E_BOSS:        want = UpdateBoss(i, e, dt); break;
                default: break;
            }
        }

        // sol
        int tx = ToTile(e->pos.x), ty = ToTile(e->pos.y);
        int tile = WorldTile(tx, ty);
        if (!IsFlying(e->type) && tile == T_WATER && !WorldIsLava()) want = Vector2Scale(want, 0.6f);

        bool hit = WorldMove(&e->pos, e->radius, Vector2Scale(want, dt), IsFlying(e->type));
        if (hit && Vector2Length(want) > 200) e->hitWall = true;

        // les ennemis restent dans leur salle tant qu'elle n'est pas nettoyée
        if (e->roomId >= 0)
        {
            Room *r = &G.world.rooms[e->roomId];
            float m = e->radius + 1;
            e->pos.x = Clamp(e->pos.x, r->x * TILE + m, (r->x + r->w) * TILE - m);
            e->pos.y = Clamp(e->pos.y, r->y * TILE + m, (r->y + r->h) * TILE - m);
        }

        if (fabsf(G.player.pos.x - e->pos.x) > 2) e->faceLeft = G.player.pos.x < e->pos.x;

        // pièges
        e->hazardCd -= dt;
        if (!IsFlying(e->type) && e->hazardCd <= 0)
        {
            if (tile == T_SPIKES && WorldSpikesUp(tx, ty)) { e->hazardCd = 0.8f; EnemyDamage(i, 2, (Vector2){ 0, -1 }, 60, false); }
            else if (tile == T_WATER && WorldIsLava()) { e->hazardCd = 0.6f; EnemyDamage(i, 1, (Vector2){ 0 }, 0, false); }
            if (!e->active) continue;
        }

        // contact avec le joueur
        if (e->awake && pl->hp > 0)
        {
            float d = Vector2Distance(e->pos, pl->pos);
            if (d < e->radius + pl->radius - 2)
            {
                bool couldHit = pl->invuln <= 0 && pl->dashT <= 0;
                PlayerDamage(e->damage, e->pos);
                if (couldHit && pl->thorns > 0 && e->active)
                    EnemyDamage(i, pl->thorns, Vector2Normalize(Vector2Subtract(e->pos, pl->pos)), 200, false);
            }
        }
    }

    // séparation : les ennemis ne se superposent pas
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *a = &G.enemies[i];
        if (!a->active || !a->awake) continue;
        for (int j = i + 1; j < MAX_ENEMIES; j++)
        {
            Enemy *b = &G.enemies[j];
            if (!b->active || !b->awake) continue;
            Vector2 d = Vector2Subtract(b->pos, a->pos);
            float min = a->radius + b->radius;
            float l2 = Vector2LengthSqr(d);
            if (l2 >= min * min || l2 < 0.0001f) continue;
            float l = sqrtf(l2);
            Vector2 push = Vector2Scale(d, (min - l) / l * 0.5f);
            float wa = (a->type == E_BOSS) ? 0.0f : 1.0f, wb = (b->type == E_BOSS) ? 0.0f : 1.0f;
            WorldMove(&a->pos, a->radius, Vector2Scale(push, -wa), false);
            WorldMove(&b->pos, b->radius, Vector2Scale(push, wb), false);
        }
    }
}

// ----------------------------------------------------------------------------
// Rendu
// ----------------------------------------------------------------------------
static void DrawSkeletonSprite(Enemy *e, float scale, Color tint, float bob)
{
    float s = 32 * scale;
    Rectangle src = { 0, 0, e->faceLeft ? -32.0f : 32.0f, 32 };
    float rise = 1.0f;
    if (e->spawnT > 0) rise = 1.0f - e->spawnT / 0.5f;
    Rectangle dst = { e->pos.x - s / 2, e->pos.y - s * 0.7f + bob + (1 - rise) * s * 0.5f, s, s * rise };
    DrawTexturePro(A.skeleton, src, dst, (Vector2){ 0 }, 0, Fade2(tint, rise));
    if (e->flash > 0)
    {
        float k = e->flash / 0.12f * (e->type == E_BOSS ? 0.45f : 1.0f);
        BeginBlendMode(BLEND_ADDITIVE);
        DrawTexturePro(A.skeleton, src, dst, (Vector2){ 0 }, 0, Fade2(WHITE, k));
        if (e->type != E_BOSS) DrawTexturePro(A.skeleton, src, dst, (Vector2){ 0 }, 0, Fade2(WHITE, k));
        EndBlendMode();
    }
}

static void DrawBat(Enemy *e)
{
    float flap = sinf(e->anim * 22);
    Vector2 c = { e->pos.x, e->pos.y - 10 + sinf(e->anim * 4) * 2 };
    Color body = e->flash > 0 ? WHITE : (Color){ 70, 40, 90, 255 };
    Color wing = e->flash > 0 ? WHITE : (Color){ 100, 60, 130, 255 };
    float wy = flap * 6;
    float sc = e->radius / 8.0f;
    DrawTriangle((Vector2){ c.x - 2 * sc, c.y }, (Vector2){ c.x - 13 * sc, c.y - 4 * sc + wy }, (Vector2){ c.x - 8 * sc, c.y + 4 * sc }, wing);
    DrawTriangle((Vector2){ c.x + 2 * sc, c.y }, (Vector2){ c.x + 8 * sc, c.y + 4 * sc }, (Vector2){ c.x + 13 * sc, c.y - 4 * sc + wy }, wing);
    DrawCircleV(c, 5 * sc, body);
    DrawTriangle((Vector2){ c.x - 4 * sc, c.y - 3 * sc }, (Vector2){ c.x - 2 * sc, c.y - 3 * sc }, (Vector2){ c.x - 4 * sc, c.y - 8 * sc }, body);
    DrawTriangle((Vector2){ c.x + 2 * sc, c.y - 3 * sc }, (Vector2){ c.x + 4 * sc, c.y - 3 * sc }, (Vector2){ c.x + 4 * sc, c.y - 8 * sc }, body);
    DrawRectangle((int)(c.x - 3 * sc), (int)(c.y - 1), 2, 2, RED);
    DrawRectangle((int)(c.x + 1 * sc), (int)(c.y - 1), 2, 2, RED);
}

static void DrawSlime(Enemy *e)
{
    float squash = (e->stateTime > 0) ? 0.25f * sinf(e->stateTime / 0.35f * PI) : 0.06f * sinf(e->anim * 5);
    float rw = e->radius * (1.0f + squash * 0.6f), rh = e->radius * (0.85f - squash);
    float lift = (e->stateTime > 0) ? sinf(e->stateTime / 0.35f * PI) * 6 : 0;
    Color c = e->flash > 0 ? WHITE : (Color){ 90, 210, 100, 220 };
    if (e->elite) c = e->flash > 0 ? WHITE : (Color){ 230, 200, 70, 230 };
    DrawEllipse((int)e->pos.x, (int)(e->pos.y - rh * 0.6f - lift), rw, rh, c);
    DrawEllipse((int)(e->pos.x - rw * 0.35f), (int)(e->pos.y - rh * 1.0f - lift), rw * 0.25f, rh * 0.2f, Fade2(WHITE, 0.6f));
    int ex = e->faceLeft ? -1 : 1;
    DrawRectangle((int)(e->pos.x + ex * rw * 0.2f - 3), (int)(e->pos.y - rh * 0.8f - lift), 2, 3, (Color){ 20, 40, 20, 255 });
    DrawRectangle((int)(e->pos.x + ex * rw * 0.2f + 2), (int)(e->pos.y - rh * 0.8f - lift), 2, 3, (Color){ 20, 40, 20, 255 });
}

static void DrawBossExtras(Enemy *e, float scale)
{
    float top = e->pos.y - 32 * scale * 0.7f;
    float cx = e->pos.x;
    // couronne
    Color gold = (Color){ 255, 200, 50, 255 };
    float w = 26, h = 10;
    float y = top + 6;
    DrawRectangle((int)(cx - w / 2), (int)(y), (int)w, 6, gold);
    for (int k = 0; k < 3; k++)
    {
        float x = cx - w / 2 + k * (w / 2);
        DrawTriangle((Vector2){ x - 4, y }, (Vector2){ x + 4, y }, (Vector2){ x, y - h }, gold);
    }
    DrawCircle((int)cx, (int)(y + 3), 2, RED);
    // yeux brillants
    BeginBlendMode(BLEND_ADDITIVE);
    float p = 0.6f + 0.4f * sinf(G.time * 6);
    DrawCircleGradient((int)(cx - 8), (int)(top + 34), 10, Fade2((Color){ 255, 40, 20, 255 }, p), (Color){ 0, 0, 0, 0 });
    DrawCircleGradient((int)(cx + 8), (int)(top + 34), 10, Fade2((Color){ 255, 40, 20, 255 }, p), (Color){ 0, 0, 0, 0 });
    EndBlendMode();
}

static void DrawTelegraph(Enemy *e)
{
    // lignes d'avertissement avant les attaques
    if (e->type == E_ARCHER && e->state == 1)
    {
        float k = 1.0f - e->stateTime / 0.55f;
        DrawLineEx(e->pos, Vector2Add(e->pos, Vector2Scale(Vector2Normalize(Vector2Subtract(G.player.pos, e->pos)), 300)), 1, Fade2(RED, 0.15f + 0.4f * k));
    }
    if ((e->type == E_BRUTE && e->state == 1) || (e->type == E_BOSS && e->state == B_CHARGE && e->aux == 0))
    {
        float len = e->type == E_BOSS ? 320 : 220;
        Vector2 end = Vector2Add(e->pos, Vector2Scale(e->dir, len));
        float wdt = e->radius * 2;
        float a = 0.25f + 0.25f * sinf(G.time * 30);
        DrawLineEx(e->pos, end, wdt, Fade2((Color){ 255, 40, 40, 255 }, a));
    }
    if (e->type == E_BOSS && (e->state == B_RING || e->state == B_SUMMON) && e->sub == 0)
    {
        float k = 1.0f - e->stateTime / 0.7f;
        DrawRing(e->pos, e->radius + 30 * k, e->radius + 30 * k + 3, 0, 360, 36, Fade2((Color){ 255, 80, 40, 255 }, k));
    }
}

void EnemiesDraw(int layer)
{
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &G.enemies[i];
        if (!e->active) continue;
        if (layer >= 0 && (e->pos.y > G.player.pos.y) != (layer == 1)) continue;
        if (!WorldVisibleAt(e->pos) && e->type != E_BOSS) continue;
        if (e->type == E_BOSS && !G.world.visible[ToTile(e->pos.y)][ToTile(e->pos.x)]) continue;

        DrawTelegraph(e);

        float shadowR = e->radius * (IsFlying(e->type) && e->type != E_BOSS ? 0.6f : 1.0f);
        DrawEllipse((int)e->pos.x, (int)(e->pos.y + e->radius * 0.6f), shadowR, shadowR * 0.4f, (Color){ 0, 0, 0, 90 });

        // aura des élites
        if (e->elite)
        {
            float p = 0.5f + 0.5f * sinf(G.time * 5);
            BeginBlendMode(BLEND_ADDITIVE);
            DrawCircleGradient((int)e->pos.x, (int)e->pos.y - 4, e->radius * 2.2f, Fade2((Color){ 255, 200, 60, 255 }, 0.25f + 0.2f * p), (Color){ 0, 0, 0, 0 });
            EndBlendMode();
        }

        float bob = (e->awake ? -fabsf(sinf(e->anim * 8)) * 1.5f : 0);
        switch (e->type)
        {
            case E_SKELETON:
                DrawSkeletonSprite(e, e->radius / 10.0f, e->elite ? (Color){ 255, 225, 140, 255 } : WHITE, bob);
                break;
            case E_ARCHER:
            {
                DrawSkeletonSprite(e, e->radius / 10.0f, e->elite ? (Color){ 255, 225, 140, 255 } : (Color){ 170, 225, 170, 255 }, bob);
                float a = AngleToPlayer(e);
                Vector2 c = Vector2Add(e->pos, Vector2Scale(V2Dir(a), 9));
                DrawRing(c, 7, 8.5f, a - 70, a + 70, 10, (Color){ 140, 90, 40, 255 });
                if (e->state == 1) DrawLineEx(e->pos, Vector2Add(e->pos, Vector2Scale(V2Dir(a), 14)), 1.5f, (Color){ 230, 230, 230, 255 });
                break;
            }
            case E_BAT: DrawBat(e); break;
            case E_SLIME:
            case E_SLIME_SMALL: DrawSlime(e); break;
            case E_BRUTE:
            {
                Color tint = (Color){ 235, 160, 150, 255 };
                if (e->elite) tint = (Color){ 255, 215, 120, 255 };
                if (e->state == 1 && fmodf(G.time, 0.12f) < 0.06f) tint = RED;
                if (e->state == 3) tint = (Color){ 180, 180, 220, 255 };
                float sh = (e->state == 1) ? RandF(-1.5f, 1.5f) : 0;
                Vector2 save = e->pos;
                e->pos.x += sh;
                DrawSkeletonSprite(e, e->radius / 9.0f, tint, bob);
                e->pos = save;
                // casque
                float s = 32 * e->radius / 9.0f;
                DrawRectangle((int)(e->pos.x - s * 0.28f), (int)(e->pos.y - s * 0.68f), (int)(s * 0.56f), (int)(s * 0.14f), (Color){ 110, 110, 125, 255 });
                if (e->state == 3)
                    for (int k = 0; k < 3; k++)
                    {
                        Vector2 st = Vector2Add(e->pos, (Vector2){ cosf(G.time * 6 + k * 2.1f) * 12, -s * 0.75f + sinf(G.time * 6 + k * 2.1f) * 3 });
                        DrawPoly(st, 4, 3, G.time * 200, YELLOW);
                    }
                break;
            }
            case E_MAGE:
            {
                Color tint = e->elite ? (Color){ 255, 215, 140, 255 } : (Color){ 200, 150, 255, 255 };
                DrawSkeletonSprite(e, e->radius / 10.0f, tint, bob);
                // capuche
                float top = e->pos.y - 32 * 0.7f + bob;
                DrawTriangle((Vector2){ e->pos.x - 11, top + 9 }, (Vector2){ e->pos.x + 11, top + 9 }, (Vector2){ e->pos.x, top - 7 }, (Color){ 80, 40, 120, 255 });
                // bâton
                float side = e->faceLeft ? -1.0f : 1.0f;
                Vector2 sb = { e->pos.x + side * 12, e->pos.y + 8 }, st = { e->pos.x + side * 12, e->pos.y - 18 };
                DrawLineEx(sb, st, 2, (Color){ 110, 80, 50, 255 });
                float glow = e->state == 1 ? 1.0f - e->stateTime / 0.7f : 0.3f;
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)st.x, (int)st.y, 6 + 10 * glow, (Color){ 180, 100, 255, (unsigned char)(150 + 100 * glow) }, (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawCircleV(st, 3, (Color){ 230, 200, 255, 255 });
                break;
            }
            case E_BOSS:
            {
                float scale = e->radius / 8.0f;
                Color tint = WHITE;
                if (e->phase == 2) tint = ColorLerp(WHITE, (Color){ 255, 90, 70, 255 }, 0.5f + 0.5f * sinf(G.time * 4));
                if (e->state == B_STUN) tint = (Color){ 170, 170, 230, 255 };
                // cape
                float top = e->pos.y - 32 * scale * 0.7f;
                DrawTriangle((Vector2){ e->pos.x - 30, top + 40 }, (Vector2){ e->pos.x - 42, e->pos.y + 22 }, (Vector2){ e->pos.x + 42, e->pos.y + 22 }, (Color){ 110, 10, 20, 255 });
                DrawTriangle((Vector2){ e->pos.x - 30, top + 40 }, (Vector2){ e->pos.x + 42, e->pos.y + 22 }, (Vector2){ e->pos.x + 30, top + 40 }, (Color){ 110, 10, 20, 255 });
                DrawSkeletonSprite(e, scale, tint, bob * 2);
                DrawBossExtras(e, scale);
                break;
            }
            default: break;
        }

        // sommeil
        if (!e->awake && e->spawnT <= 0 && e->type != E_BAT)
        {
            float t = fmodf(e->anim, 2.0f);
            DrawText("z", (int)(e->pos.x + 8 + t * 4), (int)(e->pos.y - 26 - t * 8), 10, Fade2(WHITE, 1.0f - t / 2.0f));
        }

        // barre de vie
        if (e->type != E_BOSS && e->hp < e->maxHp)
        {
            float w = e->radius * 2.4f;
            float k = (float)e->hp / e->maxHp;
            float y = e->pos.y - e->radius * 2.4f - 6;
            if (e->type == E_BAT || e->type == E_SLIME || e->type == E_SLIME_SMALL) y = e->pos.y - e->radius * 2 - 8;
            DrawRectangle((int)(e->pos.x - w / 2), (int)y, (int)w, 3, (Color){ 0, 0, 0, 180 });
            DrawRectangle((int)(e->pos.x - w / 2), (int)y, (int)(w * k), 3, e->elite ? GOLD : (Color){ 220, 50, 50, 255 });
        }
    }
}
