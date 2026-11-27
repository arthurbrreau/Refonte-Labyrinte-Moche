// =============================================================================
//  game.c : machine à états, chargement des étages, peuplement des salles,
//           logique des salles verrouillées, progression, scores.
// =============================================================================
#include "game.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

Game G;

#define SCORES_FILE "scores.txt"

// ----------------------------------------------------------------------------
// Messages
// ----------------------------------------------------------------------------
void GameMessage(const char *text, Color color)
{
    strncpy(G.msg, text, sizeof(G.msg) - 1);
    G.msg[sizeof(G.msg) - 1] = 0;
    G.msgColor = color;
    G.msgT = 3.0f;
}

void GameBanner(const char *title, const char *sub)
{
    strncpy(G.banner, title, sizeof(G.banner) - 1);
    G.banner[sizeof(G.banner) - 1] = 0;
    strncpy(G.subBanner, sub ? sub : "", sizeof(G.subBanner) - 1);
    G.subBanner[sizeof(G.subBanner) - 1] = 0;
    G.bannerT = 3.2f;
}

float GameDifficulty(void)
{
    float d = 1.0f + 0.25f * (G.floor - 1);
    if (G.floor > FINAL_FLOOR) d += 0.08f * (G.floor - FINAL_FLOOR);
    return d;
}

// ----------------------------------------------------------------------------
// Niveaux de difficulté
// ----------------------------------------------------------------------------
const DifficultyDef DIFFICULTIES[DIFF_COUNT] = {
    //                 nom           description                                              PV    vit.  nb    dmg  PV  pot score
    [DIFF_EASY]       = { "Facile",     "4 coeurs, 2 potions. Ennemis faibles et moins nombreux.", 0.70f, 0.90f, 0.75f, -1, 8, 2, 0.5f, { 120, 220, 140, 255 } },
    [DIFF_NORMAL]     = { "Moyen",      "L'experience prevue. Un vrai defi des le premier etage.", 1.00f, 1.00f, 1.00f,  0, 6, 0, 1.0f, { 255, 210, 80, 255 } },
    [DIFF_HARD]       = { "Difficile",  "Ennemis plus coriaces, rapides et nombreux. Score x1.5.", 1.35f, 1.10f, 1.25f,  0, 6, 0, 1.5f, { 255, 130, 60, 255 } },
    [DIFF_IMPOSSIBLE] = { "Impossible", "2 coeurs. Tout frappe fort. Bonne chance. Score x2.5.",    1.70f, 1.20f, 1.45f,  1, 4, 0, 2.5f, { 230, 40, 60, 255 } },
};

// ----------------------------------------------------------------------------
// Scores
// ----------------------------------------------------------------------------
void ScoresLoad(void)
{
    G.scoreCount = 0;
    FILE *f = fopen(SCORES_FILE, "r");
    if (!f) return;
    char line[160];
    while (G.scoreCount < MAX_SCORES && fgets(line, sizeof(line), f))
    {
        ScoreEntry s = { 0 };
        int won = 0, diff = DIFF_NORMAL;
        int n = sscanf(line, "%d %d %d %d %f %d %d", &s.score, &s.floor, &s.kills, &s.level, &s.time, &won, &diff);
        if (n < 6) continue;
        s.won = won != 0;
        s.difficulty = (diff >= 0 && diff < DIFF_COUNT) ? diff : DIFF_NORMAL;
        G.scores[G.scoreCount++] = s;
    }
    fclose(f);
}

void ScoresSave(void)
{
    if (G.bot) return;   // pas de pollution des records pendant les tests
    FILE *f = fopen(SCORES_FILE, "w");
    if (!f) return;
    for (int i = 0; i < G.scoreCount; i++)
    {
        ScoreEntry *s = &G.scores[i];
        fprintf(f, "%d %d %d %d %.2f %d %d\n", s->score, s->floor, s->kills, s->level, s->time, s->won ? 1 : 0, s->difficulty);
    }
    fclose(f);
}

static int ComputeScore(void)
{
    int raw = G.kills * 10 + G.goldTotal * 2 + (G.floor - 1) * 250 + G.bossKills * 1500 + G.player.level * 50 + (G.won ? 2000 : 0);
    return (int)(raw * DIFFICULTIES[G.difficulty].scoreMul);
}

static void RecordScore(void)
{
    G.score = ComputeScore();
    ScoreEntry e = { G.score, G.floor, G.kills, G.player.level, G.runTime, G.won, G.difficulty };
    int pos = G.scoreCount;
    for (int i = 0; i < G.scoreCount; i++)
        if (e.score > G.scores[i].score) { pos = i; break; }
    G.lastScoreRank = -1;
    G.newRecord = false;
    if (pos >= MAX_SCORES) return;
    int n = G.scoreCount < MAX_SCORES ? G.scoreCount + 1 : MAX_SCORES;
    for (int i = n - 1; i > pos; i--) G.scores[i] = G.scores[i - 1];
    G.scores[pos] = e;
    G.scoreCount = n;
    G.lastScoreRank = pos;
    G.newRecord = (pos == 0);
    ScoresSave();
}

// ----------------------------------------------------------------------------
// Peuplement des étages
// ----------------------------------------------------------------------------
static EnemyType PickEnemyType(void)
{
    float w[E_TYPE_COUNT] = { 0 };
    w[E_SKELETON] = 5;
    w[E_BAT] = 2;
    w[E_SLIME] = 2;
    w[E_ARCHER] = (G.floor >= 2) ? 3.0f : 1.2f;
    if (G.floor >= 3) w[E_BRUTE] = 1.2f;
    if (G.floor >= 4) { w[E_MAGE] = 1.5f; w[E_BRUTE] = 2.0f; }
    switch (G.world.biome)
    {
        case BIOME_CRYPT:  w[E_SKELETON] *= 1.3f; break;
        case BIOME_DESERT: w[E_ARCHER] *= 1.6f; w[E_BRUTE] *= 1.4f; break;
        case BIOME_ABYSS:  w[E_SLIME] *= 2.2f; w[E_BAT] *= 1.6f; break;
        case BIOME_HELL:   w[E_MAGE] *= 1.5f; break;
        default: break;
    }
    float total = 0;
    for (int i = 0; i < E_TYPE_COUNT; i++) total += w[i];
    float r = RandF(0, total);
    for (int i = 0; i < E_TYPE_COUNT; i++)
    {
        if (r < w[i]) return (EnemyType)i;
        r -= w[i];
    }
    return E_SKELETON;
}

