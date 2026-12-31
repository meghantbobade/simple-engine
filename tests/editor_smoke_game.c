#include "raylib.h"
#include <stdio.h>

int main(void) {
    FILE *marker=fopen("build/editor_game_started.txt","w");
    if(marker) { fputs("started",marker); fclose(marker); }
    InitWindow(420,260,"Editor runner smoke game");
    SetTargetFPS(30);
    double until=GetTime()+2.0;
    while(!WindowShouldClose()&&GetTime()<until) {
        BeginDrawing(); ClearBackground((Color){35,95,70,255});
        DrawText("Built and launched by SE editor",28,105,20,RAYWHITE);
        EndDrawing();
    }
    CloseWindow(); return 0;
}
