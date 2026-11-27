// =============================================================================
//  player.c : le chevalier. Déplacement fluide, coups d'épée (avec parade des
//             projectiles), dash invincible, bombes, potions, interactions.
// =============================================================================
#include "game.h"
#include <math.h>
#include <string.h>


const UpgradeDef UPGRADES[UP_COUNT] = {
    [UP_FORCE]      = { "Force",            "+1 degat a chaque coup",                 10, { 230, 80, 60, 255 } },
    [UP_VITALITE]   = { "Coeur de chene",   "+1 coeur max et soin",                   6,  { 240, 70, 90, 255 } },
    [UP_HERMES]     = { "Bottes d'Hermes",  "+10% vitesse de deplacement",            5,  { 90, 140, 255, 255 } },
    [UP_VISION]     = { "Lunettes",         "Rayon de lumiere +1.5",                  4,  { 255, 120, 160, 255 } },
    [UP_PORTEE]     = { "Lame longue",      "+18% portee de l'epee",                  4,  { 200, 200, 220, 255 } },
    [UP_FRENESIE]   = { "Frenesie",         "Frappe 15% plus vite",                   4,  { 255, 170, 40, 255 } },
    [UP_CRITIQUE]   = { "Oeil du faucon",   "+12% chance de critique (x2)",           4,  { 255, 230, 80, 255 } },
    [UP_VAMPIRE]    = { "Vampirisme",       "10% de chance de soin a chaque kill",    3,  { 170, 20, 50, 255 } },
    [UP_SPECTRALE]  = { "Lame spectrale",   "Chaque coup lance une onde",             3,  { 120, 230, 255, 255 } },
    [UP_CHARGE]     = { "Charge",           "Dash -20% recharge et blesse",           3,  { 120, 255, 160, 255 } },
    [UP_AIMANT]     = { "Aimant",           "Attire les objets de plus loin",         2,  { 180, 180, 255, 255 } },
    [UP_EPINES]     = { "Epines",           "Qui te touche prend 3 degats",           3,  { 120, 200, 80, 255 } },
    [UP_ARTIFICIER] = { "Artificier",       "+3 bombes, explosions +25%",             3,  { 255, 110, 30, 255 } },
    [UP_CUPIDITE]   = { "Cupidite",         "+50% d'or ramasse",                      2,  { 255, 210, 60, 255 } },
    [UP_PHENIX]     = { "Plume de phenix",  "Ressuscite une fois",                    1,  { 255, 140, 60, 255 } },
};

static bool gAimMouse = true;
static float gStepT = 0;
static float gHazardCd = 0;
static float gSplashT = 0;

void PlayerReset(Player *p)
{
    memset(p, 0, sizeof(*p));
    p->radius = 9;
    p->hp = p->maxHp = 6;
    p->speed = 118;
    p->atkCdMax = 0.36f;
    p->damage = 2;
    p->range = 34;
    p->crit = 0.05f;
    p->dashCdMax = 0.85f;
    p->vision = 5.5f;
    p->magnet = 42;
    p->goldMul = 1.0f;
    p->bombPower = 1.0f;
    p->level = 1;
    p->xpNext = 12;
    p->bombs = 2;
    p->potions = 0;
    p->weapon = W_SWORD;
    p->aim = (Vector2){ 1, 0 };
}

// ----------------------------------------------------------------------------
// Entrées
// ----------------------------------------------------------------------------
Vector2 PlayerInputMove(void)
{
    Vector2 m = { 0 };
    if (G.bot) return G.botMove;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) m.x += 1;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) m.x -= 1;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) m.y += 1;
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) m.y -= 1;
    if (IsGamepadAvailable(0))
    {
        Vector2 s = { GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y) };
        if (Vector2Length(s) > 0.25f) { m = s; G.usingGamepad = true; }
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) m.x += 1;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) m.x -= 1;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) m.y += 1;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP)) m.y -= 1;
    }
    if (Vector2Length(m) > 1.0f) m = Vector2Normalize(m);
    return m;
}

static bool PadPressed(int b) { return IsGamepadAvailable(0) && IsGamepadButtonPressed(0, b); }
static bool PadDown(int b) { return IsGamepadAvailable(0) && IsGamepadButtonDown(0, b); }

