// =============================================================================
//  ui.c : HUD, minimap, menus et écrans (titre, pause, niveau, fin de partie)
//         Tout est dessiné en coordonnées écran pour un texte net.
// =============================================================================
#include "game.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

static float U(void) { return G.screenScale; }
static int S(float x) { return (int)(x * G.screenScale * 0.5f); }   // tailles pensées pour 1280x720

static const Color GOLDC = { 255, 210, 80, 255 };
static const Color PANEL = { 14, 12, 22, 225 };

// ----------------------------------------------------------------------------
// Helpers
// ----------------------------------------------------------------------------
Vector2 WorldToScreen(Vector2 w)
{
    Vector2 v = GetWorldToScreen2D(w, G.cam);
    return (Vector2){ v.x * G.screenScale + G.screenOffset.x, v.y * G.screenScale + G.screenOffset.y };
}

void DrawTextShadow(const char *text, int x, int y, int size, Color color)
{
    int o = size / 14 + 1;
    DrawText(text, x + o, y + o, size, Fade2(BLACK, color.a / 255.0f * 0.85f));
    DrawText(text, x, y, size, color);
}

void DrawTextCentered(const char *text, int cx, int y, int size, Color color)
{
    int w = MeasureText(text, size);
    DrawTextShadow(text, cx - w / 2, y, size, color);
}

bool UIMouseOverRect(Rectangle r)
{
    return CheckCollisionPointRec(GetMousePosition(), r);
}

Rectangle UIMenuItemRect(int i, int count, float yFrac)
{
    (void)count;
    float w = S(420), h = S(54), gap = S(66);
    float x = GetScreenWidth() / 2.0f - w / 2;
    float y = GetScreenHeight() * yFrac + i * gap;
    return (Rectangle){ x, y, w, h };
}

int UIMenuInput(int count, int *sel, float yFrac)
{
    int before = *sel;
    bool up = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W);
    bool down = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S);
    bool ok = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_E) || IsKeyPressed(KEY_KP_ENTER);
    if (IsGamepadAvailable(0))
    {
        up |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
        down |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN);
        ok |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    }
    if (up) *sel = (*sel + count - 1) % count;
    if (down) *sel = (*sel + 1) % count;
    Vector2 md = GetMouseDelta();
    for (int i = 0; i < count; i++)
    {
        Rectangle r = UIMenuItemRect(i, count, yFrac);
        if (UIMouseOverRect(r))
        {
            if (md.x != 0 || md.y != 0) *sel = i;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { *sel = i; return i; }
        }
    }
    if (*sel != before) PlaySfx(SFX_SELECT, 1.0f, 0);
    if (ok) return *sel;
    return -1;
}

static void DrawMenu(const char **items, int count, int sel, float yFrac)
{
    for (int i = 0; i < count; i++)
    {
        Rectangle r = UIMenuItemRect(i, count, yFrac);
        bool on = (i == sel);
        float pulse = 0.6f + 0.4f * sinf(G.realTime * 6);
        DrawRectangleRec(r, on ? (Color){ 40, 32, 20, 230 } : (Color){ 12, 10, 18, 190 });
        DrawRectangleLinesEx(r, on ? 3.0f : 1.0f, on ? Fade2(GOLDC, pulse) : (Color){ 80, 70, 100, 255 });
        int size = S(30);
        DrawTextCentered(items[i], (int)(r.x + r.width / 2), (int)(r.y + r.height / 2 - size / 2), size, on ? GOLDC : (Color){ 210, 205, 225, 255 });
        if (on)
        {
            float ax = r.x - S(24) - sinf(G.realTime * 8) * S(4);
            float ay = r.y + r.height / 2;
            DrawTriangle((Vector2){ ax, ay - S(10) }, (Vector2){ ax, ay + S(10) }, (Vector2){ ax + S(14), ay }, GOLDC);
        }
    }
}

static void DrawPanel(Rectangle r)
{
    DrawRectangleRec(r, PANEL);
    DrawRectangleLinesEx(r, 2, (Color){ 90, 80, 120, 255 });
    DrawRectangleLinesEx((Rectangle){ r.x + 4, r.y + 4, r.width - 8, r.height - 8 }, 1, (Color){ 50, 44, 70, 255 });
}

static void DrawVignette(Color c, float strength)
{
    int w = GetScreenWidth(), h = GetScreenHeight();
    int bw = (int)(w * 0.18f), bh = (int)(h * 0.22f);
    Color a = Fade2(c, strength), z = Fade2(c, 0);
    DrawRectangleGradientH(0, 0, bw, h, a, z);
    DrawRectangleGradientH(w - bw, 0, bw, h, z, a);
    DrawRectangleGradientV(0, 0, w, bh, a, z);
    DrawRectangleGradientV(0, h - bh, w, bh, z, a);
}

// ----------------------------------------------------------------------------
// Icônes HUD
// ----------------------------------------------------------------------------
static void IconTex(Texture2D tex, int frame, float x, float y, float s)
{
    float sz = 32 * s * 0.62f;
    DrawTexturePro(tex, (Rectangle){ frame * 32.0f, 0, 32, 32 }, (Rectangle){ x - sz / 2, y - sz / 2, sz, sz }, (Vector2){ 0 }, 0, WHITE);
}
static void IconCoin(float x, float y, float s) { IconTex(A.gCoin, ((int)(G.realTime * 6)) % 4, x, y, s * 1.3f); }
static void IconKey(float x, float y, float s) { IconTex(A.gKey, 0, x + 4 * s, y, s); }
static void IconBomb(float x, float y, float s) { IconTex(A.gBomb, 0, x, y, s); }
static void IconPotion(float x, float y, float s) { IconTex(A.gPotion, 0, x, y, s); }

