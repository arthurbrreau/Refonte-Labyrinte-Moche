// =============================================================================
//  combat.c : projectiles (flèches, os, orbes, ondes), bombes, explosions,
//             objets destructibles.
// =============================================================================
#include "game.h"
#include <math.h>
#include <string.h>

void CombatClear(void)
{
    memset(G.proj, 0, sizeof(G.proj));
    memset(G.bombs, 0, sizeof(G.bombs));
}

Projectile *ProjSpawn(ProjType type, bool fromPlayer, Vector2 pos, Vector2 vel, int damage)
{
    for (int i = 0; i < MAX_PROJECTILES; i++)
    {
        Projectile *p = &G.proj[i];
        if (p->active) continue;
        memset(p, 0, sizeof(*p));
        p->active = true;
        p->type = type;
        p->fromPlayer = fromPlayer;
        p->pos = pos;
        p->vel = vel;
        p->damage = damage;
        p->life = 3.0f;
        switch (type)
        {
            case PR_ARROW: p->radius = 3; break;
            case PR_BONE:  p->radius = 4; p->spin = RandF(-720, 720); break;
            case PR_ORB:   p->radius = 5; break;
            case PR_BEAM:  p->radius = 8; break;
            case PR_FIRE:  p->radius = 5; break;
        }
        return p;
    }
    return NULL;
}

void BreakTile(int tx, int ty)
{
    int t = WorldTile(tx, ty);
    if (t != T_CRATE && t != T_POT) return;
    WorldSetTile(tx, ty, T_FLOOR);
    Vector2 c = TileCenter(tx, ty);
    Color col = (t == T_CRATE) ? (Color){ 140, 95, 55, 255 } : (Color){ 176, 96, 58, 255 };
    FxBurst(c, 14, 150, 0.6f, 4, col, FX_SQUARE);
    FxBurst(c, 4, 40, 0.6f, 7, (Color){ 120, 110, 100, 255 }, FX_SMOKE);
    PlaySfxAt(SFX_CRATE, c, 1.0f, 0.15f);
    if (Chance(t == T_POT ? 0.45f : 0.35f)) DropLoot(c, 0.4f);
}

void ProjUpdate(float dt)
{
    Player *pl = &G.player;
    for (int i = 0; i < MAX_PROJECTILES; i++)
    {
        Projectile *p = &G.proj[i];
        if (!p->active) continue;
        p->life -= dt;
        if (p->life <= 0) { p->active = false; continue; }

        if (p->homing && !p->fromPlayer)
        {
            Vector2 want = Vector2Normalize(Vector2Subtract(pl->pos, p->pos));
            float sp = Vector2Length(p->vel);
            Vector2 cur = Vector2Scale(p->vel, 1.0f / sp);
            cur = Vector2Normalize(Vector2Lerp(cur, want, fminf(1.0f, dt * 1.8f)));
            p->vel = Vector2Scale(cur, sp);
        }
        p->angle += p->spin * dt;
        p->pos = Vector2Add(p->pos, Vector2Scale(p->vel, dt));

        // traînées
        if (p->type == PR_ORB || p->type == PR_FIRE)
        {
            Color c = p->type == PR_ORB ? (Color){ 170, 90, 255, 255 } : (Color){ 255, 120, 30, 255 };
            if (p->fromPlayer) c = (Color){ 140, 220, 255, 255 };
            Particle *pa = FxSpawnEx(p->pos, (Vector2){ RandF(-10, 10), RandF(-10, 10) }, 0.3f, 3, c, FX_CIRCLE, 2, 0);
            pa->additive = true;
        }
        else if (p->type == PR_BEAM && Chance(0.5f))
        {
            Particle *pa = FxSpawnEx(p->pos, (Vector2){ 0 }, 0.2f, 2, (Color){ 140, 230, 255, 255 }, FX_SQUARE, 0, 0);
            pa->additive = true;
        }

        // murs
        int tx = ToTile(p->pos.x), ty = ToTile(p->pos.y);
        int t = WorldTile(tx, ty);
        if (TileIsSolid(t))
        {
            if (p->fromPlayer && (t == T_CRATE || t == T_POT)) BreakTile(tx, ty);
            FxBurst(p->pos, 6, 80, 0.3f, 2, (Color){ 200, 200, 200, 255 }, FX_SQUARE);
            p->active = false;
            continue;
        }

        if (p->fromPlayer)
        {
            for (int k = 0; k < MAX_ENEMIES && p->active; k++)
            {
                Enemy *e = &G.enemies[k];
                if (!e->active || e->spawnT > 0) continue;
                if (Vector2Distance(e->pos, p->pos) > e->radius + p->radius) continue;
                bool already = false;
                for (int h = 0; h < p->hitCount; h++) if (p->hits[h] == k) already = true;
                if (already) continue;
                if (p->hitCount < MAX_PROJ_HITS) p->hits[p->hitCount++] = k;
                bool crit = Chance(pl->crit);
                EnemyDamage(k, p->damage * (crit ? 2 : 1), Vector2Normalize(p->vel), 160, crit);
                p->pierce--;
                if (p->pierce < 0) p->active = false;
            }
        }
        else if (pl->hp > 0)
        {
            if (Vector2Distance(pl->pos, p->pos) < pl->radius + p->radius - 1)
            {
                if (pl->invuln <= 0 && pl->dashT <= 0)
                {
                    PlayerDamage(p->damage, p->pos);
                    p->active = false;
                }
            }
        }
    }
}