static void UpdateAim(Player *p)
{
    Vector2 md = GetMouseDelta();
    if (md.x != 0 || md.y != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { gAimMouse = true; G.usingGamepad = false; }
    if (IsKeyPressed(KEY_J) || IsKeyPressed(KEY_K)) gAimMouse = false;

    if (IsGamepadAvailable(0))
    {
        Vector2 r = { GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X), GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y) };
        if (Vector2Length(r) > 0.35f) { p->aim = Vector2Normalize(r); gAimMouse = false; G.usingGamepad = true; return; }
    }
    if (G.bot) return;
    if (gAimMouse && !G.usingGamepad)
    {
        Vector2 d = Vector2Subtract(G.mouseWorld, p->pos);
        if (Vector2Length(d) > 2) p->aim = Vector2Normalize(d);
    }
    else if (Vector2Length(p->moveDir) > 0.1f) p->aim = Vector2Normalize(p->moveDir);
}

// ----------------------------------------------------------------------------
// Armes
// ----------------------------------------------------------------------------
const WeaponDef WEAPONS[W_COUNT] = {
    //            nom               description                                    déblocage                         dmgMul add  portée cd    arc   recul crit  move  anim
    [W_SWORD]   = { "Epee",          "Equilibree. Pare les projectiles.",           "Arme de depart",                1.0f, 0, 1.00f, 1.00f, 140, 260, 0.00f, 0.65f, 0.20f, { 200, 215, 240, 255 } },
    [W_DAGGERS] = { "Dagues jumelles","Frappes tres rapides, critiques frequents.", "Atteindre l'etage 2",           0.6f, 0, 0.80f, 0.45f, 100, 110, 0.15f, 0.90f, 0.12f, { 140, 240, 200, 255 } },
    [W_SPEAR]   = { "Lance",         "Tres longue portee, transperce en ligne.",    "Vaincre 100 ennemis",           1.1f, 1, 1.75f, 1.15f,  36, 340, 0.05f, 0.70f, 0.22f, { 255, 120, 110, 255 } },
    [W_AXE]     = { "Hache de guerre","Coup circulaire lent et devastateur.",       "Vaincre 3 elites",              1.6f, 1, 1.12f, 1.70f, 300, 380, 0.00f, 0.45f, 0.32f, { 255, 190, 80, 255 } },
    [W_HAMMER]  = { "Marteau",       "Ecrase le sol en zone et etourdit.",          "Atteindre l'etage 4",           2.2f, 1, 0.95f, 2.10f,   0, 300, 0.00f, 0.35f, 0.40f, { 210, 160, 110, 255 } },
    [W_BOW]     = { "Arc",           "Tire des fleches a distance. Ne pare pas.",   "Vaincre le Roi Squelette",      0.9f, 0, 1.00f, 0.95f,   0,  80, 0.05f, 0.80f, 0.18f, { 170, 230, 120, 255 } },
};

int PlayerWeaponDamage(void)
{
    const Player *p = &G.player;
    const WeaponDef *w = &WEAPONS[p->weapon];
    int d = (int)roundf(p->damage * w->dmgMul) + w->dmgAdd;
    return d < 1 ? 1 : d;
}

float PlayerReach(void) { return G.player.range * WEAPONS[G.player.weapon].rangeMul; }
float PlayerAtkCd(void) { return G.player.atkCdMax * WEAPONS[G.player.weapon].cdMul; }

static bool RollCrit(Player *p) { return Chance(p->crit + WEAPONS[p->weapon].critAdd); }

static void Parry(Player *p, Projectile *pr, Vector2 dir)
{
    float sp = Vector2Length(pr->vel) * 1.4f + 60;
    pr->fromPlayer = true;
    pr->vel = Vector2Scale(dir, sp);
    int base = PlayerWeaponDamage();
    pr->damage = (base > 2 ? base : 2) + (pr->type == PR_ORB ? 2 : 0);
    pr->life = 1.5f;
    pr->homing = false;
    pr->hitCount = 0;
    PlaySfx(SFX_PARRY, 1.0f, 0.1f);
    FxHitstop(0.06f);
    FxShake(3);
    FxBurst(pr->pos, 10, 160, 0.3f, 2, (Color){ 255, 255, 200, 255 }, FX_SPARK);
    FxText(pr->pos, "PARADE!", (Color){ 160, 230, 255, 255 }, 16);
    (void)p;
}