static void DrawHearts(float x, float y)
{
    Player *p = &G.player;
    float sc = 0.42f * U();
    float step = 32 * sc + S(4);
    int containers = (p->maxHp + 1) / 2;
    int perRow = 10;
    for (int i = 0; i < containers; i++)
    {
        float hx = x + (i % perRow) * step, hy = y + (i / perRow) * step;
        int v = p->hp - i * 2;   // 2 = plein, 1 = moitié, <=0 = vide
        // pulsation du dernier coeur quand la vie est basse
        float pul = 1.0f;
        if (p->hp <= 2 && v > 0) pul = 1.0f + 0.12f * sinf(G.realTime * 10);
        float s2 = sc * pul;
        float off = (32 * s2 - 32 * sc) / 2;
        DrawTextureEx(A.heart, (Vector2){ hx - off, hy - off }, 0, s2, (Color){ 50, 25, 35, 255 });
        if (v >= 2) DrawTextureEx(A.heart, (Vector2){ hx - off, hy - off }, 0, s2, WHITE);
        else if (v == 1)
            DrawTexturePro(A.heart, (Rectangle){ 0, 0, 16, 32 }, (Rectangle){ hx - off, hy - off, 16 * s2, 32 * s2 }, (Vector2){ 0 }, 0, WHITE);
    }
}

// ----------------------------------------------------------------------------
// Minimap
// ----------------------------------------------------------------------------
static Color RoomColor(RoomType t)
{
    switch (t)
    {
        case ROOM_SHOP: return (Color){ 255, 210, 80, 255 };
        case ROOM_TREASURE: return (Color){ 255, 160, 60, 255 };
        case ROOM_SECRET: return (Color){ 200, 120, 255, 255 };
        case ROOM_BOSS: return (Color){ 230, 50, 50, 255 };
        case ROOM_ELITE: return (Color){ 255, 120, 120, 255 };
        default: return (Color){ 0 };
    }
}

void UIDrawMinimap(bool full)
{
    World *w = &G.world;
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    float cell;
    Rectangle area;
    Vector2 origin;   // position écran de la tuile (0,0)
    if (full)
    {
        cell = fminf(sw * 0.85f / MAP_W, sh * 0.76f / MAP_H);
        area = (Rectangle){ (sw - MAP_W * cell) / 2, (sh - MAP_H * cell) / 2, MAP_W * cell, MAP_H * cell };
        origin = (Vector2){ area.x, area.y };
        DrawRectangle(0, 0, sw, sh, (Color){ 2, 2, 6, 235 });
        DrawPanel((Rectangle){ area.x - 12, area.y - 12, area.width + 24, area.height + 24 });
        DrawTextCentered(TextFormat("CARTE  -  ETAGE %d", G.floor), sw / 2, (int)area.y - S(40), S(24), GOLDC);
    }
    else
    {
        cell = S(5);
        area = (Rectangle){ sw - S(230) - S(16), S(16), S(230), S(150) };
        float pcx = G.player.pos.x / TILE, pcy = G.player.pos.y / TILE;
        origin = (Vector2){ area.x + area.width / 2 - pcx * cell, area.y + area.height / 2 - pcy * cell };
        DrawRectangleRec(area, (Color){ 8, 6, 14, 190 });
        BeginScissorMode((int)area.x, (int)area.y, (int)area.width, (int)area.height);
    }

    int x0 = 0, y0 = 0, x1 = MAP_W - 1, y1 = MAP_H - 1;
    if (!full)
    {
        x0 = (int)fmaxf(0, (area.x - origin.x) / cell - 1); x1 = (int)fminf(MAP_W - 1, (area.x + area.width - origin.x) / cell + 1);
        y0 = (int)fmaxf(0, (area.y - origin.y) / cell - 1); y1 = (int)fminf(MAP_H - 1, (area.y + area.height - origin.y) / cell + 1);
    }
    float c = ceilf(cell);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
        {
            if (!w->explored[y][x]) continue;
            int t = w->tiles[y][x];
            Color col;
            if (t == T_WALL || t == T_CRACKED) col = (Color){ 70, 66, 86, 255 };
            else if (t == T_WATER) col = WorldIsLava() ? (Color){ 200, 80, 30, 255 } : (Color){ 50, 90, 140, 255 };
            else if (t == T_STAIRS) col = (Color){ 255, 230, 120, 255 };
            else if (t == T_DOOR) col = (Color){ 160, 160, 170, 255 };
            else if (t == T_PORTAL) col = (Color){ 80, 160, 255, 255 };
            else
            {
                col = (Color){ 150, 146, 165, 255 };
                int rid = w->roomId[y][x];
                if (rid >= 0)
                {
                    Color rc = RoomColor(w->rooms[rid].type);
                    if (rc.a) col = ColorLerp(col, rc, 0.35f);
                    if (!w->rooms[rid].cleared) col = ColorLerp(col, (Color){ 200, 60, 60, 255 }, 0.25f);
                }
            }
            if (w->visible[y][x]) col = ColorBrightness(col, 0.2f);
            DrawRectangle((int)(origin.x + x * cell), (int)(origin.y + y * cell), (int)c, (int)c, col);
        }

    // escalier (repère toujours visible une fois exploré)
    if (w->stairsX >= 0 && w->explored[w->stairsY][w->stairsX])
    {
        Vector2 sp = { origin.x + (w->stairsX + 0.5f) * cell, origin.y + (w->stairsY + 0.5f) * cell };
        DrawPoly(sp, 4, cell * 1.6f, 45, (Color){ 255, 230, 120, 255 });
    }
    // objets importants
    for (int i = 0; i < MAX_PICKUPS; i++)
    {
        Pickup *p = &G.pickups[i];
        if (!p->active) continue;
        int tx = ToTile(p->pos.x), ty = ToTile(p->pos.y);
        if (!w->explored[ty][tx]) continue;
        Color pc;
        if (p->type == PK_KEY) pc = GOLDC;
        else if ((p->type == PK_CHEST || p->type == PK_GOLD_CHEST) && !p->opened) pc = (Color){ 210, 150, 70, 255 };
        else if (p->type == PK_RELIC) pc = (Color){ 255, 160, 60, 255 };
        else if (p->type == PK_SHOP) pc = (Color){ 255, 230, 120, 255 };
        else continue;
        DrawRectangle((int)(origin.x + p->pos.x / TILE * cell - cell * 0.6f), (int)(origin.y + p->pos.y / TILE * cell - cell * 0.6f), (int)(cell * 1.2f), (int)(cell * 1.2f), pc);
    }
    // ennemis visibles
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &G.enemies[i];
        if (!e->active || !WorldVisibleAt(e->pos)) continue;
        DrawCircleV((Vector2){ origin.x + e->pos.x / TILE * cell, origin.y + e->pos.y / TILE * cell }, fmaxf(1.5f, cell * (e->type == E_BOSS ? 1.2f : 0.5f)), (Color){ 255, 70, 70, 255 });
    }
    // joueur
    float pul = 0.7f + 0.3f * sinf(G.realTime * 8);
    Vector2 pp = { origin.x + G.player.pos.x / TILE * cell, origin.y + G.player.pos.y / TILE * cell };
    DrawCircleV(pp, fmaxf(2.5f, cell * 0.9f), Fade2(WHITE, pul));
    DrawLineEx(pp, Vector2Add(pp, Vector2Scale(G.player.aim, cell * 2.5f)), 1.5f, WHITE);

    if (!full)
    {
        EndScissorMode();
        DrawRectangleLinesEx(area, 2, (Color){ 90, 80, 120, 255 });
        DrawText("[TAB] carte", (int)area.x + 4, (int)(area.y + area.height + 4), S(14), (Color){ 160, 150, 180, 200 });
    }
    else
    {
        int ly = (int)(area.y + area.height + S(20));
        const char *legend = "Jaune : escalier/boutique   Orange : relique   Violet : secret   Rouge : salle non nettoyee";
        DrawTextCentered(legend, sw / 2, ly, S(16), (Color){ 200, 195, 215, 255 });
    }
}

