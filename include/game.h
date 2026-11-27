// =============================================================================
//  KNIGHT MAZE : LA DESCENTE  -  PADARMA Edition
//  Roguelike d'action en vue de dessus (C17 + raylib)
//
//  Organisation des modules :
//    main.c    : fenêtre, boucle principale, rendu virtuel (pixel perfect)
//    assets.c  : textures (chargées + générées), sons (chargés + synthétisés)
//    world.c   : génération procédurale des étages, tuiles, FOV, lumière,
//                champ de flux (pathfinding), collisions, rendu du décor
//    player.c  : déplacements, attaque à l'épée, dash, bombes, interactions
//    enemy.c   : IA des 7 types d'ennemis + boss
//    combat.c  : projectiles, bombes, dégâts, explosions
//    items.c   : objets au sol, coffres, boutique, ramassage
//    fx.c      : particules, textes flottants, tremblement d'écran
//    ui.c      : HUD, minimap, menus, écrans
//    game.c    : machine à états, étages, montée de niveau, scores
// =============================================================================
#ifndef GAME_H
#define GAME_H

#include "raylib.h"
#include "raymath.h"
#include <stdbool.h>

// ----------------------------------------------------------------------------
// Constantes générales
// ----------------------------------------------------------------------------
#define TILE        32
#define MAP_W       100
#define MAP_H       72
#define VIEW_W      640     // résolution virtuelle (monde rendu en pixel art)
#define VIEW_H      360

#define MAX_ENEMIES     400
#define MAX_PROJECTILES 400
#define MAX_PICKUPS     320
#define MAX_PARTICLES   3000
#define MAX_TEXTS       96
#define MAX_ROOMS       48
#define MAX_DOORS       28
#define MAX_BOMBS       24
#define MAX_TORCHES     160
#define MAX_SCORES      10
#define MAX_PROJ_HITS   8

#define BOSS_EVERY      5    // un boss tous les 5 étages
#define FINAL_FLOOR     5    // vaincre le premier boss = victoire (puis mode infini)

// ----------------------------------------------------------------------------
// Tuiles
// ----------------------------------------------------------------------------
typedef enum {
    T_WALL = 0,
    T_FLOOR,
    T_WATER,     // ralentit
    T_SPIKES,    // pics périodiques
    T_PORTAL,    // téléporteur à usage unique
    T_STAIRS,    // escalier vers l'étage suivant
    T_DOOR,      // grille fermée pendant un combat
    T_CRACKED,   // mur fissuré : une bombe ouvre une salle secrète
    T_CRATE,     // caisse destructible
    T_POT,       // jarre destructible
} TileType;

typedef enum {
    ROOM_START = 0,
    ROOM_COMBAT,
    ROOM_ELITE,     // garde la clé de l'étage
    ROOM_TREASURE,  // relique (trophée)
    ROOM_SHOP,
    ROOM_STAIRS,
    ROOM_SECRET,
    ROOM_BOSS,
} RoomType;

typedef struct {
    int x, y, w, h;        // intérieur de la salle (en tuiles)
    RoomType type;
    bool cleared;          // plus d'ennemis
    bool locked;           // grilles fermées (combat en cours)
    bool visited;
    bool noLock;           // trop d'ouvertures : on ne ferme pas
    int waves;             // vagues d'embuscade restantes
    int doorCount;
    int doors[MAX_DOORS][2];
} Room;

typedef enum { BIOME_CRYPT = 0, BIOME_DESERT, BIOME_ABYSS, BIOME_HELL, BIOME_COUNT } Biome;

typedef struct {
    unsigned char tiles[MAP_H][MAP_W];
    unsigned char explored[MAP_H][MAP_W];
    unsigned char visible[MAP_H][MAP_W];
    unsigned char variant[MAP_H][MAP_W];
    short roomId[MAP_H][MAP_W];
    unsigned short flow[MAP_H][MAP_W];     // distance (BFS) jusqu'au joueur
    float light[MAP_H][MAP_W];             // lumière affichée (lissée)
    float staticLight[MAP_H][MAP_W];       // lumière des torches
    Room rooms[MAX_ROOMS];
    int roomCount;
    int startRoom, stairsRoom, eliteRoom, bossRoom, shopRoom;
    int stairsX, stairsY;
    bool stairsOpen;                       // escalier utilisable sans clé
    int torchCount;
    int torches[MAX_TORCHES][2];
    Biome biome;
    bool fullbright;                       // utilisé par l'écran titre
} World;

