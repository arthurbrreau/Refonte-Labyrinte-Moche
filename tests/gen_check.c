// =============================================================================
//  tests/gen_check.c : vérifie la génération procédurale sur de nombreuses
//  graines et étages (connectivité, escalier, clé, salles secrètes...).
//  Lancer : make test
// =============================================================================
#include "game.h"
#include <stdio.h>
#include <string.h>

static unsigned char seen[MAP_H][MAP_W];
static int queue[MAP_W * MAP_H];

static void Flood(World *w, int sx, int sy, bool crackedPassable)
{
    memset(seen, 0, sizeof(seen));
    int head = 0, tail = 0;
    seen[sy][sx] = 1;
    queue[tail++] = sy * MAP_W + sx;
    const int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
    while (head < tail)
    {
        int c = queue[head++], cx = c % MAP_W, cy = c / MAP_W;
        for (int k = 0; k < 4; k++)
        {
            int nx = cx + DX[k], ny = cy + DY[k];
            if (nx < 0 || ny < 0 || nx >= MAP_W || ny >= MAP_H || seen[ny][nx]) continue;
            int t = w->tiles[ny][nx];
            if (t == T_WALL || t == T_DOOR) continue;
            if (t == T_CRACKED && !crackedPassable) continue;
            seen[ny][nx] = 1;
            queue[tail++] = ny * MAP_W + nx;
        }
    }
}

static bool RoomReached(World *w, Room *r)
{
    for (int y = r->y; y < r->y + r->h; y++)
        for (int x = r->x; x < r->x + r->w; x++)
            if (seen[y][x]) return true;
    (void)w;
    return false;
}

int main(void)
{
    SetTraceLogLevel(LOG_WARNING);
    int fails = 0, floors = 0, secrets = 0, noLock = 0, rooms = 0;
    for (int seed = 1; seed <= 400; seed++)
    {
        for (int floor = 1; floor <= 10; floor++)
        {
            SetRandomSeed((unsigned)(seed * 1000 + floor));
            G.floor = floor;
            World *w = &G.world;
            WorldGenerate(w, floor);
            floors++;
            bool boss = floor % BOSS_EVERY == 0;
            Room *rs = &w->rooms[w->startRoom];
            int sx = rs->x + rs->w / 2, sy = rs->y + rs->h / 2;
            if (w->tiles[sy][sx] != T_FLOOR) { printf("seed %d floor %d : depart pas sur du sol\n", seed, floor); fails++; }
            Flood(w, sx, sy, false);
            for (int i = 0; i < w->roomCount; i++)
            {
                Room *r = &w->rooms[i];
                rooms++;
                if (r->noLock) noLock++;
                if (r->type == ROOM_SECRET) { secrets++; continue; }
                if (!RoomReached(w, r)) { printf("seed %d floor %d : salle %d (type %d) inaccessible\n", seed, floor, i, r->type); fails++; }
            }
            if (!boss)
            {
                if (w->tiles[w->stairsY][w->stairsX] != T_STAIRS) { printf("seed %d floor %d : pas d'escalier\n", seed, floor); fails++; }
                else if (!seen[w->stairsY][w->stairsX]) { printf("seed %d floor %d : escalier inaccessible\n", seed, floor); fails++; }
                if (w->eliteRoom < 0 || w->eliteRoom == w->stairsRoom || w->eliteRoom == w->startRoom)
                { printf("seed %d floor %d : salle elite invalide\n", seed, floor); fails++; }
            }
            else if (w->bossRoom < 0) { printf("seed %d floor %d : pas d'arene\n", seed, floor); fails++; }
            Flood(w, sx, sy, true);
            for (int i = 0; i < w->roomCount; i++)
                if (w->rooms[i].type == ROOM_SECRET && !RoomReached(w, &w->rooms[i]))
                { printf("seed %d floor %d : salle secrete isolee\n", seed, floor); fails++; }
            if (w->torchCount == 0) { printf("seed %d floor %d : aucune torche\n", seed, floor); fails++; }
        }
    }
    printf("%d etages generes, %d salles (%d secretes, %d sans grille), %d erreurs\n", floors, rooms, secrets, noLock, fails);
    return fails ? 1 : 0;
}