// coups en arc (épée, dagues, lance, hache)
static void SwingHits(Player *p)
{
    const WeaponDef *w = &WEAPONS[p->weapon];
    float reach = PlayerReach();
    float half = w->arc * 0.5f;
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &G.enemies[i];
        if (!e->active || e->spawnT > 0 || e->lastSwing == p->swingId) continue;
        Vector2 d = Vector2Subtract(e->pos, p->pos);
        float dist = Vector2Length(d);
        if (dist > reach + e->radius) continue;
        if (dist > e->radius + 8 && AngleDiff(V2Angle(d), p->atkAngle) > half + 6) continue;
        if (!WorldLOS(p->pos, e->pos)) continue;
        e->lastSwing = p->swingId;
        bool crit = RollCrit(p);
        int dmg = PlayerWeaponDamage() * (crit ? 2 : 1);
        EnemyDamage(i, dmg, dist > 0.1f ? Vector2Scale(d, 1.0f / dist) : p->aim, w->knock, crit);
    }
    // parade : renvoie les projectiles ennemis
    for (int i = 0; i < MAX_PROJECTILES; i++)
    {
        Projectile *pr = &G.proj[i];
        if (!pr->active || pr->fromPlayer) continue;
        Vector2 d = Vector2Subtract(pr->pos, p->pos);
        float dist = Vector2Length(d);
        if (dist > reach + pr->radius + 6) continue;
        if (dist > 10 && AngleDiff(V2Angle(d), p->atkAngle) > half + 15) continue;
        Parry(p, pr, p->aim);
    }
    // caisses et jarres
    int tx0 = ToTile(p->pos.x - reach - 16), tx1 = ToTile(p->pos.x + reach + 16);
    int ty0 = ToTile(p->pos.y - reach - 16), ty1 = ToTile(p->pos.y + reach + 16);
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++)
        {
            int t = WorldTile(tx, ty);
            if (t != T_CRATE && t != T_POT) continue;
            Vector2 c = TileCenter(tx, ty);
            Vector2 d = Vector2Subtract(c, p->pos);
            float dist = Vector2Length(d);
            if (dist > reach + 14) continue;
            if (dist > 18 && AngleDiff(V2Angle(d), p->atkAngle) > half + 10) continue;
            BreakTile(tx, ty);
        }
}

// marteau : impact en zone devant le joueur
static Vector2 SmashCenter(Player *p) { return Vector2Add(p->pos, Vector2Scale(V2Dir(p->atkAngle), PlayerReach() * 0.85f)); }
static float SmashRadius(Player *p) { return 20 + p->range * 0.45f; }

static void Smash(Player *p)
{
    const WeaponDef *w = &WEAPONS[p->weapon];
    Vector2 c = SmashCenter(p);
    float R = SmashRadius(p);
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &G.enemies[i];
        if (!e->active || e->spawnT > 0) continue;
        Vector2 d = Vector2Subtract(e->pos, c);
        float dist = Vector2Length(d);
        if (dist > R + e->radius) continue;
        bool crit = RollCrit(p);
        Vector2 dir = dist > 0.1f ? Vector2Scale(d, 1.0f / dist) : p->aim;
        e->stun = fmaxf(e->stun, e->type == E_BOSS ? 0.3f : 1.2f);
        EnemyDamage(i, PlayerWeaponDamage() * (crit ? 2 : 1), dir, w->knock, crit);
    }
    for (int i = 0; i < MAX_PROJECTILES; i++)
    {
        Projectile *pr = &G.proj[i];
        if (!pr->active || pr->fromPlayer) continue;
        if (Vector2Distance(pr->pos, c) > R + pr->radius) continue;
        Parry(p, pr, Vector2Normalize(Vector2Subtract(pr->pos, p->pos)));
    }
    int r = (int)(R / TILE) + 1;
    for (int ty = ToTile(c.y) - r; ty <= ToTile(c.y) + r; ty++)
        for (int tx = ToTile(c.x) - r; tx <= ToTile(c.x) + r; tx++)
            if (Vector2Distance(TileCenter(tx, ty), c) < R + 12) BreakTile(tx, ty);
    FxSpawn(c, (Vector2){ 0 }, 0.35f, R * 1.4f, (Color){ 255, 230, 190, 255 }, FX_RING);
    FxBurst(c, 18, 150, 0.6f, 4, (Color){ 150, 140, 130, 255 }, FX_SQUARE);
    FxBurst(c, 6, 50, 0.7f, 9, (Color){ 120, 110, 100, 255 }, FX_SMOKE);
    PlaySfxAt(SFX_CRATE, c, 1.0f, 0.1f);
    PlaySfxAt(SFX_BOOM, c, 0.35f, 0.2f);
    FxShake(6);
    FxHitstop(0.05f);
}