// ----------------------------------------------------------------------------
// Joueur et améliorations
// ----------------------------------------------------------------------------
typedef enum {
    UP_FORCE = 0, UP_VITALITE, UP_HERMES, UP_VISION, UP_PORTEE, UP_FRENESIE,
    UP_CRITIQUE, UP_VAMPIRE, UP_SPECTRALE, UP_CHARGE, UP_AIMANT, UP_EPINES,
    UP_ARTIFICIER, UP_CUPIDITE, UP_PHENIX,
    UP_COUNT
} UpgradeId;

typedef struct {
    const char *name;
    const char *desc;
    int maxStacks;
    Color color;
} UpgradeDef;

extern const UpgradeDef UPGRADES[UP_COUNT];

// ----------------------------------------------------------------------------
// Armes (débloquées au fil des parties ou trouvées dans le donjon)
// ----------------------------------------------------------------------------
typedef enum { W_SWORD = 0, W_DAGGERS, W_SPEAR, W_AXE, W_HAMMER, W_BOW, W_COUNT } WeaponId;

typedef struct {
    const char *name;
    const char *desc;
    const char *unlockText;
    float dmgMul;       // multiplicateur de la force du joueur
    int dmgAdd;
    float rangeMul;     // multiplicateur de la portée
    float cdMul;        // multiplicateur du temps entre deux coups
    float arc;          // ouverture du coup (degrés)
    float knock;        // recul infligé
    float critAdd;
    float moveMul;      // vitesse pendant l'attaque
    float animTime;     // durée de l'animation
    Color color;
} WeaponDef;

extern const WeaponDef WEAPONS[W_COUNT];

typedef struct {
    Vector2 pos;
    Vector2 moveDir;
    Vector2 aim;          // direction de visée normalisée
    float radius;

    int hp, maxHp;        // en demi-coeurs
    float speed;

    float atkTimer;       // >0 pendant l'animation du coup
    float atkCd;          // temps avant le prochain coup
    float atkCdMax;
    float atkAngle;       // angle (degrés) du coup en cours
    int swingId;
    int combo;            // alterne le sens du coup

    int damage;
    float range;
    float crit;

    float dashT, dashCd, dashCdMax;
    Vector2 dashDir;
    int dashId;

    float invuln, hurtFlash;
    float walkAnim;
    bool faceLeft;
    float trailT;

    int gold, keys, bombs, potions;
    int level, xp, xpNext;

    float vision;         // rayon de lumière en tuiles
    float magnet;         // rayon de ramassage
    float goldMul;
    float vampChance;
    float bombPower;
    int beamLevel;
    int thorns;
    bool phoenix;
    int stacks[UP_COUNT];
    WeaponId weapon;
    int shield;           // coups bloqués restants (bouclier du marchand)
    float atkDur;         // durée de l'animation du coup en cours
    float smashT;         // marteau : délai avant l'impact
} Player;

// ----------------------------------------------------------------------------
// Ennemis
// ----------------------------------------------------------------------------
typedef enum {
    E_SKELETON = 0, E_ARCHER, E_BAT, E_SLIME, E_SLIME_SMALL, E_BRUTE, E_MAGE, E_BOSS,
    E_TYPE_COUNT
} EnemyType;

typedef struct {
    bool active;
    EnemyType type;
    Vector2 pos;
    Vector2 knock;        // recul (décroît)
    Vector2 vel;          // vitesse propre (sauts, charges)
    Vector2 dir;
    float radius, speed;
    int hp, maxHp, damage;
    int roomId;
    bool awake, elite, summoned;
    int state;
    float timer, timer2, stateTime;
    float flash, anim, spawnT;
    bool faceLeft;
    int lastSwing, lastDash;
    int summoner;         // index du nécromancien invocateur (-1 sinon)
    float hazardCd;
    int phase;            // boss : phase 1 ou 2
    int sub;              // compteur interne (salves...)
    float aux;            // valeur libre (angle de spirale...)
    int lastAttack;
    bool hitWall;
    float stun;           // étourdi (marteau)
} Enemy;

