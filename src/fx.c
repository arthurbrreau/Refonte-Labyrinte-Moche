// =============================================================================
//  fx.c : particules, textes flottants, tremblement d'écran, hitstop
// =============================================================================
#include "game.h"
#include <string.h>
#include <math.h>

void FxClear(void)
{
    memset(G.particles, 0, sizeof(G.particles));
    memset(G.texts, 0, sizeof(G.texts));
    G.particleNext = 0;
}

Particle *FxSpawnEx(Vector2 pos, Vector2 vel, float life, float size, Color color, ParticleKind kind, float drag, float gravity)
{
    // tampon circulaire : on écrase la plus ancienne particule
    Particle *p = &G.particles[G.particleNext];
    G.particleNext = (G.particleNext + 1) % MAX_PARTICLES;
    p->pos = pos;
    p->vel = vel;
    p->life = p->maxLife = life;
    p->size = size;
    p->color = color;
    p->kind = kind;
    p->drag = drag;
    p->gravity = gravity;
    p->faceLeft = false;
    p->additive = false;
    return p;
}

void FxSpawn(Vector2 pos, Vector2 vel, float life, float size, Color color, ParticleKind kind)
{
    FxSpawnEx(pos, vel, life, size, color, kind, 3.0f, 0.0f);
}

void FxBurst(Vector2 pos, int count, float speed, float life, float size, Color color, ParticleKind kind)
{
    for (int i = 0; i < count; i++)
    {
        float a = RandF(0, 2 * PI);
        float s = RandF(speed * 0.3f, speed);
        FxSpawnEx(pos, (Vector2){ cosf(a) * s, sinf(a) * s }, RandF(life * 0.5f, life), RandF(size * 0.6f, size), color, kind, 4.0f, 0.0f);
    }
}

void FxText(Vector2 pos, const char *text, Color color, int size)
{
    for (int i = 0; i < MAX_TEXTS; i++)
    {
        FloatText *t = &G.texts[i];
        if (t->active) continue;
        t->active = true;
        t->pos = (Vector2){ pos.x + RandF(-6, 6), pos.y };
        t->life = t->maxLife = 0.9f;
        t->color = color;
        t->size = size;
        strncpy(t->text, text, sizeof(t->text) - 1);
        t->text[sizeof(t->text) - 1] = 0;
        return;
    }
}

void FxShake(float amount)
{
    G.shake = fminf(G.shake + amount, 14.0f);
}

void FxHitstop(float t)
{
    if (t > G.hitstop) G.hitstop = t;
}

void FxUpdate(float dt)
{
    for (int i = 0; i < MAX_PARTICLES; i++)
    {
        Particle *p = &G.particles[i];
        if (p->life <= 0) continue;
        p->life -= dt;
        p->vel.y += p->gravity * dt;
        float k = 1.0f / (1.0f + p->drag * dt);
        p->vel.x *= k;
        p->vel.y *= k;
        p->pos.x += p->vel.x * dt;
        p->pos.y += p->vel.y * dt;
    }
    for (int i = 0; i < MAX_TEXTS; i++)
    {
        FloatText *t = &G.texts[i];
        if (!t->active) continue;
        t->life -= dt;
        t->pos.y -= 28 * dt * (t->life / t->maxLife + 0.3f);
        if (t->life <= 0) t->active = false;
    }
    G.shake = fmaxf(0, G.shake - dt * 30.0f);
}

static void DrawParticle(Particle *p)
{
    float t = p->life / p->maxLife;
    Color c = Fade2(p->color, t);
    switch (p->kind)
    {
        case FX_SQUARE:
        {
            float s = p->size * (0.4f + 0.6f * t);
            DrawRectangleV((Vector2){ p->pos.x - s / 2, p->pos.y - s / 2 }, (Vector2){ s, s }, c);
            break;
        }
        case FX_CIRCLE:
            DrawCircleV(p->pos, p->size * (0.3f + 0.7f * t), c);
            break;
        case FX_SMOKE:
            DrawCircleV(p->pos, p->size * (1.6f - 0.6f * t), Fade2(p->color, t * 0.6f));
            break;
        case FX_SPARK:
        {
            Vector2 tail = Vector2Subtract(p->pos, Vector2Scale(p->vel, 0.04f));
            DrawLineEx(tail, p->pos, p->size, c);
            break;
        }
        case FX_RING:
        {
            float r = p->size * (1.0f - t) + 2;
            DrawRing(p->pos, r - 2.5f * t - 0.5f, r, 0, 360, 32, c);
            break;
        }
        case FX_GHOST:
        {
            Rectangle src = { 0, 0, p->faceLeft ? -32.0f : 32.0f, 32 };
            DrawTextureRec(A.gKnight, src, (Vector2){ p->pos.x - 16, p->pos.y - 22 }, Fade2(p->color, t * 0.5f));
            break;
        }
    }
}

void FxDraw(void)
{
    for (int i = 0; i < MAX_PARTICLES; i++)
    {
        Particle *p = &G.particles[i];
        if (p->life <= 0 || p->additive) continue;
        DrawParticle(p);
    }
}

void FxDrawGlow(void)
{
    BeginBlendMode(BLEND_ADDITIVE);
    for (int i = 0; i < MAX_PARTICLES; i++)
    {
        Particle *p = &G.particles[i];
        if (p->life <= 0 || !p->additive) continue;
        DrawParticle(p);
    }
    EndBlendMode();
}

// textes flottants : dessinés en coordonnées écran (net, hors rendu pixel)
void FxDrawTexts(void)
{
    for (int i = 0; i < MAX_TEXTS; i++)
    {
        FloatText *t = &G.texts[i];
        if (!t->active) continue;
        Vector2 s = WorldToScreen(t->pos);
        float a = fminf(1.0f, t->life / t->maxLife * 2.0f);
        float pop = 1.0f + 0.4f * fmaxf(0, (t->life - t->maxLife + 0.12f) / 0.12f);
        int size = (int)(t->size * G.screenScale * 0.5f * pop);
        if (size < 10) size = 10;
        int w = MeasureText(t->text, size);
        DrawText(t->text, (int)s.x - w / 2 + 2, (int)s.y + 2, size, Fade2(BLACK, a * 0.8f));
        DrawText(t->text, (int)s.x - w / 2, (int)s.y, size, Fade2(t->color, a));
    }
}