static int ScaleCount(int count)
{
    int n = (int)roundf(count * DIFFICULTIES[G.difficulty].enemyCount);
    return n < 1 ? 1 : n;
}

static void SpawnGroup(int roomId, int count)
{
    count = ScaleCount(count);
    for (int k = 0; k < count; k++)
    {
        Vector2 p = WorldRandomFloorInRoom(roomId, 1);
        int idx = EnemySpawn(PickEnemyType(), p, roomId, false);
        if (idx >= 0) G.enemies[idx].spawnT = 0;
    }
}

// vague d'embuscade : les ennemis surgissent du sol, loin du joueur
static void SpawnWave(int roomId, int count)
{
    count = ScaleCount(count);
    for (int k = 0; k < count; k++)
    {
        Vector2 p = WorldRandomFloorInRoom(roomId, 1);
        for (int t = 0; t < 10 && Vector2Distance(p, G.player.pos) < 90; t++) p = WorldRandomFloorInRoom(roomId, 1);
        int idx = EnemySpawn(PickEnemyType(), p, roomId, false);
        if (idx >= 0) { G.enemies[idx].awake = true; G.enemies[idx].spawnT = 0.7f; }
        FxBurst(p, 10, 80, 0.6f, 6, (Color){ 90, 70, 110, 255 }, FX_SMOKE);
    }
}

static EnemyType PickEliteType(void)
{
    if (G.floor <= 1) { EnemyType o[3] = { E_SKELETON, E_ARCHER, E_SLIME }; return o[RandI(0, 2)]; }
    if (G.floor == 2) return Chance(0.5f) ? E_ARCHER : E_BRUTE;
    if (G.floor == 3) return E_BRUTE;
    EnemyType opts[4] = { E_BRUTE, E_MAGE, E_SLIME, E_ARCHER };
    return opts[RandI(0, 3)];
}

// arme au hasard différente de celle du joueur (les armes non débloquées peuvent apparaître : les trouver les débloque)
static int RandomOtherWeapon(void)
{
    int w;
    do { w = RandI(0, W_COUNT - 1); } while (w == (int)G.player.weapon);
    return w;
}

static ShopKind PickShopKind(bool allowKey)
{
    float w[SHOP_COUNT] = { 3, 2.5f, 2, 1.6f, 1.6f, allowKey ? 1.2f : 0, 1.4f, 1.5f, 2.0f, G.floor >= 2 ? 1.0f : 0 };
    float total = 0;
    for (int i = 0; i < SHOP_COUNT; i++) total += w[i];
    float r = RandF(0, total);
    for (int i = 0; i < SHOP_COUNT; i++)
    {
        if (r < w[i]) return (ShopKind)i;
        r -= w[i];
    }
    return SHOP_POTION;
}

static int ShopPrice(ShopKind k)
{
    static const int base[SHOP_COUNT] = { 12, 10, 8, 38, 45, 45, 32, 30, 18, 12 };
    return (int)(base[k] * (1.0f + 0.12f * (G.floor - 1)));
}

// remplit la boutique : 4 articles différents
static void StockShop(int roomId)
{
    World *w = &G.world;
    Room *r = &w->rooms[roomId];
    bool allowKey = !w->stairsOpen && G.player.keys == 0 && Chance(0.6f);
    ShopKind used[4];
    for (int k = 0; k < 4; k++)
    {
        ShopKind kind;
        int tries = 0;
        bool dup;
        do
        {
            kind = PickShopKind(allowKey);
            dup = false;
            for (int j = 0; j < k; j++) if (used[j] == kind) dup = true;
        } while (dup && ++tries < 40);
        used[k] = kind;
        Pickup *p = PickupSpawn(PK_SHOP, TileCenter(r->x + r->w / 2 - 3 + k * 2, r->y + r->h / 2 + 1), 0);
        if (p)
        {
            p->shopKind = kind;
            p->price = ShopPrice(kind);
            if (kind == SHOP_WEAPON) p->value = RandomOtherWeapon();
        }
    }
}

void GameRestockShop(void)
{
    if (G.world.shopRoom < 0) return;
    for (int i = 0; i < MAX_PICKUPS; i++)
        if (G.pickups[i].active && G.pickups[i].type == PK_SHOP)
        {
            FxBurst(G.pickups[i].pos, 10, 80, 0.4f, 6, (Color){ 140, 120, 180, 255 }, FX_SMOKE);
            G.pickups[i].active = false;
        }
    StockShop(G.world.shopRoom);
}

void GameRevealMap(void)
{
    World *w = &G.world;
    for (int y = 1; y < MAP_H - 1; y++)
        for (int x = 1; x < MAP_W - 1; x++)
        {
            if (w->tiles[y][x] == T_WALL || w->tiles[y][x] == T_CRACKED) continue;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) w->explored[y + dy][x + dx] = 1;
        }
}