// ----------------------------------------------------------------------------
// Projectiles, bombes
// ----------------------------------------------------------------------------
typedef enum { PR_ARROW = 0, PR_BONE, PR_ORB, PR_BEAM, PR_FIRE } ProjType;

typedef struct {
    bool active;
    bool fromPlayer;
    ProjType type;
    Vector2 pos, vel;
    float radius, life, angle, spin;
    int damage;
    int pierce;
    bool homing;
    int hits[MAX_PROJ_HITS];
    int hitCount;
} Projectile;

typedef struct {
    bool active;
    Vector2 pos, vel;
    float fuse;
} Bomb;

// ----------------------------------------------------------------------------
// Objets au sol
// ----------------------------------------------------------------------------
typedef enum {
    PK_GOLD = 0, PK_HEART, PK_POTION, PK_KEY, PK_BOMB, PK_XP,
    PK_BOOTS, PK_LENS, PK_HEART_CONTAINER,
    PK_CHEST, PK_GOLD_CHEST, PK_RELIC, PK_SHOP, PK_ALTAR, PK_WEAPON, PK_MERCHANT,
} PickupType;

typedef enum { SHOP_POTION = 0, SHOP_BOMBS, SHOP_HEAL, SHOP_CONTAINER, SHOP_SCROLL, SHOP_KEY, SHOP_WEAPON, SHOP_WHETSTONE, SHOP_SHIELD, SHOP_MAP, SHOP_COUNT } ShopKind;

typedef struct {
    bool active;
    PickupType type;
    Vector2 pos, vel;
    float z, vz;
    float t;
    int value;
    int price;
    ShopKind shopKind;
    bool opened;
    float noMagnet;       // délai avant d'être attiré
} Pickup;

// ----------------------------------------------------------------------------
// Effets
// ----------------------------------------------------------------------------
typedef enum { FX_SQUARE = 0, FX_CIRCLE, FX_GHOST, FX_SPARK, FX_RING, FX_SMOKE } ParticleKind;

typedef struct {
    Vector2 pos, vel;
    float life, maxLife;
    float size, drag, gravity;
    Color color;
    ParticleKind kind;
    bool faceLeft;
    bool additive;
} Particle;

typedef struct {
    bool active;
    Vector2 pos;
    float life, maxLife;
    char text[24];
    Color color;
    int size;
} FloatText;

// ----------------------------------------------------------------------------
// Scores
// ----------------------------------------------------------------------------
typedef struct {
    int score;
    int floor;
    int kills;
    int level;
    float time;
    bool won;
    int difficulty;
} ScoreEntry;

// ----------------------------------------------------------------------------
// Difficulté
// ----------------------------------------------------------------------------
typedef enum { DIFF_EASY = 0, DIFF_NORMAL, DIFF_HARD, DIFF_IMPOSSIBLE, DIFF_COUNT } Difficulty;

typedef struct {
    const char *name;
    const char *desc;
    float enemyHp;      // multiplicateur des PV ennemis
    float enemySpeed;
    float enemyCount;   // multiplicateur du nombre d'ennemis
    int enemyDmg;       // dégâts ajoutés (peut être négatif, minimum 1)
    int startHp;        // PV de départ (demi-coeurs)
    int startPotions;
    float scoreMul;
    Color color;
} DifficultyDef;

extern const DifficultyDef DIFFICULTIES[DIFF_COUNT];

// ----------------------------------------------------------------------------
// Progression entre les parties (progress.txt)
// ----------------------------------------------------------------------------
typedef struct {
    unsigned int unlocked;   // bit i = arme i débloquée
    int totalKills;
    int totalElites;
    int bestFloor;
    int bossKills;
    int runs;
    int lastWeapon;
    int lastDifficulty;
} Progress;