// ----------------------------------------------------------------------------
// HUD
// ----------------------------------------------------------------------------
static void DrawBossBar(void)
{
    if (G.bossIndex < 0) return;
    Enemy *b = &G.enemies[G.bossIndex];
    if (!b->active || !b->awake) return;
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    float w = sw * 0.5f, h = S(18);
    float x = (sw - w) / 2, y = sh - S(80);
    float k = (float)b->hp / b->maxHp;
    DrawTextCentered(b->phase == 2 ? "ROI SQUELETTE - FURIEUX" : "ROI SQUELETTE", sw / 2, (int)(y - S(28)), S(22), (Color){ 255, 120, 100, 255 });
    DrawRectangle((int)x - 3, (int)y - 3, (int)w + 6, (int)h + 6, (Color){ 0, 0, 0, 200 });
    DrawRectangle((int)x, (int)y, (int)w, (int)h, (Color){ 60, 10, 10, 255 });
    DrawRectangle((int)x, (int)y, (int)(w * k), (int)h, b->phase == 2 ? (Color){ 255, 60, 30, 255 } : (Color){ 200, 30, 40, 255 });
    DrawRectangle((int)x, (int)y, (int)(w * k), (int)(h / 3), Fade2(WHITE, 0.25f));
    DrawLine((int)(x + w / 2), (int)y, (int)(x + w / 2), (int)(y + h), (Color){ 0, 0, 0, 160 });
}