static void StartSwing(Player *p)
{
    const WeaponDef *w = &WEAPONS[p->weapon];
    p->atkDur = w->animTime;
    p->atkTimer = w->animTime;
    p->atkCd = PlayerAtkCd();
    p->atkAngle = V2Angle(p->aim);
    p->swingId++;
    p->combo ^= 1;

    if (p->beamLevel > 0)
    {
        int dmg = (PlayerWeaponDamage() + 1) / 2 + p->beamLevel - 1;
        if (dmg < 1) dmg = 1;
        Projectile *b = ProjSpawn(PR_BEAM, true, Vector2Add(p->pos, Vector2Scale(p->aim, 14)), Vector2Scale(p->aim, 320), dmg);
        if (b) { b->pierce = 1 + p->beamLevel; b->life = 0.45f + 0.1f * p->beamLevel; }
    }

    switch (p->weapon)
    {
        case W_BOW:
        {
            Projectile *a = ProjSpawn(PR_ARROW, true, Vector2Add(p->pos, Vector2Scale(p->aim, 12)), Vector2Scale(p->aim, 440), PlayerWeaponDamage());
            if (a) a->life = 1.2f;
            PlaySfx(SFX_SHOOT, 0.8f, 0.1f);
            return;
        }
        case W_HAMMER:
            p->smashT = 0.18f;
            PlaySfx(SFX_SWING, 0.8f, 0.05f);
            return;
        case W_SPEAR:
            WorldMove(&p->pos, p->radius, Vector2Scale(p->aim, 8), false);
            PlaySfx(SFX_SWING, 0.9f, 0.1f);
            break;
        case W_DAGGERS:
            PlaySfx(SFX_SWING, 0.6f, 0.3f);
            break;
        default:
            WorldMove(&p->pos, p->radius, Vector2Scale(p->aim, 4), false);
            PlaySfx(SFX_SWING, 1.0f, 0.15f);
            break;
    }
    SwingHits(p);
}

static void StartDash(Player *p)
{
    Vector2 d = p->moveDir;
    if (Vector2Length(d) < 0.1f) d = p->aim;
    p->dashDir = Vector2Normalize(d);
    p->dashT = 0.17f;
    p->dashCd = p->dashCdMax;
    p->dashId++;
    p->invuln = fmaxf(p->invuln, 0.22f);
    PlaySfx(SFX_DASH, 1.0f, 0.1f);
    FxBurst(p->pos, 8, 80, 0.4f, 6, (Color){ 200, 200, 210, 255 }, FX_SMOKE);
}

void PlayerDamage(int amount, Vector2 from)
{
    Player *p = &G.player;
    if (p->invuln > 0 || p->dashT > 0 || p->hp <= 0 || G.state != ST_PLAYING) return;
    if (p->shield > 0)
    {
        p->shield--;
        p->invuln = 0.85f;
        PlaySfx(SFX_PARRY, 1.0f, 0.05f);
        FxShake(4);
        FxBurst(p->pos, 18, 150, 0.5f, 3, (Color){ 120, 170, 255, 255 }, FX_SPARK);
        FxText(p->pos, "BLOQUE", (Color){ 140, 190, 255, 255 }, 16);
        return;
    }
    p->hp -= amount;
    p->invuln = 0.85f;
    p->hurtFlash = 0.35f;
    Vector2 away = Vector2Subtract(p->pos, from);
    if (Vector2Length(away) > 0.1f) WorldMove(&p->pos, p->radius, Vector2Scale(Vector2Normalize(away), 10), false);
    PlaySfx(SFX_HURT, 1.0f, 0.05f);
    FxShake(7);
    FxHitstop(0.09f);
    FxBurst(p->pos, 14, 140, 0.5f, 3, (Color){ 200, 20, 30, 255 }, FX_SQUARE);
    FxText(p->pos, TextFormat("-%d", amount), (Color){ 255, 60, 60, 255 }, 20);

    if (p->hp <= 0)
    {
        if (p->phoenix)
        {
            p->phoenix = false;
            p->hp = (p->maxHp + 1) / 2;
            p->invuln = 2.5f;
            GameBanner("PHENIX !", "Tu renais de tes cendres");
            Explosion(p->pos, 110, 8, false);
            FxBurst(p->pos, 60, 260, 1.0f, 4, (Color){ 255, 150, 40, 255 }, FX_SQUARE);
            PlaySfx(SFX_HEAL, 1.0f, 0);
        }
        else
        {
            p->hp = 0;
            GameOnPlayerDeath();
        }
    }
}

void PlayerHeal(int amount)
{
    Player *p = &G.player;
    int before = p->hp;
    p->hp += amount;
    if (p->hp > p->maxHp) p->hp = p->maxHp;
    if (p->hp > before)
    {
        FxText(p->pos, TextFormat("+%d", p->hp - before), (Color){ 90, 255, 120, 255 }, 18);
        FxBurst(p->pos, 10, 70, 0.6f, 3, (Color){ 90, 255, 120, 255 }, FX_CIRCLE);
    }
}

