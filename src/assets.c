// =============================================================================
//  assets.c : chargement des textures / sons, génération procédurale des sols
//             et synthèse des effets sonores manquants.
// =============================================================================
#include "game.h"
#include <stdlib.h>
#include <math.h>

Assets A;

// ----------------------------------------------------------------------------
// Bruit déterministe
// ----------------------------------------------------------------------------
static unsigned int Hash(unsigned int x)
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static float Hash01(int a, int b, int c)
{
    return (Hash((unsigned)a * 73856093U ^ (unsigned)b * 19349663U ^ (unsigned)c * 83492791U) & 0xFFFF) / 65535.0f;
}

static Color Shade(Color c, float k)
{
    float r = c.r * k, g = c.g * k, b = c.b * k;
    return (Color){ (unsigned char)Clamp(r, 0, 255), (unsigned char)Clamp(g, 0, 255), (unsigned char)Clamp(b, 0, 255), 255 };
}

// ----------------------------------------------------------------------------
// Génère un atlas 128x32 (4 variantes) de dalles de sol pour un biome
// ----------------------------------------------------------------------------
static Texture2D GenFloorAtlas(Color base, Color accent, int seed, float accentAmount)
{
    Image img = GenImageColor(128, 32, base);
    for (int v = 0; v < 4; v++)
    {
        // découpage en dalles : 2x2 pour les variantes 0/1, briques décalées pour 2/3
        for (int y = 0; y < 32; y++)
        {
            for (int x = 0; x < 32; x++)
            {
                int cellX, cellY, lx, ly;
                if (v < 2) { cellX = x / 16; cellY = y / 16; lx = x % 16; ly = y % 16; }
                else
                {
                    cellY = y / 11; ly = y % 11;
                    int off = (cellY % 2) ? 8 : 0;
                    cellX = (x + off) / 16; lx = (x + off) % 16;
                }
                float stone = 0.86f + 0.22f * Hash01(seed + v, cellX, cellY);
                float n = (Hash01(seed * 7 + v, x, y) - 0.5f) * 0.16f;
                float k = stone + n;
                Color c = Shade(base, k);

                bool grout = (lx == 0 || ly == 0);
                if (grout) c = Shade(base, 0.55f);
                else if (lx == 1 || ly == 1) c = Shade(base, k * 1.12f);           // arête éclairée
                else if (lx == 15 || (v < 2 ? ly == 15 : ly == 10)) c = Shade(base, k * 0.8f); // arête ombrée

                // taches d'accent (mousse, sable, braises...)
                if (!grout && Hash01(seed * 13 + v, x / 2, y / 2) < accentAmount * (v == 3 ? 2.2f : 1.0f))
                {
                    float a = 0.5f + 0.5f * Hash01(seed, x, y);
                    c = ColorLerp(c, accent, a * 0.7f);
                }
                ImageDrawPixel(&img, v * 32 + x, y, c);
            }
        }
        // fissure occasionnelle
        if (v == 1 || v == 3)
        {
            int cx = 6 + (int)(Hash01(seed, v, 1) * 18), cy = 6 + (int)(Hash01(seed, v, 2) * 18);
            for (int i = 0; i < 9; i++)
            {
                ImageDrawPixel(&img, v * 32 + cx, cy, Shade(base, 0.45f));
                cx += (Hash01(seed, v, i + 10) < 0.5f) ? 1 : 0;
                cy += 1;
                if (cx >= 31 || cy >= 31) break;
            }
        }
    }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    return t;
}

static Texture2D GenNoiseTexture(void)
{
    Image img = GenImageColor(64, 64, BLANK);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
        {
            unsigned char a = (unsigned char)(Hash01(5, x, y) * 40);
            ImageDrawPixel(&img, x, y, (Color){ 0, 0, 0, a });
        }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    return t;
}

// ----------------------------------------------------------------------------
// Synthèse sonore
// ----------------------------------------------------------------------------
#define SR 22050

typedef struct { float *d; int n; } Buf;