void UIDrawHUD(void)
{
    Player *p = &G.player;
    int sw = GetScreenWidth(), sh = GetScreenHeight();

    DrawVignette(BLACK, 0.45f);
    if (p->hp > 0 && p->hp <= 2)
        DrawVignette((Color){ 180, 0, 0, 255 }, 0.25f + 0.2f * sinf(G.realTime * 6));
    if (p->hurtFlash > 0) DrawVignette((Color){ 255, 0, 0, 255 }, p->hurtFlash * 1.6f);

    FxDrawTexts();
    PickupsDrawPrompts();

    // coeurs
    float hx = S(20), hy = S(16);
    DrawHearts(hx, hy);
    int rows = ((p->maxHp + 1) / 2 + 9) / 10;

    // ressources
    float ry = hy + rows * (32 * 0.42f * U() + S(4)) + S(16);
    float ix = hx + S(10);
    float isc = U() * 0.9f;
    int fs = S(22);
    IconCoin(ix, ry, isc);    DrawTextShadow(TextFormat("%d", p->gold), (int)(ix + S(16)), (int)(ry - fs / 2), fs, GOLDC);
    ix += S(90);
    IconBomb(ix, ry, isc);    DrawTextShadow(TextFormat("%d", p->bombs), (int)(ix + S(16)), (int)(ry - fs / 2), fs, (Color){ 220, 220, 230, 255 });
    ix += S(70);
    IconPotion(ix, ry, isc);  DrawTextShadow(TextFormat("%d", p->potions), (int)(ix + S(16)), (int)(ry - fs / 2), fs, (Color){ 255, 140, 160, 255 });
    ix += S(70);
    if (p->shield > 0)
    {
        DrawRing((Vector2){ ix + S(110), ry }, S(8), S(11), 0, 360, 20, (Color){ 120, 170, 255, 255 });
        DrawTextShadow(TextFormat("%d", p->shield), (int)(ix + S(126)), (int)(ry - fs / 2), fs, (Color){ 140, 190, 255, 255 });
    }
    if (p->keys > 0 || G.world.stairsOpen)
    {
        IconKey(ix - S(4), ry, isc);
        DrawTextShadow(G.world.stairsOpen ? "-" : TextFormat("%d", p->keys), (int)(ix + S(22)), (int)(ry - fs / 2), fs, GOLDC);
    }
    else
    {
        IconKey(ix - S(4), ry, isc);
        DrawRectangle((int)(ix - S(12)), (int)(ry - S(12)), S(46), S(24), (Color){ 0, 0, 0, 140 });
    }

    // arme équipée
    {
        const WeaponDef *wd = &WEAPONS[p->weapon];
        float bx = S(20), by = sh - S(120);
        Rectangle box = { bx, by, S(84), S(84) };
        DrawRectangleRec(box, (Color){ 10, 8, 18, 200 });
        DrawRectangleLinesEx(box, 2, wd->color);
        DrawWeaponIcon(p->weapon, (Vector2){ bx + S(42), by + S(42) }, U() * 1.0f, 0, WHITE);
        float k = PlayerAtkCd() > 0 ? p->atkCd / PlayerAtkCd() : 0;
        if (k > 0) DrawRectangle((int)bx, (int)(by + S(84) * (1 - k)), S(84), (int)(S(84) * k), (Color){ 0, 0, 0, 120 });
        DrawTextShadow(wd->name, (int)(bx + S(96)), (int)(by + S(20)), S(22), wd->color);
        DrawTextShadow(TextFormat("Degats %d", PlayerWeaponDamage()), (int)(bx + S(96)), (int)(by + S(50)), S(17), (Color){ 200, 195, 215, 255 });
    }

    // étage + chrono
    const char *fl = TextFormat("ETAGE %d  -  %s  (%s)", G.floor, BiomeName(G.world.biome), DIFFICULTIES[G.difficulty].name);
    DrawTextCentered(fl, sw / 2, S(14), S(22), (Color){ 220, 215, 235, 255 });
    int mins = (int)(G.runTime / 60), secs = (int)G.runTime % 60;
    DrawTextCentered(TextFormat("%02d:%02d   %d kills", mins, secs, G.kills), sw / 2, S(42), S(18), (Color){ 160, 155, 180, 255 });

    UIDrawMinimap(false);

    // barre d'expérience
    float bw = sw * 0.6f, bh = S(10);
    float bx = (sw - bw) / 2, by = sh - S(26);
    float k = (float)p->xp / p->xpNext;
    DrawRectangle((int)bx - 2, (int)by - 2, (int)bw + 4, (int)bh + 4, (Color){ 0, 0, 0, 180 });
    DrawRectangle((int)bx, (int)by, (int)(bw * k), (int)bh, (Color){ 90, 230, 190, 255 });
    DrawRectangle((int)bx, (int)by, (int)(bw * k), (int)(bh / 3), Fade2(WHITE, 0.3f));
    DrawTextShadow(TextFormat("NIV %d", p->level), (int)(bx - S(70)), (int)(by - S(5)), S(20), (Color){ 140, 255, 210, 255 });

    // aide contextuelle au début
    if (G.floor == 1 && G.runTime < 25)
    {
        float a = fminf(1, (25 - G.runTime) / 3);
        const char *h1 = G.usingGamepad ? "Stick: bouger   X/RT: attaquer   A: dash   Y: bombe   LB: potion   B: interagir"
                                         : "ZQSD/WASD: bouger   Clic: attaquer   Espace/Clic droit: dash   F: bombe   R: potion   E: interagir";
        DrawTextCentered(h1, sw / 2, sh - S(62), S(17), Fade2((Color){ 230, 225, 240, 255 }, a));
        DrawTextCentered("Frappe les projectiles pour les renvoyer !   TAB: carte   Echap: pause", sw / 2, sh - S(84), S(17), Fade2((Color){ 170, 220, 255, 255 }, a));
    }

    DrawBossBar();

    // message
    if (G.msgT > 0)
    {
        float a = fminf(1, G.msgT * 2);
        int size = S(22);
        int w = MeasureText(G.msg, size);
        int y = sh - S(140);
        DrawRectangle(sw / 2 - w / 2 - S(14), y - S(8), w + S(28), size + S(16), Fade2((Color){ 0, 0, 0, 160 }, a));
        DrawTextCentered(G.msg, sw / 2, y, size, Fade2(G.msgColor, a));
    }

    // bannière
    if (G.bannerT > 0)
    {
        float t = 3.2f - G.bannerT;
        float a = fminf(1, fminf(t * 3, G.bannerT * 1.5f));
        float slide = (1 - fminf(1, t * 4)) * S(30);
        int y = (int)(sh * 0.26f - slide);
        DrawRectangle(0, y - S(16), sw, S(120), Fade2((Color){ 0, 0, 0, 150 }, a));
        DrawRectangle(0, y - S(16), sw, 2, Fade2(GOLDC, a * 0.6f));
        DrawRectangle(0, y + S(104), sw, 2, Fade2(GOLDC, a * 0.6f));
        DrawTextCentered(G.banner, sw / 2, y, S(56), Fade2(GOLDC, a));
        DrawTextCentered(G.subBanner, sw / 2, y + S(64), S(24), Fade2((Color){ 230, 225, 240, 255 }, a));
    }
}

void UIDrawCursor(void)
{
    Vector2 m = GetMousePosition();
    float r = S(10);
    float cd = G.player.atkCd / G.player.atkCdMax;
    DrawRing(m, r - 1.5f, r + 1.5f, 0, 360, 24, (Color){ 0, 0, 0, 150 });
    DrawRing(m, r - 1, r + 1, 0, 360, 24, (Color){ 255, 255, 255, 220 });
    if (cd > 0) DrawRing(m, r + 3, r + 5, -90, -90 + 360 * (1 - cd), 24, (Color){ 255, 220, 120, 220 });
    DrawCircleV(m, 2, WHITE);
}

