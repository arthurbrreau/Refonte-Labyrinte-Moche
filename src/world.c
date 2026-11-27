// =============================================================================
//  world.c : génération procédurale des étages, collisions, champ de vision,
//            lumière dynamique, pathfinding (champ de flux) et rendu du décor.
// =============================================================================
#include "game.h"
#include "rlgl.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

#define WLD (&G.world)

// ----------------------------------------------------------------------------
// Accès aux tuiles
// ----------------------------------------------------------------------------
bool TileIsSolid(int t)
{
    return t == T_WALL || t == T_DOOR || t == T_CRACKED || t == T_CRATE || t == T_POT;
}

bool TileBlocksSight(int t)
{
    return t == T_WALL || t == T_DOOR || t == T_CRACKED;
}

static bool InBounds(int tx, int ty) { return tx >= 0 && ty >= 0 && tx < MAP_W && ty < MAP_H; }

int WorldTile(int tx, int ty)
{
    if (!InBounds(tx, ty)) return T_WALL;
    return WLD->tiles[ty][tx];
}

void WorldSetTile(int tx, int ty, int t)
{
    if (!InBounds(tx, ty)) return;
    WLD->tiles[ty][tx] = (unsigned char)t;
    G.fovDirty = true;
}

bool WorldSolidAt(int tx, int ty) { return TileIsSolid(WorldTile(tx, ty)); }

bool WorldSpikesUp(int tx, int ty)
{
    float ph = fmodf(G.time + (tx + ty) * 0.12f, 2.6f);
    return ph > 1.8f;
}

static bool WorldSpikesWarn(int tx, int ty)
{
    float ph = fmodf(G.time + (tx + ty) * 0.12f, 2.6f);
    return ph > 1.45f && ph <= 1.8f;
}

bool WorldIsLava(void) { return WLD->biome == BIOME_HELL; }

const char *BiomeName(Biome b)
{
    switch (b)
    {
        case BIOME_CRYPT:  return "Cryptes oubliees";
        case BIOME_DESERT: return "Sables engloutis";
        case BIOME_ABYSS:  return "Abysses inondes";
        case BIOME_HELL:   return "Antre du Roi Squelette";
        default:           return "???";
    }
}

Color BiomeAmbient(Biome b)
{
    switch (b)
    {
        case BIOME_CRYPT:  return (Color){ 6, 5, 14, 255 };
        case BIOME_DESERT: return (Color){ 14, 9, 4, 255 };
        case BIOME_ABYSS:  return (Color){ 2, 8, 16, 255 };
        case BIOME_HELL:   return (Color){ 16, 3, 3, 255 };
        default:           return BLACK;
    }
}

static Color BiomeWallTint(Biome b)
{
    switch (b)
    {
        case BIOME_DESERT: return (Color){ 232, 196, 146, 255 };
        case BIOME_ABYSS:  return (Color){ 150, 182, 212, 255 };
        case BIOME_HELL:   return (Color){ 214, 118, 104, 255 };
        default:           return (Color){ 220, 220, 235, 255 };
    }
}

static Color BiomeWallTop(Biome b)
{
    switch (b)
    {
        case BIOME_DESERT: return (Color){ 84, 62, 40, 255 };
        case BIOME_ABYSS:  return (Color){ 22, 32, 46, 255 };
        case BIOME_HELL:   return (Color){ 46, 18, 18, 255 };
        default:           return (Color){ 32, 30, 44, 255 };
    }
}

// ----------------------------------------------------------------------------
// Collisions (AABB contre la grille, axes séparés => glissement le long des murs)
// ----------------------------------------------------------------------------
static bool BoxHitsSolid(float x, float y, float r)
{
    int x0 = ToTile(x - r), x1 = ToTile(x + r - 0.01f);
    int y0 = ToTile(y - r), y1 = ToTile(y + r - 0.01f);
    for (int ty = y0; ty <= y1; ty++)
        for (int tx = x0; tx <= x1; tx++)
            if (WorldSolidAt(tx, ty)) return true;
    return false;
}

bool WorldMove(Vector2 *pos, float r, Vector2 d, bool flying)
{
    (void)flying;
    bool hit = false;
    float maxd = fmaxf(fabsf(d.x), fabsf(d.y));
    int steps = (int)ceilf(maxd / (r * 0.8f));
    if (steps < 1) steps = 1;
    if (steps > 16) steps = 16;
    Vector2 s = { d.x / steps, d.y / steps };

    for (int i = 0; i < steps; i++)
    {
        if (s.x != 0)
        {
            float nx = pos->x + s.x;
            if (!BoxHitsSolid(nx, pos->y, r)) pos->x = nx;
            else
            {
                hit = true;
                float snapped = (s.x > 0) ? ToTile(nx + r) * TILE - r - 0.02f : (ToTile(nx - r) + 1) * TILE + r + 0.02f;
                if ((s.x > 0 && snapped > pos->x) || (s.x < 0 && snapped < pos->x))
                    if (!BoxHitsSolid(snapped, pos->y, r)) pos->x = snapped;
            }
        }
        if (s.y != 0)
        {
            float ny = pos->y + s.y;
            if (!BoxHitsSolid(pos->x, ny, r)) pos->y = ny;
            else
            {
                hit = true;
                float snapped = (s.y > 0) ? ToTile(ny + r) * TILE - r - 0.02f : (ToTile(ny - r) + 1) * TILE + r + 0.02f;
                if ((s.y > 0 && snapped > pos->y) || (s.y < 0 && snapped < pos->y))
                    if (!BoxHitsSolid(pos->x, snapped, r)) pos->y = snapped;
            }
        }
    }
    return hit;
}

bool WorldLOS(Vector2 a, Vector2 b)
{
    float d = Vector2Distance(a, b);
    int n = (int)(d / 8.0f) + 1;
    for (int i = 1; i < n; i++)
    {
        Vector2 p = Vector2Lerp(a, b, (float)i / n);
        if (TileBlocksSight(WorldTile(ToTile(p.x), ToTile(p.y)))) return false;
    }
    return true;
}

int WorldRoomAt(Vector2 p)
{
    int tx = ToTile(p.x), ty = ToTile(p.y);
    if (!InBounds(tx, ty)) return -1;
    return WLD->roomId[ty][tx];
}

bool WorldInsideRoom(int roomId, Vector2 p, float margin)
{
    if (roomId < 0 || roomId >= WLD->roomCount) return false;
    Room *r = &WLD->rooms[roomId];
    return p.x >= r->x * TILE + margin && p.x <= (r->x + r->w) * TILE - margin &&
           p.y >= r->y * TILE + margin && p.y <= (r->y + r->h) * TILE - margin;
}

Vector2 WorldRandomFloorInRoom(int roomId, int margin)
{
    Room *r = &WLD->rooms[roomId];
    for (int i = 0; i < 80; i++)
    {
        int tx = RandI(r->x + margin, r->x + r->w - 1 - margin);
        int ty = RandI(r->y + margin, r->y + r->h - 1 - margin);
        if (WorldTile(tx, ty) == T_FLOOR) return TileCenter(tx, ty);
    }
    return TileCenter(r->x + r->w / 2, r->y + r->h / 2);
}

void WorldLockRoom(int roomId)
{
    Room *r = &WLD->rooms[roomId];
    if (r->noLock) return;
    for (int i = 0; i < r->doorCount; i++)
        if (WorldTile(r->doors[i][0], r->doors[i][1]) == T_FLOOR)
            WorldSetTile(r->doors[i][0], r->doors[i][1], T_DOOR);
    r->locked = true;
}