void PlayerApplyUpgrade(UpgradeId id)
{
    Player *p = &G.player;
    p->stacks[id]++;
    switch (id)
    {
        case UP_FORCE:      p->damage += 1; break;
        case UP_VITALITE:   p->maxHp += 2; p->hp += 2; break;
        case UP_HERMES:     p->speed *= 1.10f; break;
        case UP_VISION:     p->vision += 1.5f; G.fovDirty = true; break;
        case UP_PORTEE:     p->range *= 1.18f; break;
        case UP_FRENESIE:   p->atkCdMax *= 0.85f; break;
        case UP_CRITIQUE:   p->crit += 0.12f; break;
        case UP_VAMPIRE:    p->vampChance += 0.10f; break;
        case UP_SPECTRALE:  p->beamLevel += 1; break;
        case UP_CHARGE:     p->dashCdMax *= 0.8f; break;
        case UP_AIMANT:     p->magnet *= 1.7f; break;
        case UP_EPINES:     p->thorns += 3; break;
        case UP_ARTIFICIER: p->bombs += 3; p->bombPower *= 1.25f; break;
        case UP_CUPIDITE:   p->goldMul += 0.5f; break;
        case UP_PHENIX:     p->phoenix = true; break;
        default: break;
    }
    if (p->hp > p->maxHp) p->hp = p->maxHp;
}

void PlayerAddXP(int xp)
{
    Player *p = &G.player;
    p->xp += xp;
    while (p->xp >= p->xpNext)
    {
        p->xp -= p->xpNext;
        p->level++;
        p->xpNext = (int)(p->xpNext * 1.28f + 5);
        G.pendingLevelUps++;
        PlaySfx(SFX_LEVELUP, 1.0f, 0);
        FxText(Vector2Add(p->pos, (Vector2){ 0, -20 }), "NIVEAU +1", (Color){ 255, 230, 90, 255 }, 22);
        FxBurst(p->pos, 30, 180, 0.8f, 3, (Color){ 255, 230, 90, 255 }, FX_SPARK);
        PlayerHeal(2);
    }
}

// ----------------------------------------------------------------------------
// Pièges et sols spéciaux
// ----------------------------------------------------------------------------
static void Teleport(Player *p)
{
    World *w = &G.world;
    int tries = 0, ri;
    do { ri = RandI(0, w->roomCount - 1); tries++; }
    while (tries < 50 && (w->rooms[ri].type == ROOM_SECRET || w->rooms[ri].type == ROOM_BOSS || w->rooms[ri].locked ||
                          WorldInsideRoom(ri, p->pos, 0)));
    FxBurst(p->pos, 30, 160, 0.6f, 3, (Color){ 80, 160, 255, 255 }, FX_CIRCLE);
    p->pos = WorldRandomFloorInRoom(ri, 1);
    G.cam.target = p->pos;
    FxBurst(p->pos, 30, 160, 0.6f, 3, (Color){ 80, 160, 255, 255 }, FX_CIRCLE);
    PlaySfx(SFX_TP, 1.0f, 0);
    GameMessage("Un portail t'a aspire !", (Color){ 120, 180, 255, 255 });
    G.fovDirty = true;
    p->invuln = fmaxf(p->invuln, 0.6f);
}

static void CheckHazards(Player *p, float dt)
{
    gHazardCd -= dt;
    int tx = ToTile(p->pos.x), ty = ToTile(p->pos.y);
    int t = WorldTile(tx, ty);
    if (t == T_SPIKES && WorldSpikesUp(tx, ty) && p->dashT <= 0 && p->invuln <= 0)
    {
        PlaySfx(SFX_TRAP, 1.0f, 0.1f);
        PlayerDamage(1, TileCenter(tx, ty));
    }
    if (t == T_WATER && WorldIsLava() && p->dashT <= 0 && p->invuln <= 0 && gHazardCd <= 0)
    {
        gHazardCd = 0.5f;
        PlayerDamage(1, p->pos);
        FxBurst(p->pos, 10, 90, 0.5f, 3, (Color){ 255, 140, 30, 255 }, FX_SQUARE);
    }
    if (t == T_PORTAL)
    {
        WorldSetTile(tx, ty, T_FLOOR);
        Teleport(p);
    }
}

// ----------------------------------------------------------------------------
// Mise à jour
// ----------------------------------------------------------------------------
static void TryStairs(Player *p)
{
    World *w = &G.world;
    int tx = ToTile(p->pos.x), ty = ToTile(p->pos.y);
    bool near = false;
    for (int dy = -1; dy <= 1 && !near; dy++)
        for (int dx = -1; dx <= 1 && !near; dx++)
            if (WorldTile(tx + dx, ty + dy) == T_STAIRS && Vector2Distance(TileCenter(tx + dx, ty + dy), p->pos) < 30) near = true;
    if (!near) return;
    if (w->stairsOpen) { GameNextFloor(); return; }
    if (p->keys > 0) { p->keys--; GameNextFloor(); return; }
    PlaySfx(SFX_DENY, 1.0f, 0);
    GameMessage("Verrouille. La cle est gardee par un elite (crane dore).", (Color){ 255, 200, 90, 255 });
}