// ----------------------------------------------------------------------------
// Écrans
// ----------------------------------------------------------------------------
void UIDrawTitle(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, (Color){ 5, 4, 10, 90 });
    DrawVignette(BLACK, 0.8f);
    DrawRectangleGradientV(0, 0, sw, sh / 2, (Color){ 0, 0, 0, 160 }, (Color){ 0, 0, 0, 40 });

    float t = G.realTime;
    int ty = (int)(sh * 0.14f);
    // chevalier animé
    float kb = sinf(t * 3) * S(6);
    float ks = U() * 2.6f;
    int kf = ((int)(t * 5)) % 4, sf = ((int)(t * 4)) % 2;
    DrawTexturePro(A.gKnight, (Rectangle){ kf * 32.0f, 0, 32, 32 }, (Rectangle){ sw / 2 - 16 * ks - S(380), ty + S(10) + kb, 32 * ks, 32 * ks }, (Vector2){ 0 }, 0, WHITE);
    DrawTexturePro(A.gSkeleton, (Rectangle){ sf * 32.0f, 0, -32, 32 }, (Rectangle){ sw / 2 - 16 * ks + S(380), ty + S(10) - kb, 32 * ks, 32 * ks }, (Vector2){ 0 }, 0, WHITE);

    DrawTextCentered("KNIGHT MAZE", sw / 2, ty, S(104), (Color){ 235, 230, 250, 255 });
    DrawTextCentered("LA DESCENTE", sw / 2, ty + S(112), S(48), GOLDC);
    DrawTextCentered("PADARMA Edition", sw / 2, ty + S(170), S(20), (Color){ 170, 160, 200, 255 });

    const char *items[4] = { "Nouvelle partie", "Records", "Commandes", "Quitter" };
    DrawMenu(items, 4, G.menuSel, 0.56f);

    int nUnlocked = 0;
    for (int i = 0; i < W_COUNT; i++) if (WeaponUnlocked((WeaponId)i)) nUnlocked++;
    DrawTextCentered(TextFormat("Armes debloquees : %d / %d", nUnlocked, W_COUNT), sw / 2, sh - S(98), S(20), (Color){ 180, 200, 255, 255 });
    if (G.scoreCount > 0)
        DrawTextCentered(TextFormat("Meilleur score : %d  (etage %d)", G.scores[0].score, G.scores[0].floor), sw / 2, sh - S(70), S(20), (Color){ 200, 190, 140, 255 });
    DrawTextCentered("F11 plein ecran   F2 musique on/off", sw / 2, sh - S(40), S(16), (Color){ 130, 125, 150, 255 });
}

static void DrawBuild(Rectangle r)
{
    Player *p = &G.player;
    DrawPanel(r);
    int x = (int)r.x + S(20), y = (int)r.y + S(16);
    int fs = S(18), lh = S(26);
    DrawTextShadow("TON CHEVALIER", x, y, S(22), GOLDC);
    y += S(36);
    DrawTextShadow(TextFormat("Niveau %d   Arme : %s", p->level, WEAPONS[p->weapon].name), x, y, fs, WHITE); y += lh;
    DrawTextShadow(TextFormat("Degats : %d   Critique : %d%%", PlayerWeaponDamage(), (int)((p->crit + WEAPONS[p->weapon].critAdd) * 100)), x, y, fs, WHITE); y += lh;
    DrawTextShadow(TextFormat("Vitesse : %d   Portee : %d", (int)p->speed, (int)PlayerReach()), x, y, fs, WHITE); y += lh;
    DrawTextShadow(TextFormat("Cadence : %.2fs   Dash : %.2fs", PlayerAtkCd(), p->dashCdMax), x, y, fs, WHITE); y += lh;
    DrawTextShadow(TextFormat("Vision : %.1f   Or total : %d", p->vision, G.goldTotal), x, y, fs, WHITE); y += lh + S(8);
    DrawTextShadow("Ameliorations :", x, y, fs, GOLDC); y += lh;
    bool any = false;
    for (int i = 0; i < UP_COUNT; i++)
    {
        if (p->stacks[i] == 0) continue;
        any = true;
        DrawRectangle(x, y + S(4), S(10), S(10), UPGRADES[i].color);
        DrawTextShadow(TextFormat("%s x%d", UPGRADES[i].name, p->stacks[i]), x + S(18), y, fs, (Color){ 220, 215, 235, 255 });
        y += S(22);
        if (y > r.y + r.height - S(30)) break;
    }
    if (!any) DrawTextShadow("aucune pour l'instant", x, y, fs, GRAY);
}

void UIDrawPause(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, (Color){ 0, 0, 0, 160 });
    DrawTextCentered("PAUSE", sw / 2, (int)(sh * 0.22f), S(72), WHITE);
    const char *items[4] = { "Reprendre", "Recommencer", "Commandes", "Abandonner" };
    DrawMenu(items, 4, G.menuSel, 0.45f);
    DrawBuild((Rectangle){ S(30), sh * 0.3f, S(380), sh * 0.6f });
}

Rectangle UICardRect(int i, int count)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    float w = S(300), h = S(360), gap = S(36);
    float total = count * w + (count - 1) * gap;
    float x = (sw - total) / 2 + i * (w + gap);
    float y = sh * 0.32f;
    return (Rectangle){ x, y, w, h };
}