void WorldUnlockRoom(int roomId)
{
    Room *r = &WLD->rooms[roomId];
    for (int i = 0; i < r->doorCount; i++)
        if (WorldTile(r->doors[i][0], r->doors[i][1]) == T_DOOR)
            WorldSetTile(r->doors[i][0], r->doors[i][1], T_FLOOR);
    r->locked = false;
}

// ----------------------------------------------------------------------------
// Génération
// ----------------------------------------------------------------------------
static bool AreaIsWall(World *w, int x, int y, int rw, int rh)
{
    if (x < 1 || y < 2 || x + rw > MAP_W - 1 || y + rh > MAP_H - 1) return false;
    for (int ty = y; ty < y + rh; ty++)
        for (int tx = x; tx < x + rw; tx++)
            if (w->tiles[ty][tx] != T_WALL) return false;
    return true;
}

static int AddRoom(World *w, int x, int y, int rw, int rh, RoomType type)
{
    if (w->roomCount >= MAX_ROOMS) return -1;
    int id = w->roomCount++;
    Room *r = &w->rooms[id];
    memset(r, 0, sizeof(*r));
    r->x = x; r->y = y; r->w = rw; r->h = rh; r->type = type;
    for (int ty = y; ty < y + rh; ty++)
        for (int tx = x; tx < x + rw; tx++)
        {
            w->tiles[ty][tx] = T_FLOOR;
            w->roomId[ty][tx] = (short)id;
        }
    return id;
}

static void CarveTile(World *w, int tx, int ty)
{
    if (tx < 1 || ty < 2 || tx >= MAP_W - 1 || ty >= MAP_H - 1) return;
    if (w->tiles[ty][tx] == T_WALL) w->tiles[ty][tx] = T_FLOOR;
}

static void CarveCorridor(World *w, int x0, int y0, int x1, int y1, bool wide)
{
    bool horizFirst = Chance(0.5f);
    int x = x0, y = y0;
    if (horizFirst)
    {
        while (x != x1) { CarveTile(w, x, y); if (wide) CarveTile(w, x, y + 1); x += (x1 > x) ? 1 : -1; }
        while (y != y1) { CarveTile(w, x, y); if (wide) CarveTile(w, x + 1, y); y += (y1 > y) ? 1 : -1; }
    }
    else
    {
        while (y != y1) { CarveTile(w, x, y); if (wide) CarveTile(w, x + 1, y); y += (y1 > y) ? 1 : -1; }
        while (x != x1) { CarveTile(w, x, y); if (wide) CarveTile(w, x, y + 1); x += (x1 > x) ? 1 : -1; }
    }
    CarveTile(w, x1, y1);
}

static Vector2 RoomCenterT(Room *r) { return (Vector2){ r->x + r->w / 2.0f, r->y + r->h / 2.0f }; }

static void ConnectRooms(World *w, float extraChance)
{
    bool inTree[MAX_ROOMS] = { 0 };
    inTree[0] = true;
    for (int k = 1; k < w->roomCount; k++)
    {
        int ba = -1, bb = -1;
        float best = 1e9f;
        for (int a = 0; a < w->roomCount; a++)
        {
            if (!inTree[a]) continue;
            for (int b = 0; b < w->roomCount; b++)
            {
                if (inTree[b]) continue;
                float d = Vector2Distance(RoomCenterT(&w->rooms[a]), RoomCenterT(&w->rooms[b]));
                if (d < best) { best = d; ba = a; bb = b; }
            }
        }
        if (bb < 0) break;
        inTree[bb] = true;
        Room *ra = &w->rooms[ba], *rb = &w->rooms[bb];
        CarveCorridor(w, ra->x + ra->w / 2, ra->y + ra->h / 2, rb->x + rb->w / 2, rb->y + rb->h / 2, Chance(0.3f));
    }
    // boucles supplémentaires (évite un donjon trop linéaire)
    for (int a = 0; a < w->roomCount; a++)
    {
        if (!Chance(extraChance)) continue;
        int best = -1; float bd = 1e9f;
        for (int b = 0; b < w->roomCount; b++)
        {
            if (b == a) continue;
            float d = Vector2Distance(RoomCenterT(&w->rooms[a]), RoomCenterT(&w->rooms[b]));
            if (d < bd && d > 4) { bd = d; best = b; }
        }
        if (best >= 0 && bd < 40)
        {
            Room *ra = &w->rooms[a], *rb = &w->rooms[best];
            CarveCorridor(w, ra->x + ra->w / 2, ra->y + ra->h / 2, rb->x + rb->w / 2, rb->y + rb->h / 2, false);
        }
    }
}

// BFS sur les tuiles praticables depuis (sx,sy) ; dist en tuiles (0xFFFF = inatteignable)
static unsigned short gTmpDist[MAP_H][MAP_W];
static int gQueue[MAP_W * MAP_H];

static void BFS(World *w, int sx, int sy, unsigned short dist[MAP_H][MAP_W], bool solidCheck)
{
    for (int y = 0; y < MAP_H; y++) for (int x = 0; x < MAP_W; x++) dist[y][x] = 0xFFFF;
    if (!InBounds(sx, sy)) return;
    int head = 0, tail = 0;
    dist[sy][sx] = 0;
    gQueue[tail++] = sy * MAP_W + sx;
    static const int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
    while (head < tail)
    {
        int c = gQueue[head++];
        int cx = c % MAP_W, cy = c / MAP_W;
        for (int i = 0; i < 4; i++)
        {
            int nx = cx + DX[i], ny = cy + DY[i];
            if (!InBounds(nx, ny) || dist[ny][nx] != 0xFFFF) continue;
            int t = w->tiles[ny][nx];
            if (solidCheck ? TileIsSolid(t) : (t == T_WALL)) continue;
            dist[ny][nx] = dist[cy][cx] + 1;
            gQueue[tail++] = ny * MAP_W + nx;
        }
    }
}

static bool IsNearDoor(World *w, int tx, int ty)
{
    static const int DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    for (int i = 0; i < 8; i++)
    {
        int nx = tx + DX[i], ny = ty + DY[i];
        if (!InBounds(nx, ny)) continue;
        if (w->tiles[ny][nx] != T_WALL && w->roomId[ny][nx] < 0) return true;
    }
    return false;
}

static void ComputeDoors(World *w)
{
    for (int i = 0; i < w->roomCount; i++)
    {
        Room *r = &w->rooms[i];
        r->doorCount = 0;
        r->noLock = false;
        for (int tx = r->x; tx < r->x + r->w; tx++)
        {
            int ys[2] = { r->y - 1, r->y + r->h };
            for (int k = 0; k < 2; k++)
                if (w->tiles[ys[k]][tx] == T_FLOOR)
                {
                    if (r->doorCount < MAX_DOORS) { r->doors[r->doorCount][0] = tx; r->doors[r->doorCount][1] = ys[k]; r->doorCount++; }
                    else r->noLock = true;
                }
        }
        for (int ty = r->y; ty < r->y + r->h; ty++)
        {
            int xs[2] = { r->x - 1, r->x + r->w };
            for (int k = 0; k < 2; k++)
                if (w->tiles[ty][xs[k]] == T_FLOOR)
                {
                    if (r->doorCount < MAX_DOORS) { r->doors[r->doorCount][0] = xs[k]; r->doors[r->doorCount][1] = ty; r->doorCount++; }
                    else r->noLock = true;
                }
        }
    }
}