static void PopulateFloor(void)
{
    World *w = &G.world;
    for (int i = 0; i < w->roomCount; i++)
    {
        Room *r = &w->rooms[i];
        Vector2 center = TileCenter(r->x + r->w / 2, r->y + r->h / 2);
        switch (r->type)
        {
            case ROOM_START:
                if (G.floor == 1)
                {
                    PickupSpawn(PK_CHEST, Vector2Add(center, (Vector2){ 48, 0 }), 0);
                }
                r->cleared = true;
                break;
            case ROOM_COMBAT:
            {
                int n = 2 + (r->w * r->h) / 32 + G.floor / 2 + RandI(-1, 1);
                if (n < 3) n = 3;
                if (n > 12) n = 12;
                if (Chance(G.floor >= 2 ? 0.25f : 0.12f))
                {
                    r->waves = 1 + (G.floor >= 6 ? 1 : 0);
                    n = n * 2 / 3 + 1;
                }
                SpawnGroup(i, n);
                if (Chance(0.15f) || r->waves > 0) PickupSpawn(PK_CHEST, WorldRandomFloorInRoom(i, 1), 0);
                break;
            }
            case ROOM_ELITE:
            {
                int idx = EnemySpawn(PickEliteType(), center, i, true);
                if (idx >= 0) G.enemies[idx].spawnT = 0;
                SpawnGroup(i, 2 + G.floor / 3);
                break;
            }
            case ROOM_TREASURE:
                PickupSpawn(PK_RELIC, center, 0);
                PickupSpawn(PK_CHEST, Vector2Add(center, (Vector2){ 0, 40 }), 0);
                if (Chance(0.6f)) PickupSpawn(PK_WEAPON, Vector2Add(center, (Vector2){ 48, 0 }), RandomOtherWeapon());
                if (Chance(0.6f)) SpawnGroup(i, 2 + G.floor / 2);
                else r->cleared = true;
                break;
            case ROOM_SHOP:
                StockShop(i);
                PickupSpawn(PK_MERCHANT, TileCenter(r->x + r->w / 2, r->y + 1), 0);
                r->cleared = true;
                break;
            case ROOM_STAIRS:
                SpawnGroup(i, 2 + G.floor / 2);
                break;
            case ROOM_SECRET:
                PickupSpawn(PK_GOLD_CHEST, center, 0);
                for (int k = 0; k < 6; k++) PickupSpawn(PK_GOLD, WorldRandomFloorInRoom(i, 0), RandI(2, 5));
                r->cleared = true;
                break;
            case ROOM_BOSS:
            {
                int idx = EnemySpawn(E_BOSS, center, i, false);
                if (idx >= 0) G.enemies[idx].spawnT = 0;
                break;
            }
        }
        if (EnemiesAliveInRoom(i) == 0) r->cleared = true;
    }

    // autel de sacrifice dans une salle de combat (risque / récompense)
    if (G.floor >= 2 && Chance(0.45f))
    {
        for (int tries = 0; tries < 40; tries++)
        {
            int ri = RandI(0, w->roomCount - 1);
            Room *r = &w->rooms[ri];
            if (r->type != ROOM_COMBAT) continue;
            int tx = r->x + r->w / 2, ty = r->y + r->h / 2;
            if (w->tiles[ty][tx] != T_FLOOR) continue;
            PickupSpawn(PK_ALTAR, TileCenter(tx, ty), 0);
            break;
        }
    }

    // chauves-souris errantes dans les couloirs
    if (G.floor >= 2)
    {
        int n = 1 + G.floor / 3;
        Room *rs = &w->rooms[w->startRoom];
        Vector2 sc = TileCenter(rs->x + rs->w / 2, rs->y + rs->h / 2);
        for (int k = 0, tries = 0; k < n && tries < 400; tries++)
        {
            int tx = RandI(1, MAP_W - 2), ty = RandI(1, MAP_H - 2);
            if (w->tiles[ty][tx] != T_FLOOR || w->roomId[ty][tx] >= 0) continue;
            Vector2 p = TileCenter(tx, ty);
            if (Vector2Distance(p, sc) < 20 * TILE) continue;
            int idx = EnemySpawn(E_BAT, p, -1, false);
            if (idx >= 0) G.enemies[idx].spawnT = 0;
            k++;
        }
    }
}

static void LoadFloor(void)
{
    World *w = &G.world;
    WorldGenerate(w, G.floor);
    EnemiesClear();
    CombatClear();
    PickupsClear();
    FxClear();
    G.activeRoom = -1;
    G.bossIndex = -1;
    G.deathT = 0;
    G.pendingVictory = 0;

    Room *rs = &w->rooms[w->startRoom];
    G.player.pos = TileCenter(rs->x + rs->w / 2, rs->y + rs->h / 2);
    G.player.keys = 0;
    G.player.dashT = 0;
    G.player.atkTimer = 0;
    G.player.invuln = 1.0f;
    G.cam.target = G.player.pos;
    G.lastPlayerTX = G.lastPlayerTY = -1;
    G.fovDirty = true;
    PopulateFloor();
    WorldComputeFOV();
    WorldComputeFlow();
    G.fovDirty = false;

    bool boss = (G.floor % BOSS_EVERY) == 0;
    GameBanner(TextFormat("ETAGE %d", G.floor), BiomeName(w->biome));
    if (boss) GameMessage("Un grondement sourd fait trembler les murs...", (Color){ 255, 120, 90, 255 });
    else if (G.floor == 1) GameMessage("Trouve la cle (elite au crane dore) puis l'escalier.", (Color){ 230, 230, 255, 255 });
    MusicSwitch(&A.musicGame);
    if (!G.bot && G.floor > G.progress.bestFloor) G.progress.bestFloor = G.floor;
    ProgressCheckUnlocks();
    ProgressSave();
}

// ----------------------------------------------------------------------------
// Progression permanente : armes débloquées
// ----------------------------------------------------------------------------
#define PROGRESS_FILE "progress.txt"

bool WeaponUnlocked(WeaponId w) { return (G.progress.unlocked >> w) & 1u; }

static void ProgressLoad(void)
{
    memset(&G.progress, 0, sizeof(G.progress));
    G.progress.unlocked = 1u << W_SWORD;
    G.progress.lastDifficulty = DIFF_NORMAL;
    // première fois : on reprend le meilleur étage des records existants
    for (int i = 0; i < G.scoreCount; i++)
        if (G.scores[i].floor > G.progress.bestFloor) G.progress.bestFloor = G.scores[i].floor;
    FILE *f = fopen(PROGRESS_FILE, "r");
    if (!f) { if (G.progress.bestFloor >= 2) G.progress.unlocked |= 1u << W_DAGGERS; if (G.progress.bestFloor >= 4) G.progress.unlocked |= 1u << W_HAMMER; return; }
    Progress p = { 0 };
    p.lastDifficulty = DIFF_NORMAL;
    if (fscanf(f, "%u %d %d %d %d %d %d %d", &p.unlocked, &p.totalKills, &p.totalElites, &p.bestFloor, &p.bossKills, &p.runs, &p.lastWeapon, &p.lastDifficulty) >= 6)
    {
        G.progress = p;
        G.progress.unlocked |= 1u << W_SWORD;
        if (G.progress.lastWeapon < 0 || G.progress.lastWeapon >= W_COUNT) G.progress.lastWeapon = 0;
        if (G.progress.lastDifficulty < 0 || G.progress.lastDifficulty >= DIFF_COUNT) G.progress.lastDifficulty = DIFF_NORMAL;
    }
    fclose(f);
}