static void DrawWrapped(const char *text, Rectangle r, int size, Color c)
{
    // découpe simple par mots
    char line[128] = { 0 };
    char word[64];
    int y = (int)r.y;
    const char *s = text;
    while (*s)
    {
        int n = 0;
        while (*s == ' ') s++;
        while (*s && *s != ' ' && n < 63) word[n++] = *s++;
        word[n] = 0;
        if (n == 0) break;
        char test[192];
        if (line[0]) snprintf(test, sizeof(test), "%s %s", line, word);
        else snprintf(test, sizeof(test), "%s", word);
        if (MeasureText(test, size) > r.width && line[0])
        {
            DrawTextCentered(line, (int)(r.x + r.width / 2), y, size, c);
            y += size + S(6);
            snprintf(line, sizeof(line), "%s", word);
        }
        else snprintf(line, sizeof(line), "%s", test);
    }
    if (line[0]) DrawTextCentered(line, (int)(r.x + r.width / 2), y, size, c);
}

void UIDrawLevelUp(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    float a = fminf(1, G.stateT * 4);
    DrawRectangle(0, 0, sw, sh, Fade2((Color){ 4, 3, 10, 255 }, 0.75f * a));
    DrawTextCentered("CHOISIS UNE AMELIORATION", sw / 2, (int)(sh * 0.14f), S(52), Fade2(GOLDC, a));
    if (G.pendingLevelUps > 1)
        DrawTextCentered(TextFormat("(+%d en attente)", G.pendingLevelUps - 1), sw / 2, (int)(sh * 0.14f) + S(62), S(20), Fade2(LIGHTGRAY, a));

    for (int i = 0; i < G.choiceCount; i++)
    {
        const UpgradeDef *u = &UPGRADES[G.choices[i]];
        Rectangle r = UICardRect(i, G.choiceCount);
        float appear = fminf(1, fmaxf(0, G.stateT * 4 - i * 0.4f));
        r.y += (1 - appear) * S(60);
        bool on = (i == G.menuSel);
        if (on) r.y -= S(12);
        DrawRectangleRec(r, Fade2((Color){ 20, 16, 32, 245 }, appear));
        DrawRectangleLinesEx(r, on ? 4 : 2, Fade2(on ? u->color : (Color){ 90, 80, 120, 255 }, appear));
        // icône
        Vector2 ic = { r.x + r.width / 2, r.y + S(80) };
        DrawCircleV(ic, S(48), Fade2(ColorBrightness(u->color, -0.6f), appear));
        DrawRing(ic, S(44), S(48), 0, 360, 32, Fade2(u->color, appear));
        char init[2] = { u->name[0], 0 };
        DrawTextCentered(init, (int)ic.x, (int)ic.y - S(28), S(56), Fade2(u->color, appear));
        DrawTextCentered(u->name, (int)(r.x + r.width / 2), (int)(r.y + S(150)), S(28), Fade2(WHITE, appear));
        DrawWrapped(u->desc, (Rectangle){ r.x + S(20), r.y + S(200), r.width - S(40), S(100) }, S(20), Fade2((Color){ 200, 195, 220, 255 }, appear));
        int st = G.player.stacks[G.choices[i]];
        DrawTextCentered(TextFormat("Niveau %d / %d", st + 1, u->maxStacks), (int)(r.x + r.width / 2), (int)(r.y + r.height - S(66)), S(18), Fade2(u->color, appear));
        DrawTextCentered(TextFormat("[%d]", i + 1), (int)(r.x + r.width / 2), (int)(r.y + r.height - S(36)), S(20), Fade2(GRAY, appear));
    }
}

static void DrawRunStats(int y)
{
    int sw = GetScreenWidth();
    int fs = S(24), lh = S(36);
    int mins = (int)(G.runTime / 60), secs = (int)G.runTime % 60;
    Rectangle r = { sw / 2.0f - S(260), (float)y - S(20), S(520), lh * 6 + S(30) };
    DrawPanel(r);
    DrawTextCentered(TextFormat("Etage atteint : %d", G.floor), sw / 2, y, fs, WHITE); y += lh;
    DrawTextCentered(TextFormat("Ennemis vaincus : %d", G.kills), sw / 2, y, fs, WHITE); y += lh;
    DrawTextCentered(TextFormat("Niveau : %d    Or : %d", G.player.level, G.goldTotal), sw / 2, y, fs, WHITE); y += lh;
    DrawTextCentered(TextFormat("Temps : %02d:%02d", mins, secs), sw / 2, y, fs, WHITE); y += lh;
    DrawTextCentered(TextFormat("SCORE : %d  (%s)", G.score, DIFFICULTIES[G.difficulty].name), sw / 2, y, S(34), GOLDC); y += lh + S(8);
    if (G.newRecord) DrawTextCentered("NOUVEAU RECORD !", sw / 2, y, S(24), (Color){ 120, 255, 170, (unsigned char)(180 + 75 * sinf(G.realTime * 8)) });
    else if (G.lastScoreRank >= 0) DrawTextCentered(TextFormat("Classement : #%d", G.lastScoreRank + 1), sw / 2, y, S(22), (Color){ 200, 200, 220, 255 });
}

void UIDrawGameOver(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    float a = fminf(1, G.stateT * 1.5f);
    DrawRectangle(0, 0, sw, sh, Fade2((Color){ 30, 0, 0, 255 }, 0.75f * a));
    DrawVignette(BLACK, 0.9f);
    DrawTextCentered("TU ES MORT", sw / 2, (int)(sh * 0.1f), S(90), Fade2((Color){ 230, 50, 50, 255 }, a));
    DrawTextCentered("Les profondeurs reclament une ame de plus...", sw / 2, (int)(sh * 0.1f) + S(100), S(22), Fade2(LIGHTGRAY, a));
    DrawRunStats((int)(sh * 0.32f));
    if (G.stateT > 0.8f)
    {
        const char *items[2] = { "Rejouer", "Menu principal" };
        DrawMenu(items, 2, G.menuSel, 0.74f);
    }
}