// Salle secrète reliée par un mur fissuré
static void TrySecretRoom(World *w)
{
    for (int attempt = 0; attempt < 60; attempt++)
    {
        int ri = RandI(0, w->roomCount - 1);
        Room *r = &w->rooms[ri];
        if (r->type == ROOM_BOSS || r->type == ROOM_SHOP) continue;
        int sw = RandI(5, 7), sh = RandI(4, 6), gap = RandI(2, 4);
        int dir = RandI(0, 3);
        int sx, sy;
        if (dir == 0)      { sx = r->x + r->w + 1 + gap; sy = r->y + r->h / 2 - sh / 2; }
        else if (dir == 1) { sx = r->x - gap - 1 - sw;   sy = r->y + r->h / 2 - sh / 2; }
        else if (dir == 2) { sx = r->x + r->w / 2 - sw / 2; sy = r->y + r->h + 1 + gap; }
        else               { sx = r->x + r->w / 2 - sw / 2; sy = r->y - gap - 1 - sh; }

        if (!AreaIsWall(w, sx - 2, sy - 2, sw + 4, sh + 4)) continue;

        // couloir droit : vérifie qu'il ne touche rien
        bool ok = true;
        int cx[16], cy[16], cn = 0;
        if (dir <= 1)
        {
            int y = r->y + r->h / 2;
            int xa = (dir == 0) ? r->x + r->w : sx + sw;
            int xb = (dir == 0) ? sx - 1 : r->x - 1;
            for (int x = xa; x <= xb && cn < 16; x++) { cx[cn] = x; cy[cn] = y; cn++; }
            for (int i = 0; i < cn && ok; i++)
                if (w->tiles[cy[i]][cx[i]] != T_WALL || w->tiles[cy[i] - 1][cx[i]] != T_WALL || w->tiles[cy[i] + 1][cx[i]] != T_WALL) ok = false;
        }
        else
        {
            int x = r->x + r->w / 2;
            int ya = (dir == 2) ? r->y + r->h : sy + sh;
            int yb = (dir == 2) ? sy - 1 : r->y - 1;
            for (int y = ya; y <= yb && cn < 16; y++) { cx[cn] = x; cy[cn] = y; cn++; }
            for (int i = 0; i < cn && ok; i++)
                if (w->tiles[cy[i]][cx[i]] != T_WALL || w->tiles[cy[i]][cx[i] - 1] != T_WALL || w->tiles[cy[i]][cx[i] + 1] != T_WALL) ok = false;
        }
        if (!ok || cn < 2) continue;

        AddRoom(w, sx, sy, sw, sh, ROOM_SECRET);
        for (int i = 0; i < cn; i++) w->tiles[cy[i]][cx[i]] = T_FLOOR;
        // la tuile collée à la salle d'origine devient un mur fissuré
        int crackIdx = (dir == 0 || dir == 2) ? 0 : cn - 1;
        w->tiles[cy[crackIdx]][cx[crackIdx]] = T_CRACKED;
        return;
    }
}

static void PlacePillars(World *w, Room *r, bool force)
{
    if (r->w < 10 || r->h < 8) return;
    if (!force && !Chance(0.5f)) return;
    int ox = (r->w >= 16) ? 4 : 2, oy = (r->h >= 12) ? 3 : 2;
    int px[4] = { r->x + ox, r->x + r->w - ox - 2, r->x + ox, r->x + r->w - ox - 2 };
    int py[4] = { r->y + oy, r->y + oy, r->y + r->h - oy - 2, r->y + r->h - oy - 2 };
    for (int i = 0; i < 4; i++)
        for (int dy = 0; dy < 2; dy++)
            for (int dx = 0; dx < 2; dx++)
                if (w->tiles[py[i] + dy][px[i] + dx] == T_FLOOR) w->tiles[py[i] + dy][px[i] + dx] = T_WALL;
}

static void PlaceWater(World *w, Room *r)
{
    float ch = 0.2f;
    if (w->biome == BIOME_ABYSS) ch = 0.65f;
    else if (w->biome == BIOME_DESERT) ch = 0.1f;
    else if (w->biome == BIOME_HELL) ch = 0.35f;
    if (!Chance(ch)) return;
    int blobs = RandI(1, 2);
    for (int b = 0; b < blobs; b++)
    {
        float cx = RandF(r->x + 1, r->x + r->w - 2), cy = RandF(r->y + 1, r->y + r->h - 2);
        float rx = RandF(1.5f, 3.5f), ry = RandF(1.2f, 2.8f);
        for (int ty = r->y + 1; ty < r->y + r->h - 1; ty++)
            for (int tx = r->x + 1; tx < r->x + r->w - 1; tx++)
            {
                float dx = (tx + 0.5f - cx) / rx, dy = (ty + 0.5f - cy) / ry;
                if (dx * dx + dy * dy < 1.0f && w->tiles[ty][tx] == T_FLOOR && !IsNearDoor(w, tx, ty))
                    w->tiles[ty][tx] = T_WATER;
            }
    }
}

static void PlaceSpikes(World *w, Room *r)
{
    float ch = (w->biome == BIOME_HELL) ? 0.5f : 0.3f;
    if (!Chance(ch)) return;
    int pattern = RandI(0, 2);
    if (pattern == 0)       // ligne horizontale
    {
        int ty = r->y + r->h / 2;
        for (int tx = r->x + 1; tx < r->x + r->w - 1; tx++)
            if (w->tiles[ty][tx] == T_FLOOR && !IsNearDoor(w, tx, ty) && (tx % 4 != 0)) w->tiles[ty][tx] = T_SPIKES;
    }
    else if (pattern == 1)  // colonne
    {
        int tx = r->x + r->w / 2;
        for (int ty = r->y + 1; ty < r->y + r->h - 1; ty++)
            if (w->tiles[ty][tx] == T_FLOOR && !IsNearDoor(w, tx, ty) && (ty % 3 != 0)) w->tiles[ty][tx] = T_SPIKES;
    }
    else                    // damier
    {
        int cx = r->x + RandI(1, r->w - 4), cy = r->y + RandI(1, r->h - 4);
        for (int ty = cy; ty < cy + 3; ty++)
            for (int tx = cx; tx < cx + 3; tx++)
                if (((tx + ty) % 2 == 0) && w->tiles[ty][tx] == T_FLOOR && !IsNearDoor(w, tx, ty)) w->tiles[ty][tx] = T_SPIKES;
    }
}

static void PlaceBreakables(World *w, Room *r, int count)
{
    for (int i = 0, tries = 0; i < count && tries < 60; tries++)
    {
        int side = RandI(0, 3), tx, ty;
        if (side == 0)      { tx = RandI(r->x, r->x + r->w - 1); ty = r->y; }
        else if (side == 1) { tx = RandI(r->x, r->x + r->w - 1); ty = r->y + r->h - 1; }
        else if (side == 2) { tx = r->x; ty = RandI(r->y, r->y + r->h - 1); }
        else                { tx = r->x + r->w - 1; ty = RandI(r->y, r->y + r->h - 1); }
        if (w->tiles[ty][tx] != T_FLOOR || IsNearDoor(w, tx, ty)) continue;
        w->tiles[ty][tx] = Chance(0.5f) ? T_CRATE : T_POT;
        i++;
    }
}

static void PlaceTorches(World *w)
{
    w->torchCount = 0;
    for (int i = 0; i < w->roomCount; i++)
    {
        Room *r = &w->rooms[i];
        if (r->type == ROOM_SECRET) continue;
        int step = (r->type == ROOM_BOSS) ? 4 : 4;
        for (int tx = r->x + 1 + RandI(0, 1); tx < r->x + r->w - 1; tx += step)
        {
            int ty = r->y - 1;
            if (w->tiles[ty][tx] == T_WALL && w->tiles[ty + 1][tx] != T_WALL && w->torchCount < MAX_TORCHES)
            {
                w->torches[w->torchCount][0] = tx;
                w->torches[w->torchCount][1] = ty;
                w->torchCount++;
            }
        }
    }
}

