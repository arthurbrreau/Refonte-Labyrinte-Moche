// =============================================================================
//  items.c : objets au sol (or, coeurs, potions, clés...), coffres, reliques,
//            boutique du marchand.
// =============================================================================
#include "game.h"
#include <math.h>
#include <string.h>

void PickupsClear(void)
{
    memset(G.pickups, 0, sizeof(G.pickups));
}

Pickup *PickupSpawn(PickupType type, Vector2 pos, int value)
{
    for (int i = 0; i < MAX_PICKUPS; i++)
    {
        Pickup *p = &G.pickups[i];
        if (p->active) continue;
        memset(p, 0, sizeof(*p));
        p->active = true;
        p->type = type;
        p->pos = pos;
        p->value = value;
        p->t = RandF(0, 10);
        return p;
    }
    return NULL;
}

void PickupBurst(PickupType type, Vector2 pos, int value)
{
    Pickup *p = PickupSpawn(type, pos, value);
    if (!p) return;
    float a = RandF(0, 2 * PI), s = RandF(40, 110);
    p->vel = (Vector2){ cosf(a) * s, sinf(a) * s };
    p->vz = RandF(90, 150);
    p->z = 1;
    p->noMagnet = 0.45f;
}

void DropLoot(Vector2 pos, float luck)
{
    float r = RandF(0, 1);
    if (r < 0.55f)
    {
        int n = RandI(1, 2 + (int)(luck * 3));
        for (int i = 0; i < n; i++) PickupBurst(PK_GOLD, pos, RandI(1, 2) + G.floor / 3);
    }
    else if (r < 0.55f + 0.12f * luck + 0.05f) PickupBurst(PK_HEART, pos, 2);
    else if (r < 0.80f) PickupBurst(PK_BOMB, pos, 1);
    else if (r < 0.84f) PickupBurst(PK_POTION, pos, 1);
}

const char *ShopName(ShopKind k)
{
    switch (k)
    {
        case SHOP_POTION:    return "Potion de soin";
        case SHOP_BOMBS:     return "3 bombes";
        case SHOP_HEAL:      return "Repas chaud (+2 coeurs)";
        case SHOP_CONTAINER: return "Coeur de cristal (+1 max)";
        case SHOP_SCROLL:    return "Parchemin (amelioration)";
        case SHOP_KEY:       return "Cle de l'etage";
        default:             return "?";
    }
}

// ----------------------------------------------------------------------------
// Ramassage
// ----------------------------------------------------------------------------
static bool IsCollectible(Pickup *p)
{
    Player *pl = &G.player;
    switch (p->type)
    {
        case PK_GOLD: case PK_XP: case PK_POTION: case PK_KEY: case PK_BOMB:
        case PK_BOOTS: case PK_LENS: case PK_HEART_CONTAINER: return true;
        case PK_HEART: return pl->hp < pl->maxHp;
        default: return false;
    }
}