void ProgressSave(void)
{
    if (G.bot) return;
    FILE *f = fopen(PROGRESS_FILE, "w");
    if (!f) return;
    Progress *p = &G.progress;
    fprintf(f, "%u %d %d %d %d %d %d %d\n", p->unlocked, p->totalKills, p->totalElites, p->bestFloor, p->bossKills, p->runs, p->lastWeapon, p->lastDifficulty);
    fclose(f);
}

void WeaponUnlock(WeaponId w, bool announce)
{
    if (WeaponUnlocked(w)) return;
    G.progress.unlocked |= 1u << w;
    ProgressSave();
    if (announce)
    {
        GameBanner("NOUVELLE ARME DEBLOQUEE", TextFormat("%s - %s", WEAPONS[w].name, WEAPONS[w].desc));
        PlaySfx(SFX_LEVELUP, 1.0f, 0);
    }
}

static bool UnlockConditionMet(WeaponId w)
{
    Progress *p = &G.progress;
    switch (w)
    {
        case W_SWORD:   return true;
        case W_DAGGERS: return p->bestFloor >= 2;
        case W_SPEAR:   return p->totalKills >= 100;
        case W_AXE:     return p->totalElites >= 3;
        case W_HAMMER:  return p->bestFloor >= 4;
        case W_BOW:     return p->bossKills >= 1;
        default:        return false;
    }
}

const char *WeaponUnlockProgress(WeaponId w)
{
    Progress *p = &G.progress;
    switch (w)
    {
        case W_DAGGERS: return TextFormat("Record d'etage : %d / 2", p->bestFloor);
        case W_SPEAR:   return TextFormat("Ennemis vaincus : %d / 100", p->totalKills);
        case W_AXE:     return TextFormat("Elites vaincus : %d / 3", p->totalElites);
        case W_HAMMER:  return TextFormat("Record d'etage : %d / 4", p->bestFloor);
        case W_BOW:     return TextFormat("Rois vaincus : %d / 1", p->bossKills);
        default:        return "";
    }
}

void ProgressCheckUnlocks(void)
{
    if (G.bot) return;
    for (int w = 0; w < W_COUNT; w++)
        if (!WeaponUnlocked((WeaponId)w) && UnlockConditionMet((WeaponId)w)) WeaponUnlock((WeaponId)w, G.state == ST_PLAYING);
}

// ----------------------------------------------------------------------------
// Événements de jeu
// ----------------------------------------------------------------------------
void GameStartRun(void)
{
    PlayerReset(&G.player);
    if (G.progress.lastWeapon >= 0 && G.progress.lastWeapon < W_COUNT && WeaponUnlocked((WeaponId)G.progress.lastWeapon))
        G.player.weapon = (WeaponId)G.progress.lastWeapon;
    if (!G.bot) G.progress.runs++;
    {
        const DifficultyDef *d = &DIFFICULTIES[G.difficulty];
        G.player.hp = G.player.maxHp = d->startHp;
        G.player.potions = d->startPotions;
    }
    G.floor = 1;
    G.runTime = 0;
    G.kills = 0;
    G.goldTotal = 0;
    G.bossKills = 0;
    G.won = false;
    G.endless = false;
    G.newRecord = false;
    G.pendingLevelUps = 0;
    G.time = 0;
    G.hitstop = 0;
    G.shake = 0;
    G.world.fullbright = false;
    LoadFloor();
    G.state = ST_PLAYING;
    G.stateT = 0;
    G.fade = 1.0f;
    G.fadeAction = 0;
}

void GameNextFloor(void)
{
    if (G.fadeAction != 0) return;
    G.fadeAction = 1;
    PlaySfx(SFX_TP, 1.0f, 0);
}

void GameOnEnemyKilled(int idx)
{
    Enemy *e = &G.enemies[idx];
    Player *pl = &G.player;
    G.kills++;

    static const int XP[E_TYPE_COUNT] = { [E_SKELETON] = 3, [E_ARCHER] = 4, [E_BAT] = 2, [E_SLIME] = 3, [E_SLIME_SMALL] = 1,
                                          [E_BRUTE] = 9, [E_MAGE] = 7, [E_BOSS] = 0 };
    int xp = XP[e->type];
    if (e->elite) xp *= 3;
    if (e->summoned) xp = 1;
    while (xp > 0)
    {
        int v = xp >= 5 ? 5 : xp;
        PickupBurst(PK_XP, e->pos, v);
        xp -= v;
    }

    if (!e->summoned)
    {
        if (Chance(0.6f)) PickupBurst(PK_GOLD, e->pos, RandI(1, 3) + G.floor / 2);
        if (Chance(0.05f)) PickupBurst(PK_HEART, e->pos, 2);
        if (Chance(0.03f)) PickupBurst(PK_BOMB, e->pos, 1);
    }
    if (!G.bot) G.progress.totalKills++;
    if (e->elite)
    {
        if (!G.bot) G.progress.totalElites++;
        if (Chance(0.25f)) PickupBurst(PK_WEAPON, e->pos, RandomOtherWeapon());
        for (int k = 0; k < 5; k++) PickupBurst(PK_GOLD, e->pos, RandI(2, 4));
        if (e->roomId == G.world.eliteRoom && !G.world.stairsOpen)
        {
            Pickup *key = PickupSpawn(PK_KEY, e->pos, 1);
            if (key) { key->vz = 160; key->z = 1; key->noMagnet = 0.6f; }
            GameBanner("CLE OBTENUE", "L'escalier t'attend");
        }
    }
    if (pl->vampChance > 0 && Chance(pl->vampChance)) PlayerHeal(1);

    // les invocations meurent avec leur maître
    if (e->type == E_MAGE || e->type == E_BOSS)
        for (int i = 0; i < MAX_ENEMIES; i++)
            if (G.enemies[i].active && G.enemies[i].summoner == idx)
            {
                G.enemies[i].summoner = -1;
                EnemyDamage(i, 9999, (Vector2){ 0 }, 0, false);
            }

    if (e->type == E_BOSS) GameOnBossKilled();
    ProgressCheckUnlocks();
}