// ----------------------------------------------------------------------------
// État global du jeu
// ----------------------------------------------------------------------------
typedef enum {
    ST_TITLE = 0, ST_PLAYING, ST_PAUSED, ST_LEVELUP, ST_GAMEOVER, ST_VICTORY,
    ST_SCORES, ST_HELP, ST_WEAPONSELECT, ST_DIFFICULTY,
} GameState;

typedef struct {
    GameState state;
    World world;
    Player player;
    Enemy enemies[MAX_ENEMIES];
    Projectile proj[MAX_PROJECTILES];
    Pickup pickups[MAX_PICKUPS];
    Bomb bombs[MAX_BOMBS];
    Particle particles[MAX_PARTICLES];
    int particleNext;
    FloatText texts[MAX_TEXTS];

    Camera2D cam;
    float shake;
    float hitstop;
    float time;           // temps de jeu (s'arrête en pause)
    float realTime;

    int floor;
    Difficulty difficulty;
    float runTime;
    int kills;
    int goldTotal;
    int bossKills;
    bool won;
    bool endless;
    int score;
    bool newRecord;

    float bannerT;
    char banner[64];
    char subBanner[96];
    float msgT;
    char msg[96];
    Color msgColor;

    float fade;           // 0 = transparent, 1 = noir
    int fadeAction;       // action à réaliser quand l'écran est noir
    float stateT;         // temps passé dans l'état courant

    int choices[3];
    int choiceCount;
    int pendingLevelUps;
    int menuSel;
    bool showMap;
    bool musicMuted;

    int bossIndex;        // index de l'ennemi boss (-1 sinon)
    int lastPlayerTX, lastPlayerTY;
    float flowTimer;
    bool fovDirty;
    int activeRoom;       // salle verrouillée en cours (-1 sinon)

    // rendu virtuel
    float screenScale;
    Vector2 screenOffset;
    Vector2 mouseWorld;
    Vector2 mouseScreen;
    bool usingGamepad;

    Progress progress;    // progression permanente (armes débloquées)
    ScoreEntry scores[MAX_SCORES];
    int scoreCount;
    int lastScoreRank;
    bool quit;
    float deathT;         // ralenti de la mort
    float pendingVictory; // délai avant l'écran de victoire
    float titleT;
    float roomCheckT;
    int prevState;        // pour revenir depuis l'aide

    // pilote automatique (tests : KM_AUTOTEST=1)
    bool bot;
    Vector2 botMove;
    bool botAttack, botDash, botMap;
} Game;

extern Game G;

// ----------------------------------------------------------------------------
// Assets
// ----------------------------------------------------------------------------
typedef enum {
    SFX_HIT = 0, SFX_HURT, SFX_ENEMY_DIE, SFX_GAMEOVER, SFX_DASH, SFX_VISION, SFX_HEAL,
    SFX_TRAP, SFX_TP, SFX_JINGLE,
    // sons synthétisés
    SFX_SWING, SFX_COIN, SFX_BOOM, SFX_SHOOT, SFX_PICKUP, SFX_SELECT, SFX_CONFIRM,
    SFX_DOOR, SFX_LEVELUP, SFX_CHEST, SFX_PARRY, SFX_STEP, SFX_FUSE, SFX_ROAR, SFX_BUY,
    SFX_DENY, SFX_CRATE, SFX_SPLASH,
    SFX_COUNT
} SfxId;

#define SFX_VOICES 4

typedef struct {
    Texture2D knight, knightLeft, knightHurt, skeleton, heart, hermes, lens, trophy;
    Texture2D attack, hammer, spikesUp, spikesDown, portal, wall, sand, water, sol;
    Texture2D floors[BIOME_COUNT];   // atlas 4 variantes générées (128x32)
    Texture2D noise;                 // bruit pour la vignette
    // textures pixel art générées par tools/make_gfx.py (assets/gfx)
    Texture2D gKnight, gKnightHurt, gSkeleton, gSlime, gSlimeGold, gBat, gPot, gCrate, gChest;
    Texture2D gDoor, gStairs, gWallTop, gWallDecor, gCoin, gKey, gPotion, gBomb, gPedestal, gWeapons;
    Sound sfx[SFX_COUNT][SFX_VOICES];
    int sfxNext[SFX_COUNT];
    bool sfxLoaded[SFX_COUNT];
    Music musicMenu, musicGame, musicBoss;
    Music *current;
} Assets;