static void Collect(Pickup *p)
{
    Player *pl = &G.player;
    p->active = false;
    switch (p->type)
    {
        case PK_GOLD:
        {
            int v = (int)ceilf(p->value * pl->goldMul);
            pl->gold += v;
            G.goldTotal += v;
            PlaySfx(SFX_COIN, 0.8f, 0.1f);
            FxText(p->pos, TextFormat("+%d", v), (Color){ 255, 220, 80, 255 }, 12);
            break;
        }
        case PK_XP:
            PlayerAddXP(p->value);
            PlaySfx(SFX_PICKUP, 0.35f, 0.3f);
            break;
        case PK_HEART:
            PlayerHeal(p->value);
            PlaySfx(SFX_HEAL, 1.0f, 0.05f);
            break;
        case PK_POTION:
            pl->potions++;
            PlaySfx(SFX_PICKUP, 1.0f, 0);
            FxText(p->pos, "+1 Potion", (Color){ 255, 120, 140, 255 }, 14);
            break;
        case PK_BOMB:
            pl->bombs += p->value;
            PlaySfx(SFX_PICKUP, 1.0f, 0);
            FxText(p->pos, TextFormat("+%d Bombe", p->value), LIGHTGRAY, 14);
            break;
        case PK_KEY:
            pl->keys++;
            PlaySfx(SFX_CHEST, 1.0f, 0);
            GameMessage("Cle de l'etage obtenue ! Trouve l'escalier.", (Color){ 255, 220, 100, 255 });
            FxBurst(p->pos, 24, 160, 0.7f, 3, (Color){ 255, 220, 100, 255 }, FX_SPARK);
            break;
        case PK_BOOTS:
            pl->speed *= 1.07f;
            PlaySfx(SFX_DASH, 1.0f, 0);
            FxText(p->pos, "Vitesse +", (Color){ 120, 170, 255, 255 }, 16);
            break;
        case PK_LENS:
            pl->vision += 1.0f;
            G.fovDirty = true;
            PlaySfx(SFX_VISION, 1.0f, 0);
            FxText(p->pos, "Vision +", (Color){ 255, 140, 170, 255 }, 16);
            break;
        case PK_HEART_CONTAINER:
            pl->maxHp += 2;
            pl->hp += 2;
            PlaySfx(SFX_HEAL, 1.0f, 0);
            FxText(p->pos, "Coeur max +1", (Color){ 255, 90, 110, 255 }, 16);
            break;
        default: break;
    }
}

void PickupsUpdate(float dt)
{
    Player *pl = &G.player;
    for (int i = 0; i < MAX_PICKUPS; i++)
    {
        Pickup *p = &G.pickups[i];
        if (!p->active) continue;
        p->t += dt;
        p->noMagnet = fmaxf(0, p->noMagnet - dt);

        // rebond
        if (p->z > 0 || p->vz > 0)
        {
            p->vz -= 500 * dt;
            p->z += p->vz * dt;
            if (p->z <= 0) { p->z = 0; p->vz = (p->vz < -60) ? -p->vz * 0.4f : 0; }
        }
        if (Vector2LengthSqr(p->vel) > 0.5f)
        {
            bool hit = WorldMove(&p->pos, 4, Vector2Scale(p->vel, dt), false);
            if (hit) p->vel = Vector2Scale(p->vel, -0.5f);
            p->vel = Vector2Scale(p->vel, expf(-4 * dt));
        }

        if (!IsCollectible(p) || p->noMagnet > 0 || pl->hp <= 0) continue;
        float d = Vector2Distance(p->pos, pl->pos);
        float mag = pl->magnet * (p->type == PK_XP ? 1.6f : 1.0f);
        if (d < mag)
        {
            Vector2 dir = Vector2Normalize(Vector2Subtract(pl->pos, p->pos));
            float sp = 260 * (1.0f - d / mag) + 80;
            p->pos = Vector2Add(p->pos, Vector2Scale(dir, sp * dt));
        }
        if (d < 12) Collect(p);
    }
}

// ----------------------------------------------------------------------------
// Interactions (coffres, reliques, boutique)
// ----------------------------------------------------------------------------
static Pickup *NearestInteractable(float maxDist)
{
    Pickup *best = NULL;
    float bd = maxDist;
    for (int i = 0; i < MAX_PICKUPS; i++)
    {
        Pickup *p = &G.pickups[i];
        if (!p->active) continue;
        bool inter = (p->type == PK_CHEST || p->type == PK_GOLD_CHEST || p->type == PK_ALTAR) ? !p->opened : (p->type == PK_RELIC || p->type == PK_SHOP);
        if (!inter) continue;
        float d = Vector2Distance(p->pos, G.player.pos);
        if (d < bd) { bd = d; best = p; }
    }
    return best;
}