void UIDrawVictory(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    float a = fminf(1, G.stateT * 1.5f);
    DrawRectangle(0, 0, sw, sh, Fade2((Color){ 20, 14, 0, 255 }, 0.7f * a));
    DrawTextureEx(A.trophy, (Vector2){ sw / 2 - 16 * U() * 2.5f, sh * 0.02f }, 0, U() * 2.5f, Fade2(WHITE, a));
    DrawTextCentered("VICTOIRE !", sw / 2, (int)(sh * 0.15f), S(90), Fade2(GOLDC, a));
    DrawTextCentered("Le Roi Squelette est tombe. Le donjon est libere.", sw / 2, (int)(sh * 0.15f) + S(100), S(22), Fade2(WHITE, a));
    DrawRunStats((int)(sh * 0.34f));
    if (G.stateT > 1.0f)
    {
        const char *items[2] = { "Continuer (mode infini)", "Terminer la partie" };
        DrawMenu(items, 2, G.menuSel, 0.74f);
    }
}

void UIDrawScores(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, (Color){ 4, 3, 10, 200 });
    DrawTextCentered("RECORDS", sw / 2, (int)(sh * 0.08f), S(64), GOLDC);
    Rectangle r = { sw / 2.0f - S(420), sh * 0.2f, S(840), sh * 0.66f };
    DrawPanel(r);
    int fs = S(22), y = (int)r.y + S(24);
    int cols[7] = { (int)r.x + S(30), (int)r.x + S(80), (int)r.x + S(220), (int)r.x + S(400), (int)r.x + S(500), (int)r.x + S(610), (int)r.x + S(720) };
    const char *hdr[7] = { "#", "Score", "Difficulte", "Etage", "Kills", "Niveau", "Temps" };
    for (int i = 0; i < 7; i++) DrawTextShadow(hdr[i], cols[i], y, fs, GOLDC);
    y += S(40);
    if (G.scoreCount == 0) DrawTextCentered("Aucune partie enregistree. A toi de jouer !", sw / 2, y + S(40), fs, LIGHTGRAY);
    for (int i = 0; i < G.scoreCount; i++)
    {
        ScoreEntry *s = &G.scores[i];
        Color c = (i == 0) ? GOLDC : (i < 3 ? (Color){ 220, 220, 235, 255 } : (Color){ 170, 165, 190, 255 });
        DrawTextShadow(TextFormat("%d", i + 1), cols[0], y, fs, c);
        DrawTextShadow(TextFormat("%d%s", s->score, s->won ? " *" : ""), cols[1], y, fs, c);
        DrawTextShadow(DIFFICULTIES[s->difficulty].name, cols[2], y, fs, DIFFICULTIES[s->difficulty].color);
        DrawTextShadow(TextFormat("%d", s->floor), cols[3], y, fs, c);
        DrawTextShadow(TextFormat("%d", s->kills), cols[4], y, fs, c);
        DrawTextShadow(TextFormat("%d", s->level), cols[5], y, fs, c);
        DrawTextShadow(TextFormat("%02d:%02d", (int)(s->time / 60), (int)s->time % 60), cols[6], y, fs, c);
        y += S(38);
    }
    DrawTextCentered("* = Roi Squelette vaincu        [Echap] retour", sw / 2, (int)(r.y + r.height + S(20)), S(18), GRAY);
}

void UIDrawHelp(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, (Color){ 4, 3, 10, 215 });
    DrawTextCentered("COMMANDES", sw / 2, (int)(sh * 0.06f), S(60), GOLDC);
    Rectangle r = { sw / 2.0f - S(560), sh * 0.17f, S(1120), sh * 0.72f };
    DrawPanel(r);
    int fs = S(20), lh = S(30);
    int x1 = (int)r.x + S(40), x2 = (int)(r.x + r.width / 2) + S(10);
    int y = (int)r.y + S(26);
    const char *left[] = {
        "CLAVIER + SOURIS",
        "ZQSD / WASD / fleches : se deplacer",
        "Clic gauche / J : coup d'epee (vise a la souris)",
        "Espace / Shift / Clic droit : dash (invincible)",
        "F / B / Clic molette : poser une bombe",
        "R / H : boire une potion",
        "E / Entree : ouvrir, acheter, descendre",
        "TAB : carte du donjon    Echap / P : pause",
        "",
        "MANETTE",
        "Stick gauche : bouger    Stick droit : viser",
        "X / RT : attaque    A / LT : dash",
        "Y : bombe    LB : potion    B : interagir",
    };
    const char *right[] = {
        "CONSEILS",
        "- Chaque etage cache une CLE, gardee par un",
        "  ennemi elite (aura doree). Elle ouvre l'escalier.",
        "- Les salles se ferment tant qu'il reste des ennemis.",
        "- Frappe les fleches et orbes pour les RENVOYER.",
        "- Les murs fissures cachent des salles secretes :",
        "  fais-les sauter avec une bombe.",
        "- Les pics sortent en rythme : observe-les.",
        "- Le marchand accepte ton or. Les reliques et les",
        "  niveaux donnent des ameliorations au choix.",
        "- Le Roi Squelette attend a l'etage 5.",
        "- La lave de son antre brule.",
        "- Armes : debloque-les par tes exploits ou trouve-",
        "  les dans le donjon (tresors, elites, marchand).",
    };
    for (size_t i = 0; i < sizeof(left) / sizeof(left[0]); i++)
    {
        bool hdr = (i == 0 || i == 9);
        DrawTextShadow(left[i], x1, y + (int)i * lh, hdr ? S(22) : fs, hdr ? GOLDC : (Color){ 220, 215, 235, 255 });
    }
    for (size_t i = 0; i < sizeof(right) / sizeof(right[0]); i++)
    {
        bool hdr = (i == 0);
        DrawTextShadow(right[i], x2, y + (int)i * lh, hdr ? S(22) : fs, hdr ? GOLDC : (Color){ 220, 215, 235, 255 });
    }
    DrawTextCentered("[Echap] retour", sw / 2, (int)(r.y + r.height + S(16)), S(18), GRAY);
}

