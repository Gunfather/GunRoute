// GunRoute - carregador minimo de funcoes OpenGL usadas pelo NanoVG GL2
#pragma once
#include <SDL_opengl.h>

// Funcoes GL 1.x basicas (typedefs proprios; SDL_opengl_glext.h so traz as extensoes)
typedef void (GLAPIENTRY *GRPFN_BindTexture)(GLenum, GLenum);
typedef void (GLAPIENTRY *GRPFN_ColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
typedef void (GLAPIENTRY *GRPFN_CullFace)(GLenum);
typedef void (GLAPIENTRY *GRPFN_DeleteTextures)(GLsizei, const GLuint*);
typedef void (GLAPIENTRY *GRPFN_Disable)(GLenum);
typedef void (GLAPIENTRY *GRPFN_DrawArrays)(GLenum, GLint, GLsizei);
typedef void (GLAPIENTRY *GRPFN_Enable)(GLenum);
typedef void (GLAPIENTRY *GRPFN_Finish)(void);
typedef void (GLAPIENTRY *GRPFN_FrontFace)(GLenum);
typedef void (GLAPIENTRY *GRPFN_GenTextures)(GLsizei, GLuint*);
typedef GLenum (GLAPIENTRY *GRPFN_GetError)(void);
typedef void (GLAPIENTRY *GRPFN_GetIntegerv)(GLenum, GLint*);
typedef void (GLAPIENTRY *GRPFN_PixelStorei)(GLenum, GLint);
typedef void (GLAPIENTRY *GRPFN_StencilFunc)(GLenum, GLint, GLuint);
typedef void (GLAPIENTRY *GRPFN_StencilMask)(GLuint);
typedef void (GLAPIENTRY *GRPFN_StencilOp)(GLenum, GLenum, GLenum);
typedef void (GLAPIENTRY *GRPFN_TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
typedef void (GLAPIENTRY *GRPFN_TexParameteri)(GLenum, GLenum, GLint);
typedef void (GLAPIENTRY *GRPFN_TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);

#define GR_GL_FUNCS(X) \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) \
    X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) \
    X(PFNGLBINDBUFFERRANGEPROC, glBindBufferRange) \
    X(GRPFN_BindTexture, glBindTexture) \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) \
    X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate) \
    X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(GRPFN_ColorMask, glColorMask) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLCREATESHADERPROC, glCreateShader) \
    X(GRPFN_CullFace, glCullFace) \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers) \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) \
    X(PFNGLDELETESHADERPROC, glDeleteShader) \
    X(GRPFN_DeleteTextures, glDeleteTextures) \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays) \
    X(GRPFN_Disable, glDisable) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
    X(GRPFN_DrawArrays, glDrawArrays) \
    X(GRPFN_Enable, glEnable) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(GRPFN_Finish, glFinish) \
    X(GRPFN_FrontFace, glFrontFace) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) \
    X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap) \
    X(GRPFN_GenTextures, glGenTextures) \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) \
    X(GRPFN_GetError, glGetError) \
    X(GRPFN_GetIntegerv, glGetIntegerv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETUNIFORMBLOCKINDEXPROC, glGetUniformBlockIndex) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(GRPFN_PixelStorei, glPixelStorei) \
    X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(GRPFN_StencilFunc, glStencilFunc) \
    X(GRPFN_StencilMask, glStencilMask) \
    X(GRPFN_StencilOp, glStencilOp) \
    X(PFNGLSTENCILOPSEPARATEPROC, glStencilOpSeparate) \
    X(GRPFN_TexImage2D, glTexImage2D) \
    X(GRPFN_TexParameteri, glTexParameteri) \
    X(GRPFN_TexSubImage2D, glTexSubImage2D) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLUNIFORM2FVPROC, glUniform2fv) \
    X(PFNGLUNIFORM4FVPROC, glUniform4fv) \
    X(PFNGLUNIFORMBLOCKBINDINGPROC, glUniformBlockBinding) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)

extern "C" {
#define GR_GL_DECL(type, name) extern type p_##name;
GR_GL_FUNCS(GR_GL_DECL)
#undef GR_GL_DECL
}

bool GrLoadGL();

#ifndef GR_NO_GL_REDEFINE
#define glActiveTexture p_glActiveTexture
#define glAttachShader p_glAttachShader
#define glBindAttribLocation p_glBindAttribLocation
#define glBindBuffer p_glBindBuffer
#define glBindBufferRange p_glBindBufferRange
#define glBindTexture p_glBindTexture
#define glBindVertexArray p_glBindVertexArray
#define glBlendFuncSeparate p_glBlendFuncSeparate
#define glBufferData p_glBufferData
#define glColorMask p_glColorMask
#define glCompileShader p_glCompileShader
#define glCreateProgram p_glCreateProgram
#define glCreateShader p_glCreateShader
#define glCullFace p_glCullFace
#define glDeleteBuffers p_glDeleteBuffers
#define glDeleteProgram p_glDeleteProgram
#define glDeleteShader p_glDeleteShader
#define glDeleteTextures p_glDeleteTextures
#define glDeleteVertexArrays p_glDeleteVertexArrays
#define glDisable p_glDisable
#define glDisableVertexAttribArray p_glDisableVertexAttribArray
#define glDrawArrays p_glDrawArrays
#define glEnable p_glEnable
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
#define glFinish p_glFinish
#define glFrontFace p_glFrontFace
#define glGenBuffers p_glGenBuffers
#define glGenerateMipmap p_glGenerateMipmap
#define glGenTextures p_glGenTextures
#define glGenVertexArrays p_glGenVertexArrays
#define glGetError p_glGetError
#define glGetIntegerv p_glGetIntegerv
#define glGetProgramInfoLog p_glGetProgramInfoLog
#define glGetProgramiv p_glGetProgramiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glGetShaderiv p_glGetShaderiv
#define glGetUniformBlockIndex p_glGetUniformBlockIndex
#define glGetUniformLocation p_glGetUniformLocation
#define glLinkProgram p_glLinkProgram
#define glPixelStorei p_glPixelStorei
#define glShaderSource p_glShaderSource
#define glStencilFunc p_glStencilFunc
#define glStencilMask p_glStencilMask
#define glStencilOp p_glStencilOp
#define glStencilOpSeparate p_glStencilOpSeparate
#define glTexImage2D p_glTexImage2D
#define glTexParameteri p_glTexParameteri
#define glTexSubImage2D p_glTexSubImage2D
#define glUniform1i p_glUniform1i
#define glUniform2fv p_glUniform2fv
#define glUniform4fv p_glUniform4fv
#define glUniformBlockBinding p_glUniformBlockBinding
#define glUseProgram p_glUseProgram
#define glVertexAttribPointer p_glVertexAttribPointer
#endif