static void OpenChest(Pickup *p)
{
    p->opened = true;
    PlaySfx(SFX_CHEST, 1.0f, 0);
    FxBurst(p->pos, 20, 140, 0.6f, 3, (Color){ 255, 220, 120, 255 }, FX_SPARK);
    int gold = RandI(3, 6) + G.floor;
    for (int k = 0; k < gold; k++) PickupBurst(PK_GOLD, p->pos, RandI(1, 3));
    if (p->type == PK_GOLD_CHEST)
    {
        PickupBurst(PK_HEART_CONTAINER, p->pos, 1);
        if (Chance(0.5f)) PickupBurst(PK_POTION, p->pos, 1);
        G.pendingLevelUps++;
        GameMessage("Tresor ancien ! Choisis une amelioration.", (Color){ 255, 220, 100, 255 });
        return;
    }
    if (Chance(0.5f)) PickupBurst(PK_HEART, p->pos, 2);
    if (Chance(0.35f)) PickupBurst(PK_BOMB, p->pos, 2);
    if (Chance(0.25f)) PickupBurst(PK_POTION, p->pos, 1);
    if (Chance(0.15f)) PickupBurst(Chance(0.5f) ? PK_BOOTS : PK_LENS, p->pos, 1);
}

static void Buy(Pickup *p)
{
    Player *pl = &G.player;
    if (pl->gold < p->price)
    {
        PlaySfx(SFX_DENY, 1.0f, 0);
        GameMessage(TextFormat("Pas assez d'or (%d/%d).", pl->gold, p->price), (Color){ 255, 120, 100, 255 });
        return;
    }
    pl->gold -= p->price;
    PlaySfx(SFX_BUY, 1.0f, 0);
    FxBurst(p->pos, 20, 120, 0.6f, 3, (Color){ 255, 220, 80, 255 }, FX_SPARK);
    switch (p->shopKind)
    {
        case SHOP_POTION:    pl->potions++; break;
        case SHOP_BOMBS:     pl->bombs += 3; break;
        case SHOP_HEAL:      PlayerHeal(4); break;
        case SHOP_CONTAINER: pl->maxHp += 2; pl->hp += 2; break;
        case SHOP_SCROLL:    G.pendingLevelUps++; break;
        case SHOP_KEY:       pl->keys++; break;
        default: break;
    }
    GameMessage(TextFormat("Achete : %s", ShopName(p->shopKind)), (Color){ 255, 220, 120, 255 });
    p->active = false;
}

bool PickupsInteract(void)
{
    Pickup *p = NearestInteractable(30);
    if (!p) return false;
    switch (p->type)
    {
        case PK_CHEST:
        case PK_GOLD_CHEST: OpenChest(p); break;
        case PK_RELIC:
            p->active = false;
            G.pendingLevelUps++;
            PlaySfx(SFX_JINGLE, 0.8f, 0);
            GameMessage("Relique ancienne ! Choisis une amelioration.", (Color){ 255, 220, 100, 255 });
            FxBurst(p->pos, 40, 200, 0.9f, 3, (Color){ 255, 220, 100, 255 }, FX_SPARK);
            break;
        case PK_SHOP: Buy(p); break;
        case PK_ALTAR:
            if (G.player.maxHp <= 2)
            {
                PlaySfx(SFX_DENY, 1.0f, 0);
                GameMessage("L'autel refuse : il ne te reste qu'un coeur.", (Color){ 255, 120, 100, 255 });
                break;
            }
            p->opened = true;
            G.player.maxHp -= 2;
            if (G.player.hp > G.player.maxHp) G.player.hp = G.player.maxHp;
            G.pendingLevelUps += 2;
            PlaySfx(SFX_ROAR, 0.6f, 0.1f);
            PlaySfx(SFX_HURT, 1.0f, 0);
            FxShake(6);
            FxBurst(p->pos, 40, 180, 1.0f, 3, (Color){ 200, 20, 40, 255 }, FX_SQUARE);
            GameMessage("Le sang coule... deux ameliorations t'attendent.", (Color){ 255, 90, 100, 255 });
            break;
        default: return false;
    }
    return true;
}

// ----------------------------------------------------------------------------
// Rendu
// ----------------------------------------------------------------------------
static void DrawCoin(Vector2 c, float t, float r)
{
    float w = fabsf(cosf(t * 4)) * r + 1;
    DrawEllipse((int)c.x, (int)c.y, w, r, (Color){ 230, 170, 30, 255 });
    DrawEllipse((int)c.x, (int)c.y, fmaxf(0.5f, w - 1.5f), r - 1.5f, (Color){ 255, 215, 70, 255 });
    if (w > r * 0.5f) DrawRectangle((int)(c.x - w * 0.3f), (int)(c.y - r * 0.5f), 1, (int)r, (Color){ 255, 250, 200, 255 });
}