static Buf BufNew(float seconds)
{
    Buf b;
    b.n = (int)(seconds * SR);
    b.d = calloc((size_t)b.n, sizeof(float));
    return b;
}

static float Noise(void) { return (float)rand() / (float)RAND_MAX * 2.0f - 1.0f; }
static float Square(float ph) { return fmodf(ph, 1.0f) < 0.5f ? 1.0f : -1.0f; }
static float Tri(float ph) { float f = fmodf(ph, 1.0f); return f < 0.5f ? f * 4.0f - 1.0f : 3.0f - f * 4.0f; }
static float Saw(float ph) { return fmodf(ph, 1.0f) * 2.0f - 1.0f; }

// ajoute une note (forme d'onde) avec enveloppe exponentielle
static void AddTone(Buf *b, float start, float dur, float f0, float f1, float vol, int wave, float decay)
{
    int s = (int)(start * SR), n = (int)(dur * SR);
    float ph = 0;
    for (int i = 0; i < n && s + i < b->n; i++)
    {
        float t = (float)i / n;
        float f = f0 + (f1 - f0) * t;
        ph += f / SR;
        float env = expf(-t * decay) * fminf(1.0f, i / (SR * 0.004f));
        float v;
        switch (wave)
        {
            case 0: v = sinf(ph * 2 * PI); break;
            case 1: v = Square(ph) * 0.5f; break;
            case 2: v = Tri(ph); break;
            default: v = Saw(ph) * 0.6f; break;
        }
        b->d[s + i] += v * vol * env;
    }
}

// bruit filtré passe-bas (cutoff 0..1) avec enveloppe
static void AddNoise(Buf *b, float start, float dur, float cut0, float cut1, float vol, float decay, float attack)
{
    int s = (int)(start * SR), n = (int)(dur * SR);
    float lp = 0, lp2 = 0;
    for (int i = 0; i < n && s + i < b->n; i++)
    {
        float t = (float)i / n;
        float cut = cut0 + (cut1 - cut0) * t;
        lp += (Noise() - lp) * cut;
        lp2 += (lp - lp2) * cut;
        float env = expf(-t * decay);
        if (attack > 0) env *= fminf(1.0f, t / attack);
        b->d[s + i] += lp2 * vol * env;
    }
}

static Sound BufToSound(Buf *b)
{
    short *pcm = malloc(sizeof(short) * (size_t)b->n);
    for (int i = 0; i < b->n; i++)
    {
        float v = b->d[i];
        v = tanhf(v * 1.2f);  // saturation douce
        pcm[i] = (short)(v * 30000.0f);
    }
    Wave w = { (unsigned int)b->n, SR, 16, 1, pcm };
    Sound s = LoadSoundFromWave(w);
    free(pcm);
    free(b->d);
    return s;
}