static void ComputeStaticLight(World *w)
{
    memset(w->staticLight, 0, sizeof(w->staticLight));
    const int R = 7;
    for (int i = 0; i < w->torchCount; i++)
    {
        int sx = w->torches[i][0], sy = w->torches[i][1] + 1;
        // BFS local limité : la lumière contourne les murs mais ne les traverse pas
        static unsigned char seen[MAP_H][MAP_W];
        memset(seen, 0, sizeof(seen));
        int head = 0, tail = 0;
        gQueue[tail++] = sy * MAP_W + sx;
        seen[sy][sx] = 1;
        while (head < tail)
        {
            int c = gQueue[head++];
            int cx = c % MAP_W, cy = c / MAP_W;
            float d = sqrtf((float)((cx - sx) * (cx - sx) + (cy - sy) * (cy - sy)));
            float l = 1.0f - d / R;
            if (l <= 0) continue;
            l = l * l * 0.95f + 0.05f;
            if (l > w->staticLight[cy][cx]) w->staticLight[cy][cx] = l;
            static const int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
            for (int k = 0; k < 4; k++)
            {
                int nx = cx + DX[k], ny = cy + DY[k];
                if (!InBounds(nx, ny) || seen[ny][nx]) continue;
                seen[ny][nx] = 1;
                if (TileBlocksSight(w->tiles[ny][nx]))
                {
                    float dd = sqrtf((float)((nx - sx) * (nx - sx) + (ny - sy) * (ny - sy)));
                    float wl = 1.0f - dd / R;
                    if (wl > 0) { wl = wl * wl; if (wl > w->staticLight[ny][nx]) w->staticLight[ny][nx] = wl; }
                    continue;
                }
                gQueue[tail++] = ny * MAP_W + nx;
            }
        }
        if (w->staticLight[sy - 1][sx] < 0.9f) w->staticLight[sy - 1][sx] = 0.9f;
    }
    // la lave éclaire
    if (w->biome == BIOME_HELL)
        for (int y = 1; y < MAP_H - 1; y++)
            for (int x = 1; x < MAP_W - 1; x++)
                if (w->tiles[y][x] == T_WATER)
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++)
                        {
                            float l = (dx == 0 && dy == 0) ? 0.75f : 0.45f;
                            if (w->staticLight[y + dy][x + dx] < l) w->staticLight[y + dy][x + dx] = l;
                        }
}

static void AssignRoomTypes(World *w)
{
    int start = RandI(0, w->roomCount - 1);
    Room *rs = &w->rooms[start];
    BFS(w, rs->x + rs->w / 2, rs->y + rs->h / 2, gTmpDist, false);
    int dist[MAX_ROOMS];
    for (int i = 0; i < w->roomCount; i++)
    {
        Room *r = &w->rooms[i];
        dist[i] = gTmpDist[r->y + r->h / 2][r->x + r->w / 2];
        r->type = ROOM_COMBAT;
    }
    rs->type = ROOM_START;
    w->startRoom = start;

    int stairs = -1, best = -1;
    for (int i = 0; i < w->roomCount; i++)
        if (i != start && dist[i] != 0xFFFF && dist[i] > best) { best = dist[i]; stairs = i; }
    w->stairsRoom = stairs;
    w->rooms[stairs].type = ROOM_STAIRS;

    // salle élite : loin du départ, mais pas l'escalier
    int elite = -1; best = -1;
    for (int i = 0; i < w->roomCount; i++)
    {
        if (i == start || i == stairs) continue;
        float dStairs = Vector2Distance(RoomCenterT(&w->rooms[i]), RoomCenterT(&w->rooms[stairs]));
        int score = dist[i] + (int)(dStairs * 0.5f);
        if (score > best) { best = score; elite = i; }
    }
    w->eliteRoom = elite;
    w->rooms[elite].type = ROOM_ELITE;

    // boutique et trésor(s) parmi les salles restantes
    int free[MAX_ROOMS], nf = 0;
    for (int i = 0; i < w->roomCount; i++) if (w->rooms[i].type == ROOM_COMBAT) free[nf++] = i;
    for (int i = nf - 1; i > 0; i--) { int j = RandI(0, i); int t = free[i]; free[i] = free[j]; free[j] = t; }
    int k = 0;
    w->shopRoom = -1;
    if (k < nf) { w->shopRoom = free[k]; w->rooms[free[k++]].type = ROOM_SHOP; }
    if (k < nf) w->rooms[free[k++]].type = ROOM_TREASURE;
    if (w->roomCount >= 16 && k < nf && Chance(0.5f)) w->rooms[free[k++]].type = ROOM_TREASURE;
}

static void Decorate(World *w)
{
    for (int i = 0; i < w->roomCount; i++)
    {
        Room *r = &w->rooms[i];
        switch (r->type)
        {
            case ROOM_COMBAT:
                PlacePillars(w, r, false);
                PlaceWater(w, r);
                PlaceSpikes(w, r);
                PlaceBreakables(w, r, RandI(0, 4));
                break;
            case ROOM_ELITE:
            case ROOM_STAIRS:
                PlacePillars(w, r, false);
                PlaceBreakables(w, r, RandI(0, 2));
                break;
            case ROOM_BOSS:
                PlacePillars(w, r, true);
                // bassins de lave dans les coins de l'arène
                for (int c = 0; c < 4; c++)
                {
                    int cx = (c % 2 == 0) ? r->x + 1 : r->x + r->w - 4;
                    int cy = (c < 2) ? r->y + 1 : r->y + r->h - 3;
                    for (int ty = cy; ty < cy + 2; ty++)
                        for (int tx = cx; tx < cx + 3; tx++)
                            if (w->tiles[ty][tx] == T_FLOOR && !IsNearDoor(w, tx, ty)) w->tiles[ty][tx] = T_WATER;
                }
                break;
            case ROOM_TREASURE:
            case ROOM_SECRET:
                PlaceBreakables(w, r, RandI(2, 5));
                break;
            default:
                break;
        }
    }
    // portails de téléportation
    int portals = RandI(1, 2);
    for (int p = 0, tries = 0; p < portals && tries < 50; tries++)
    {
        int ri = RandI(0, w->roomCount - 1);
        if (w->rooms[ri].type != ROOM_COMBAT) continue;
        Vector2 c = WorldRandomFloorInRoom(ri, 1);
        int tx = ToTile(c.x), ty = ToTile(c.y);
        if (w->tiles[ty][tx] == T_FLOOR) { w->tiles[ty][tx] = T_PORTAL; p++; }
    }
}

// supprime les zones isolées (sécurité : tout doit être atteignable depuis le départ)
static void EnsureConnectivity(World *w)
{
    Room *rs = &w->rooms[w->startRoom];
    BFS(w, rs->x + rs->w / 2, rs->y + rs->h / 2, gTmpDist, false);
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
        {
            int t = w->tiles[y][x];
            if (t != T_WALL && t != T_CRACKED && gTmpDist[y][x] == 0xFFFF)
            {
                // tuile isolée : si elle appartient à une salle secrète on garde, sinon mur
                int rid = w->roomId[y][x];
                if (rid >= 0 && w->rooms[rid].type == ROOM_SECRET) continue;
                if (rid < 0) { w->tiles[y][x] = T_WALL; continue; }
                // case de salle isolée par un pilier/obstacle : on la libère
                w->tiles[y][x] = T_FLOOR;
            }
        }
}

