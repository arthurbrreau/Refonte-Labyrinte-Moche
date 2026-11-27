// =============================================================================
//  KNIGHT MAZE : LA DESCENTE  -  PADARMA Edition
//  main.c : fenêtre, boucle principale, rendu pixel-perfect mis à l'échelle.
// =============================================================================
#include "game.h"
#include <time.h>
#include <math.h>

int main(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "Knight Maze : La Descente - PADARMA Edition");
    SetWindowMinSize(VIEW_W, VIEW_H);
    InitAudioDevice();
    SetExitKey(KEY_NULL);           // Echap sert à la pause
    SetTargetFPS(60);
    SetRandomSeed((unsigned int)time(NULL));

    AssetsLoad();

    // le monde est rendu en 640x360 puis agrandi : pixels nets
    RenderTexture2D target = LoadRenderTexture(VIEW_W, VIEW_H);
    SetTextureFilter(target.texture, TEXTURE_FILTER_POINT);

    GameBoot();

    while (!WindowShouldClose() && !G.quit)
    {
        float dt = GetFrameTime();
        if (dt > 1.0f / 30.0f) dt = 1.0f / 30.0f;

        // mise à l'échelle (entière quand c'est possible)
        float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
        float scale = fminf(sw / VIEW_W, sh / VIEW_H);
        if (scale >= 1.0f && fabsf(scale - floorf(scale)) < 0.15f) scale = floorf(scale);
        G.screenScale = scale;
        G.screenOffset = (Vector2){ floorf((sw - VIEW_W * scale) / 2), floorf((sh - VIEW_H * scale) / 2) };

        Vector2 m = GetMousePosition();
        G.mouseScreen = m;
        Vector2 virt = { (m.x - G.screenOffset.x) / scale, (m.y - G.screenOffset.y) / scale };
        G.mouseWorld = GetScreenToWorld2D(virt, G.cam);

        AutotestUpdate();
        GameUpdate(dt);

        BeginTextureMode(target);
        GameDrawWorld();
        EndTextureMode();

        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(target.texture, (Rectangle){ 0, 0, VIEW_W, -VIEW_H },
                       (Rectangle){ G.screenOffset.x, G.screenOffset.y, VIEW_W * scale, VIEW_H * scale },
                       (Vector2){ 0 }, 0, WHITE);
        GameDrawUI();
        EndDrawing();
    }

    UnloadRenderTexture(target);
    AssetsUnload();
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