void PlayerUpdate(float dt)
{
    Player *p = &G.player;

    p->moveDir = PlayerInputMove();
    UpdateAim(p);

    p->atkTimer = fmaxf(0, p->atkTimer - dt);
    p->atkCd = fmaxf(0, p->atkCd - dt);
    p->dashCd = fmaxf(0, p->dashCd - dt);
    p->invuln = fmaxf(0, p->invuln - dt);
    p->hurtFlash = fmaxf(0, p->hurtFlash - dt);

    bool attack = G.botAttack || IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsKeyDown(KEY_J) || PadDown(GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || PadDown(GAMEPAD_BUTTON_RIGHT_TRIGGER_2);
    bool dash = G.botDash || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_LEFT_SHIFT) || IsKeyPressed(KEY_K) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) ||
                PadPressed(GAMEPAD_BUTTON_RIGHT_FACE_DOWN) || PadPressed(GAMEPAD_BUTTON_LEFT_TRIGGER_2);
    bool bomb = IsKeyPressed(KEY_F) || IsKeyPressed(KEY_B) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE) || PadPressed(GAMEPAD_BUTTON_RIGHT_FACE_UP);
    bool potion = IsKeyPressed(KEY_R) || IsKeyPressed(KEY_H) || PadPressed(GAMEPAD_BUTTON_LEFT_TRIGGER_1);
    bool interact = IsKeyPressed(KEY_E) || IsKeyPressed(KEY_ENTER) || PadPressed(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);

    if (dash && p->dashCd <= 0 && p->dashT <= 0) StartDash(p);
    if (attack && p->atkCd <= 0 && p->dashT <= 0) StartSwing(p);
    else if (p->atkTimer > p->atkDur * 0.45f && p->weapon != W_BOW && p->weapon != W_HAMMER) SwingHits(p);  // la lame reste active un court instant
    if (p->smashT > 0)
    {
        p->smashT -= dt;
        if (p->smashT <= 0) Smash(p);
    }

    if (bomb)
    {
        if (p->bombs > 0)
        {
            p->bombs--;
            BombThrow(Vector2Add(p->pos, Vector2Scale(p->aim, 8)), Vector2Add(Vector2Scale(p->aim, 170), Vector2Scale(p->moveDir, 60)));
        }
        else { PlaySfx(SFX_DENY, 0.6f, 0); GameMessage("Plus de bombes !", LIGHTGRAY); }
    }
    if (potion)
    {
        if (p->potions > 0 && p->hp < p->maxHp)
        {
            p->potions--;
            PlayerHeal(4);
            PlaySfx(SFX_HEAL, 1.0f, 0);
        }
        else if (p->potions <= 0) { PlaySfx(SFX_DENY, 0.6f, 0); GameMessage("Aucune potion.", LIGHTGRAY); }
        else GameMessage("Tu es deja en pleine forme.", LIGHTGRAY);
    }
    if (interact)
    {
        if (!PickupsInteract()) TryStairs(p);
    }

    // déplacement
    int tx = ToTile(p->pos.x), ty = ToTile(p->pos.y);
    bool inWater = WorldTile(tx, ty) == T_WATER;
    Vector2 vel;
    if (p->dashT > 0)
    {
        p->dashT -= dt;
        vel = Vector2Scale(p->dashDir, 370);
        p->trailT -= dt;
        if (p->trailT <= 0)
        {
            p->trailT = 0.03f;
            Particle *g = FxSpawnEx(p->pos, (Vector2){ 0 }, 0.25f, 1, (Color){ 140, 200, 255, 255 }, FX_GHOST, 0, 0);
            g->faceLeft = p->faceLeft;
        }
        // Charge : le dash blesse
        if (p->stacks[UP_CHARGE] > 0)
        {
            for (int i = 0; i < MAX_ENEMIES; i++)
            {
                Enemy *e = &G.enemies[i];
                if (!e->active || e->spawnT > 0 || e->lastDash == p->dashId) continue;
                if (Vector2Distance(e->pos, p->pos) < e->radius + p->radius + 6)
                {
                    e->lastDash = p->dashId;
                    EnemyDamage(i, PlayerWeaponDamage() + p->stacks[UP_CHARGE], p->dashDir, 200, false);
                }
            }
        }
    }
    else
    {
        float sp = p->speed * (inWater ? 0.6f : 1.0f) * ((p->atkTimer > 0 || p->smashT > 0) ? WEAPONS[p->weapon].moveMul : 1.0f);
        vel = Vector2Scale(p->moveDir, sp);
    }
    WorldMove(&p->pos, p->radius, Vector2Scale(vel, dt), false);

    float moving = Vector2Length(p->moveDir);
    if (moving > 0.1f)
    {
        p->walkAnim += dt * 12;
        gStepT -= dt;
        if (gStepT <= 0) { gStepT = 0.32f; PlaySfx(inWater ? SFX_SPLASH : SFX_STEP, inWater ? 0.6f : 1.0f, 0.2f); }
        if (inWater)
        {
            gSplashT -= dt;
            if (gSplashT <= 0) { gSplashT = 0.08f; FxSpawnEx(Vector2Add(p->pos, (Vector2){ RandF(-6, 6), 8 }), (Vector2){ RandF(-30, 30), RandF(-60, -20) }, 0.4f, 2, (Color){ 160, 210, 255, 200 }, FX_SQUARE, 1, 200); }
        }
    }
    else p->walkAnim = 0;

    // orientation du sprite : suit la visée pendant une attaque, sinon le mouvement
    if (p->atkTimer > 0 || gAimMouse) p->faceLeft = p->aim.x < -0.1f ? true : (p->aim.x > 0.1f ? false : p->faceLeft);
    else if (fabsf(p->moveDir.x) > 0.1f) p->faceLeft = p->moveDir.x < 0;

    CheckHazards(p, dt);
}