void WorldGenerate(World *w, int floor)
{
    bool boss = (floor % BOSS_EVERY) == 0;
    Biome biome = boss ? BIOME_HELL : (Biome)(((floor - 1) / 2) % 3);
    memset(w, 0, sizeof(*w));
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
        {
            w->roomId[y][x] = -1;
            w->variant[y][x] = (unsigned char)RandI(0, 255);
        }
    w->biome = biome;
    w->bossRoom = -1;
    w->eliteRoom = -1;
    w->shopRoom = -1;

    if (boss)
    {
        int rw = 24, rh = 16;
        int bx = (MAP_W - rw) / 2, by = (MAP_H - rh) / 2;
        w->bossRoom = AddRoom(w, bx, by, rw, rh, ROOM_BOSS);
        int target = 7;
        for (int tries = 0; tries < 1500 && w->roomCount < target; tries++)
        {
            int rw2 = RandI(7, 11), rh2 = RandI(6, 8);
            int x = RandI(2, MAP_W - rw2 - 3), y = RandI(3, MAP_H - rh2 - 3);
            if (AreaIsWall(w, x - 2, y - 2, rw2 + 4, rh2 + 4)) AddRoom(w, x, y, rw2, rh2, ROOM_COMBAT);
        }
        ConnectRooms(w, 0.2f);
        // départ : la salle la plus éloignée de l'arène
        int start = 1; float bd = -1;
        for (int i = 1; i < w->roomCount; i++)
        {
            float d = Vector2Distance(RoomCenterT(&w->rooms[i]), RoomCenterT(&w->rooms[0]));
            if (d > bd) { bd = d; start = i; }
        }
        w->startRoom = start;
        w->rooms[start].type = ROOM_START;
        for (int i = 1; i < w->roomCount; i++)
            if (w->rooms[i].type == ROOM_COMBAT) { w->rooms[i].type = ROOM_SHOP; w->shopRoom = i; break; }
        for (int i = 1; i < w->roomCount; i++)
            if (w->rooms[i].type == ROOM_COMBAT) { w->rooms[i].type = ROOM_TREASURE; break; }
        w->stairsRoom = -1;
        w->stairsOpen = true;
        w->stairsX = w->stairsY = -1;
    }
    else
    {
        int target = 12 + (floor < 8 ? floor : 8);
        for (int tries = 0; tries < 3000 && w->roomCount < target; tries++)
        {
            int rw = RandI(7, 14), rh = RandI(6, 10);
            if (Chance(0.15f)) { rw = RandI(14, 18); rh = RandI(10, 13); }   // grandes salles
            int x = RandI(2, MAP_W - rw - 3), y = RandI(3, MAP_H - rh - 3);
            if (AreaIsWall(w, x - 2, y - 2, rw + 4, rh + 4)) AddRoom(w, x, y, rw, rh, ROOM_COMBAT);
        }
        ConnectRooms(w, 0.3f);
        AssignRoomTypes(w);
        Room *rs = &w->rooms[w->stairsRoom];
        w->stairsX = rs->x + rs->w / 2;
        w->stairsY = rs->y + rs->h / 2;
        w->stairsOpen = false;
    }

    TrySecretRoom(w);
    ComputeDoors(w);
    Decorate(w);
    if (!boss) w->tiles[w->stairsY][w->stairsX] = T_STAIRS;
    EnsureConnectivity(w);
    PlaceTorches(w);
    ComputeStaticLight(w);
}

// ----------------------------------------------------------------------------
// Champ de vision (raycasting de Bresenham) + exploration
// ----------------------------------------------------------------------------
static void CastRay(int x0, int y0, int x1, int y1, int R2)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, x = x0, y = y0;
    for (;;)
    {
        if (!InBounds(x, y)) return;
        int ddx = x - x0, ddy = y - y0;
        if (ddx * ddx + ddy * ddy > R2) return;
        WLD->visible[y][x] = 1;
        if (TileBlocksSight(WLD->tiles[y][x]) && !(x == x0 && y == y0)) return;
        if (x == x1 && y == y1) return;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x += sx; }
        if (e2 <= dx) { err += dx; y += sy; }
    }
}

void WorldComputeFOV(void)
{
    World *w = WLD;
    memset(w->visible, 0, sizeof(w->visible));
    int px = ToTile(G.player.pos.x), py = ToTile(G.player.pos.y);
    int R = (int)(G.player.vision + 6);
    if (R > 18) R = 18;
    int R2 = R * R + R;
    for (int i = -R; i <= R; i++)
    {
        CastRay(px, py, px + i, py - R, R2);
        CastRay(px, py, px + i, py + R, R2);
        CastRay(px, py, px - R, py + i, R2);
        CastRay(px, py, px + R, py + i, R2);
    }
    // corrige les artefacts : les murs voisins d'une case visible sont visibles
    for (int y = py - R; y <= py + R; y++)
        for (int x = px - R; x <= px + R; x++)
        {
            if (!InBounds(x, y) || !w->visible[y][x] || TileBlocksSight(w->tiles[y][x])) continue;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (InBounds(x + dx, y + dy) && TileBlocksSight(w->tiles[y + dy][x + dx]))
                        w->visible[y + dy][x + dx] = 2;
        }
    // exploration : ce qui est visible et éclairé est mémorisé
    float vis = G.player.vision + 0.5f;
    for (int y = py - R; y <= py + R; y++)
        for (int x = px - R; x <= px + R; x++)
        {
            if (!InBounds(x, y) || !w->visible[y][x]) continue;
            float d = sqrtf((float)((x - px) * (x - px) + (y - py) * (y - py)));
            if (d <= vis || w->staticLight[y][x] > 0.15f) w->explored[y][x] = 1;
        }
}

// ----------------------------------------------------------------------------
// Champ de flux : distance BFS de chaque case au joueur (IA des ennemis)
// ----------------------------------------------------------------------------
void WorldComputeFlow(void)
{
    BFS(WLD, ToTile(G.player.pos.x), ToTile(G.player.pos.y), WLD->flow, true);
}

Vector2 WorldFlowDir(Vector2 from)
{
    int tx = ToTile(from.x), ty = ToTile(from.y);
    if (!InBounds(tx, ty)) return (Vector2){ 0 };
    unsigned short cur = WLD->flow[ty][tx];
    if (cur == 0) return Vector2Normalize(Vector2Subtract(G.player.pos, from));
    int bx = tx, by = ty;
    unsigned short best = cur;
    static const int DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    for (int i = 0; i < 8; i++)
    {
        int nx = tx + DX[i], ny = ty + DY[i];
        if (!InBounds(nx, ny)) continue;
        if (i >= 4 && (WorldSolidAt(tx + DX[i], ty) || WorldSolidAt(tx, ty + DY[i]))) continue; // pas de coupe de coin
        unsigned short f = WLD->flow[ny][nx];
        if (f < best) { best = f; bx = nx; by = ny; }
    }
    if (bx == tx && by == ty) return (Vector2){ 0 };
    return Vector2Normalize(Vector2Subtract(TileCenter(bx, by), from));
}