static Sound SynthSfx(SfxId id)
{
    Buf b;
    switch (id)
    {
        case SFX_SWING:
            b = BufNew(0.18f);
            AddNoise(&b, 0, 0.18f, 0.08f, 0.5f, 1.4f, 4.0f, 0.25f);
            break;
        case SFX_COIN:
            b = BufNew(0.25f);
            AddTone(&b, 0, 0.06f, 988, 988, 0.35f, 1, 1.0f);
            AddTone(&b, 0.06f, 0.19f, 1319, 1319, 0.35f, 1, 4.0f);
            break;
        case SFX_BOOM:
            b = BufNew(0.9f);
            AddNoise(&b, 0, 0.9f, 0.25f, 0.02f, 2.2f, 4.0f, 0);
            AddTone(&b, 0, 0.6f, 110, 35, 0.9f, 0, 4.0f);
            break;
        case SFX_SHOOT:
            b = BufNew(0.14f);
            AddTone(&b, 0, 0.14f, 900, 260, 0.35f, 1, 3.0f);
            AddNoise(&b, 0, 0.06f, 0.6f, 0.3f, 0.3f, 3.0f, 0);
            break;
        case SFX_PICKUP:
            b = BufNew(0.12f);
            AddTone(&b, 0, 0.12f, 600, 1400, 0.4f, 2, 2.0f);
            break;
        case SFX_SELECT:
            b = BufNew(0.05f);
            AddTone(&b, 0, 0.05f, 660, 660, 0.25f, 1, 3.0f);
            break;
        case SFX_CONFIRM:
            b = BufNew(0.2f);
            AddTone(&b, 0, 0.08f, 523, 523, 0.3f, 1, 1.0f);
            AddTone(&b, 0.08f, 0.12f, 784, 784, 0.3f, 1, 3.0f);
            break;
        case SFX_DOOR:
            b = BufNew(0.5f);
            AddNoise(&b, 0, 0.3f, 0.2f, 0.05f, 1.2f, 6.0f, 0);
            AddTone(&b, 0, 0.4f, 95, 40, 0.8f, 0, 5.0f);
            AddTone(&b, 0.02f, 0.45f, 310, 305, 0.25f, 0, 6.0f);
            AddTone(&b, 0.02f, 0.45f, 447, 440, 0.18f, 0, 7.0f);
            break;
        case SFX_LEVELUP:
            b = BufNew(0.7f);
            AddTone(&b, 0.00f, 0.10f, 523, 523, 0.3f, 1, 1.5f);
            AddTone(&b, 0.09f, 0.10f, 659, 659, 0.3f, 1, 1.5f);
            AddTone(&b, 0.18f, 0.10f, 784, 784, 0.3f, 1, 1.5f);
            AddTone(&b, 0.27f, 0.42f, 1047, 1047, 0.35f, 1, 3.0f);
            AddTone(&b, 0.27f, 0.42f, 1568, 1568, 0.12f, 2, 3.0f);
            break;
        case SFX_CHEST:
            b = BufNew(0.6f);
            AddNoise(&b, 0, 0.08f, 0.3f, 0.1f, 0.8f, 4.0f, 0);
            AddTone(&b, 0.05f, 0.12f, 392, 392, 0.3f, 2, 1.0f);
            AddTone(&b, 0.15f, 0.12f, 523, 523, 0.3f, 2, 1.0f);
            AddTone(&b, 0.25f, 0.35f, 784, 784, 0.35f, 2, 3.0f);
            break;
        case SFX_PARRY:
            b = BufNew(0.35f);
            AddTone(&b, 0, 0.35f, 1800, 1790, 0.35f, 0, 6.0f);
            AddTone(&b, 0, 0.30f, 2710, 2700, 0.25f, 0, 8.0f);
            AddTone(&b, 0, 0.20f, 3930, 3900, 0.18f, 0, 9.0f);
            AddNoise(&b, 0, 0.03f, 0.9f, 0.9f, 0.6f, 3.0f, 0);
            break;
        case SFX_STEP:
            b = BufNew(0.04f);
            AddNoise(&b, 0, 0.04f, 0.15f, 0.05f, 0.5f, 6.0f, 0);
            break;
        case SFX_FUSE:
            b = BufNew(0.3f);
            AddNoise(&b, 0, 0.3f, 0.9f, 0.8f, 0.25f, 1.0f, 0);
            break;
        case SFX_ROAR:
            b = BufNew(1.3f);
            {
                float ph = 0;
                for (int i = 0; i < b.n; i++)
                {
                    float t = (float)i / b.n;
                    float f = 70 + 25 * sinf(t * 30) + 40 * (1 - t);
                    ph += f / SR;
                    float env = fminf(1.0f, t * 8) * (1 - t);
                    b.d[i] += (Saw(ph) * 0.9f + Square(ph * 1.01f) * 0.4f) * env;
                }
            }
            AddNoise(&b, 0, 1.3f, 0.3f, 0.1f, 0.8f, 2.0f, 0.1f);
            break;
        case SFX_BUY:
            b = BufNew(0.35f);
            AddTone(&b, 0, 0.06f, 784, 784, 0.3f, 1, 1.0f);
            AddTone(&b, 0.06f, 0.06f, 988, 988, 0.3f, 1, 1.0f);
            AddTone(&b, 0.12f, 0.2f, 1319, 1319, 0.3f, 1, 3.0f);
            break;
        case SFX_DENY:
            b = BufNew(0.25f);
            AddTone(&b, 0, 0.09f, 160, 150, 0.4f, 1, 1.0f);
            AddTone(&b, 0.12f, 0.12f, 130, 120, 0.4f, 1, 2.0f);
            break;
        case SFX_CRATE:
            b = BufNew(0.2f);
            AddNoise(&b, 0, 0.2f, 0.35f, 0.08f, 1.3f, 5.0f, 0);
            AddTone(&b, 0, 0.12f, 180, 90, 0.5f, 2, 4.0f);
            break;
        case SFX_SPLASH:
            b = BufNew(0.3f);
            AddNoise(&b, 0, 0.3f, 0.5f, 0.2f, 0.6f, 4.0f, 0.1f);
            break;
        default:
            b = BufNew(0.05f);
            break;
    }
    return BufToSound(&b);
}

