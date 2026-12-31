// GunRoute - carregador GL
#define GR_NO_GL_REDEFINE
#include "gl_loader.h"
#include <SDL.h>

extern "C" {
#define GR_GL_DEF(type, name) type p_##name = nullptr;
GR_GL_FUNCS(GR_GL_DEF)
#undef GR_GL_DEF
}

bool GrLoadGL() {
    bool ok = true;
#define GR_GL_LOAD(type, name) \
    p_##name = (type)SDL_GL_GetProcAddress(#name); \
    if (!p_##name) { SDL_Log("GL: funcao em falta: %s", #name); ok = false; }
    GR_GL_FUNCS(GR_GL_LOAD)
#undef GR_GL_LOAD
    return ok;
}