static void DrawBone(Vector2 pos, float ang, float len, Color c)
{
    Vector2 d = Vector2Scale(V2Dir(ang), len / 2);
    Vector2 a = Vector2Subtract(pos, d), b = Vector2Add(pos, d);
    DrawLineEx(a, b, 2.5f, c);
    DrawCircleV(a, 2.2f, c);
    DrawCircleV(b, 2.2f, c);
}

void ProjDraw(void)
{
    for (int i = 0; i < MAX_PROJECTILES; i++)
    {
        Projectile *p = &G.proj[i];
        if (!p->active) continue;
        if (!p->fromPlayer && !WorldVisibleAt(p->pos) && WorldLightAt(p->pos) < 0.05f) continue;
        float ang = V2Angle(p->vel);
        switch (p->type)
        {
            case PR_ARROW:
            {
                Vector2 d = V2Dir(ang);
                Vector2 tail = Vector2Subtract(p->pos, Vector2Scale(d, 10));
                Color shaft = p->fromPlayer ? (Color){ 150, 220, 255, 255 } : (Color){ 170, 120, 70, 255 };
                DrawLineEx(tail, p->pos, 2, shaft);
                DrawCircleV(p->pos, 2, (Color){ 220, 220, 230, 255 });
                DrawLineEx(tail, Vector2Add(tail, Vector2Scale(V2Dir(ang + 150), 4)), 1.5f, WHITE);
                DrawLineEx(tail, Vector2Add(tail, Vector2Scale(V2Dir(ang - 150), 4)), 1.5f, WHITE);
                break;
            }
            case PR_BONE:
                DrawBone(p->pos, p->angle, 10, p->fromPlayer ? (Color){ 150, 220, 255, 255 } : (Color){ 240, 235, 215, 255 });
                break;
            case PR_ORB:
            {
                Color c = p->fromPlayer ? (Color){ 140, 220, 255, 255 } : (Color){ 180, 100, 255, 255 };
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)p->pos.x, (int)p->pos.y, 12, Fade2(c, 0.6f), (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawCircleV(p->pos, 4, (Color){ 240, 220, 255, 255 });
                break;
            }
            case PR_FIRE:
            {
                Color c = p->fromPlayer ? (Color){ 140, 220, 255, 255 } : (Color){ 255, 120, 30, 255 };
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)p->pos.x, (int)p->pos.y, 11, Fade2(c, 0.7f), (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawCircleV(p->pos, 3.5f, (Color){ 255, 230, 150, 255 });
                break;
            }
            case PR_BEAM:
            {
                BeginBlendMode(BLEND_ADDITIVE);
                DrawRing(Vector2Subtract(p->pos, Vector2Scale(V2Dir(ang), 8)), 9, 13, ang - 60, ang + 60, 12, Fade2((Color){ 140, 230, 255, 255 }, fminf(1, p->life * 4)));
                EndBlendMode();
                break;
            }
        }
    }
}

// ----------------------------------------------------------------------------
// Bombes
// ----------------------------------------------------------------------------
void BombThrow(Vector2 pos, Vector2 vel)
{
    for (int i = 0; i < MAX_BOMBS; i++)
    {
        Bomb *b = &G.bombs[i];
        if (b->active) continue;
        b->active = true;
        b->pos = pos;
        b->vel = vel;
        b->fuse = 1.6f;
        PlaySfxAt(SFX_FUSE, pos, 1.0f, 0.1f);
        return;
    }
}