// ----------------------------------------------------------------------------
// Chargement
// ----------------------------------------------------------------------------
static void LoadSfxFile(SfxId id, const char *path)
{
    Sound s = LoadSound(path);
    A.sfx[id][0] = s;
    for (int i = 1; i < SFX_VOICES; i++) A.sfx[id][i] = LoadSoundAlias(s);
    A.sfxLoaded[id] = true;
}

static void LoadSfxSynth(SfxId id)
{
    Sound s = SynthSfx(id);
    A.sfx[id][0] = s;
    for (int i = 1; i < SFX_VOICES; i++) A.sfx[id][i] = LoadSoundAlias(s);
    A.sfxLoaded[id] = true;
}

void AssetsLoad(void)
{
    A.knight      = LoadTexture("assets/knight.png");
    A.knightLeft  = LoadTexture("assets/knight_left.png");
    A.knightHurt  = LoadTexture("assets/knight_hurt1.png");
    A.skeleton    = LoadTexture("assets/skeleton.png");
    A.heart       = LoadTexture("assets/coeur.png");
    A.hermes      = LoadTexture("assets/hermes.png");
    A.lens        = LoadTexture("assets/lunettes.png");
    A.trophy      = LoadTexture("assets/trophy.png");
    A.attack      = LoadTexture("assets/attack.png");
    A.hammer      = LoadTexture("assets/tool.png");
    A.spikesUp    = LoadTexture("assets/trap_v4.png");
    A.spikesDown  = LoadTexture("assets/Piege_pique-2.png");
    A.portal      = LoadTexture("assets/Piege_portail-2.png");
    A.wall        = LoadTexture("assets/wall.png");
    A.sand        = LoadTexture("assets/sand.png");
    A.water       = LoadTexture("assets/water.png");
    A.sol         = LoadTexture("assets/sol.png");
    SetTextureWrap(A.water, TEXTURE_WRAP_REPEAT);

    A.gKnight     = LoadTexture("assets/gfx/knight.png");
    A.gKnightHurt = LoadTexture("assets/gfx/knight_hurt.png");
    A.gSkeleton   = LoadTexture("assets/gfx/skeleton.png");
    A.gSlime      = LoadTexture("assets/gfx/slime.png");
    A.gSlimeGold  = LoadTexture("assets/gfx/slime_gold.png");
    A.gBat        = LoadTexture("assets/gfx/bat.png");
    A.gPot        = LoadTexture("assets/gfx/pot.png");
    A.gCrate      = LoadTexture("assets/gfx/crate.png");
    A.gChest      = LoadTexture("assets/gfx/chest.png");
    A.gDoor       = LoadTexture("assets/gfx/door.png");
    A.gStairs     = LoadTexture("assets/gfx/stairs.png");
    A.gWallTop    = LoadTexture("assets/gfx/wall_top.png");
    A.gWallDecor  = LoadTexture("assets/gfx/wall_decor.png");
    A.gCoin       = LoadTexture("assets/gfx/coin.png");
    A.gKey        = LoadTexture("assets/gfx/key.png");
    A.gPotion     = LoadTexture("assets/gfx/potion.png");
    A.gBomb       = LoadTexture("assets/gfx/bomb.png");
    A.gPedestal   = LoadTexture("assets/gfx/pedestal.png");
    A.gWeapons    = LoadTexture("assets/gfx/weapons.png");
    SetTextureWrap(A.sand, TEXTURE_WRAP_REPEAT);

    A.floors[BIOME_CRYPT]  = GenFloorAtlas((Color){ 74, 72, 92, 255 },  (Color){ 70, 104, 64, 255 }, 11, 0.05f);
    A.floors[BIOME_DESERT] = GenFloorAtlas((Color){ 160, 128, 86, 255 }, (Color){ 214, 182, 120, 255 }, 23, 0.12f);
    A.floors[BIOME_ABYSS]  = GenFloorAtlas((Color){ 48, 66, 84, 255 },  (Color){ 40, 120, 120, 255 }, 37, 0.07f);
    A.floors[BIOME_HELL]   = GenFloorAtlas((Color){ 82, 44, 42, 255 },  (Color){ 200, 80, 30, 255 }, 53, 0.04f);
    A.noise = GenNoiseTexture();

    LoadSfxFile(SFX_HIT,       "assets/hit_sound.ogg");
    LoadSfxFile(SFX_HURT,      "assets/hurt_sound.mp3");
    LoadSfxFile(SFX_ENEMY_DIE, "assets/death_sound.ogg");
    LoadSfxFile(SFX_GAMEOVER,  "assets/gameover.mp3");
    LoadSfxFile(SFX_DASH,      "assets/kachow.mp3");
    LoadSfxFile(SFX_VISION,    "assets/vision.mp3");
    LoadSfxFile(SFX_HEAL,      "assets/heart.ogg");
    LoadSfxFile(SFX_TRAP,      "assets/trap_sound.mp3");
    LoadSfxFile(SFX_TP,        "assets/tp_sound.mp3");
    LoadSfxFile(SFX_JINGLE,    "assets/Panjabi2m.ogg");
    for (int i = SFX_SWING; i < SFX_COUNT; i++) LoadSfxSynth((SfxId)i);

    A.musicMenu = LoadMusicStream("assets/Panjabi.ogg");
    A.musicGame = LoadMusicStream("assets/8bit-chase.ogg");
    A.musicBoss = LoadMusicStream("assets/thecroods.mp3");
    A.musicMenu.looping = true;
    A.musicGame.looping = true;
    A.musicBoss.looping = true;
    SetMusicVolume(A.musicMenu, 0.35f);
    SetMusicVolume(A.musicGame, 0.30f);
    SetMusicVolume(A.musicBoss, 0.40f);
    A.current = NULL;
}

