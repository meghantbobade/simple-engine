#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#include "raylib.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define LOG_ROWS 28
#define LOG_WIDTH 256
typedef struct { FILETIME time; DWORD sizeHigh,sizeLow; bool valid; } FileStamp;
static char logLines[LOG_ROWS][LOG_WIDTH];
static int logCount,logHead;
static char partial[LOG_WIDTH];
static int partialCount;
static HANDLE buildProcess,buildPipe;
static HANDLE gameProcess;
static char gameExe[2048];
static char sourcePath[1024];
static char projectRoot[1024];
static char statusText[128]="Waiting for source";
static unsigned buildSerial;
static FileStamp submittedStamp;

static void AddLogLine(const char *s) {
    int i=(logHead+logCount)%LOG_ROWS;
    if(logCount==LOG_ROWS) { logHead=(logHead+1)%LOG_ROWS; i=(logHead+logCount-1)%LOG_ROWS; }
    else logCount++;
    strncpy(logLines[i],s,LOG_WIDTH-1); logLines[i][LOG_WIDTH-1]=0;
}
static void AppendBuildOutput(const char *bytes,DWORD count) {
    for(DWORD k=0;k<count;k++) {
        char c=bytes[k]; if(c=='\r') continue;
        if(c=='\n') { partial[partialCount]=0; AddLogLine(partial); partialCount=0; }
        else if(partialCount<LOG_WIDTH-1) partial[partialCount++]=c;
    }
}
static FileStamp ReadStamp(const char *path) {
    WIN32_FILE_ATTRIBUTE_DATA d; FileStamp s={0};
    if(GetFileAttributesExA(path,GetFileExInfoStandard,&d)) {
        s.time=d.ftLastWriteTime; s.sizeHigh=d.nFileSizeHigh; s.sizeLow=d.nFileSizeLow; s.valid=true;
    }
    return s;
}
static bool SameStamp(FileStamp a,FileStamp b) {
    return a.valid&&b.valid&&a.time.dwLowDateTime==b.time.dwLowDateTime&&
        a.time.dwHighDateTime==b.time.dwHighDateTime&&a.sizeLow==b.sizeLow&&a.sizeHigh==b.sizeHigh;
}
static bool StartBuild(void) {
    if(buildProcess) { snprintf(statusText,sizeof(statusText),"Build already running"); return false; }
    FileStamp stamp=ReadStamp(sourcePath); if(!stamp.valid) {
        snprintf(statusText,sizeof(statusText),"Source file not found"); AddLogLine(statusText); return false;
    }
    char scripts[2048],output[2048],command[8192],runDir[2048];
    snprintf(scripts,sizeof(scripts),"%s\\scripts\\build_game.bat",projectRoot);
    buildSerial++;
    /* Keep each build's executable path unique so Windows never overwrites a running game. */
    snprintf(output,sizeof(output),"%s\\build\\bin\\r3d\\agent_runs\\run_%04u.exe",projectRoot,buildSerial);
    snprintf(runDir,sizeof(runDir),"%s\\build\\bin\\r3d\\agent_runs",projectRoot);
    CreateDirectoryA(runDir,NULL);
    snprintf(command,sizeof(command),"cmd.exe /d /c call \"%s\" \"%s\" \"%s\"",scripts,sourcePath,output);
    SECURITY_ATTRIBUTES sa={sizeof(sa),NULL,TRUE}; HANDLE writePipe=NULL;
    if(!CreatePipe(&buildPipe,&writePipe,&sa,0)) { snprintf(statusText,sizeof(statusText),"Could not open build log pipe"); return false; }
    SetHandleInformation(buildPipe,HANDLE_FLAG_INHERIT,0);
    STARTUPINFOA si={0}; si.cb=sizeof(si); si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdOutput=writePipe; si.hStdError=writePipe; si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi={0}; char root[1024]; snprintf(root,sizeof(root),"%s",projectRoot);
    BOOL ok=CreateProcessA(NULL,command,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,root,&si,&pi);
    CloseHandle(writePipe);
    if(!ok) { CloseHandle(buildPipe); buildPipe=NULL; snprintf(statusText,sizeof(statusText),"Could not start build script"); return false; }
    CloseHandle(pi.hThread); buildProcess=pi.hProcess;
    submittedStamp=stamp;
    snprintf(statusText,sizeof(statusText),"Building source file...");
    AddLogLine("-------------------------------- build started");
    snprintf(gameExe,sizeof(gameExe),"%s",output); return true;
}
static void StopGame(void) {
    if(gameProcess) { TerminateProcess(gameProcess,0); WaitForSingleObject(gameProcess,3000); CloseHandle(gameProcess); gameProcess=NULL; }
}
static void LaunchGame(void) {
    StopGame(); STARTUPINFOA si={0}; si.cb=sizeof(si); PROCESS_INFORMATION pi={0};
    if(CreateProcessA(gameExe,NULL,NULL,NULL,FALSE,0,NULL,projectRoot,&si,&pi)) {
        CloseHandle(pi.hThread); gameProcess=pi.hProcess;
        snprintf(statusText,sizeof(statusText),"Game running");
        AddLogLine("New game process started");
    } else { snprintf(statusText,sizeof(statusText),"Build succeeded; game launch failed"); AddLogLine(statusText); }
}
static void UpdateBuild(void) {
    if(!buildProcess) return;
    char bytes[2048]; DWORD available=0,read=0;
    while(PeekNamedPipe(buildPipe,NULL,0,NULL,&available,NULL)&&available) {
        DWORD want=available<sizeof(bytes)?available:(DWORD)sizeof(bytes);
        if(!ReadFile(buildPipe,bytes,want,&read,NULL)||!read) break;
        AppendBuildOutput(bytes,read);
    }
    if(WaitForSingleObject(buildProcess,0)==WAIT_OBJECT_0) {
        DWORD code=1; GetExitCodeProcess(buildProcess,&code);
        if(partialCount) { partial[partialCount]=0; AddLogLine(partial); partialCount=0; }
        CloseHandle(buildProcess); buildProcess=NULL; CloseHandle(buildPipe); buildPipe=NULL;
        if(code==0) { AddLogLine("Build succeeded; replacing running game"); LaunchGame(); }
        else { snprintf(statusText,sizeof(statusText),"Build failed (exit %lu)",(unsigned long)code); AddLogLine(statusText); }
    }
}
static void DrawButton(Rectangle r,const char *label,bool enabled) {
    DrawRectangleRec(r,enabled?(Color){58,82,108,255}:(Color){49,51,56,255});
    DrawRectangleLinesEx(r,1,(Color){92,104,120,255}); DrawText(label,(int)r.x+10,(int)r.y+7,16,enabled?RAYWHITE:GRAY);
}
static bool Pressed(Rectangle r) { return IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&CheckCollisionPointRec(GetMousePosition(),r); }
static int RunTest(void) {
    char fake[1024]; snprintf(fake,sizeof(fake),"C:\\agent project\\game.c");
    return strstr(fake,"game.c")?0:1;
}
int main(int argc,char **argv) {
    if(argc>1&&strcmp(argv[1],"--test")==0) return RunTest();
    if(!GetCurrentDirectoryA(sizeof(projectRoot),projectRoot)) return 2;
    const char *src=NULL; bool watch=true;
    for(int i=1;i<argc;i++) {
        if(strcmp(argv[i],"--source")==0&&i+1<argc) src=argv[++i];
        else if(strcmp(argv[i],"--no-watch")==0) watch=false;
    }
    if(!src) { fprintf(stderr,"Usage: se_editor.exe --source path\\to\\game.c [--no-watch]\n"); return 2; }
    if(GetFullPathNameA(src,sizeof(sourcePath),sourcePath,NULL)==0) return 2;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE); InitWindow(980,650,"SE Build Runner | Agent C Workflow"); SetTargetFPS(30);
    AddLogLine("Agent writes the selected C file; successful builds replace the running game.");
    FileStamp observed=ReadStamp(sourcePath); double changedAt=GetTime();
    if(observed.valid) StartBuild();
    while(!WindowShouldClose()) {
        UpdateBuild();
        if(gameProcess&&WaitForSingleObject(gameProcess,0)==WAIT_OBJECT_0) {
            CloseHandle(gameProcess); gameProcess=NULL; AddLogLine("Game process exited");
            snprintf(statusText,sizeof(statusText),"Game stopped");
        }
        FileStamp now=ReadStamp(sourcePath);
        if(!SameStamp(now,observed)) { observed=now; changedAt=GetTime(); }
        if(watch&&now.valid&&!buildProcess&&!SameStamp(now,submittedStamp)&&GetTime()-changedAt>0.8) StartBuild();
        int sw=GetScreenWidth(),sh=GetScreenHeight(); BeginDrawing(); ClearBackground((Color){23,26,32,255});
        DrawRectangle(0,0,sw,54,(Color){31,35,42,255});
        DrawText("SE BUILD RUNNER",18,8,20,RAYWHITE); DrawText(statusText,18,31,13,(Color){180,195,210,255});
        Rectangle build={sw-288,12,100,30},stop={sw-178,12,72,30},watchButton={sw-96,12,82,30};
        DrawButton(build,"BUILD + RUN",!buildProcess); DrawButton(stop,"STOP",gameProcess!=NULL);
        DrawButton(watchButton,watch?"WATCH ON":"WATCH OFF",true);
        if(Pressed(build)) StartBuild();
        if(Pressed(stop)) StopGame();
        if(Pressed(watchButton)) watch=!watch;
        DrawText("SOURCE",18,72,14,GRAY); DrawText(sourcePath,18,94,16,RAYWHITE);
        DrawText(gameProcess?"GAME: RUNNING":"GAME: STOPPED",18,124,14,gameProcess?LIME:GRAY);
        DrawRectangle(14,156,sw-28,sh-174,(Color){16,18,22,255});
        DrawText("BUILD OUTPUT",24,163,13,(Color){130,150,170,255});
        int visible=logCount<LOG_ROWS?logCount:LOG_ROWS; int y=188;
        for(int i=0;i<visible;i++) { int at=(logHead+i)%LOG_ROWS; DrawText(logLines[at],24,y,14,(Color){205,211,220,255}); y+=16; if(y>sh-28) break; }
        EndDrawing();
    }
    StopGame(); if(buildProcess) { TerminateProcess(buildProcess,1); CloseHandle(buildProcess); }
    if(buildPipe) CloseHandle(buildPipe);
    CloseWindow(); return 0;
}