static void DrawKeyIcon(Vector2 c, float s, Color col)
{
    DrawRing(Vector2Add(c, (Vector2){ -5 * s, 0 }), 2.0f * s, 4.0f * s, 0, 360, 12, col);
    DrawRectangle((int)(c.x - 2 * s), (int)(c.y - 1 * s), (int)(10 * s), (int)(2.5f * s), col);
    DrawRectangle((int)(c.x + 5 * s), (int)(c.y), (int)(2 * s), (int)(4 * s), col);
    DrawRectangle((int)(c.x + 2 * s), (int)(c.y), (int)(2 * s), (int)(3 * s), col);
}

static void DrawPotionIcon(Vector2 c, float s)
{
    DrawRectangle((int)(c.x - 2 * s), (int)(c.y - 8 * s), (int)(4 * s), (int)(4 * s), (Color){ 200, 200, 220, 255 });
    DrawRectangle((int)(c.x - 2.5f * s), (int)(c.y - 9 * s), (int)(5 * s), (int)(2 * s), (Color){ 140, 90, 50, 255 });
    DrawCircleV((Vector2){ c.x, c.y }, 5.5f * s, (Color){ 220, 220, 240, 255 });
    DrawCircleV((Vector2){ c.x, c.y + 0.5f * s }, 4.5f * s, (Color){ 230, 40, 70, 255 });
    DrawCircleV((Vector2){ c.x - 1.5f * s, c.y - 1.5f * s }, 1.2f * s, (Color){ 255, 200, 210, 255 });
}

static void DrawBombIcon(Vector2 c, float s)
{
    DrawCircleV(c, 5 * s, (Color){ 40, 40, 50, 255 });
    DrawCircleV(Vector2Add(c, (Vector2){ -1.5f * s, -1.5f * s }), 1.5f * s, (Color){ 140, 140, 160, 255 });
    DrawLineEx(Vector2Add(c, (Vector2){ 2 * s, -4 * s }), Vector2Add(c, (Vector2){ 4 * s, -7 * s }), 1.5f * s, (Color){ 170, 130, 80, 255 });
}

static void DrawChest(Vector2 c, bool opened, bool golden)
{
    Color wood = golden ? (Color){ 200, 160, 40, 255 } : (Color){ 130, 80, 40, 255 };
    Color trim = golden ? (Color){ 255, 240, 160, 255 } : (Color){ 210, 170, 60, 255 };
    DrawEllipse((int)c.x, (int)c.y + 9, 13, 4, (Color){ 0, 0, 0, 90 });
    DrawRectangle((int)c.x - 12, (int)c.y - 4, 24, 13, wood);
    DrawRectangle((int)c.x - 12, (int)c.y - 4, 24, 2, trim);
    DrawRectangle((int)c.x - 12, (int)c.y + 7, 24, 2, ColorBrightness(wood, -0.4f));
    if (opened)
    {
        DrawRectangle((int)c.x - 11, (int)c.y - 3, 22, 4, (Color){ 20, 12, 8, 255 });
        DrawRectangle((int)c.x - 12, (int)c.y - 13, 24, 8, ColorBrightness(wood, -0.2f));
        DrawRectangle((int)c.x - 12, (int)c.y - 13, 24, 2, trim);
    }
    else
    {
        DrawRectangle((int)c.x - 12, (int)c.y - 11, 24, 8, ColorBrightness(wood, 0.1f));
        DrawRectangle((int)c.x - 12, (int)c.y - 11, 24, 2, trim);
        DrawRectangle((int)c.x - 2, (int)c.y - 6, 4, 6, trim);
        DrawRectangle((int)c.x - 1, (int)c.y - 3, 2, 2, (Color){ 30, 20, 10, 255 });
    }
    DrawRectangle((int)c.x - 12, (int)c.y - 11, 2, 20, trim);
    DrawRectangle((int)c.x + 10, (int)c.y - 11, 2, 20, trim);
}