// ----------------------------------------------------------------------------
// Choix de l'arme de départ
// ----------------------------------------------------------------------------
Rectangle UIWeaponCardRect(int i)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    float w = S(360), h = S(240), gx = S(24), gy = S(20);
    float total = 3 * w + 2 * gx;
    float x = (sw - total) / 2 + (i % 3) * (w + gx);
    float y = sh * 0.18f + (i / 3) * (h + gy);
    return (Rectangle){ x, y, w, h };
}

void UIDrawWeaponSelect(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, (Color){ 4, 3, 10, 200 });
    DrawTextCentered("CHOISIS TON ARME", sw / 2, (int)(sh * 0.07f), S(56), GOLDC);
    for (int i = 0; i < W_COUNT; i++)
    {
        const WeaponDef *w = &WEAPONS[i];
        bool unlocked = WeaponUnlocked((WeaponId)i);
        bool on = (i == G.menuSel);
        Rectangle r = UIWeaponCardRect(i);
        if (on) r.y -= S(6);
        DrawRectangleRec(r, unlocked ? (Color){ 20, 16, 32, 240 } : (Color){ 12, 10, 16, 240 });
        DrawRectangleLinesEx(r, on ? 4 : 2, on ? (unlocked ? w->color : (Color){ 120, 110, 130, 255 }) : (Color){ 70, 62, 90, 255 });
        float cx = r.x + r.width / 2;
        Vector2 ic = { cx, r.y + S(62) };
        if (unlocked)
        {
            BeginBlendMode(BLEND_ADDITIVE);
            DrawCircleGradient((int)ic.x, (int)ic.y, S(56), (Color){ w->color.r, w->color.g, w->color.b, 70 }, (Color){ 0, 0, 0, 0 });
            EndBlendMode();
        }
        DrawWeaponIcon((WeaponId)i, ic, U() * 1.5f, on ? sinf(G.realTime * 3) * 6 : 0, unlocked ? WHITE : (Color){ 20, 18, 26, 255 });
        DrawTextCentered(unlocked ? w->name : "???", (int)cx, (int)(r.y + S(112)), S(26), unlocked ? w->color : GRAY);
        if (unlocked)
        {
            DrawWrapped(w->desc, (Rectangle){ r.x + S(14), r.y + S(146), r.width - S(28), S(40) }, S(16), (Color){ 210, 205, 225, 255 });
            int dmg = (int)roundf(2 * w->dmgMul) + w->dmgAdd;
            DrawTextCentered(TextFormat("Degats %d   Portee x%.1f   Vitesse x%.1f", dmg, w->rangeMul, 1.0f / w->cdMul), (int)cx, (int)(r.y + r.height - S(30)), S(15), (Color){ 160, 155, 180, 255 });
        }
        else
        {
            DrawTextCentered(TextFormat("Verrouille : %s", w->unlockText), (int)cx, (int)(r.y + S(146)), S(16), (Color){ 220, 110, 110, 255 });
            DrawTextCentered(WeaponUnlockProgress((WeaponId)i), (int)cx, (int)(r.y + S(172)), S(15), (Color){ 180, 175, 200, 255 });
            DrawTextCentered("ou trouve-la dans le donjon", (int)cx, (int)(r.y + r.height - S(30)), S(14), (Color){ 130, 125, 150, 255 });
        }
    }
    DrawTextCentered("Fleches / souris : choisir    Entree : commencer    Echap : retour", sw / 2, sh - S(36), S(18), GRAY);
}

// ----------------------------------------------------------------------------
// Choix de la difficulté
// ----------------------------------------------------------------------------
void UIDrawDifficulty(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, (Color){ 4, 3, 10, 190 });
    DrawTextCentered("DIFFICULTE", sw / 2, (int)(sh * 0.1f), S(60), GOLDC);
    for (int i = 0; i < DIFF_COUNT; i++)
    {
        const DifficultyDef *d = &DIFFICULTIES[i];
        Rectangle r = UIMenuItemRect(i, DIFF_COUNT, 0.3f);
        bool on = (i == G.menuSel);
        float pulse = 0.6f + 0.4f * sinf(G.realTime * 6);
        DrawRectangleRec(r, on ? (Color){ 30, 24, 20, 235 } : (Color){ 12, 10, 18, 190 });
        DrawRectangleLinesEx(r, on ? 3.0f : 1.0f, on ? Fade2(d->color, pulse) : (Color){ 80, 70, 100, 255 });
        int size = S(30);
        DrawTextCentered(d->name, (int)(r.x + r.width / 2), (int)(r.y + r.height / 2 - size / 2), size, on ? d->color : (Color){ 210, 205, 225, 255 });
        if (on)
        {
            float ax = r.x - S(24) - sinf(G.realTime * 8) * S(4), ay = r.y + r.height / 2;
            DrawTriangle((Vector2){ ax, ay - S(10) }, (Vector2){ ax, ay + S(10) }, (Vector2){ ax + S(14), ay }, d->color);
        }
    }
    const DifficultyDef *d = &DIFFICULTIES[G.menuSel];
    Rectangle last = UIMenuItemRect(DIFF_COUNT - 1, DIFF_COUNT, 0.3f);
    DrawTextCentered(d->desc, sw / 2, (int)(last.y + last.height + S(40)), S(22), d->color);
    DrawTextCentered("Les armes se debloquent dans toutes les difficultes.", sw / 2, (int)(last.y + last.height + S(76)), S(17), (Color){ 170, 165, 190, 255 });
    DrawTextCentered("Entree : continuer    Echap : retour", sw / 2, sh - S(36), S(18), GRAY);
}