extern Assets A;

// ----------------------------------------------------------------------------
// Utilitaires (inline)
// ----------------------------------------------------------------------------
static inline float RandF(float a, float b) { return a + (b - a) * (float)GetRandomValue(0, 100000) / 100000.0f; }
static inline int RandI(int a, int b) { return GetRandomValue(a, b); }
static inline bool Chance(float p) { return RandF(0.0f, 1.0f) < p; }
static inline Vector2 TileCenter(int tx, int ty) { return (Vector2){ tx * TILE + TILE * 0.5f, ty * TILE + TILE * 0.5f }; }
static inline int ToTile(float v) { return (int)(v / TILE); }
static inline Vector2 V2Dir(float deg) { float r = deg * DEG2RAD; return (Vector2){ cosf(r), sinf(r) }; }
static inline float V2Angle(Vector2 v) { return atan2f(v.y, v.x) * RAD2DEG; }
static inline float AngleDiff(float a, float b) { float d = fmodf(b - a + 540.0f, 360.0f) - 180.0f; return fabsf(d); }
static inline float Approach(float v, float target, float step) { return v < target ? fminf(v + step, target) : fmaxf(v - step, target); }
static inline Color Fade2(Color c, float a) { if (a < 0) a = 0; if (a > 1) a = 1; c.a = (unsigned char)(c.a * a); return c; }

// ----------------------------------------------------------------------------
// assets.c
// ----------------------------------------------------------------------------
void AssetsLoad(void);
void AssetsUnload(void);
void PlaySfx(SfxId id, float volume, float pitchVar);
void PlaySfxAt(SfxId id, Vector2 pos, float volume, float pitchVar);
void MusicSwitch(Music *m);
void MusicUpdate(void);

// ----------------------------------------------------------------------------
// world.c
// ----------------------------------------------------------------------------
void WorldGenerate(World *w, int floor);
bool TileIsSolid(int t);
bool TileBlocksSight(int t);
bool WorldSolidAt(int tx, int ty);
bool WorldSpikesUp(int tx, int ty);
bool WorldIsLava(void);
int  WorldTile(int tx, int ty);
void WorldSetTile(int tx, int ty, int t);
bool WorldMove(Vector2 *pos, float radius, Vector2 delta, bool flying);  // true si collision
bool WorldLOS(Vector2 a, Vector2 b);
int  WorldRoomAt(Vector2 p);
bool WorldInsideRoom(int roomId, Vector2 p, float margin);
void WorldComputeFOV(void);
void WorldComputeFlow(void);
Vector2 WorldFlowDir(Vector2 from);
void WorldUpdateLight(float dt);
void WorldLockRoom(int roomId);
void WorldUnlockRoom(int roomId);
Vector2 WorldRandomFloorInRoom(int roomId, int margin);
void WorldDraw(Rectangle view);
void WorldDrawOverlay(Rectangle view);   // torches, éléments au-dessus des entités
void WorldDrawLighting(Rectangle view);
float WorldLightAt(Vector2 p);
bool WorldVisibleAt(Vector2 p);
const char *BiomeName(Biome b);
Color BiomeAmbient(Biome b);

// ----------------------------------------------------------------------------
// player.c
// ----------------------------------------------------------------------------
void PlayerReset(Player *p);
void PlayerUpdate(float dt);
void PlayerDraw(void);
void PlayerDamage(int amount, Vector2 from);
void PlayerHeal(int amount);
void PlayerApplyUpgrade(UpgradeId id);
void PlayerAddXP(int xp);
Vector2 PlayerInputMove(void);
int PlayerWeaponDamage(void);
float PlayerReach(void);
float PlayerAtkCd(void);

// ----------------------------------------------------------------------------
// enemy.c
// ----------------------------------------------------------------------------
int  EnemySpawn(EnemyType type, Vector2 pos, int roomId, bool elite);
void EnemiesUpdate(float dt);
void EnemiesDraw(int layer);   // 0 = derrière le joueur, 1 = devant, -1 = tous
void EnemyDamage(int idx, int amount, Vector2 knockDir, float knockForce, bool crit);
int  EnemiesAliveInRoom(int roomId);
const char *EnemyName(EnemyType t);
void EnemiesClear(void);