static void DrawShopItem(Pickup *p, Vector2 c)
{
    // piédestal
    DrawRectangle((int)c.x - 11, (int)c.y + 2, 22, 10, (Color){ 90, 80, 100, 255 });
    DrawRectangle((int)c.x - 11, (int)c.y + 2, 22, 2, (Color){ 140, 130, 150, 255 });
    float bob = sinf(p->t * 3) * 2;
    Vector2 ic = { c.x, c.y - 8 + bob };
    switch (p->shopKind)
    {
        case SHOP_POTION:    DrawPotionIcon(ic, 1.0f); break;
        case SHOP_BOMBS:     DrawBombIcon(ic, 1.1f); break;
        case SHOP_HEAL:      DrawTextureEx(A.heart, (Vector2){ ic.x - 10, ic.y - 10 }, 0, 0.62f, WHITE); break;
        case SHOP_CONTAINER: DrawTextureEx(A.heart, (Vector2){ ic.x - 12, ic.y - 12 }, 0, 0.75f, (Color){ 160, 220, 255, 255 }); break;
        case SHOP_SCROLL:
            DrawRectangle((int)ic.x - 7, (int)ic.y - 6, 14, 12, (Color){ 235, 220, 180, 255 });
            DrawRectangle((int)ic.x - 8, (int)ic.y - 7, 16, 3, (Color){ 190, 160, 110, 255 });
            DrawRectangle((int)ic.x - 8, (int)ic.y + 4, 16, 3, (Color){ 190, 160, 110, 255 });
            DrawRectangle((int)ic.x - 4, (int)ic.y - 2, 8, 1, (Color){ 120, 90, 60, 255 });
            DrawRectangle((int)ic.x - 4, (int)ic.y + 1, 6, 1, (Color){ 120, 90, 60, 255 });
            break;
        case SHOP_KEY: DrawKeyIcon(ic, 1.0f, (Color){ 255, 210, 70, 255 }); break;
        default: break;
    }
    const char *price = TextFormat("%d", p->price);
    int w = MeasureText(price, 10);
    Color pc = G.player.gold >= p->price ? (Color){ 255, 220, 80, 255 } : (Color){ 200, 90, 80, 255 };
    DrawRectangle((int)c.x - w / 2 - 3, (int)c.y + 12, w + 6, 12, (Color){ 0, 0, 0, 170 });
    DrawText(price, (int)c.x - w / 2, (int)c.y + 13, 10, pc);
}

static void DrawMerchant(void)
{
    World *w = &G.world;
    if (w->shopRoom < 0) return;
    Room *r = &w->rooms[w->shopRoom];
    Vector2 c = TileCenter(r->x + r->w / 2, r->y + 1);
    if (!w->explored[ToTile(c.y)][ToTile(c.x)]) return;
    float bob = sinf(G.time * 2) * 1.5f;
    DrawEllipse((int)c.x, (int)c.y + 12, 12, 4, (Color){ 0, 0, 0, 100 });
    // tapis
    DrawRectangle((int)c.x - 40, (int)c.y + 14, 80, 4, (Color){ 120, 30, 40, 255 });
    // robe
    DrawTriangle((Vector2){ c.x, c.y - 18 + bob }, (Vector2){ c.x - 12, c.y + 12 }, (Vector2){ c.x + 12, c.y + 12 }, (Color){ 70, 50, 120, 255 });
    DrawTriangle((Vector2){ c.x, c.y - 14 + bob }, (Vector2){ c.x - 6, c.y + 12 }, (Vector2){ c.x + 6, c.y + 12 }, (Color){ 100, 70, 160, 255 });
    // capuche + visage
    DrawCircle((int)c.x, (int)(c.y - 12 + bob), 8, (Color){ 70, 50, 120, 255 });
    DrawCircle((int)c.x, (int)(c.y - 11 + bob), 5, (Color){ 15, 10, 25, 255 });
    float blink = fmodf(G.time, 3.5f) < 0.12f ? 0 : 1;
    DrawRectangle((int)c.x - 3, (int)(c.y - 12 + bob), 2, (int)(2 * blink), (Color){ 255, 230, 120, 255 });
    DrawRectangle((int)c.x + 1, (int)(c.y - 12 + bob), 2, (int)(2 * blink), (Color){ 255, 230, 120, 255 });
    // lanterne
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCircleGradient((int)c.x + 16, (int)(c.y - 2), 22, (Color){ 140, 100, 30, 120 }, (Color){ 0, 0, 0, 0 });
    EndBlendMode();
    DrawRectangle((int)c.x + 13, (int)(c.y - 5), 6, 7, (Color){ 255, 210, 100, 255 });
    DrawRectangleLines((int)c.x + 13, (int)(c.y - 5), 6, 7, (Color){ 80, 60, 30, 255 });

    if (Vector2Distance(G.player.pos, c) < 110)
    {
        const char *t = "Bienvenue, voyageur...";
        int tw = MeasureText(t, 10);
        DrawRectangle((int)c.x - tw / 2 - 4, (int)c.y - 42, tw + 8, 14, (Color){ 0, 0, 0, 170 });
        DrawText(t, (int)c.x - tw / 2, (int)c.y - 40, 10, (Color){ 230, 220, 255, 255 });
    }
}

