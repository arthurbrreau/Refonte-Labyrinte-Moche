// =============================================================================
//  autotest.c : outil de développement. Lancer avec KM_AUTOTEST=1 :
//  un pilote automatique joue un scénario (titre, combat, montée de niveau,
//  désert, boss, pause, mort) et enregistre des captures d'écran shot_*.png.
//  Avec KM_AUTOTEST=soak : enchaîne 30 étages pour détecter les plantages.
// =============================================================================
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gFrame = 0;
static bool gGod = true;
static bool gSoak = false;

static void Shot(const char *name)
{
    TakeScreenshot(TextFormat("shot_%s.png", name));
    printf("[autotest] frame %d : %s (etat %d, etage %d, pv %d/%d, ennemis salle %d)\n", gFrame, name, G.state, G.floor,
           G.player.hp, G.player.maxHp, G.activeRoom >= 0 ? EnemiesAliveInRoom(G.activeRoom) : -1);
    fflush(stdout);
}

static void BotThink(void)
{
    Player *p = &G.player;
    G.botMove = (Vector2){ 0 };
    G.botAttack = false;
    G.botDash = false;
    if (G.state != ST_PLAYING || p->hp <= 0) return;
    if (gGod) { p->hp = p->maxHp; }

    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &G.enemies[i];
        if (!e->active || e->spawnT > 0) continue;
        if (G.activeRoom >= 0 && e->roomId != G.activeRoom) continue;
        float d = Vector2Distance(e->pos, p->pos);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return;
    Enemy *e = &G.enemies[best];
    Vector2 dir = Vector2Normalize(Vector2Subtract(e->pos, p->pos));
    p->aim = dir;
    if (p->weapon != W_BOW && bd > PlayerReach() + e->radius - 6)
    {
        Vector2 perp = { -dir.y, dir.x };
        G.botMove = Vector2Normalize(Vector2Add(dir, Vector2Scale(perp, sinf(gFrame * 0.05f) * 0.4f)));
    }
    if (bd < PlayerReach() + e->radius + 6) G.botAttack = true;
    if (p->weapon == W_BOW && WorldLOS(p->pos, e->pos)) { G.botAttack = true; if (bd < 120) G.botMove = Vector2Scale(dir, -1); }
    if ((gFrame % 90) == 0) G.botDash = true;
}

static void TeleportToRoom(int r, int dy)
{
    if (r < 0) return;
    Room *room = &G.world.rooms[r];
    G.player.pos = TileCenter(room->x + room->w / 2, room->y + room->h / 2 + dy);
    G.cam.target = G.player.pos;
    G.fovDirty = true;
}

static void KillRoom(int r)
{
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (G.enemies[i].active && G.enemies[i].roomId == r)
        {
            G.enemies[i].spawnT = 0;
            EnemyDamage(i, 99999, (Vector2){ 0, -1 }, 0, false);
        }
}

static void SoakStep(void)
{
    // toutes les 40 frames : nettoie l'étage et descend
    if (G.state == ST_LEVELUP)
    {
        PlayerApplyUpgrade((UpgradeId)G.choices[0]);
        G.pendingLevelUps = 0;
        G.state = ST_PLAYING;
    }
    if (G.state == ST_VICTORY) { G.endless = true; G.state = ST_PLAYING; }
    if (G.state != ST_PLAYING || G.fadeAction) return;
    G.player.hp = G.player.maxHp;
    int phase = gFrame % 40;
    if (phase == 1)
    {
        World *w = &G.world;
        for (int r = 0; r < w->roomCount; r++)
        {
            TeleportToRoom(r, 0);
            KillRoom(r);
        }
        G.hitstop = 0;
    }
    if (phase == 20)
    {
        if (G.world.bossRoom >= 0 && G.bossIndex >= 0)
        {
            KillRoom(G.world.bossRoom);
        }
        G.player.keys = 1;
        G.world.stairsOpen = true;
        G.hitstop = 0;
        G.pendingVictory = 0;
        G.pendingLevelUps = 0;
        GameNextFloor();
        printf("[soak] etage %d -> suivant (salles %d, ennemis tues %d)\n", G.floor, G.world.roomCount, G.kills);
        fflush(stdout);
    }
    if (G.floor >= 30) G.quit = true;
}

