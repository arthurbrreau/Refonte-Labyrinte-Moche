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
        case SHOP_WEAPON:    return "Arme";
        case SHOP_WHETSTONE: return "Pierre d'aiguisage (+1 degat)";
        case SHOP_SHIELD:    return "Bouclier (bloque 2 coups)";
        case SHOP_MAP:       return "Carte de l'etage";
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
        bool inter = (p->type == PK_CHEST || p->type == PK_GOLD_CHEST || p->type == PK_ALTAR) ? !p->opened : (p->type == PK_RELIC || p->type == PK_SHOP || p->type == PK_WEAPON || p->type == PK_MERCHANT);
        if (!inter) continue;
        float d = Vector2Distance(p->pos, G.player.pos);
        if (d < bd) { bd = d; best = p; }
    }
    return best;
}

static void TakeWeapon(WeaponId w, Vector2 at)
{
    Player *pl = &G.player;
    WeaponId old = pl->weapon;
    if (old != w)
    {
        Pickup *d = PickupSpawn(PK_WEAPON, at, old);
        if (d) { d->vz = 120; d->z = 1; }
    }
    pl->weapon = w;
    pl->atkCd = 0.3f;
    pl->atkTimer = 0;
    pl->smashT = 0;
    PlaySfx(SFX_PARRY, 1.0f, 0);
    FxBurst(pl->pos, 24, 140, 0.6f, 3, WEAPONS[w].color, FX_SPARK);
    if (!WeaponUnlocked(w)) WeaponUnlock(w, true);
    else GameMessage(TextFormat("%s : %s", WEAPONS[w].name, WEAPONS[w].desc), WEAPONS[w].color);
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
        case SHOP_WEAPON:    TakeWeapon((WeaponId)p->value, Vector2Add(p->pos, (Vector2){ 0, 22 })); break;
        case SHOP_WHETSTONE: pl->damage += 1; FxText(pl->pos, "+1 degat", (Color){ 255, 200, 120, 255 }, 18); break;
        case SHOP_SHIELD:    pl->shield = pl->shield + 2 > 4 ? 4 : pl->shield + 2; break;
        case SHOP_MAP:       GameRevealMap(); break;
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
        case PK_MERCHANT:
        {
            int cost = 6 + p->value * 6;
            if (G.player.gold < cost)
            {
                PlaySfx(SFX_DENY, 1.0f, 0);
                GameMessage(TextFormat("\"Reviens avec %d pieces d'or...\"", cost), (Color){ 200, 180, 255, 255 });
                break;
            }
            G.player.gold -= cost;
            p->value++;
            GameRestockShop();
            PlaySfx(SFX_BUY, 1.0f, 0.1f);
            GameMessage("\"Voyons ce que j'ai d'autre...\"", (Color){ 200, 180, 255, 255 });
            break;
        }
        case PK_WEAPON:
        {
            WeaponId w = (WeaponId)p->value;
            Vector2 at = p->pos;
            p->active = false;
            TakeWeapon(w, at);
            break;
        }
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
static void DrawCentered(Texture2D tex, int frame, Vector2 c, float scale, Color tint)
{
    float sz = 32 * scale;
    DrawTexturePro(tex, (Rectangle){ frame * 32.0f, 0, 32, 32 }, (Rectangle){ c.x - sz / 2, c.y - sz / 2, sz, sz }, (Vector2){ 0 }, 0, tint);
}

static void DrawCoin(Vector2 c, float t, float r)
{
    DrawCentered(A.gCoin, ((int)(t * 8)) % 4, c, r / 5.0f, WHITE);
}

static void DrawKeyIcon(Vector2 c, float s, Color col)
{
    (void)col;
    DrawCentered(A.gKey, 0, c, 0.75f * s, WHITE);
}

static void DrawPotionIcon(Vector2 c, float s) { DrawCentered(A.gPotion, 0, c, 0.7f * s, WHITE); }
static void DrawBombIcon(Vector2 c, float s) { DrawCentered(A.gBomb, 0, c, 0.65f * s, WHITE); }

static void DrawChest(Vector2 c, bool opened, bool golden)
{
    DrawEllipse((int)c.x, (int)c.y + 9, 13, 4, (Color){ 0, 0, 0, 90 });
    DrawTextureRec(A.gChest, (Rectangle){ ((golden ? 2 : 0) + (opened ? 1 : 0)) * 32.0f, 0, 32, 32 }, (Vector2){ c.x - 16, c.y - 18 }, WHITE);
}

static void DrawPedestal(Vector2 c)
{
    DrawTexture(A.gPedestal, (int)c.x - 16, (int)c.y - 10, WHITE);
}

static void DrawShopItem(Pickup *p, Vector2 c)
{
    DrawPedestal(c);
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
        case SHOP_WEAPON: DrawWeaponIcon((WeaponId)p->value, ic, 0.8f, 0, WHITE); break;
        case SHOP_WHETSTONE:
            DrawRectangle((int)ic.x - 8, (int)ic.y - 3, 16, 7, (Color){ 130, 130, 145, 255 });
            DrawRectangle((int)ic.x - 8, (int)ic.y - 3, 16, 2, (Color){ 190, 190, 205, 255 });
            DrawRectangleLines((int)ic.x - 9, (int)ic.y - 4, 18, 9, (Color){ 24, 20, 34, 255 });
            DrawPoly((Vector2){ ic.x + 6, ic.y - 7 }, 4, 2.5f, G.time * 180, WHITE);
            break;
        case SHOP_SHIELD:
            DrawTriangle((Vector2){ ic.x - 8, ic.y - 2 }, (Vector2){ ic.x, ic.y + 10 }, (Vector2){ ic.x + 8, ic.y - 2 }, (Color){ 70, 120, 210, 255 });
            DrawRectangle((int)ic.x - 8, (int)ic.y - 9, 16, 8, (Color){ 70, 120, 210, 255 });
            DrawRectangle((int)ic.x - 1, (int)ic.y - 8, 2, 14, (Color){ 230, 200, 80, 255 });
            DrawRectangle((int)ic.x - 6, (int)ic.y - 4, 12, 2, (Color){ 230, 200, 80, 255 });
            break;
        case SHOP_MAP:
            DrawRectangle((int)ic.x - 8, (int)ic.y - 7, 16, 13, (Color){ 230, 214, 170, 255 });
            DrawRectangleLines((int)ic.x - 9, (int)ic.y - 8, 18, 15, (Color){ 120, 90, 50, 255 });
            DrawLine((int)ic.x - 6, (int)ic.y - 3, (int)ic.x + 2, (int)ic.y - 3, (Color){ 120, 90, 50, 255 });
            DrawLine((int)ic.x - 6, (int)ic.y + 1, (int)ic.x, (int)ic.y + 1, (Color){ 120, 90, 50, 255 });
            DrawText("x", (int)ic.x + 2, (int)ic.y - 2, 10, (Color){ 200, 40, 40, 255 });
            break;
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

    float dm = Vector2Distance(G.player.pos, c);
    if (dm < 110 && dm > 34)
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
        if (p->type != PK_SHOP && p->type != PK_CHEST && p->type != PK_GOLD_CHEST && p->type != PK_ALTAR && p->type != PK_MERCHANT)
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
                DrawPedestal(p->pos);
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)c.x, (int)c.y - 10, 26, (Color){ 255, 210, 80, 100 }, (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawTextureEx(A.trophy, (Vector2){ c.x - 12, c.y - 24 }, 0, 0.75f, WHITE);
                break;
            }
            case PK_SHOP: DrawShopItem(p, p->pos); break;
            case PK_MERCHANT: break;
            case PK_WEAPON:
            {
                Color gc = WEAPONS[p->value].color;
                BeginBlendMode(BLEND_ADDITIVE);
                DrawCircleGradient((int)c.x, (int)c.y - 6, 22, (Color){ gc.r, gc.g, gc.b, 90 }, (Color){ 0, 0, 0, 0 });
                EndBlendMode();
                DrawWeaponIcon((WeaponId)p->value, (Vector2){ c.x, c.y - 8 }, 0.9f, sinf(p->t * 2) * 8, WHITE);
                break;
            }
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
            case PK_SHOP:
                if (p->shopKind == SHOP_WEAPON) txt = TextFormat("[E] %s - %d or", WEAPONS[p->value].name, p->price);
                else txt = TextFormat("[E] %s - %d or", ShopName(p->shopKind), p->price);
                break;
            case PK_MERCHANT: txt = TextFormat("[E] Nouveau stock - %d or", 6 + p->value * 6); break;
            case PK_WEAPON: txt = TextFormat("[E] Prendre : %s (%s)", WEAPONS[p->value].name, WEAPONS[p->value].desc); break;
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