// ----------------------------------------------------------------------------
// combat.c
// ----------------------------------------------------------------------------
Projectile *ProjSpawn(ProjType type, bool fromPlayer, Vector2 pos, Vector2 vel, int damage);
void ProjUpdate(float dt);
void ProjDraw(void);
void BombThrow(Vector2 pos, Vector2 vel);
void BombsUpdate(float dt);
void BombsDraw(void);
void Explosion(Vector2 pos, float radius, int damage, bool hurtsPlayer);
void CombatClear(void);
void BreakTile(int tx, int ty);

// ----------------------------------------------------------------------------
// items.c
// ----------------------------------------------------------------------------
Pickup *PickupSpawn(PickupType type, Vector2 pos, int value);
void PickupBurst(PickupType type, Vector2 pos, int value);
void DropLoot(Vector2 pos, float luck);
void PickupsUpdate(float dt);
void PickupsDraw(void);
void PickupsDrawPrompts(void);
bool PickupsInteract(void);
void PickupsClear(void);
const char *ShopName(ShopKind k);

// ----------------------------------------------------------------------------
// fx.c
// ----------------------------------------------------------------------------
void FxClear(void);
void FxSpawn(Vector2 pos, Vector2 vel, float life, float size, Color color, ParticleKind kind);
Particle *FxSpawnEx(Vector2 pos, Vector2 vel, float life, float size, Color color, ParticleKind kind, float drag, float gravity);
void FxBurst(Vector2 pos, int count, float speed, float life, float size, Color color, ParticleKind kind);
void FxText(Vector2 pos, const char *text, Color color, int size);
void FxShake(float amount);
void FxHitstop(float t);
void FxUpdate(float dt);
void FxDraw(void);
void FxDrawGlow(void);
void FxDrawTexts(void);

// ----------------------------------------------------------------------------
// ui.c
// ----------------------------------------------------------------------------
void UIDrawHUD(void);
void UIDrawMinimap(bool full);
void UIDrawTitle(void);
void UIDrawPause(void);
void UIDrawLevelUp(void);
void UIDrawGameOver(void);
void UIDrawVictory(void);
void UIDrawScores(void);
void UIDrawHelp(void);
void UIDrawCursor(void);
void DrawTextCentered(const char *text, int cx, int y, int size, Color color);
void DrawTextShadow(const char *text, int x, int y, int size, Color color);
Vector2 WorldToScreen(Vector2 w);
int  UIMenuInput(int count, int *sel, float yFrac);  // renvoie l'index validé ou -1
Rectangle UIMenuItemRect(int i, int count, float yFrac);
Rectangle UICardRect(int i, int count);
Rectangle UIWeaponCardRect(int i);
void UIDrawWeaponSelect(void);
void UIDrawDifficulty(void);
bool UIMouseOverRect(Rectangle r);

// ----------------------------------------------------------------------------
// game.c
// ----------------------------------------------------------------------------
void GameBoot(void);
void GameUpdate(float dt);
void GameDrawWorld(void);
void GameDrawUI(void);
void GameStartRun(void);
void GameNextFloor(void);
void GameMessage(const char *text, Color color);
void GameBanner(const char *title, const char *sub);
void GameOnEnemyKilled(int idx);
void GameOnRoomCleared(int roomId);
void GameRestockShop(void);
void GameRevealMap(void);
void GameOnBossKilled(void);
void GameOnPlayerDeath(void);
void GameOfferUpgrades(void);
void GameRequestLevelUp(void);
float GameDifficulty(void);
void ScoresLoad(void);
void ScoresSave(void);
void ProgressSave(void);
bool WeaponUnlocked(WeaponId w);
void WeaponUnlock(WeaponId w, bool announce);
void ProgressCheckUnlocks(void);
const char *WeaponUnlockProgress(WeaponId w);
void DrawWeaponIcon(WeaponId w, Vector2 pos, float scale, float rotation, Color tint);

// autotest.c (outil de développement)
void AutotestUpdate(void);

#endif