void GameOnRoomCleared(int roomId)
{
    Room *r = &G.world.rooms[roomId];
    PlaySfx(SFX_DOOR, 1.0f, 0);
    FxShake(3);
    Vector2 c = TileCenter(r->x + r->w / 2, r->y + r->h / 2);
    if (r->type == ROOM_COMBAT || r->type == ROOM_STAIRS)
    {
        for (int k = 0; k < RandI(2, 4); k++) PickupBurst(PK_GOLD, c, RandI(1, 3) + G.floor / 2);
        if (Chance(0.45f)) DropLoot(c, 1.0f);
        GameMessage("Salle nettoyee !", (Color){ 160, 255, 160, 255 });
    }
}

void GameOnBossKilled(void)
{
    World *w = &G.world;
    Enemy *b = &G.enemies[G.bossIndex];
    G.bossKills++;
    G.bossIndex = -1;
    if (!G.bot) { G.progress.bossKills++; ProgressCheckUnlocks(); ProgressSave(); }
    FxShake(14);
    FxHitstop(0.4f);
    PlaySfx(SFX_JINGLE, 1.0f, 0);
    for (int k = 0; k < 4; k++) FxBurst(b->pos, 40, 300, 1.4f, 5, (Color){ 255, 200 - k * 40, 60, 255 }, FX_SQUARE);
    FxSpawn(b->pos, (Vector2){ 0 }, 0.8f, 200, (Color){ 255, 230, 180, 255 }, FX_RING);
    for (int k = 0; k < 25; k++) PickupBurst(PK_GOLD, b->pos, RandI(3, 6));
    PickupBurst(PK_HEART_CONTAINER, b->pos, 1);
    PickupBurst(PK_HEART, b->pos, 2);
    PickupBurst(PK_HEART, b->pos, 2);
    G.pendingLevelUps++;

    Room *r = &w->rooms[w->bossRoom];
    w->stairsX = r->x + r->w / 2;
    w->stairsY = r->y + r->h / 2 + 3;
    WorldSetTile(w->stairsX, w->stairsY, T_STAIRS);
    w->stairsOpen = true;
    MusicSwitch(&A.musicGame);
    GameBanner("ROI SQUELETTE VAINCU", "L'escalier vers les profondeurs s'ouvre");
    if (G.floor == FINAL_FLOOR && !G.endless)
    {
        G.won = true;
        G.pendingVictory = 4.0f;
    }
}

void GameOnPlayerDeath(void)
{
    G.deathT = 1.6f;
    PlaySfx(SFX_GAMEOVER, 1.0f, 0);
    FxBurst(G.player.pos, 50, 200, 1.2f, 4, (Color){ 200, 20, 30, 255 }, FX_SQUARE);
}

// ----------------------------------------------------------------------------
// Améliorations
// ----------------------------------------------------------------------------
void GameOfferUpgrades(void)
{
    int avail[UP_COUNT], n = 0;
    for (int i = 0; i < UP_COUNT; i++)
        if (G.player.stacks[i] < UPGRADES[i].maxStacks) avail[n++] = i;
    // mélange
    for (int i = n - 1; i > 0; i--) { int j = RandI(0, i); int t = avail[i]; avail[i] = avail[j]; avail[j] = t; }
    G.choiceCount = n < 3 ? n : 3;
    for (int i = 0; i < G.choiceCount; i++) G.choices[i] = avail[i];
    if (G.choiceCount == 0)
    {
        // tout est au max : simple soin + or
        G.pendingLevelUps = 0;
        PlayerHeal(4);
        G.player.gold += 25;
        return;
    }
    G.state = ST_LEVELUP;
    G.stateT = 0;
    G.menuSel = 0;
}

void GameRequestLevelUp(void) { G.pendingLevelUps++; }

static void ChooseUpgrade(int i)
{
    if (i < 0 || i >= G.choiceCount) return;
    PlayerApplyUpgrade((UpgradeId)G.choices[i]);
    PlaySfx(SFX_CONFIRM, 1.0f, 0);
    FxText(G.player.pos, UPGRADES[G.choices[i]].name, UPGRADES[G.choices[i]].color, 18);
    G.pendingLevelUps--;
    G.state = ST_PLAYING;
    G.stateT = 0;
}

// ----------------------------------------------------------------------------
// Écran titre : un donjon généré défile en fond
// ----------------------------------------------------------------------------
static void SetupTitle(void)
{
    G.floor = 1 + RandI(0, 5) * 2;
    if (G.floor % BOSS_EVERY == 0) G.floor++;
    WorldGenerate(&G.world, G.floor);
    G.world.fullbright = true;
    memset(G.world.explored, 1, sizeof(G.world.explored));
    memset(G.world.visible, 1, sizeof(G.world.visible));
    EnemiesClear();
    CombatClear();
    PickupsClear();
    FxClear();
    // quelques squelettes pour l'ambiance
    for (int i = 0; i < G.world.roomCount; i++)
    {
        Room *r = &G.world.rooms[i];
        if (r->type == ROOM_COMBAT && Chance(0.6f))
            for (int k = 0; k < 2; k++)
            {
                int idx = EnemySpawn(Chance(0.3f) ? E_SLIME : E_SKELETON, WorldRandomFloorInRoom(i, 1), i, false);
                if (idx >= 0) G.enemies[idx].spawnT = 0;
            }
    }
    G.state = ST_TITLE;
    G.stateT = 0;
    G.menuSel = 0;
    G.titleT = RandF(0, 100);
    {
        Room *r0 = &G.world.rooms[RandI(0, G.world.roomCount - 1)];
        G.cam.target = TileCenter(r0->x + r0->w / 2, r0->y + r0->h / 2);
    }
    MusicSwitch(&A.musicMenu);
}

void GameBoot(void)
{
    memset(&G, 0, sizeof(G));
    G.cam.zoom = 1.0f;
    G.cam.offset = (Vector2){ VIEW_W / 2.0f, VIEW_H / 2.0f };
    G.bossIndex = -1;
    G.activeRoom = -1;
    G.screenScale = 2;
    PlayerReset(&G.player);
    ScoresLoad();
    ProgressLoad();
    G.difficulty = (Difficulty)G.progress.lastDifficulty;
    SetupTitle();
}