void AssetsUnload(void)
{
    Texture2D *texs[] = { &A.knight, &A.knightLeft, &A.knightHurt, &A.skeleton, &A.heart, &A.hermes, &A.lens,
                          &A.trophy, &A.attack, &A.hammer, &A.spikesUp, &A.spikesDown, &A.portal, &A.wall,
                          &A.sand, &A.water, &A.sol, &A.noise,
                          &A.gKnight, &A.gKnightHurt, &A.gSkeleton, &A.gSlime, &A.gSlimeGold, &A.gBat, &A.gPot, &A.gCrate,
                          &A.gChest, &A.gDoor, &A.gStairs, &A.gWallTop, &A.gWallDecor, &A.gCoin, &A.gKey, &A.gPotion,
                          &A.gBomb, &A.gPedestal, &A.gWeapons };
    for (size_t i = 0; i < sizeof(texs) / sizeof(texs[0]); i++) UnloadTexture(*texs[i]);
    for (int b = 0; b < BIOME_COUNT; b++) UnloadTexture(A.floors[b]);

    for (int i = 0; i < SFX_COUNT; i++)
    {
        if (!A.sfxLoaded[i]) continue;
        for (int v = 1; v < SFX_VOICES; v++) UnloadSoundAlias(A.sfx[i][v]);
        UnloadSound(A.sfx[i][0]);
    }
    UnloadMusicStream(A.musicMenu);
    UnloadMusicStream(A.musicGame);
    UnloadMusicStream(A.musicBoss);
}