// ----------------------------------------------------------------------------
// Lumière
// ----------------------------------------------------------------------------
static float SmoothStep(float a, float b, float x)
{
    float t = Clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

void WorldUpdateLight(float dt)
{
    World *w = WLD;
    Rectangle v = { G.cam.target.x - VIEW_W / 2.0f - 64, G.cam.target.y - VIEW_H / 2.0f - 64, VIEW_W + 128, VIEW_H + 128 };
    int x0 = (int)fmaxf(0, v.x / TILE), y0 = (int)fmaxf(0, v.y / TILE);
    int x1 = (int)fminf(MAP_W - 1, (v.x + v.width) / TILE), y1 = (int)fminf(MAP_H - 1, (v.y + v.height) / TILE);
    float flicker = 0.92f + 0.05f * sinf(G.time * 9.0f) + 0.03f * sinf(G.time * 23.0f);
    Vector2 pp = G.player.pos;
    float vision = G.player.vision;
    float k = fminf(1.0f, dt * 9.0f);

    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
        {
            float target;
            if (w->fullbright) target = 0.8f;
            else if (w->visible[y][x])
            {
                float d = Vector2Distance(TileCenter(x, y), pp) / TILE;
                float pl = 1.0f - SmoothStep(vision * 0.35f, vision, d);
                float sl = w->staticLight[y][x] * flicker;
                target = fmaxf(pl, sl);
                target = fmaxf(target, 0.10f);
            }
            else if (w->explored[y][x]) target = 0.06f;
            else target = 0.0f;
            w->light[y][x] += (target - w->light[y][x]) * k;
        }

    // braises des torches visibles
    for (int i = 0; i < w->torchCount; i++)
    {
        int tx = w->torches[i][0], ty = w->torches[i][1];
        if (!w->visible[ty][tx] || tx < x0 || tx > x1 || ty < y0 || ty > y1) continue;
        if (Chance(dt * 3.0f))
        {
            Vector2 p = { tx * TILE + 16 + RandF(-3, 3), ty * TILE + 12 };
            Particle *pa = FxSpawnEx(p, (Vector2){ RandF(-8, 8), RandF(-30, -15) }, RandF(0.5f, 1.0f), RandF(1, 2), (Color){ 255, 180, 60, 255 }, FX_SQUARE, 0.5f, -10);
            if (pa) pa->additive = true;
        }
    }
}

float WorldLightAt(Vector2 p)
{
    int tx = ToTile(p.x), ty = ToTile(p.y);
    if (!InBounds(tx, ty)) return 0;
    return WLD->light[ty][tx];
}

bool WorldVisibleAt(Vector2 p)
{
    int tx = ToTile(p.x), ty = ToTile(p.y);
    if (!InBounds(tx, ty)) return false;
    if (WLD->fullbright) return true;
    return WLD->visible[ty][tx] && WLD->light[ty][tx] > 0.16f;
}

// ----------------------------------------------------------------------------
// Rendu des tuiles
// ----------------------------------------------------------------------------
static void DrawFloorTile(int x, int y, int px, int py)
{
    unsigned char v = WLD->variant[y][x];
    int idx = v < 150 ? 0 : (v < 205 ? 2 : (v < 235 ? 1 : 3));
    Rectangle src = { idx * 32.0f, 0, 32, 32 };
    DrawTextureRec(A.floors[WLD->biome], src, (Vector2){ (float)px, (float)py }, WHITE);
}

static void DrawWallFace(int x, int y, int px, int py, bool cracked)
{
    Color tint = BiomeWallTint(WLD->biome);
    // légère variation par tuile
    float k = 0.88f + (WLD->variant[y][x] % 16) / 100.0f;
    tint = (Color){ (unsigned char)(tint.r * k), (unsigned char)(tint.g * k), (unsigned char)(tint.b * k), 255 };
    DrawTexture(A.wall, px, py, tint);
    // bord supérieur
    DrawRectangle(px, py, TILE, 3, BiomeWallTop(WLD->biome));
    // ombre en bas du mur
    DrawRectangleGradientV(px, py + TILE - 6, TILE, 6, (Color){ 0, 0, 0, 0 }, (Color){ 0, 0, 0, 90 });
    if (cracked)
    {
        Color c = (Color){ 20, 16, 20, 200 };
        DrawLineEx((Vector2){ px + 10.0f, py + 4.0f }, (Vector2){ px + 15.0f, py + 14.0f }, 1.5f, c);
        DrawLineEx((Vector2){ px + 15.0f, py + 14.0f }, (Vector2){ px + 11.0f, py + 22.0f }, 1.5f, c);
        DrawLineEx((Vector2){ px + 15.0f, py + 14.0f }, (Vector2){ px + 23.0f, py + 19.0f }, 1.5f, c);
        DrawLineEx((Vector2){ px + 11.0f, py + 22.0f }, (Vector2){ px + 14.0f, py + 30.0f }, 1.5f, c);
    }
}

static bool IsWallLike(int t) { return t == T_WALL || t == T_CRACKED; }

static void DrawWallTop(int x, int y, int px, int py, bool cracked)
{
    Color top = BiomeWallTop(WLD->biome);
    DrawRectangle(px, py, TILE, TILE, top);
    Color rim = ColorBrightness(top, 0.35f);
    if (!IsWallLike(WorldTile(x - 1, y))) DrawRectangle(px, py, 2, TILE, rim);
    if (!IsWallLike(WorldTile(x + 1, y))) DrawRectangle(px + TILE - 2, py, 2, TILE, rim);
    if (!IsWallLike(WorldTile(x, y - 1))) DrawRectangle(px, py, TILE, 2, rim);
    if (cracked) DrawLineEx((Vector2){ px + 8.0f, py + 8.0f }, (Vector2){ px + 24.0f, py + 22.0f }, 1.5f, (Color){ 0, 0, 0, 160 });
}

static void DrawDoor(int px, int py)
{
    Color bar = (Color){ 70, 70, 80, 255 }, hi = (Color){ 140, 140, 155, 255 };
    DrawRectangle(px, py, TILE, TILE, (Color){ 10, 10, 14, 200 });
    for (int i = 0; i < 5; i++)
    {
        int bx = px + 3 + i * 6;
        DrawRectangle(bx, py, 3, TILE, bar);
        DrawRectangle(bx, py, 1, TILE, hi);
        DrawTriangle((Vector2){ bx - 1.0f, py + TILE - 4.0f }, (Vector2){ bx + 1.5f, py + TILE + 0.0f }, (Vector2){ bx + 4.0f, py + TILE - 4.0f }, bar);
    }
    DrawRectangle(px, py + 7, TILE, 3, bar);
    DrawRectangle(px, py + 20, TILE, 3, bar);
    DrawRectangle(px, py + 7, TILE, 1, hi);
    DrawRectangle(px, py + 20, TILE, 1, hi);
}

static void DrawCrate(int px, int py)
{
    Color wood = (Color){ 132, 88, 48, 255 }, dark = (Color){ 78, 50, 28, 255 }, light = (Color){ 168, 118, 68, 255 };
    DrawEllipse(px + 16, py + 28, 13, 4, (Color){ 0, 0, 0, 80 });
    DrawRectangle(px + 4, py + 4, 24, 24, wood);
    DrawRectangleLines(px + 4, py + 4, 24, 24, dark);
    DrawRectangle(px + 5, py + 5, 22, 3, light);
    DrawLineEx((Vector2){ px + 6.0f, py + 26.0f }, (Vector2){ px + 26.0f, py + 6.0f }, 2.5f, dark);
    DrawRectangle(px + 4, py + 15, 24, 2, dark);
}

static void DrawPot(int px, int py, unsigned char v)
{
    Color clay = (v % 2) ? (Color){ 176, 96, 58, 255 } : (Color){ 120, 110, 150, 255 };
    DrawEllipse(px + 16, py + 28, 10, 3, (Color){ 0, 0, 0, 80 });
    DrawCircle(px + 16, py + 19, 9, clay);
    DrawRectangle(px + 12, py + 6, 8, 6, clay);
    DrawRectangle(px + 11, py + 5, 10, 2, ColorBrightness(clay, -0.3f));
    DrawCircle(px + 13, py + 16, 3, ColorBrightness(clay, 0.3f));
    DrawRectangle(px + 8, py + 20, 16, 2, ColorBrightness(clay, -0.25f));
}

static void DrawStairs(int px, int py)
{
    DrawRectangle(px, py, TILE, TILE, (Color){ 8, 6, 10, 255 });
    for (int i = 0; i < 4; i++)
    {
        unsigned char c = (unsigned char)(110 - i * 26);
        DrawRectangle(px + 2 + i * 2, py + 2 + i * 7, TILE - 4 - i * 4, 6, (Color){ c, c, (unsigned char)(c + 10), 255 });
    }
    bool usable = WLD->stairsOpen || G.player.keys > 0;
    if (usable)
    {
        float p = 0.5f + 0.5f * sinf(G.time * 4);
        DrawRectangleLinesEx((Rectangle){ (float)px, (float)py, TILE, TILE }, 2, Fade2((Color){ 255, 220, 120, 255 }, 0.4f + 0.5f * p));
    }
    else
    {
        Color ch = (Color){ 150, 150, 160, 255 };
        DrawLineEx((Vector2){ (float)px, (float)py }, (Vector2){ (float)px + TILE, (float)py + TILE }, 3, ch);
        DrawLineEx((Vector2){ (float)px + TILE, (float)py }, (Vector2){ (float)px, (float)py + TILE }, 3, ch);
        DrawRectangle(px + 11, py + 12, 10, 9, (Color){ 200, 170, 60, 255 });
        DrawRing((Vector2){ px + 16.0f, py + 12.0f }, 3, 5, 180, 360, 8, (Color){ 200, 170, 60, 255 });
        DrawRectangle(px + 15, py + 15, 2, 4, (Color){ 60, 40, 10, 255 });
    }
}

static void DrawWater(int x, int y, int px, int py)
{
    bool lava = WorldIsLava();
    float t = G.time;
    Rectangle src = { fmodf(x * 32 + t * (lava ? 4.0f : 7.0f), 64.0f), fmodf(y * 32 + t * 3.0f, 64.0f), 64, 64 };
    Rectangle dst = { (float)px, (float)py, TILE, TILE };
    if (lava)
    {
        // lave : fond rouge sombre + texture en additif + bulles
        DrawRectangle(px, py, TILE, TILE, (Color){ 110, 22, 6, 255 });
        BeginBlendMode(BLEND_ADDITIVE);
        DrawTexturePro(A.water, src, dst, (Vector2){ 0 }, 0, (Color){ 255, 110, 20, 255 });
        EndBlendMode();
        for (int k = 0; k < 2; k++)
        {
            float ph = fmodf(t * 0.7f + (x * 7 + y * 13 + k * 5) * 0.37f, 1.0f);
            float bx = px + 6 + fmodf((x * 31 + y * 17 + k * 11) * 1.0f, 20.0f);
            float by = py + 6 + fmodf((x * 13 + y * 29 + k * 7) * 1.0f, 20.0f);
            float r = 1.0f + 2.5f * sinf(ph * PI);
            DrawCircleV((Vector2){ bx, by }, r, (Color){ 255, 220, 90, (unsigned char)(200 * sinf(ph * PI)) });
        }
    }
    else
    {
        Color tint = (WLD->biome == BIOME_ABYSS) ? (Color){ 170, 220, 230, 255 } : WHITE;
        DrawTexturePro(A.water, src, dst, (Vector2){ 0 }, 0, tint);
        float sh = 0.5f + 0.5f * sinf(t * 1.5f + x * 0.9f + y * 0.6f);
        DrawRectangle(px + 4, py + 10 + (int)(sh * 6), 10, 1, (Color){ 220, 240, 255, (unsigned char)(60 * sh) });
    }
    // berges
    Color edge = lava ? (Color){ 60, 20, 10, 255 } : (Color){ 20, 30, 40, 200 };
    if (WorldTile(x, y - 1) != T_WATER) DrawRectangle(px, py, TILE, 4, edge);
    if (WorldTile(x - 1, y) != T_WATER) DrawRectangle(px, py, 2, TILE, Fade2(edge, 0.6f));
    if (WorldTile(x + 1, y) != T_WATER) DrawRectangle(px + TILE - 2, py, 2, TILE, Fade2(edge, 0.6f));
}

static void DrawFloorDeco(int x, int y, int px, int py)
{
    unsigned char v = WLD->variant[y][x];
    if (v < 246) return;
    Color bone = (Color){ 210, 205, 190, 200 };
    if (v < 250)
    {
        DrawLineEx((Vector2){ px + 8.0f, py + 20.0f }, (Vector2){ px + 20.0f, py + 14.0f }, 2, bone);
        DrawCircle(px + 8, py + 20, 2, bone);
        DrawCircle(px + 20, py + 14, 2, bone);
    }
    else if (v < 253)
    {
        DrawCircle(px + 16, py + 16, 4, bone);
        DrawRectangle(px + 14, py + 19, 5, 3, bone);
        DrawPixel(px + 14, py + 16, BLACK);
        DrawPixel(px + 17, py + 16, BLACK);
    }
    else
    {
        // touffe d'herbe / débris
        Color g = WLD->biome == BIOME_DESERT ? (Color){ 120, 110, 60, 200 } : (Color){ 60, 100, 60, 200 };
        DrawLineEx((Vector2){ px + 12.0f, py + 24.0f }, (Vector2){ px + 10.0f, py + 17.0f }, 1, g);
        DrawLineEx((Vector2){ px + 14.0f, py + 24.0f }, (Vector2){ px + 15.0f, py + 15.0f }, 1, g);
        DrawLineEx((Vector2){ px + 16.0f, py + 24.0f }, (Vector2){ px + 19.0f, py + 18.0f }, 1, g);
    }
}

static void DrawTorch(int tx, int ty)
{
    int px = tx * TILE, py = ty * TILE;
    DrawRectangle(px + 14, py + 16, 4, 10, (Color){ 80, 52, 30, 255 });
    DrawRectangle(px + 11, py + 14, 10, 3, (Color){ 60, 60, 70, 255 });
    float f = sinf(G.time * 12 + tx * 3.1f) * 1.5f;
    Vector2 b = { px + 16.0f, py + 15.0f };
    DrawTriangle((Vector2){ b.x - 5, b.y }, (Vector2){ b.x + 5, b.y }, (Vector2){ b.x + f, b.y - 12 }, (Color){ 255, 120, 30, 255 });
    DrawTriangle((Vector2){ b.x - 3, b.y }, (Vector2){ b.x + 3, b.y }, (Vector2){ b.x + f * 0.6f, b.y - 8 }, (Color){ 255, 220, 90, 255 });
}

void WorldDraw(Rectangle view)
{
    World *w = WLD;
    int x0 = (int)fmaxf(0, view.x / TILE - 1), y0 = (int)fmaxf(0, view.y / TILE - 1);
    int x1 = (int)fminf(MAP_W - 1, (view.x + view.width) / TILE + 1), y1 = (int)fminf(MAP_H - 1, (view.y + view.height) / TILE + 1);

    for (int y = y0; y <= y1; y++)
    {
        for (int x = x0; x <= x1; x++)
        {
            if (!w->explored[y][x] && !w->fullbright && w->light[y][x] < 0.01f) continue;
            int px = x * TILE, py = y * TILE;
            int t = w->tiles[y][x];

            if (IsWallLike(t))
            {
                bool faceBelow = !IsWallLike(WorldTile(x, y + 1));
                if (faceBelow) DrawWallFace(x, y, px, py, t == T_CRACKED);
                else DrawWallTop(x, y, px, py, t == T_CRACKED);
                continue;
            }

            if (t == T_WATER) DrawWater(x, y, px, py);
            else DrawFloorTile(x, y, px, py);

            // occlusion ambiante sous les murs
            if (IsWallLike(WorldTile(x, y - 1))) DrawRectangleGradientV(px, py, TILE, 10, (Color){ 0, 0, 0, 110 }, (Color){ 0, 0, 0, 0 });
            if (IsWallLike(WorldTile(x - 1, y))) DrawRectangleGradientH(px, py, 6, TILE, (Color){ 0, 0, 0, 70 }, (Color){ 0, 0, 0, 0 });
            if (IsWallLike(WorldTile(x + 1, y))) DrawRectangleGradientH(px + TILE - 6, py, 6, TILE, (Color){ 0, 0, 0, 0 }, (Color){ 0, 0, 0, 70 });

            switch (t)
            {
                case T_FLOOR: DrawFloorDeco(x, y, px, py); break;
                case T_SPIKES:
                    if (WorldSpikesUp(x, y)) DrawTexture(A.spikesUp, px, py, (Color){ 200, 196, 212, 255 });
                    else
                    {
                        DrawTexture(A.spikesDown, px, py, WorldSpikesWarn(x, y) ? (Color){ 255, 140, 140, 255 } : (Color){ 200, 200, 200, 255 });
                    }
                    break;
                case T_PORTAL:
                {
                    float s = 1.0f + 0.08f * sinf(G.time * 5);
                    DrawTexturePro(A.portal, (Rectangle){ 0, 0, 32, 32 }, (Rectangle){ px + 16.0f, py + 16.0f, 32 * s, 32 * s },
                                   (Vector2){ 16 * s, 16 * s }, G.time * 90.0f, WHITE);
                    break;
                }
                case T_STAIRS: DrawStairs(px, py); break;
                case T_DOOR:   DrawDoor(px, py); break;
                case T_CRATE:  DrawCrate(px, py); break;
                case T_POT:    DrawPot(px, py, w->variant[y][x]); break;
                default: break;
            }
        }
    }

    for (int i = 0; i < w->torchCount; i++)
    {
        int tx = w->torches[i][0], ty = w->torches[i][1];
        if (tx < x0 || tx > x1 || ty < y0 || ty > y1) continue;
        if (!w->explored[ty][tx] && !w->fullbright) continue;
        DrawTorch(tx, ty);
    }
}

// halos additifs (torches, lave, portails) dessinés après l'obscurité
void WorldDrawOverlay(Rectangle view)
{
    World *w = WLD;
    int x0 = (int)fmaxf(0, view.x / TILE - 2), y0 = (int)fmaxf(0, view.y / TILE - 2);
    int x1 = (int)fminf(MAP_W - 1, (view.x + view.width) / TILE + 2), y1 = (int)fminf(MAP_H - 1, (view.y + view.height) / TILE + 2);
    BeginBlendMode(BLEND_ADDITIVE);
    float flick = 0.85f + 0.15f * sinf(G.time * 11);
    for (int i = 0; i < w->torchCount; i++)
    {
        int tx = w->torches[i][0], ty = w->torches[i][1];
        if (tx < x0 || tx > x1 || ty < y0 || ty > y1) continue;
        if (!w->visible[ty][tx] && !w->fullbright) continue;
        Vector2 c = { tx * TILE + 16.0f, ty * TILE + 10.0f };
        DrawCircleGradient((int)c.x, (int)c.y, 70 * flick, (Color){ 120, 60, 10, 70 }, (Color){ 0, 0, 0, 0 });
        DrawCircleGradient((int)c.x, (int)c.y, 14, (Color){ 255, 180, 80, 120 }, (Color){ 0, 0, 0, 0 });
    }
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
        {
            if (!w->visible[y][x] && !w->fullbright) continue;
            int t = w->tiles[y][x];
            if (t == T_PORTAL)
                DrawCircleGradient(x * TILE + 16, y * TILE + 16, 40, (Color){ 40, 120, 200, 90 }, (Color){ 0, 0, 0, 0 });
            else if (t == T_STAIRS && (w->stairsOpen || G.player.keys > 0))
                DrawCircleGradient(x * TILE + 16, y * TILE + 16, 46, (Color){ 140, 110, 40, 80 }, (Color){ 0, 0, 0, 0 });
            else if (t == T_WATER && WorldIsLava() && ((x + y) % 4 == 0))
                DrawCircleGradient(x * TILE + 16, y * TILE + 16, 40, (Color){ 70, 22, 0, 30 }, (Color){ 0, 0, 0, 0 });
        }
    EndBlendMode();
}

// obscurité : un quad par tuile avec la lumière interpolée aux coins
static float CornerLight(int cx, int cy)
{
    float s = 0;
    for (int dy = -1; dy <= 0; dy++)
        for (int dx = -1; dx <= 0; dx++)
        {
            int x = cx + dx, y = cy + dy;
            if (InBounds(x, y)) s += WLD->light[y][x];
        }
    return s * 0.25f;
}

void WorldDrawLighting(Rectangle view)
{
    int x0 = (int)fmaxf(0, view.x / TILE - 1), y0 = (int)fmaxf(0, view.y / TILE - 1);
    int x1 = (int)fminf(MAP_W - 1, (view.x + view.width) / TILE + 1), y1 = (int)fminf(MAP_H - 1, (view.y + view.height) / TILE + 1);
    Color amb = BiomeAmbient(WLD->biome);

    // hors carte : noir complet
    static float cornerCache[MAP_H + 1][MAP_W + 1];
    for (int y = y0; y <= y1 + 1; y++)
        for (int x = x0; x <= x1 + 1; x++)
            cornerCache[y][x] = CornerLight(x, y);

    rlSetTexture(0);
    rlBegin(RL_TRIANGLES);
    for (int y = y0; y <= y1; y++)
    {
        for (int x = x0; x <= x1; x++)
        {
            float l00 = cornerCache[y][x], l10 = cornerCache[y][x + 1];
            float l01 = cornerCache[y + 1][x], l11 = cornerCache[y + 1][x + 1];
            if (l00 > 0.99f && l10 > 0.99f && l01 > 0.99f && l11 > 0.99f) continue;
            unsigned char a00 = (unsigned char)(255 * Clamp(1.0f - l00, 0, 1));
            unsigned char a10 = (unsigned char)(255 * Clamp(1.0f - l10, 0, 1));
            unsigned char a01 = (unsigned char)(255 * Clamp(1.0f - l01, 0, 1));
            unsigned char a11 = (unsigned char)(255 * Clamp(1.0f - l11, 0, 1));
            float px = (float)(x * TILE), py = (float)(y * TILE);
            rlCheckRenderBatchLimit(6);
            // triangle 1 : haut-gauche, bas-gauche, bas-droite
            rlColor4ub(amb.r, amb.g, amb.b, a00); rlVertex2f(px, py);
            rlColor4ub(amb.r, amb.g, amb.b, a01); rlVertex2f(px, py + TILE);
            rlColor4ub(amb.r, amb.g, amb.b, a11); rlVertex2f(px + TILE, py + TILE);
            // triangle 2 : haut-gauche, bas-droite, haut-droite
            rlColor4ub(amb.r, amb.g, amb.b, a00); rlVertex2f(px, py);
            rlColor4ub(amb.r, amb.g, amb.b, a11); rlVertex2f(px + TILE, py + TILE);
            rlColor4ub(amb.r, amb.g, amb.b, a10); rlVertex2f(px + TILE, py);
        }
    }
    rlEnd();
}