// ----------------------------------------------------------------------------
// Logique des salles
// ----------------------------------------------------------------------------
static void BossIntro(void)
{
    MusicSwitch(&A.musicBoss);
    PlaySfx(SFX_ROAR, 1.0f, 0);
    FxShake(10);
    GameBanner("LE ROI SQUELETTE", "Seigneur des profondeurs");
}

static void UpdateRooms(float dt)
{
    World *w = &G.world;
    Player *p = &G.player;
    if (p->hp <= 0) return;

    if (G.activeRoom < 0)
    {
        int r = WorldRoomAt(p->pos);
        if (r >= 0)
        {
            Room *room = &w->rooms[r];
            if (!room->visited)
            {
                room->visited = true;
                if (room->type == ROOM_SHOP) GameMessage("Une boutique ! Depense ton or.", (Color){ 255, 220, 120, 255 });
                if (room->type == ROOM_SECRET) GameMessage("Salle secrete !", (Color){ 255, 220, 120, 255 });
                if (room->type == ROOM_TREASURE) GameMessage("Une relique repose ici...", (Color){ 255, 220, 120, 255 });
            }
            if (!room->cleared && !room->noLock && WorldInsideRoom(r, p->pos, p->radius + 6) && EnemiesAliveInRoom(r) > 0)
            {
                WorldLockRoom(r);
                G.activeRoom = r;
                PlaySfx(SFX_DOOR, 1.0f, 0);
                FxShake(4);
                p->invuln = fmaxf(p->invuln, 0.6f);
                for (int i = 0; i < MAX_ENEMIES; i++)
                    if (G.enemies[i].active && G.enemies[i].roomId == r) G.enemies[i].awake = true;
                if (room->type == ROOM_BOSS) BossIntro();
            }
        }
    }
    else if (!WorldInsideRoom(G.activeRoom, p->pos, 0))
    {
        // le joueur est sorti d'une salle verrouillée (portail...) : on rouvre les grilles.
        // La salle reste à nettoyer et se refermera à son retour.
        WorldUnlockRoom(G.activeRoom);
        G.activeRoom = -1;
    }
    else if (EnemiesAliveInRoom(G.activeRoom) == 0 && w->rooms[G.activeRoom].waves > 0)
    {
        Room *room = &w->rooms[G.activeRoom];
        room->waves--;
        SpawnWave(G.activeRoom, 2 + (room->w * room->h) / 40 + G.floor / 2);
        PlaySfx(SFX_ROAR, 0.5f, 0.2f);
        FxShake(5);
        GameMessage(room->waves > 0 ? "Embuscade ! Encore une vague..." : "Embuscade ! Derniere vague !", (Color){ 255, 120, 100, 255 });
    }
    else if (EnemiesAliveInRoom(G.activeRoom) == 0)
    {
        int r = G.activeRoom;
        WorldUnlockRoom(r);
        w->rooms[r].cleared = true;
        G.activeRoom = -1;
        GameOnRoomCleared(r);
    }

    // salles sans grille : nettoyées quand plus aucun ennemi
    G.roomCheckT -= dt;
    if (G.roomCheckT <= 0)
    {
        G.roomCheckT = 0.5f;
        for (int i = 0; i < w->roomCount; i++)
            if (!w->rooms[i].cleared && !w->rooms[i].locked && EnemiesAliveInRoom(i) == 0) w->rooms[i].cleared = true;
    }
}

// ----------------------------------------------------------------------------
// Caméra
// ----------------------------------------------------------------------------
static void UpdateGameCamera(float dt)
{
    Player *p = &G.player;
    Vector2 look = Vector2Scale(p->aim, 22);
    Vector2 target = Vector2Add(p->pos, look);
    G.cam.target = Vector2Lerp(G.cam.target, target, fminf(1.0f, dt * 7.0f));
    float hw = VIEW_W / 2.0f, hh = VIEW_H / 2.0f;
    G.cam.target.x = Clamp(G.cam.target.x, hw, MAP_W * TILE - hw);
    G.cam.target.y = Clamp(G.cam.target.y, hh, MAP_H * TILE - hh);
}

// ----------------------------------------------------------------------------
// Mise à jour principale
// ----------------------------------------------------------------------------
static void UpdatePlaying(float dt)
{
    Player *p = &G.player;

    if ((IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P) || (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT))) && G.deathT <= 0)
    {
        G.state = ST_PAUSED;
        G.stateT = 0;
        G.menuSel = 0;
        PlaySfx(SFX_SELECT, 1.0f, 0);
        return;
    }
    G.showMap = G.botMap || IsKeyDown(KEY_TAB) || (IsGamepadAvailable(0) && IsGamepadButtonDown(0, GAMEPAD_BUTTON_MIDDLE_LEFT));

    float sdt = dt;
    if (G.deathT > 0)
    {
        G.deathT -= dt;
        sdt = dt * 0.3f;
        if (G.deathT <= 0)
        {
            RecordScore();
            ProgressSave();
            G.state = ST_GAMEOVER;
            G.stateT = 0;
            G.menuSel = 0;
            return;
        }
    }
    if (G.hitstop > 0) { G.hitstop -= dt; sdt = 0; }
    if (G.fadeAction != 0) sdt = 0;

    if (sdt > 0)
    {
        G.time += sdt;
        if (p->hp > 0) { G.runTime += sdt; PlayerUpdate(sdt); }

        int tx = ToTile(p->pos.x), ty = ToTile(p->pos.y);
        if (tx != G.lastPlayerTX || ty != G.lastPlayerTY)
        {
            G.lastPlayerTX = tx;
            G.lastPlayerTY = ty;
            G.fovDirty = true;
        }
        G.flowTimer -= sdt;
        if (G.flowTimer <= 0) { G.flowTimer = 0.5f; G.fovDirty = true; }

        EnemiesUpdate(sdt);
        ProjUpdate(sdt);
        BombsUpdate(sdt);
        PickupsUpdate(sdt);
        UpdateRooms(sdt);
    }
    if (G.fovDirty)
    {
        WorldComputeFOV();
        WorldComputeFlow();
        G.fovDirty = false;
    }
    WorldUpdateLight(dt);
    FxUpdate(sdt > 0 ? sdt : dt * 0.1f);
    UpdateGameCamera(dt);

    if (G.pendingVictory > 0)
    {
        G.pendingVictory -= dt;
        if (G.pendingVictory <= 0)
        {
            G.state = ST_VICTORY;
            G.stateT = 0;
            G.menuSel = 0;
            G.score = ComputeScore();
            return;
        }
    }

    if (G.pendingLevelUps > 0 && G.deathT <= 0 && G.fadeAction == 0 && G.hitstop <= 0 && p->hp > 0 && G.pendingVictory <= 0)
        GameOfferUpgrades();
}