// ----------------------------------------------------------------------------
// Rendu
// ----------------------------------------------------------------------------
// arme tenue : l'icône pointe vers le haut-droite, poignée en bas à gauche
static void DrawHeld(WeaponId w, Vector2 hand, float angleDeg, float scale, Color tint)
{
    float s = 32 * scale;
    DrawTexturePro(A.gWeapons, (Rectangle){ w * 32.0f, 0, 32, 32 }, (Rectangle){ hand.x, hand.y, s, s },
                   (Vector2){ 5 * scale, 27 * scale }, angleDeg + 45, tint);
}

static void DrawWeapon(Player *p)
{
    WeaponId w = p->weapon;
    float reach = PlayerReach();
    Vector2 dir = V2Dir(p->atkAngle);
    bool attacking = p->atkTimer > 0 || p->smashT > 0;
    float t = attacking && p->atkDur > 0 ? 1.0f - p->atkTimer / p->atkDur : 1.0f;
    float alpha = 1.0f - t;
    float side = p->combo ? 1.0f : -1.0f;

    if (!attacking)
    {
        if (w == W_BOW) { DrawHeld(w, Vector2Add(p->pos, Vector2Scale(p->aim, 5)), V2Angle(p->aim), 0.75f, WHITE); return; }
        Vector2 hand = { p->pos.x + (p->faceLeft ? -7.0f : 7.0f), p->pos.y + 3 };
        float rest = p->faceLeft ? 125.0f : 55.0f;
        DrawHeld(w, hand, rest, 0.7f, WHITE);
        return;
    }

    switch (w)
    {
        case W_SWORD:
        case W_AXE:
        {
            float span = (w == W_AXE) ? 300.0f : 140.0f;
            float speed = (w == W_AXE) ? 1.4f : 1.8f;
            float a0 = p->atkAngle - span / 2 * side;
            float a1 = a0 + span * side * fminf(1.0f, t * speed);
            float lo = fminf(a0, a1), hi = fmaxf(a0, a1);
            Color trail = (w == W_AXE) ? (Color){ 255, 210, 150, 255 } : (Color){ 200, 230, 255, 255 };
            DrawRing(p->pos, reach * 0.45f, reach + 4, lo, hi, 24, Fade2(WHITE, 0.3f * alpha));
            DrawRing(p->pos, reach, reach + 3, lo, hi, 24, Fade2(trail, 0.8f * alpha));
            if (w == W_SWORD)
            {
                float sz = reach * 1.5f;
                DrawTexturePro(A.attack, (Rectangle){ 0, 0, 32, side > 0 ? 32.0f : -32.0f },
                               (Rectangle){ p->pos.x + dir.x * reach * 0.6f, p->pos.y + dir.y * reach * 0.6f, sz, sz },
                               (Vector2){ sz / 2, sz / 2 }, p->atkAngle + 90, Fade2(WHITE, alpha));
            }
            DrawHeld(w, Vector2Add(p->pos, Vector2Scale(V2Dir(a1), 4)), a1, (w == W_AXE ? 1.1f : 0.95f) * reach / 34.0f / (w == W_AXE ? 1.12f : 1.0f), WHITE);
            break;
        }
        case W_DAGGERS:
        {
            float ext = sinf(t * PI);
            float a = p->atkAngle + 14 * side;
            DrawRing(p->pos, reach * 0.5f, reach + 2, p->atkAngle - 50, p->atkAngle + 50, 12, Fade2((Color){ 160, 255, 220, 255 }, 0.35f * alpha));
            DrawHeld(w, Vector2Add(p->pos, Vector2Scale(V2Dir(a), 3 + ext * 9)), a, 0.8f, WHITE);
            break;
        }
        case W_SPEAR:
        {
            float ext = sinf(t * PI);
            Vector2 hand = Vector2Add(p->pos, Vector2Scale(dir, -4 + ext * reach * 0.45f));
            DrawLineEx(p->pos, Vector2Add(p->pos, Vector2Scale(dir, reach * (0.5f + 0.5f * ext))), 2, Fade2(WHITE, 0.45f * alpha));
            DrawHeld(w, hand, p->atkAngle, 1.25f, WHITE);
            break;
        }
        case W_HAMMER:
        {
            float sideSign = (dir.x >= 0) ? 1.0f : -1.0f;
            if (p->smashT > 0)
            {
                float k = 1.0f - p->smashT / 0.18f;
                float a = p->atkAngle - 160 * sideSign * (1.0f - k * k);
                DrawCircleLinesV(SmashCenter(p), SmashRadius(p), Fade2((Color){ 255, 200, 140, 255 }, 0.25f + 0.4f * k));
                DrawHeld(w, Vector2Add(p->pos, Vector2Scale(V2Dir(a), 3)), a, 1.1f, WHITE);
            }
            else DrawHeld(w, Vector2Add(p->pos, Vector2Scale(dir, 4)), p->atkAngle + 10 * sideSign, 1.1f, WHITE);
            break;
        }
        case W_BOW:
        {
            float kick = sinf(t * PI) * 3;
            DrawHeld(w, Vector2Add(p->pos, Vector2Scale(dir, 5 - kick)), p->atkAngle, 0.75f, WHITE);
            break;
        }
        default: break;
    }
}