void Explosion(Vector2 pos, float radius, int damage, bool hurtsPlayer)
{
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &G.enemies[i];
        if (!e->active || e->spawnT > 0) continue;
        float d = Vector2Distance(e->pos, pos);
        if (d > radius + e->radius) continue;
        Vector2 dir = d > 0.1f ? Vector2Scale(Vector2Subtract(e->pos, pos), 1.0f / d) : (Vector2){ 0, -1 };
        EnemyDamage(i, damage, dir, 380, false);
    }
    if (hurtsPlayer && Vector2Distance(G.player.pos, pos) < radius + G.player.radius)
        PlayerDamage(2, pos);

    int r = (int)(radius / TILE) + 1;
    int cx = ToTile(pos.x), cy = ToTile(pos.y);
    for (int ty = cy - r; ty <= cy + r; ty++)
        for (int tx = cx - r; tx <= cx + r; tx++)
        {
            if (Vector2Distance(TileCenter(tx, ty), pos) > radius + 10) continue;
            int t = WorldTile(tx, ty);
            if (t == T_CRATE || t == T_POT) BreakTile(tx, ty);
            else if (t == T_CRACKED)
            {
                WorldSetTile(tx, ty, T_FLOOR);
                FxBurst(TileCenter(tx, ty), 30, 200, 0.8f, 4, (Color){ 130, 120, 140, 255 }, FX_SQUARE);
                GameMessage("Un passage secret !", (Color){ 255, 230, 120, 255 });
                PlaySfx(SFX_CHEST, 1.0f, 0);
            }
        }

    FxBurst(pos, 40, radius * 3.2f, 0.5f, 5, (Color){ 255, 170, 50, 255 }, FX_SQUARE);
    FxBurst(pos, 16, radius * 1.2f, 1.0f, 12, (Color){ 70, 60, 60, 255 }, FX_SMOKE);
    for (int k = 0; k < 18; k++)
    {
        float a = RandF(0, 2 * PI), s = RandF(40, radius * 3.5f);
        Particle *pa = FxSpawnEx(pos, (Vector2){ cosf(a) * s, sinf(a) * s }, RandF(0.2f, 0.5f), 3, (Color){ 255, 220, 120, 255 }, FX_SPARK, 4, 0);
        pa->additive = true;
    }
    FxSpawn(pos, (Vector2){ 0 }, 0.35f, radius * 1.1f, (Color){ 255, 230, 180, 255 }, FX_RING);
    Particle *flash = FxSpawnEx(pos, (Vector2){ 0 }, 0.18f, radius * 0.9f, (Color){ 255, 200, 120, 255 }, FX_CIRCLE, 0, 0);
    flash->additive = true;
    PlaySfxAt(SFX_BOOM, pos, 1.0f, 0.1f);
    FxShake(10);
    FxHitstop(0.05f);
}

void BombsUpdate(float dt)
{
    for (int i = 0; i < MAX_BOMBS; i++)
    {
        Bomb *b = &G.bombs[i];
        if (!b->active) continue;
        b->fuse -= dt;
        bool hit = WorldMove(&b->pos, 5, Vector2Scale(b->vel, dt), false);
        if (hit) b->vel = Vector2Scale(b->vel, -0.4f);
        b->vel = Vector2Scale(b->vel, expf(-5 * dt));
        if (Chance(dt * 40))
        {
            Particle *pa = FxSpawnEx(Vector2Add(b->pos, (Vector2){ 3, -8 }), (Vector2){ RandF(-30, 30), RandF(-50, -10) }, 0.3f, 1.5f, (Color){ 255, 200, 80, 255 }, FX_SQUARE, 2, 40);
            pa->additive = true;
        }
        if (b->fuse <= 0)
        {
            b->active = false;
            float pw = G.player.bombPower;
            Explosion(b->pos, 64 * pw, (int)(6 * pw) + G.player.damage / 2, true);
        }
    }
}

void BombsDraw(void)
{
    for (int i = 0; i < MAX_BOMBS; i++)
    {
        Bomb *b = &G.bombs[i];
        if (!b->active) continue;
        float pulse = (b->fuse < 0.6f) ? 1.0f + 0.15f * sinf(G.time * 50) : 1.0f;
        DrawEllipse((int)b->pos.x, (int)b->pos.y + 6, 7, 3, (Color){ 0, 0, 0, 90 });
        Color body = (fmodf(b->fuse, b->fuse < 0.6f ? 0.1f : 0.3f) < 0.05f) ? (Color){ 255, 80, 60, 255 } : (Color){ 40, 40, 50, 255 };
        DrawCircleV(b->pos, 7 * pulse, body);
        DrawCircleV(Vector2Add(b->pos, (Vector2){ -2, -2 }), 2, (Color){ 140, 140, 160, 255 });
        DrawLineEx(Vector2Add(b->pos, (Vector2){ 2, -6 }), Vector2Add(b->pos, (Vector2){ 5, -10 }), 2, (Color){ 160, 120, 80, 255 });
        // rayon d'explosion indicatif
        DrawCircleLinesV(b->pos, 64 * G.player.bombPower, Fade2((Color){ 255, 80, 60, 255 }, 0.25f * (1.6f - b->fuse)));
    }
}