void PickupsDraw(void)
{
    World *w = &G.world;
    DrawMerchant();
    for (int i = 0; i < MAX_PICKUPS; i++)
    {
        Pickup *p = &G.pickups[i];
        if (!p->active) continue;
        int tx = ToTile(p->pos.x), ty = ToTile(p->pos.y);
        if (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H || !w->explored[ty][tx]) continue;
        float bob = (p->z <= 0) ? sinf(p->t * 3) * 1.5f : 0;
        Vector2 c = { p->pos.x, p->pos.y - p->z + bob };
        bool small = p->type == PK_GOLD || p->type == PK_XP;
        if (p->type != PK_SHOP && p->type != PK_CHEST && p->type != PK_GOLD_CHEST && p->type != PK_ALTAR)
            DrawEllipse((int)p->pos.x, (int)p->pos.y + 6, small ? 4 : 7, small ? 1.5f : 2.5f, (Color){ 0, 0, 0, 80 });
        switch (p->type)
        {
            case PK_GOLD: DrawCoin(c, p->t, p->value > 4 ? 5.0f : 3.5f); break;
            case PK_XP:
            {
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)c.x, (int)c.y, 7, (Color){ 60, 255, 200, 120 }, (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawPoly(c, 4, 3.0f + (p->value > 5 ? 1.5f : 0), p->t * 90, (Color){ 120, 255, 210, 255 });
                break;
            }
            case PK_HEART: DrawTextureEx(A.heart, (Vector2){ c.x - 8, c.y - 8 }, 0, 0.5f, WHITE); break;
            case PK_POTION: DrawPotionIcon(c, 0.9f); break;
            case PK_BOMB: DrawBombIcon(c, 1.0f); break;
            case PK_KEY:
            {
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)c.x, (int)c.y, 18, (Color){ 255, 200, 60, 110 }, (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawKeyIcon(c, 1.2f, (Color){ 255, 210, 70, 255 });
                break;
            }
            case PK_BOOTS: DrawTextureEx(A.hermes, (Vector2){ c.x - 10, c.y - 12 }, 0, 0.65f, WHITE); break;
            case PK_LENS: DrawTextureEx(A.lens, (Vector2){ c.x - 10, c.y - 12 }, 0, 0.65f, WHITE); break;
            case PK_HEART_CONTAINER:
            {
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)c.x, (int)c.y - 2, 18, (Color){ 255, 60, 90, 110 }, (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawTextureEx(A.heart, (Vector2){ c.x - 12, c.y - 14 }, 0, 0.75f, (Color){ 160, 220, 255, 255 });
                break;
            }
            case PK_CHEST: DrawChest(p->pos, p->opened, false); break;
            case PK_GOLD_CHEST: DrawChest(p->pos, p->opened, true); break;
            case PK_RELIC:
            {
                DrawRectangle((int)p->pos.x - 12, (int)p->pos.y + 2, 24, 10, (Color){ 100, 90, 110, 255 });
                DrawRectangle((int)p->pos.x - 12, (int)p->pos.y + 2, 24, 2, (Color){ 160, 150, 170, 255 });
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)c.x, (int)c.y - 10, 26, (Color){ 255, 210, 80, 100 }, (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawTextureEx(A.trophy, (Vector2){ c.x - 12, c.y - 24 }, 0, 0.75f, WHITE);
                break;
            }
            case PK_SHOP: DrawShopItem(p, p->pos); break;
            case PK_ALTAR:
            {
                Vector2 b = p->pos;
                DrawEllipse((int)b.x, (int)b.y + 10, 16, 5, (Color){ 0, 0, 0, 100 });
                DrawRectangle((int)b.x - 14, (int)b.y - 4, 28, 14, (Color){ 70, 64, 78, 255 });
                DrawRectangle((int)b.x - 16, (int)b.y - 8, 32, 5, (Color){ 100, 94, 110, 255 });
                DrawRectangle((int)b.x - 10, (int)b.y + 1, 20, 2, (Color){ 50, 44, 58, 255 });
                if (!p->opened)
                {
                    float pul = 0.6f + 0.4f * sinf(p->t * 3);
                    BeginBlendMode(BLEND_ADDITIVE);
                    DrawCircleGradient((int)b.x, (int)b.y - 10, 26 * pul + 8, (Color){ 160, 10, 30, 120 }, (Color){ 0, 0, 0, 0 });
                    EndBlendMode();
                    DrawEllipse((int)b.x, (int)b.y - 8, 8, 3, (Color){ 150, 10, 30, 255 });
                    DrawTextureEx(A.heart, (Vector2){ b.x - 8, b.y - 26 + sinf(p->t * 2) * 2 }, 0, 0.5f, (Color){ 120, 20, 40, 255 });
                }
                else DrawEllipse((int)b.x, (int)b.y - 8, 8, 3, (Color){ 60, 10, 15, 255 });
                break;
            }
        }
    }
}