void PlayerDraw(void)
{
    Player *p = &G.player;
    if (p->hp <= 0 && G.state == ST_GAMEOVER) return;

    DrawEllipse((int)p->pos.x, (int)p->pos.y + 10, 9, 3.5f, (Color){ 0, 0, 0, 90 });

    bool blink = p->invuln > 0 && p->dashT <= 0 && fmodf(p->invuln, 0.14f) < 0.07f;
    float bob = (p->walkAnim > 0) ? -fabsf(sinf(p->walkAnim)) * 1.5f : 0;

    // l'arme passe derrière le chevalier quand il vise vers le haut
    bool behind = (p->atkTimer > 0 || p->smashT > 0) ? V2Dir(p->atkAngle).y < -0.4f : false;
    if (behind) DrawWeapon(p);

    if (!blink)
    {
        Texture2D tex = p->hurtFlash > 0 ? A.gKnightHurt : A.gKnight;
        int frame = (p->walkAnim > 0) ? ((int)(p->walkAnim * 0.6f)) % 4 : 0;
        Rectangle src = { frame * 32.0f, 0, p->faceLeft ? -32.0f : 32.0f, 32 };
        Color tint = WHITE;
        if (p->dashT > 0) tint = (Color){ 190, 225, 255, 255 };
        DrawTextureRec(tex, src, (Vector2){ roundf(p->pos.x - 16), roundf(p->pos.y - 22 + bob) }, tint);
    }

    if (!behind) DrawWeapon(p);

    // bouclier
    if (p->shield > 0)
    {
        float pul = 0.5f + 0.5f * sinf(G.time * 4);
        DrawRing((Vector2){ p->pos.x, p->pos.y - 6 }, 15, 16.5f + p->shield * 0.5f, 0, 360, 24, Fade2((Color){ 120, 170, 255, 255 }, 0.25f + 0.2f * pul));
    }

    // barre de recharge du dash
    if (p->dashCd > 0)
    {
        float k = 1.0f - p->dashCd / p->dashCdMax;
        DrawRectangle((int)p->pos.x - 9, (int)p->pos.y + 14, 18, 3, (Color){ 0, 0, 0, 160 });
        DrawRectangle((int)p->pos.x - 9, (int)p->pos.y + 14, (int)(18 * k), 3, (Color){ 120, 200, 255, 220 });
    }
}
