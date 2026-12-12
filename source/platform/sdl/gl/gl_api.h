/*
Copyright (C) 2026 NZ:P Team

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/

#pragma once

#ifdef __EMSCRIPTEN__
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define qglCreateShader glCreateShader
#define qglShaderSource glShaderSource
#define qglCompileShader glCompileShader
#define qglGetShaderiv glGetShaderiv
#define qglGetShaderInfoLog glGetShaderInfoLog
#define qglDeleteShader glDeleteShader
#define qglCreateProgram glCreateProgram
#define qglAttachShader glAttachShader
#define qglBindAttribLocation glBindAttribLocation
#define qglLinkProgram glLinkProgram
#define qglGetProgramiv glGetProgramiv
#define qglGetProgramInfoLog glGetProgramInfoLog
#define qglUseProgram glUseProgram
#define qglDeleteProgram glDeleteProgram
#define qglGetUniformLocation glGetUniformLocation
#define qglUniformMatrix4fv glUniformMatrix4fv
#define qglUniform4fv glUniform4fv
#define qglUniform1f glUniform1f
#define qglUniform1i glUniform1i
#define qglVertexAttribPointer glVertexAttribPointer
#define qglEnableVertexAttribArray glEnableVertexAttribArray
#define qglDisableVertexAttribArray glDisableVertexAttribArray
#define qglVertexAttrib4fv glVertexAttrib4fv
#define qglGenBuffers glGenBuffers
#define qglBindBuffer glBindBuffer
#define qglBufferData glBufferData
#define qglDeleteBuffers glDeleteBuffers
#define qglActiveTexture glActiveTexture
#define qglGenFramebuffers glGenFramebuffers
#define qglBindFramebuffer glBindFramebuffer
#define qglDeleteFramebuffers glDeleteFramebuffers
#define qglFramebufferTexture2D glFramebufferTexture2D
#define qglCheckFramebufferStatus glCheckFramebufferStatus
#define qglGenRenderbuffers glGenRenderbuffers
#define qglBindRenderbuffer glBindRenderbuffer
#define qglRenderbufferStorage glRenderbufferStorage
#define qglFramebufferRenderbuffer glFramebufferRenderbuffer
#define qglDeleteRenderbuffers glDeleteRenderbuffers
#else
#include <SDL_opengl.h>
#include <SDL_opengl_glext.h>
#define HYENA_GL_FUNCTIONS(X) \
    X(PFNGLCREATESHADERPROC, CreateShader) \
    X(PFNGLSHADERSOURCEPROC, ShaderSource) \
    X(PFNGLCOMPILESHADERPROC, CompileShader) \
    X(PFNGLGETSHADERIVPROC, GetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) \
    X(PFNGLDELETESHADERPROC, DeleteShader) \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram) \
    X(PFNGLATTACHSHADERPROC, AttachShader) \
    X(PFNGLBINDATTRIBLOCATIONPROC, BindAttribLocation) \
    X(PFNGLLINKPROGRAMPROC, LinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog) \
    X(PFNGLUSEPROGRAMPROC, UseProgram) \
    X(PFNGLDELETEPROGRAMPROC, DeleteProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation) \
    X(PFNGLUNIFORMMATRIX4FVPROC, UniformMatrix4fv) \
    X(PFNGLUNIFORM4FVPROC, Uniform4fv) \
    X(PFNGLUNIFORM1FPROC, Uniform1f) \
    X(PFNGLUNIFORM1IPROC, Uniform1i) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, DisableVertexAttribArray) \
    X(PFNGLVERTEXATTRIB4FVPROC, VertexAttrib4fv) \
    X(PFNGLGENBUFFERSPROC, GenBuffers) \
    X(PFNGLBINDBUFFERPROC, BindBuffer) \
    X(PFNGLBUFFERDATAPROC, BufferData) \
    X(PFNGLDELETEBUFFERSPROC, DeleteBuffers) \
    X(PFNGLACTIVETEXTUREPROC, ActiveTexture)
#define HYENA_GL_FRAMEBUFFER_FUNCTIONS(X) \
    X(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers) \
    X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer) \
    X(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, CheckFramebufferStatus) \
    X(PFNGLGENRENDERBUFFERSPROC, GenRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC, BindRenderbuffer) \
    X(PFNGLRENDERBUFFERSTORAGEPROC, RenderbufferStorage) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, FramebufferRenderbuffer) \
    X(PFNGLDELETERENDERBUFFERSPROC, DeleteRenderbuffers)
#define HYENA_GL_DECLARE(type, name) extern type qgl##name;
HYENA_GL_FUNCTIONS(HYENA_GL_DECLARE)
HYENA_GL_FRAMEBUFFER_FUNCTIONS(HYENA_GL_DECLARE)
#undef HYENA_GL_DECLARE
#endif

void Hyena_GLInit(void);
void Hyena_GLShutdown(void);

extern cvar_t vid_render_scale;
void Hyena_GLBeginScene(int width, int height);