// invites d'interaction (coordonnées écran)
void PickupsDrawPrompts(void)
{
    Pickup *p = NearestInteractable(30);
    const char *txt = NULL;
    Vector2 at = { 0 };
    if (p)
    {
        at = p->pos;
        switch (p->type)
        {
            case PK_CHEST: case PK_GOLD_CHEST: txt = "[E] Ouvrir"; break;
            case PK_RELIC: txt = "[E] Prendre la relique"; break;
            case PK_SHOP: txt = TextFormat("[E] %s - %d or", ShopName(p->shopKind), p->price); break;
            case PK_ALTAR: txt = "[E] Sacrifier 1 coeur max : 2 ameliorations"; break;
            default: break;
        }
    }
    else
    {
        int tx = ToTile(G.player.pos.x), ty = ToTile(G.player.pos.y);
        for (int dy = -1; dy <= 1 && !txt; dy++)
            for (int dx = -1; dx <= 1 && !txt; dx++)
                if (WorldTile(tx + dx, ty + dy) == T_STAIRS && Vector2Distance(TileCenter(tx + dx, ty + dy), G.player.pos) < 30)
                {
                    at = TileCenter(tx + dx, ty + dy);
                    if (G.world.stairsOpen) txt = "[E] Descendre";
                    else if (G.player.keys > 0) txt = "[E] Deverrouiller et descendre";
                    else txt = "Verrouille : il faut la cle";
                }
    }
    if (!txt) return;
    Vector2 s = WorldToScreen((Vector2){ at.x, at.y - 30 });
    int size = (int)(9 * G.screenScale);
    if (size < 14) size = 14;
    int w = MeasureText(txt, size);
    float pulse = 0.85f + 0.15f * sinf(G.realTime * 5);
    DrawRectangle((int)s.x - w / 2 - 8, (int)s.y - 4, w + 16, size + 8, (Color){ 10, 8, 16, 200 });
    DrawRectangleLines((int)s.x - w / 2 - 8, (int)s.y - 4, w + 16, size + 8, Fade2((Color){ 255, 220, 120, 255 }, pulse));
    DrawText(txt, (int)s.x - w / 2, (int)s.y, size, (Color){ 255, 240, 200, 255 });
}