// ----------------------------------------------------------------------------
// Équilibrage : le bot (sans invincibilité) nettoie chaque salle des étages 1-5
// ----------------------------------------------------------------------------
static void BalanceStep(void)
{
    static int room = -1, hpStart = 0, deaths = 0, roomsDone = 0, dmgFloor = 0, framesFloor = 0;
    static int roomFrames = 0;
    if (G.state == ST_LEVELUP)
    {
        PlayerApplyUpgrade((UpgradeId)G.choices[RandI(0, G.choiceCount - 1)]);
        G.pendingLevelUps--;
        G.state = ST_PLAYING;
        return;
    }
    if (G.state == ST_GAMEOVER || G.deathT > 0)
    {
        // mort : on note et on ressuscite pour continuer la mesure
        deaths++;
        G.deathT = 0;
        G.state = ST_PLAYING;
        G.player.hp = G.player.maxHp;
        return;
    }
    if (G.state == ST_VICTORY) { G.state = ST_PLAYING; G.endless = true; }
    if (G.state != ST_PLAYING || G.fadeAction) return;

    World *w = &G.world;
    if (room >= 0)
    {
        roomFrames++;
        framesFloor++;
        if (!w->rooms[room].locked && G.activeRoom < 0 && roomFrames > 30)
        {
            dmgFloor += hpStart - G.player.hp;
            roomsDone++;
            room = -1;
        }
        else if (roomFrames > 60 * 60)
        {
            printf("[balance] salle %d bloquee (etage %d, type %d, vagues %d) joueur (%.0f,%.0f)\n", room, G.floor, w->rooms[room].type, w->rooms[room].waves, G.player.pos.x / TILE, G.player.pos.y / TILE);
            for (int i = 0; i < MAX_ENEMIES; i++)
            {
                Enemy *e = &G.enemies[i];
                if (!e->active || e->roomId != room) continue;
                printf("   ennemi %d type %d pos (%.1f,%.1f) tuile %d spawnT %.2f awake %d hp %d state %d los %d\n", i, e->type, e->pos.x / TILE, e->pos.y / TILE,
                       WorldTile(ToTile(e->pos.x), ToTile(e->pos.y)), e->spawnT, e->awake, e->hp, e->state, WorldLOS(e->pos, G.player.pos));
            }
            KillRoom(room);
            roomFrames = 0;
        }
        return;
    }
    // prochaine salle à nettoyer
    for (int r = 0; r < w->roomCount; r++)
    {
        if (w->rooms[r].cleared || w->rooms[r].type == ROOM_SECRET) continue;
        room = r;
        roomFrames = 0;
        G.player.hp = G.player.maxHp;
        hpStart = G.player.hp;
        TeleportToRoom(r, 0);
        return;
    }
    printf("[balance] etage %d : %d salles, degats subis %d demi-coeurs (%.1f / salle), %.1f s / salle, morts cumulees %d, niveau %d\n",
           G.floor, roomsDone, dmgFloor, roomsDone ? (float)dmgFloor / roomsDone : 0, roomsDone ? framesFloor / 60.0f / roomsDone : 0,
           deaths, G.player.level);
    fflush(stdout);
    roomsDone = 0; dmgFloor = 0; framesFloor = 0;
    if (G.floor >= 5) { G.quit = true; return; }
    G.player.keys = 1;
    G.world.stairsOpen = true;
    GameNextFloor();
}

void AutotestUpdate(void)
{
    static int mode = -1;
    if (mode < 0)
    {
        const char *env = getenv("KM_AUTOTEST");
        mode = env ? (strcmp(env, "soak") == 0 ? 2 : (strcmp(env, "balance") == 0 ? 3 : 1)) : 0;
        if (mode) { G.bot = true; SetMasterVolume(0.0f); }
        gSoak = (mode == 2);
    }
    if (!mode) return;
    gFrame++;

    if (mode == 3)
    {
        gGod = false;
        if (gFrame == 5) GameStartRun();
        if (gFrame > 10) { BotThink(); BalanceStep(); }
        return;
    }
    if (gSoak)
    {
        if (gFrame == 5) GameStartRun();
        if (gFrame > 10) SoakStep();
        return;
    }

    BotThink();
    switch (gFrame)
    {
        case 60:  Shot("01_title"); break;
        case 85:  G.state = ST_DIFFICULTY; G.stateT = 0; G.menuSel = 2; break;
        case 88:  Shot("01a_difficulty"); break;
        case 91:  G.state = ST_WEAPONSELECT; G.stateT = 0; G.menuSel = 1; break;
        case 130: Shot("01b_weapons"); break;
        case 131: GameStartRun(); break;
        case 200: Shot("02_floor1_start"); break;
        case 210: G.botMap = true; break;
        case 215: Shot("03_map"); G.botMap = false; break;
        case 220: TeleportToRoom(G.world.eliteRoom, 2); break;
        case 330: Shot("04_combat"); break;
        case 340: G.player.weapon = W_SPEAR; break;
        case 372: Shot("04b_spear"); break;
        case 380: G.player.weapon = W_AXE; break;
        case 412: Shot("04c_axe"); break;
        case 420: G.player.weapon = W_HAMMER; break;
        case 452: Shot("04d_hammer"); break;
        case 460: G.player.weapon = W_BOW; break;
        case 490: Shot("04e_bow"); break;
        case 500: G.player.weapon = W_DAGGERS; break;
        case 520: Shot("05_combat_later"); break;
        case 700: G.pendingLevelUps = 1; break;
        case 760: Shot("06_levelup"); break;
        case 761:
            if (G.state == ST_LEVELUP) { PlayerApplyUpgrade((UpgradeId)G.choices[0]); G.pendingLevelUps = 0; G.state = ST_PLAYING; }
            break;
        case 780: G.floor = 2; G.player.keys = 1; GameNextFloor(); break;
        case 900: Shot("07_floor3"); break;
        case 905: TeleportToRoom(G.world.shopRoom, 1); G.player.gold = 80; G.player.shield = 2; break;
        case 960: Shot("08_shop"); break;
        case 980: G.floor = 6; GameNextFloor(); break;
        case 1100: Shot("09_floor7"); break;
        case 1110: G.floor = 4; GameNextFloor(); break;
        case 1230: TeleportToRoom(G.world.bossRoom, 5); break;
        case 1330: Shot("10_boss_intro"); break;
        case 1600: Shot("11_boss_fight"); break;
        case 1900: Shot("12_boss_fight2"); break;
        case 1950: G.state = ST_PAUSED; break;
        case 1960: Shot("13_pause"); break;
        case 1961: G.state = ST_PLAYING; break;
        case 1970: gGod = false; G.player.phoenix = false; G.player.invuln = 0; PlayerDamage(99, G.player.pos); break;
        case 2140: Shot("14_gameover"); break;
        case 2150: G.state = ST_SCORES; break;
        case 2160: Shot("15_scores"); break;
        case 2170: G.quit = true; break;
    }
}