static void UpdateFade(float dt)
{
    if (G.fadeAction != 0)
    {
        G.fade = fminf(1.0f, G.fade + dt * 2.5f);
        if (G.fade >= 1.0f)
        {
            if (G.fadeAction == 1)
            {
                G.floor++;
                LoadFloor();
            }
            G.fadeAction = 0;
        }
    }
    else G.fade = fmaxf(0.0f, G.fade - dt * 1.8f);
}

void GameUpdate(float dt)
{
    G.realTime += dt;
    G.stateT += dt;
    G.bannerT = fmaxf(0, G.bannerT - dt);
    G.msgT = fmaxf(0, G.msgT - dt);
    MusicUpdate();

    if (IsKeyPressed(KEY_F2)) G.musicMuted = !G.musicMuted;
    if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();

    switch (G.state)
    {
        case ST_TITLE:
        {
            G.titleT += dt;
            G.time += dt;
            // la caméra voyage lentement de salle en salle
            static int titleRoom = 0;
            static float titleNext = 0;
            titleNext -= dt;
            if (titleNext <= 0 && G.world.roomCount > 0)
            {
                titleNext = 6.0f;
                titleRoom = RandI(0, G.world.roomCount - 1);
            }
            Room *tr = &G.world.rooms[titleRoom];
            Vector2 target = TileCenter(tr->x + tr->w / 2, tr->y + tr->h / 2);
            Vector2 delta = Vector2Subtract(target, G.cam.target);
            float dl = Vector2Length(delta);
            if (dl > 1) G.cam.target = Vector2Add(G.cam.target, Vector2Scale(delta, fminf(1.0f, 70.0f * dt / dl)));
            G.player.pos = G.cam.target;
            WorldUpdateLight(dt);
            FxUpdate(dt);
            int pick = UIMenuInput(4, &G.menuSel, 0.56f);
            if (pick == 0)
            {
                PlaySfx(SFX_CONFIRM, 1.0f, 0);
                G.state = ST_DIFFICULTY;
                G.stateT = 0;
                G.menuSel = G.progress.lastDifficulty;
            }
            else if (pick == 1) { PlaySfx(SFX_CONFIRM, 1.0f, 0); G.state = ST_SCORES; G.stateT = 0; }
            else if (pick == 2) { PlaySfx(SFX_CONFIRM, 1.0f, 0); G.prevState = ST_TITLE; G.state = ST_HELP; G.stateT = 0; }
            else if (pick == 3) G.quit = true;
            break;
        }
        case ST_PLAYING:
            UpdatePlaying(dt);
            break;
        case ST_PAUSED:
        {
            WorldUpdateLight(dt);
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) { G.state = ST_PLAYING; break; }
            int pick = UIMenuInput(4, &G.menuSel, 0.45f);
            if (pick == 0) G.state = ST_PLAYING;
            else if (pick == 1) { PlaySfx(SFX_CONFIRM, 1.0f, 0); GameStartRun(); }
            else if (pick == 2) { G.prevState = ST_PAUSED; G.state = ST_HELP; G.stateT = 0; }
            else if (pick == 3) { RecordScore(); SetupTitle(); }
            break;
        }
        case ST_LEVELUP:
        {
            WorldUpdateLight(dt);
            FxUpdate(dt * 0.2f);
            if (G.stateT < 0.35f) break;  // évite un clic accidentel
            int n = G.choiceCount;
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) { G.menuSel = (G.menuSel + n - 1) % n; PlaySfx(SFX_SELECT, 1, 0); }
            if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) { G.menuSel = (G.menuSel + 1) % n; PlaySfx(SFX_SELECT, 1, 0); }
            if (IsGamepadAvailable(0))
            {
                if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) { G.menuSel = (G.menuSel + n - 1) % n; PlaySfx(SFX_SELECT, 1, 0); }
                if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) { G.menuSel = (G.menuSel + 1) % n; PlaySfx(SFX_SELECT, 1, 0); }
                if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) ChooseUpgrade(G.menuSel);
            }
            for (int i = 0; i < n; i++)
            {
                if (IsKeyPressed(KEY_ONE + i) || IsKeyPressed(KEY_KP_1 + i)) { ChooseUpgrade(i); return; }
                Rectangle r = UICardRect(i, n);
                if (UIMouseOverRect(r))
                {
                    if (GetMouseDelta().x != 0 || GetMouseDelta().y != 0) G.menuSel = i;
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ChooseUpgrade(i); return; }
                }
            }
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_E)) ChooseUpgrade(G.menuSel);
            break;
        }
        case ST_GAMEOVER:
        {
            WorldUpdateLight(dt);
            FxUpdate(dt);
            if (G.stateT < 0.8f) break;
            int pick = UIMenuInput(2, &G.menuSel, 0.74f);
            if (pick == 0) { PlaySfx(SFX_CONFIRM, 1.0f, 0); GameStartRun(); }
            else if (pick == 1) SetupTitle();
            break;
        }
        case ST_VICTORY:
        {
            WorldUpdateLight(dt);
            FxUpdate(dt);
            if (Chance(dt * 6))
            {
                Vector2 p = Vector2Add(G.cam.target, (Vector2){ RandF(-300, 300), RandF(-160, 160) });
                FxBurst(p, 30, 160, 1.0f, 3, ColorFromHSV(RandF(0, 360), 0.6f, 1.0f), FX_SPARK);
            }
            if (G.stateT < 1.0f) break;
            int pick = UIMenuInput(2, &G.menuSel, 0.74f);
            if (pick == 0)
            {
                G.endless = true;
                G.state = ST_PLAYING;
                GameMessage("Mode infini : les profondeurs n'ont pas de fin...", (Color){ 255, 150, 120, 255 });
            }
            else if (pick == 1) { RecordScore(); SetupTitle(); }
            break;
        }
        case ST_DIFFICULTY:
        {
            G.titleT += dt;
            G.time += dt;
            WorldUpdateLight(dt);
            if (G.stateT < 0.2f) break;
            if (IsKeyPressed(KEY_ESCAPE) || (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)))
            {
                G.state = ST_TITLE; G.stateT = 0; G.menuSel = 0; PlaySfx(SFX_SELECT, 1.0f, 0);
                break;
            }
            int pick = UIMenuInput(DIFF_COUNT, &G.menuSel, 0.3f);
            if (pick >= 0)
            {
                G.difficulty = (Difficulty)pick;
                G.progress.lastDifficulty = pick;
                PlaySfx(SFX_CONFIRM, 1.0f, 0);
                G.state = ST_WEAPONSELECT;
                G.stateT = 0;
                G.menuSel = G.progress.lastWeapon;
            }
            break;
        }
        case ST_WEAPONSELECT:
        {
            G.titleT += dt;
            G.time += dt;
            WorldUpdateLight(dt);
            if (G.stateT < 0.2f) break;
            int n = W_COUNT, cols = 3, sel = G.menuSel;
            bool left = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A), right = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D);
            bool up = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W), down = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S);
            bool ok = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_E);
            bool back = IsKeyPressed(KEY_ESCAPE);
            if (IsGamepadAvailable(0))
            {
                left |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
                right |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
                up |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
                down |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN);
                ok |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
                back |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
            }
            if (left) sel = (sel + n - 1) % n;
            if (right) sel = (sel + 1) % n;
            if (up) sel = (sel + n - cols) % n;
            if (down) sel = (sel + cols) % n;
            for (int i = 0; i < n; i++)
            {
                Rectangle r = UIWeaponCardRect(i);
                if (UIMouseOverRect(r))
                {
                    if (GetMouseDelta().x != 0 || GetMouseDelta().y != 0) sel = i;
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { sel = i; ok = true; }
                }
            }
            if (sel != G.menuSel) { G.menuSel = sel; PlaySfx(SFX_SELECT, 1.0f, 0); }
            if (back) { G.state = ST_DIFFICULTY; G.stateT = 0; G.menuSel = G.difficulty; PlaySfx(SFX_SELECT, 1.0f, 0); break; }
            if (ok)
            {
                if (WeaponUnlocked((WeaponId)G.menuSel))
                {
                    G.progress.lastWeapon = G.menuSel;
                    ProgressSave();
                    PlaySfx(SFX_CONFIRM, 1.0f, 0);
                    GameStartRun();
                }
                else PlaySfx(SFX_DENY, 1.0f, 0);
            }
            break;
        }
        case ST_SCORES:
        case ST_HELP:
            if (G.state == ST_TITLE || G.prevState == ST_TITLE || G.state == ST_SCORES)
            {
                G.titleT += dt;
                G.time += dt;
                WorldUpdateLight(dt);
            }
            if (G.stateT > 0.2f && (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) ||
                                     IsMouseButtonPressed(MOUSE_BUTTON_LEFT) ||
                                     (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT))))
            {
                PlaySfx(SFX_SELECT, 1.0f, 0);
                if (G.state == ST_HELP && G.prevState == ST_PAUSED) G.state = ST_PAUSED;
                else { G.state = ST_TITLE; G.menuSel = 0; }
                G.stateT = 0;
            }
            break;
    }
    UpdateFade(dt);
}