// ----------------------------------------------------------------------------
// Lecture
// ----------------------------------------------------------------------------
static const float SFX_BASE_VOL[SFX_COUNT] = {
    [SFX_HIT] = 0.45f, [SFX_HURT] = 0.7f, [SFX_ENEMY_DIE] = 0.35f, [SFX_GAMEOVER] = 0.8f,
    [SFX_DASH] = 0.25f, [SFX_VISION] = 0.2f, [SFX_HEAL] = 0.6f, [SFX_TRAP] = 0.6f, [SFX_TP] = 0.6f,
    [SFX_JINGLE] = 0.6f, [SFX_SWING] = 0.35f, [SFX_COIN] = 0.35f, [SFX_BOOM] = 0.8f, [SFX_SHOOT] = 0.3f,
    [SFX_PICKUP] = 0.4f, [SFX_SELECT] = 0.4f, [SFX_CONFIRM] = 0.5f, [SFX_DOOR] = 0.6f, [SFX_LEVELUP] = 0.6f,
    [SFX_CHEST] = 0.6f, [SFX_PARRY] = 0.5f, [SFX_STEP] = 0.12f, [SFX_FUSE] = 0.3f, [SFX_ROAR] = 0.8f,
    [SFX_BUY] = 0.5f, [SFX_DENY] = 0.5f, [SFX_CRATE] = 0.5f, [SFX_SPLASH] = 0.3f,
};

void PlaySfx(SfxId id, float volume, float pitchVar)
{
    if (id < 0 || id >= SFX_COUNT || !A.sfxLoaded[id]) return;
    int v = A.sfxNext[id];
    A.sfxNext[id] = (v + 1) % SFX_VOICES;
    Sound s = A.sfx[id][v];
    SetSoundVolume(s, Clamp(volume * SFX_BASE_VOL[id], 0.0f, 1.0f));
    SetSoundPitch(s, 1.0f + RandF(-pitchVar, pitchVar));
    SetSoundPan(s, 0.5f);
    PlaySound(s);
}

void PlaySfxAt(SfxId id, Vector2 pos, float volume, float pitchVar)
{
    float d = Vector2Distance(pos, G.player.pos);
    float att = 1.0f - d / 520.0f;
    if (att <= 0.02f) return;
    if (id < 0 || id >= SFX_COUNT || !A.sfxLoaded[id]) return;
    int v = A.sfxNext[id];
    A.sfxNext[id] = (v + 1) % SFX_VOICES;
    Sound s = A.sfx[id][v];
    SetSoundVolume(s, Clamp(volume * att * SFX_BASE_VOL[id], 0.0f, 1.0f));
    SetSoundPitch(s, 1.0f + RandF(-pitchVar, pitchVar));
    // raylib : pan 1.0 = gauche, 0.0 = droite
    float pan = 0.5f - Clamp((pos.x - G.player.pos.x) / 640.0f, -0.4f, 0.4f);
    SetSoundPan(s, pan);
    PlaySound(s);
}

void MusicSwitch(Music *m)
{
    if (A.current == m) return;
    if (A.current) StopMusicStream(*A.current);
    A.current = m;
    if (m) PlayMusicStream(*m);
}

void MusicUpdate(void)
{
    if (!A.current) return;
    if (G.musicMuted) { if (IsMusicStreamPlaying(*A.current)) PauseMusicStream(*A.current); return; }
    if (!IsMusicStreamPlaying(*A.current)) ResumeMusicStream(*A.current);
    UpdateMusicStream(*A.current);
}

// icône d'arme centrée sur pos (l'icône pointe naturellement vers le haut-droite)
void DrawWeaponIcon(WeaponId w, Vector2 pos, float scale, float rotation, Color tint)
{
    float s = 32 * scale;
    DrawTexturePro(A.gWeapons, (Rectangle){ w * 32.0f, 0, 32, 32 }, (Rectangle){ pos.x, pos.y, s, s }, (Vector2){ s / 2, s / 2 }, rotation, tint);
}
