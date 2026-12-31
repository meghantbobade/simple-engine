#include "raylib.h"
#define Rectangle WinRectangle
#define CloseWindow WinCloseWindow
#define ShowCursor WinShowCursor
#include <windows.h>
#include <GL/gl.h>
#undef Rectangle
#undef CloseWindow
#undef ShowCursor
#include <stdio.h>
#include <string.h>

typedef const GLubyte *(APIENTRY *GetStringIndex)(GLenum,GLuint);
int main(void) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(64,64,"GL capability check");
    if(!IsWindowReady()) { puts("Window initialization failed"); return 1; }
    GetStringIndex getIndex=(GetStringIndex)wglGetProcAddress("glGetStringi");
    GLint count=0; glGetIntegerv(0x821D,&count); /* GL_NUM_EXTENSIONS */
    bool found=false;
    for(GLint i=0;getIndex && i<count;i++) {
        const char *name=(const char *)getIndex(GL_EXTENSIONS,(GLuint)i);
        if(name && !strcmp(name,"GL_ARB_texture_cube_map_array")) found=true;
    }
    printf("Renderer: %s\nOpenGL: %s\nCube map arrays: %s\n",
        glGetString(GL_RENDERER),glGetString(GL_VERSION),found?"yes":"no");
    CloseWindow(); return found?0:2;
}