// ----------------------------------------------------------------------------
// Rendu
// ----------------------------------------------------------------------------
void GameDrawWorld(void)
{
    ClearBackground(BiomeAmbient(G.world.biome));
    Camera2D cam = G.cam;
    cam.target.x = roundf(cam.target.x);
    cam.target.y = roundf(cam.target.y);
    if (G.shake > 0)
    {
        cam.offset.x += RandF(-G.shake, G.shake) * 0.5f;
        cam.offset.y += RandF(-G.shake, G.shake) * 0.5f;
    }
    Rectangle view = { cam.target.x - VIEW_W / 2.0f - 16, cam.target.y - VIEW_H / 2.0f - 16, VIEW_W + 32, VIEW_H + 32 };

    BeginMode2D(cam);
    WorldDraw(view);
    PickupsDraw();
    BombsDraw();
    bool showPlayer = G.state != ST_TITLE && G.state != ST_SCORES && G.state != ST_WEAPONSELECT && G.state != ST_DIFFICULTY && !(G.state == ST_HELP && G.prevState == ST_TITLE);
    if (showPlayer)
    {
        EnemiesDraw(0);
        PlayerDraw();
        EnemiesDraw(1);
    }
    else EnemiesDraw(-1);
    FxDraw();
    WorldDrawLighting(view);
    WorldDrawOverlay(view);
    ProjDraw();
    FxDrawGlow();
    EndMode2D();
}

void GameDrawUI(void)
{
    switch (G.state)
    {
        case ST_TITLE: UIDrawTitle(); break;
        case ST_WEAPONSELECT: UIDrawWeaponSelect(); break;
        case ST_DIFFICULTY: UIDrawDifficulty(); break;
        case ST_SCORES: UIDrawScores(); break;
        case ST_HELP:
            if (G.prevState == ST_PAUSED) UIDrawHUD();
            UIDrawHelp();
            break;
        case ST_PLAYING:
            UIDrawHUD();
            if (G.showMap) UIDrawMinimap(true);
            break;
        case ST_PAUSED: UIDrawHUD(); UIDrawPause(); break;
        case ST_LEVELUP: UIDrawHUD(); UIDrawLevelUp(); break;
        case ST_GAMEOVER: UIDrawGameOver(); break;
        case ST_VICTORY: UIDrawVictory(); break;
    }
    if (G.fade > 0) DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade2(BLACK, G.fade));
    static bool cursorHidden = false;
    bool hide = (G.state == ST_PLAYING && !G.usingGamepad);
    if (hide != cursorHidden)
    {
        if (hide) HideCursor(); else ShowCursor();
        cursorHidden = hide;
    }
    if (G.state == ST_PLAYING && !G.usingGamepad) UIDrawCursor();
}
