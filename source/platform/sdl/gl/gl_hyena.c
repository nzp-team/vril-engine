/*
Copyright (C) 1996-1997 Id Software, Inc.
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

#include "../../../nzportable_def.h"
#include "../../../render/r_pixels.h"
#include "../../../render/r_texture.h"
#include "../sdl_local.h"
#include "gl_api.h"
#include "gl_shaders.h"
#include <stddef.h>

#ifndef __EMSCRIPTEN__
#define HYENA_GL_DEFINE(type, name) type qgl##name;
HYENA_GL_FUNCTIONS(HYENA_GL_DEFINE)
HYENA_GL_FRAMEBUFFER_FUNCTIONS(HYENA_GL_DEFINE)
#undef HYENA_GL_DEFINE
#endif

#define HYENA_MATRIX_DEPTH 32
#define HYENA_ATTRIBUTE_COUNT 3

cvar_t vid_render_scale = { "vid_render_scale", "100", CVAR_ARCHIVE };

static qboolean framebuffer_supported, packed_depth_stencil, scene_active;
static GLuint scene_framebuffer, scene_texture, scene_depth;
static int scene_width, scene_height;
static int output_width, output_height, scene_size_limit;

static float matrices[2][HYENA_MATRIX_DEPTH][16];
static unsigned matrix_depth[2];
static int matrix_mode;
static qboolean matrices_dirty = true;
static float current_color[4] = { 1, 1, 1, 1 };
static float texture_transform[4] = { 1, 1, 0, 0 };
static float fog_color[4] = { 0.5f, 0.5f, 0.5f, 1 };
static float fog_start, fog_end = 1, alpha_threshold = 0.666f;
static float hyena_blend_alpha = 1;
static qboolean textured = true, alpha_test = true, fog_enabled, modulate = true;
static GLuint program, white_texture, streams[HYENA_ATTRIBUTE_COUNT], stream_indices, quad_indices;
static GLuint bound_array, bound_indices;
static int quad_capacity;
static int hyena_vertex_mode;
static vec3_t hyena_translation, hyena_scale;
static hyena_colored_vertex_t * hyena_2d_vertices;
static int hyena_2d_capacity;
static GLint uniform_mvp, uniform_modelview, uniform_uv, uniform_fog, uniform_params, uniform_flags, uniform_scale,
    uniform_alpha;
static float uploaded_uv[4], uploaded_fog[4], uploaded_params[4], uploaded_flags[4], uploaded_color[4];
static float uploaded_scale, uploaded_alpha;
static qboolean uniforms_valid, color_valid;

typedef struct {
    GLuint buffer;
    uintptr_t offset;
    GLenum type;
    int size, stride;
    GLboolean normalized, enabled, valid;
} hyena_attribute_state_t;

static hyena_attribute_state_t attributes[HYENA_ATTRIBUTE_COUNT];

struct hyena_buffer_s {
    int target;
    size_t size;
    void * data;
    qboolean owned;
    GLuint gpu;
};

static void Hyena_GLPresentScene(void);
static void Hyena_GLFreeScene(void);

static void
Hyena_MatrixIdentity(float * m)
{
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1;
}

static void
Hyena_MatrixMultiply(float * out, const float * a, const float * b)
{
    float result[16];
    int row, column, k;
    for (column = 0; column < 4; ++column)
        for (row = 0; row < 4; ++row) {
            float value = 0;
            for (k = 0; k < 4; ++k)
                value += a[k * 4 + row] * b[column * 4 + k];
            result[column * 4 + row] = value;
        }
    memcpy(out, result, sizeof(result));
}

static float *
Hyena_CurrentMatrix(void)
{
    return matrices[matrix_mode][matrix_depth[matrix_mode]];
}

void
Hyena_MatrixMode(int mode)
{
    matrix_mode = mode == HYE_PROJECTION ? 1 : 0;
}

void
Hyena_LoadIdentity(void)
{
    Hyena_MatrixIdentity(Hyena_CurrentMatrix());
    matrices_dirty = true;
}

void
Hyena_LoadMatrix(const float * m)
{
    memcpy(Hyena_CurrentMatrix(), m, 16 * sizeof(float));
    matrices_dirty = true;
}

void
Hyena_GetMatrix(float * m)
{
    memcpy(m, Hyena_CurrentMatrix(), 16 * sizeof(float));
}

void
Hyena_PushMatrix(void)
{
    unsigned depth = matrix_depth[matrix_mode];
    if (depth + 1 >= HYENA_MATRIX_DEPTH)
        Sys_Error("Hyena: matrix stack overflow");
    memcpy(matrices[matrix_mode][depth + 1], Hyena_CurrentMatrix(), 16 * sizeof(float));
    ++matrix_depth[matrix_mode];
}

void
Hyena_PopMatrix(void)
{
    if (!matrix_depth[matrix_mode])
        Sys_Error("Hyena: matrix stack underflow");
    --matrix_depth[matrix_mode];
    matrices_dirty = true;
}

void
Hyena_MatrixTranslate(float x, float y, float z)
{
    float m[16];
    Hyena_MatrixIdentity(m);
    m[12] = x;
    m[13] = y;
    m[14] = z;
    Hyena_MatrixMultiply(Hyena_CurrentMatrix(), Hyena_CurrentMatrix(), m);
    matrices_dirty = true;
}

void
Hyena_MatrixScale(float x, float y, float z)
{
    float m[16];
    Hyena_MatrixIdentity(m);
    m[0] = x;
    m[5] = y;
    m[10] = z;
    Hyena_MatrixMultiply(Hyena_CurrentMatrix(), Hyena_CurrentMatrix(), m);
    matrices_dirty = true;
}

void
Hyena_MatrixRotate(float degrees, float x, float y, float z)
{
    float m[16], length = sqrtf(x * x + y * y + z * z);
    float c = cosf(degrees * (float) M_PI / 180), s = sinf(degrees * (float) M_PI / 180), t = 1 - c;
    if (!length)
        return;
    x /= length;
    y /= length;
    z /= length;
    Hyena_MatrixIdentity(m);
    m[0] = t * x * x + c;
    m[4] = t * x * y - s * z;
    m[8] = t * x * z + s * y;
    m[1] = t * x * y + s * z;
    m[5] = t * y * y + c;
    m[9] = t * y * z - s * x;
    m[2] = t * x * z - s * y;
    m[6] = t * y * z + s * x;
    m[10] = t * z * z + c;
    Hyena_MatrixMultiply(Hyena_CurrentMatrix(), Hyena_CurrentMatrix(), m);
    matrices_dirty = true;
}

void
Hyena_Frustum(float l, float r, float b, float t, float n, float f)
{
    float m[16] = { 0 };
    if (r == l || t == b || f == n || n <= 0 || f <= 0)
        Sys_Error("Hyena: invalid frustum");
    m[0] = 2 * n / (r - l);
    m[5] = 2 * n / (t - b);
    m[8] = (r + l) / (r - l);
    m[9] = (t + b) / (t - b);
    m[10] = -(f + n) / (f - n);
    m[11] = -1;
    m[14] = -2 * f * n / (f - n);
    Hyena_MatrixMultiply(Hyena_CurrentMatrix(), Hyena_CurrentMatrix(), m);
    matrices_dirty = true;
}

void
Hyena_UpdateMatrices(void)
{

}

void
Hyena_LoadViewMatrix(const float * m)
{
    Hyena_LoadMatrix(m);
}

void
Hyena_FlushMatrices(void)
{
}

static void
Hyena_BindBuffer(GLenum target, GLuint buffer)
{
    GLuint * bound = target == GL_ARRAY_BUFFER ? &bound_array : &bound_indices;
    if (*bound != buffer) {
        qglBindBuffer(target, buffer);
        *bound = buffer;
    }
}

static GLuint
Hyena_UploadStream(int attribute, const void * data, size_t bytes)
{
    if (!streams[attribute])
        qglGenBuffers(1, &streams[attribute]);
    Hyena_BindBuffer(GL_ARRAY_BUFFER, streams[attribute]);
    qglBufferData(GL_ARRAY_BUFFER, bytes, data, GL_STREAM_DRAW);
    return streams[attribute];
}

static GLenum
Hyena_ArrayType(int type)
{
    return type == HYE_SHORT ? GL_SHORT : type == HYE_UBYTE ? GL_UNSIGNED_BYTE : GL_FLOAT;
}

static int
Hyena_ComponentSize(int type)
{
    return type == HYE_SHORT ? sizeof(short) : type == HYE_UBYTE ? 1 : sizeof(float);
}

static const void *
Hyena_ArrayPointer(const hyena_array_t * array)
{
    return array->buffer ? (const byte *) array->buffer->data + (size_t) array->data : array->data;
}

static qboolean
Hyena_HasArray(const hyena_array_t * array)
{
    return array->data || array->buffer;
}

static void
Hyena_SetAttribute(int index, GLuint buffer, uintptr_t offset, const hyena_array_t * array, int size)
{
    hyena_attribute_state_t * old = attributes + index;
    GLenum type = Hyena_ArrayType(array->type);
    GLboolean normalized = index == 2 && type != GL_FLOAT;
    if (!old->enabled) {
        qglEnableVertexAttribArray(index);
        old->enabled = true;
    }
    if (!old->valid || old->buffer != buffer || old->offset != offset || old->type != type || old->size != size ||
        old->stride != array->stride || old->normalized != normalized) {
        Hyena_BindBuffer(GL_ARRAY_BUFFER, buffer);
        qglVertexAttribPointer(index, size, type, normalized, array->stride, (const void *) offset);
        old->buffer = buffer;
        old->offset = offset;
        old->type = type;
        old->size = size;
        old->stride = array->stride;
        old->normalized = normalized;
        old->valid = true;
    }
}

static void
Hyena_DisableAttribute(int index)
{
    if (attributes[index].enabled) {
        qglDisableVertexAttribArray(index);
        attributes[index].enabled = false;
    }
}

static void
Hyena_PrepareArrays(const hyena_arrays_t * arrays)
{
    const hyena_array_t * list[3] = { &arrays->position, &arrays->uv, &arrays->color };
    const int components[3] = { 3, 2, 4 };
    qboolean present[3] = { true, Hyena_HasArray(&arrays->uv), Hyena_HasArray(&arrays->color) };
    uintptr_t low = (uintptr_t) Hyena_ArrayPointer(&arrays->position), high = low;
    int i, stride = arrays->position.stride;
    qboolean interleaved = stride > 0 && !arrays->position.buffer;
    if (arrays->count <= 0)
        Sys_Error("Hyena: missing vertex count");
    for (i = 0; i < 3; ++i)
        if (present[i]) {
            uintptr_t pointer = (uintptr_t) Hyena_ArrayPointer(list[i]);
            uintptr_t end = pointer + components[i] * Hyena_ComponentSize(list[i]->type);
            interleaved = interleaved && !list[i]->buffer && list[i]->stride == stride;
            if (pointer < low)
                low = pointer;
            if (end > high)
                high = end;
        }
    interleaved = interleaved && high - low <= (uintptr_t) stride;
    if (interleaved)
        Hyena_UploadStream(0, (const void *) low, (arrays->count - 1) * (size_t) stride + high - low);
    for (i = 0; i < 3; ++i) {
        const hyena_array_t * array = list[i];
        GLuint buffer;
        uintptr_t offset;
        if (!present[i]) {
            Hyena_DisableAttribute(i);
            continue;
        }
        if (interleaved) {
            buffer = streams[0];
            offset = (uintptr_t) Hyena_ArrayPointer(array) - low;
        } else if (array->buffer) {
            buffer = array->buffer->gpu;
            offset = (uintptr_t) array->data;
        } else {
            size_t element = components[i] * Hyena_ComponentSize(array->type);
            size_t bytes = (arrays->count - 1) * (size_t) (array->stride ? array->stride : element) + element;
            buffer = Hyena_UploadStream(i, array->data, bytes);
            offset = 0;
        }
        Hyena_SetAttribute(i, buffer, offset, array, components[i]);
    }
    if (!present[2] && (!color_valid || memcmp(uploaded_color, current_color, sizeof(current_color)))) {
        qglVertexAttrib4fv(2, current_color);
        memcpy(uploaded_color, current_color, sizeof(current_color));
        color_valid = true;
    }
}

static void
Hyena_UpdateUniformVector(GLint location, const float * value, float * previous)
{
    if (uniforms_valid && !memcmp(value, previous, 4 * sizeof(float)))
        return;

    qglUniform4fv(location, 1, value);
    memcpy(previous, value, 4 * sizeof(float));
}

static void
Hyena_PrepareUniforms(float scale)
{
    float params[4] = { fog_start, fog_end, alpha_threshold, textured ? 1 : 0 };
    float flags[4] = { modulate ? 1 : 0, fog_enabled ? 1 : 0, alpha_test ? 1 : 0, 0 };
    if (matrices_dirty) {
        float mvp[16];
        Hyena_MatrixMultiply(mvp, matrices[1][matrix_depth[1]], matrices[0][matrix_depth[0]]);
        qglUniformMatrix4fv(uniform_mvp, 1, GL_FALSE, mvp);
        qglUniformMatrix4fv(uniform_modelview, 1, GL_FALSE, matrices[0][matrix_depth[0]]);
        matrices_dirty = false;
    }
    Hyena_UpdateUniformVector(uniform_uv, texture_transform, uploaded_uv);
    Hyena_UpdateUniformVector(uniform_fog, fog_color, uploaded_fog);
    Hyena_UpdateUniformVector(uniform_params, params, uploaded_params);
    Hyena_UpdateUniformVector(uniform_flags, flags, uploaded_flags);
    if (!uniforms_valid || scale != uploaded_scale) {
        qglUniform1f(uniform_scale, scale);
        uploaded_scale = scale;
    }
    if (!uniforms_valid || hyena_blend_alpha != uploaded_alpha) {
        qglUniform1f(uniform_alpha, hyena_blend_alpha);
        uploaded_alpha = hyena_blend_alpha;
    }
    uniforms_valid = true;
}

static GLuint
Hyena_CompileShader(GLenum type, const char * prefix, const char * source)
{
    const GLchar * parts[2] = { prefix, source };
    GLuint shader = qglCreateShader(type);
    GLint status;
    char log[4096];
    qglShaderSource(shader, 2, parts, NULL);
    qglCompileShader(shader);
    qglGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (!status) {
        qglGetShaderInfoLog(shader, sizeof(log), NULL, log);
        Sys_Error("Hyena shader compilation failed: %s", log);
    }
    return shader;
}

void
Hyena_GLInit(void)
{
    const char *vertex_prefix, *fragment_prefix;
    GLuint vertex, fragment;
    GLint status;
    char log[4096];
    const byte white[4] = { 255, 255, 255, 255 };
#ifndef __EMSCRIPTEN__
#define HYENA_GL_LOAD(type, name) \
    qgl##name = (type) SDL_GL_GetProcAddress("gl" #name); \
    if (!qgl##name) \
        Sys_Error("OpenGL 2.1 entry point missing: gl%s", #name);
    HYENA_GL_FUNCTIONS(HYENA_GL_LOAD)
#undef HYENA_GL_LOAD
    framebuffer_supported = SDL_GL_ExtensionSupported("GL_ARB_framebuffer_object") ||
                            SDL_GL_ExtensionSupported("GL_EXT_framebuffer_object");
    packed_depth_stencil = SDL_GL_ExtensionSupported("GL_ARB_framebuffer_object") ||
                           SDL_GL_ExtensionSupported("GL_EXT_packed_depth_stencil");
    if (framebuffer_supported) {
        const char * suffix = SDL_GL_ExtensionSupported("GL_ARB_framebuffer_object") ? "" : "EXT";
        char name[64];
#define HYENA_GL_LOAD_FRAMEBUFFER(type, function) \
    snprintf(name, sizeof(name), "gl%s%s", #function, suffix); \
    qgl##function = (type) SDL_GL_GetProcAddress(name); \
    if (!qgl##function) \
        framebuffer_supported = false;
        HYENA_GL_FRAMEBUFFER_FUNCTIONS(HYENA_GL_LOAD_FRAMEBUFFER)
#undef HYENA_GL_LOAD_FRAMEBUFFER
    }
    vertex_prefix = fragment_prefix = "#version 120\n#define HYE_PRECISION\n";
#else
    GLint range[2], precision;
    framebuffer_supported = packed_depth_stencil = true;
    glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, range, &precision);
    vertex_prefix = precision ? "#version 100\nprecision highp float;\n#define HYE_PRECISION highp\n"
                              : "#version 100\nprecision highp float;\n#define HYE_PRECISION mediump\n";
    fragment_prefix = precision ? "#version 100\nprecision highp float;\n#define HYE_PRECISION highp\n"
                                : "#version 100\nprecision mediump float;\n#define HYE_PRECISION mediump\n";
#endif
    vertex = Hyena_CompileShader(GL_VERTEX_SHADER, vertex_prefix, hyena_vertex_shader);
    fragment = Hyena_CompileShader(GL_FRAGMENT_SHADER, fragment_prefix, hyena_fragment_shader);
    program = qglCreateProgram();
    qglAttachShader(program, vertex);
    qglAttachShader(program, fragment);
    qglBindAttribLocation(program, 0, "a_position");
    qglBindAttribLocation(program, 1, "a_uv");
    qglBindAttribLocation(program, 2, "a_color");
    qglLinkProgram(program);
    qglGetProgramiv(program, GL_LINK_STATUS, &status);
    if (!status) {
        qglGetProgramInfoLog(program, sizeof(log), NULL, log);
        Sys_Error("Hyena shader link failed: %s", log);
    }
    qglDeleteShader(vertex);
    qglDeleteShader(fragment);
    qglUseProgram(program);
    uniform_mvp = qglGetUniformLocation(program, "u_mvp");
    uniform_modelview = qglGetUniformLocation(program, "u_modelview");
    uniform_uv = qglGetUniformLocation(program, "u_uv");
    uniform_params = qglGetUniformLocation(program, "u_params");
    uniform_flags = qglGetUniformLocation(program, "u_flags");
    uniform_scale = qglGetUniformLocation(program, "u_scale");
    uniform_fog = qglGetUniformLocation(program, "u_fog_color");
    uniform_alpha = qglGetUniformLocation(program, "u_alpha_scale");
    qglUniform1i(qglGetUniformLocation(program, "u_texture"), 0);
    qglActiveTexture(GL_TEXTURE0);
    Hyena_MatrixIdentity(matrices[0][0]);
    Hyena_MatrixIdentity(matrices[1][0]);
    memset(matrix_depth, 0, sizeof(matrix_depth));
    matrix_mode = 0;
    matrices_dirty = true;
    uniforms_valid = color_valid = false;
    memset(attributes, 0, sizeof(attributes));
    bound_array = bound_indices = 0;
    glGenTextures(1, &white_texture);
    glBindTexture(GL_TEXTURE_2D, white_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    Con_SafePrintf("SDL Hyena shader pipeline: %s / %s\n", glGetString(GL_VERSION),
                   glGetString(GL_SHADING_LANGUAGE_VERSION));
}

void
Hyena_GLShutdown(void)
{
    Hyena_GLFreeScene();
    qglDeleteBuffers(HYENA_ATTRIBUTE_COUNT, streams);
    memset(streams, 0, sizeof(streams));
    if (stream_indices)
        qglDeleteBuffers(1, &stream_indices);
    if (quad_indices)
        qglDeleteBuffers(1, &quad_indices);
    stream_indices = quad_indices = 0;
    quad_capacity = 0;
    free(hyena_2d_vertices);
    hyena_2d_vertices = NULL;
    hyena_2d_capacity = 0;
    if (white_texture)
        glDeleteTextures(1, &white_texture);
    white_texture = 0;
    if (program)
        qglDeleteProgram(program);
    program = 0;
}

hyena_buffer_t *
Hyena_CreateBuffer(int target, const void * data, size_t size)
{
    hyena_buffer_t * buffer = calloc(1, sizeof(*buffer));
    if (!buffer)
        Sys_Error("Hyena: out of buffer memory");
    buffer->target = target;
    if (size)
        Hyena_UpdateBuffer(buffer, data, size);
    return buffer;
}

static GLenum
Hyena_BufferTarget(const hyena_buffer_t * buffer)
{
    return buffer->target == HYE_ARRAY_BUFFER ? GL_ARRAY_BUFFER : GL_ELEMENT_ARRAY_BUFFER;
}

static void
Hyena_UploadBuffer(hyena_buffer_t * buffer)
{
    GLenum target = Hyena_BufferTarget(buffer);
    if (!buffer->gpu)
        qglGenBuffers(1, &buffer->gpu);
    Hyena_BindBuffer(target, buffer->gpu);
    qglBufferData(target, buffer->size, buffer->data,
                  buffer->target == HYE_INDEX_BUFFER ? GL_STREAM_DRAW : GL_STATIC_DRAW);
}

void
Hyena_UpdateBuffer(hyena_buffer_t * buffer, const void * data, size_t size)
{
    if (buffer->owned)
        free(buffer->data);
    buffer->owned = buffer->target == HYE_ARRAY_BUFFER;
    if (buffer->owned) {
        buffer->data = size ? malloc(size) : NULL;
        if (size && !buffer->data)
            Sys_Error("Hyena: out of vertex memory");
        if (size && data)
            memcpy(buffer->data, data, size);
    } else
        buffer->data = (void *) data;
    buffer->size = size;
    if (data)
        Hyena_UploadBuffer(buffer);
}

void *
Hyena_MapBuffer(hyena_buffer_t * buffer)
{
    return buffer->data;
}

void
Hyena_UnmapBuffer(hyena_buffer_t * buffer)
{
    if (buffer)
        Hyena_UploadBuffer(buffer);
}

void
Hyena_DestroyBuffer(hyena_buffer_t * buffer)
{
    int i;
    if (!buffer)
        return;
    if (buffer->gpu) {
        if (bound_array == buffer->gpu)
            Hyena_BindBuffer(GL_ARRAY_BUFFER, 0);
        if (bound_indices == buffer->gpu)
            Hyena_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        for (i = 0; i < HYENA_ATTRIBUTE_COUNT; ++i)
            if (attributes[i].buffer == buffer->gpu)
                attributes[i].valid = false;
        qglDeleteBuffers(1, &buffer->gpu);
    }
    if (buffer->owned)
        free(buffer->data);
    free(buffer);
}

static GLenum
Hyena_ArrayMode(int mode)
{
    switch (mode) {
    case HYE_TRIANGLE_FAN:
        return GL_TRIANGLE_FAN;
    case HYE_TRIANGLE_STRIP:
        return GL_TRIANGLE_STRIP;
    case HYE_LINE_STRIP:
        return GL_LINE_STRIP;
    default:
        return GL_TRIANGLES;
    }
}

static void
Hyena_DrawQuads(int count)
{
    int i;
    if (count % 4 || count > 65536)
        Sys_Error("Hyena: invalid quad batch");
    if (count > quad_capacity) {
        unsigned short * indices = malloc(count / 4 * 6 * sizeof(*indices));
        if (!indices)
            Sys_Error("Hyena: out of quad indices");
        for (i = 0; i < count / 4; ++i) {
            int v = i * 4, j = i * 6;
            indices[j] = v;
            indices[j + 1] = v + 1;
            indices[j + 2] = v + 2;
            indices[j + 3] = v;
            indices[j + 4] = v + 2;
            indices[j + 5] = v + 3;
        }
        if (!quad_indices)
            qglGenBuffers(1, &quad_indices);
        Hyena_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, quad_indices);
        qglBufferData(GL_ELEMENT_ARRAY_BUFFER, count / 4 * 6 * sizeof(*indices), indices, GL_STATIC_DRAW);
        quad_capacity = count;
        free(indices);
    }
    Hyena_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, quad_indices);
    glDrawElements(GL_TRIANGLES, count / 4 * 6, GL_UNSIGNED_SHORT, 0);
}

void
Hyena_BeginArrays(int mask)
{
    (void) mask;
}

void
Hyena_EndArrays(void)
{
}

void
Hyena_DrawArrays(int mode, const hyena_arrays_t * arrays, int count)
{
    if (!count)
        return;
    Hyena_PrepareArrays(arrays);
    Hyena_PrepareUniforms(arrays->scale ? arrays->scale : 1);
    if (mode == HYE_QUADS)
        Hyena_DrawQuads(count);
    else
        glDrawArrays(Hyena_ArrayMode(mode), 0, count);
}

void
Hyena_DrawElements(int mode, const hyena_arrays_t * arrays, int count, hyena_buffer_t * indices, size_t offset)
{
    if (!count)
        return;
    if (offset + count * sizeof(unsigned short) > indices->size)
        Sys_Error("Hyena: index range outside buffer");
    Hyena_PrepareArrays(arrays);
    Hyena_PrepareUniforms(arrays->scale ? arrays->scale : 1);
    if (mode == HYE_QUADS) {
        const unsigned short * source = (const unsigned short *) ((const byte *) indices->data + offset);
        unsigned short * triangles;
        int i;
        if (count % 4)
            Sys_Error("Hyena: invalid indexed quads");
        triangles = malloc(count / 4 * 6 * sizeof(*triangles));
        if (!triangles)
            Sys_Error("Hyena: out of quad memory");
        for (i = 0; i < count / 4; ++i) {
            int j = i * 6, k = i * 4;
            triangles[j] = source[k];
            triangles[j + 1] = source[k + 1];
            triangles[j + 2] = source[k + 2];
            triangles[j + 3] = source[k];
            triangles[j + 4] = source[k + 2];
            triangles[j + 5] = source[k + 3];
        }
        if (!stream_indices)
            qglGenBuffers(1, &stream_indices);
        Hyena_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, stream_indices);
        qglBufferData(GL_ELEMENT_ARRAY_BUFFER, count / 4 * 6 * sizeof(*triangles), triangles, GL_STREAM_DRAW);
        free(triangles);
        glDrawElements(GL_TRIANGLES, count / 4 * 6, GL_UNSIGNED_SHORT, 0);
    } else {
        Hyena_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices->gpu);
        glDrawElements(Hyena_ArrayMode(mode), count, GL_UNSIGNED_SHORT, (const void *) offset);
    }
}

static GLuint hyena_texture_objects[HYENA_MAX_TEXTURES];
static GLuint current_gl_id;

static int
Hyena_GLFilter(int filter)
{
    static const int filters[] = { GL_NEAREST,
                                   GL_LINEAR,
                                   GL_NEAREST_MIPMAP_NEAREST,
                                   GL_LINEAR_MIPMAP_NEAREST,
                                   GL_NEAREST_MIPMAP_LINEAR,
                                   GL_LINEAR_MIPMAP_LINEAR };

    return filters[filter];
}

void
Hyena_BackendTextureFilter(int texture, int min_filter, int mag_filter)
{
    GLuint object = hyena_texture_objects[texture];

    if (current_gl_id != object) {
        glBindTexture(GL_TEXTURE_2D, object);
        current_gl_id = object;
    }
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, Hyena_GLFilter(min_filter));
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, Hyena_GLFilter(mag_filter));
}

void
Hyena_BackendBindTexture(int texture, int min_filter, int mag_filter)
{
    if (current_gl_id == hyena_texture_objects[texture])
        return;

    Hyena_BackendTextureFilter(texture, min_filter, mag_filter);
}

void
Hyena_BackendDestroyTexture(int texture)
{
    glDeleteTextures(1, &hyena_texture_objects[texture]);
    hyena_texture_objects[texture] = 0;
    current_gl_id = (GLuint) -1;
}

void
Hyena_BackendInitTextureResources(void)
{
    Hyena_ResetTextureRegistry();
    Hyena_InitTextureSettings("1024", true, HYENA_MAX_TEXTURES);
}

void
Hyena_BackendUploadLevel(int texture, int level, int storage, int width, int height, int x, int y, qboolean replace,
                         const void * pixels)
{
    int format = storage == HYE_PIXELS_L8 ? GL_LUMINANCE : GL_RGBA;
    int type = storage == HYE_PIXELS_RGBA5551   ? GL_UNSIGNED_SHORT_5_5_5_1
               : storage == HYE_PIXELS_RGBA4444 ? GL_UNSIGNED_SHORT_4_4_4_4
                                                : GL_UNSIGNED_BYTE;
    GLint alignment;

    glBindTexture(GL_TEXTURE_2D, hyena_texture_objects[texture]);
    current_gl_id = hyena_texture_objects[texture];

    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (replace)
        glTexImage2D(GL_TEXTURE_2D, level, format, width, height, 0, format, type, pixels);
    else
        glTexSubImage2D(GL_TEXTURE_2D, level, x, y, width, height, format, type, pixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
}

void
Hyena_BackendUploadTexture(int texture, const hyena_texture_desc_t * desc)
{
    if (!hyena_textures[texture].used)
        glGenTextures(1, &hyena_texture_objects[texture]);
    Hyena_PrepareTextureUpload(texture, desc, HYE_PIXELS_RGBA5551, Hyena_BackendUploadLevel);
    if (!desc->lightmap)
        modulate = true;
}

void
Hyena_SetColor(float r, float g, float b, float a)
{
    current_color[0] = r;
    current_color[1] = g;
    current_color[2] = b;
    current_color[3] = a;
}

void
Hyena_SetCurrentColor(float r, float g, float b, float a)
{
    Hyena_SetColor(r, g, b, a);
}

void
Hyena_SetTextureMode(int mode)
{
    modulate = mode == HYE_MODULATE;
}

void
Hyena_SetShadeMode(int mode)
{
    (void) mode;
}

static GLenum
Hyena_ResolveCapability(int capability)
{
    switch (capability) {
    case HYE_BLEND:
        return GL_BLEND;
    case HYE_DEPTH_TEST:
        return GL_DEPTH_TEST;
    case HYE_CULL_FACE:
        return GL_CULL_FACE;
    default:
        Sys_Error("Hyena: unknown capability %d", capability);
    }
    return 0;
}

void
Hyena_EnableCapability(int capability)
{
    if (capability == HYE_TEXTURE_2D)
        textured = true;
    else if (capability == HYE_ALPHA_TEST)
        alpha_test = true;
    else
        glEnable(Hyena_ResolveCapability(capability));
}

void
Hyena_DisableCapability(int capability)
{
    if (capability == HYE_TEXTURE_2D)
        textured = false;
    else if (capability == HYE_ALPHA_TEST)
        alpha_test = false;
    else
        glDisable(Hyena_ResolveCapability(capability));
}

void
Hyena_DepthMask(qboolean value)
{
    glDepthMask(value ? GL_TRUE : GL_FALSE);
}

static GLenum
Hyena_ResolveBlend(int blend)
{
    switch (blend) {
    case HYE_ZERO:
        return GL_ZERO;
    case HYE_ONE:
        return GL_ONE;
    case HYE_SRC_ALPHA:
        return GL_SRC_ALPHA;
    case HYE_ONE_MINUS_SRC_ALPHA:
        return GL_ONE_MINUS_SRC_ALPHA;
    case HYE_DST_COLOR:
        return GL_DST_COLOR;
    case HYE_SRC_COLOR:
        return GL_SRC_COLOR;
    case HYE_ONE_MINUS_SRC_COLOR:
        return GL_ONE_MINUS_SRC_COLOR;
    default:
        Sys_Error("Hyena: unknown blend %d", blend);
    }
    return GL_ONE;
}

void
Hyena_SetBlendFunction(int source, int destination)
{
    hyena_blend_alpha = 1;
    glBlendFunc(Hyena_ResolveBlend(source), Hyena_ResolveBlend(destination));
}

static void
Hyena_GLDepthRange(double near_value, double far_value)
{
#ifdef __EMSCRIPTEN__
    glDepthRangef(near_value, far_value);
#else
    glDepthRange(near_value, far_value);
#endif
}

void
Hyena_SetDepthRange(float n, float f)
{
    double range = gldepthmax - gldepthmin;
    Hyena_GLDepthRange(gldepthmin + n * range, gldepthmin + f * range);
}

void
Hyena_ResetDepthRange(void)
{
    Hyena_GLDepthRange(gldepthmin + 0.3f * (gldepthmax - gldepthmin), gldepthmax);
}

void
Hyena_SetDepthOffset(float offset)
{
    if (offset) {
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(offset, offset);
    } else
        glDisable(GL_POLYGON_OFFSET_FILL);
}

void
Hyena_DepthFunction(int function)
{
    if (function == HYE_EQUAL)
        glDepthFunc(GL_EQUAL);
    else if (function == HYE_GEQUAL || gldepthmin > gldepthmax)
        glDepthFunc(GL_GEQUAL);
    else
        glDepthFunc(GL_LEQUAL);
}

void
Hyena_AlphaFunction(int function, float value)
{
    (void) function;
    alpha_threshold = value;
}

void
Hyena_TextureFilter(int filter)
{
    int mode = filter == HYE_FILTER_LINEAR ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mode);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mode);
}

void
Hyena_TextureTransform(float uscale, float vscale, float uoffset, float voffset)
{
    texture_transform[0] = uscale;
    texture_transform[1] = vscale;
    texture_transform[2] = uoffset;
    texture_transform[3] = voffset;
}

void
Hyena_TextureAlpha(float alpha)
{
    Hyena_SetColor(1, 1, 1, alpha);
    modulate = true;
}

void
Hyena_BlendConstant(float alpha)
{
    hyena_blend_alpha = alpha;
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void
Hyena_FogSet(bool world, float start, float end, float r, float g, float b, float a)
{
    fog_start = start;
    fog_end = end;
    fog_color[0] = world ? 0.5f : r * 0.01f;
    fog_color[1] = world ? 0.5f : g * 0.01f;
    fog_color[2] = world ? 0.5f : b * 0.01f;
    fog_color[3] = a;
}

void
Hyena_FogEnable(void)
{
    fog_enabled = true;
}

void
Hyena_FogDisable(void)
{
    fog_enabled = false;
}

void
Hyena_FogInit(void)
{
}

void
Hyena_Set2D(void)
{
    float m[16];
    qboolean present = scene_active;

    if (present) {
        qglBindFramebuffer(GL_FRAMEBUFFER, 0);
        scene_active = false;
    }
    Hyena_MatrixIdentity(m);
    m[0] = 2.0f / vid.width;
    m[5] = -2.0f / vid.height;
    m[10] = -2.0f / 199998;
    m[12] = -1;
    m[13] = 1;
    Hyena_MatrixMode(HYE_PROJECTION);
    Hyena_LoadMatrix(m);
    Hyena_MatrixMode(HYE_MODELVIEW);
    Hyena_LoadIdentity();
    glViewport(glx, gly, glwidth, glheight);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    if (present)
        Hyena_GLPresentScene();
}

void
Hyena_BeginVertices(int mode)
{
    hyena_vertex_mode = mode;
    VectorClear(hyena_translation);
    hyena_scale[0] = hyena_scale[1] = hyena_scale[2] = 1;
}

void
Hyena_Translate(float x, float y, float z)
{
    hyena_translation[0] = x;
    hyena_translation[1] = y;
    hyena_translation[2] = z;
}

void
Hyena_Scale(float x, float y, float z)
{
    hyena_scale[0] = x;
    hyena_scale[1] = y;
    hyena_scale[2] = z;
}

void
Hyena_RotateXYZ(float x, float y, float z)
{
    (void) x;
    (void) y;
    (void) z;
}

void
Hyena_RotateZYX(float z, float y, float x)
{
    (void) x;
    (void) y;
    (void) z;
}

vertex_t *
Hyena_AllocateMemoryForVertices(int count)
{
    return malloc(count * sizeof(vertex_t));
}

void
Hyena_2DTextureCoord(vertex_t * v, float u, float w)
{
    v->uv.u = u;
    v->uv.v = w;
}

void
Hyena_VertexXYZ(vertex_t * v, float x, float y, float z)
{
    v->xyz.x = x;
    v->xyz.y = y;
    v->xyz.z = z;
}

void
Hyena_DrawVertices(vertex_t * vertices, int count, int texture_precision, int vertex_precision)
{
    int i;
    hyena_arrays_t arrays = { 0 };
    qboolean was_textured = textured;
    (void) vertex_precision;
    if (count <= 0) {
        free(vertices);
        return;
    }
    for (i = 0; i < count; ++i) {
        vertices[i].xyz.x = vertices[i].xyz.x * hyena_scale[0] + hyena_translation[0];
        vertices[i].xyz.y = vertices[i].xyz.y * hyena_scale[1] + hyena_translation[1];
        vertices[i].xyz.z = vertices[i].xyz.z * hyena_scale[2] + hyena_translation[2];
    }
    arrays.position.data = &vertices[0].xyz;
    arrays.position.stride = sizeof(*vertices);
    textured = texture_precision != HYE_TEXTURE_NOTEXTURE;
    if (textured) {
        arrays.uv.data = &vertices[0].uv;
        arrays.uv.stride = sizeof(*vertices);
    }
    arrays.count = count;
    Hyena_DrawArrays(hyena_vertex_mode, &arrays, count);
    textured = was_textured;
    free(vertices);
}

void
Hyena_EndVertices(void)
{
}

void
Hyena_DrawIndexedTriangles(const hyena_colored_vertex_t * vertices, int vertex_count, const unsigned short * indices,
                           int index_count, qboolean use_texture)
{
    hyena_arrays_t arrays = { 0 };
    qboolean was_textured = textured;
    if (!index_count)
        return;
    arrays.position.data = vertices[0].xyz;
    arrays.position.stride = sizeof(*vertices);
    arrays.color.data = vertices[0].color;
    arrays.color.stride = sizeof(*vertices);
    arrays.color.type = HYE_UBYTE;
    if (use_texture) {
        arrays.uv.data = vertices[0].uv;
        arrays.uv.stride = sizeof(*vertices);
    }
    arrays.count = vertex_count;
    textured = use_texture;
    Hyena_PrepareArrays(&arrays);
    Hyena_PrepareUniforms(1);
    if (!stream_indices)
        qglGenBuffers(1, &stream_indices);
    Hyena_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, stream_indices);
    qglBufferData(GL_ELEMENT_ARRAY_BUFFER, index_count * sizeof(*indices), indices, GL_STREAM_DRAW);
    glDrawElements(GL_TRIANGLES, index_count, GL_UNSIGNED_SHORT, 0);
    textured = was_textured;
}

void
Hyena_Draw2DQuads(const hyena_2d_quad_t * quads, int count, int texture, unsigned int flags)
{
    static const int corners[6] = { 0, 1, 2, 0, 2, 3 };
    int i, vertex_count = count * 6;
    hyena_arrays_t arrays = { 0 };
    if (!count)
        return;
    if (vertex_count > hyena_2d_capacity) {
        void * resized = realloc(hyena_2d_vertices, vertex_count * sizeof(*hyena_2d_vertices));
        if (!resized)
            Sys_Error("Hyena: out of UI vertices");
        hyena_2d_vertices = resized;
        hyena_2d_capacity = vertex_count;
    }
    for (i = 0; i < vertex_count; ++i) {
        const hyena_2d_quad_t * q = quads + i / 6;
        int corner = corners[i % 6];
        hyena_colored_vertex_t * v = hyena_2d_vertices + i;
        v->xyz[0] = (corner == 0 || corner == 3) ? q->x0 : q->x1;
        v->xyz[1] = corner < 2 ? q->y0 : q->y1;
        v->xyz[2] = 0;
        v->uv[0] = (corner == 0 || corner == 3) ? q->u0 : q->u1;
        v->uv[1] = corner < 2 ? q->v0 : q->v1;
        v->color[0] = q->r;
        v->color[1] = q->g;
        v->color[2] = q->b;
        v->color[3] = q->a;
    }
    textured = (flags & HYE_2D_TEXTURED) != 0;
    if (textured) {
        Hyena_BindTexture(texture);
        modulate = true;
        Hyena_TextureFilter(flags & HYE_2D_LINEAR ? HYE_FILTER_LINEAR : HYE_FILTER_NEAREST);
    }
    if (flags & HYE_2D_BLEND) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    } else
        glDisable(GL_BLEND);
    alpha_test = false;
    arrays.position.data = hyena_2d_vertices[0].xyz;
    arrays.position.stride = sizeof(*hyena_2d_vertices);
    arrays.color.data = hyena_2d_vertices[0].color;
    arrays.color.stride = sizeof(*hyena_2d_vertices);
    arrays.color.type = HYE_UBYTE;
    if (textured) {
        arrays.uv.data = hyena_2d_vertices[0].uv;
        arrays.uv.stride = sizeof(*hyena_2d_vertices);
    }
    arrays.count = vertex_count;
    Hyena_DrawArrays(HYE_TRIANGLES, &arrays, vertex_count);
    Hyena_SetColor(1, 1, 1, 1);
    textured = true;
    glDisable(GL_BLEND);
    alpha_test = true;
}

void
Hyena_InvalidateTextureBinding(void)
{
    current_gl_id = (GLuint) -1;
}

void
Hyena_Viewport(int x, int y, int width, int height)
{
    if (scene_active) {
        int right = (x + width) * scene_width / output_width;
        int top = (y + height) * scene_height / output_height;
        x = x * scene_width / output_width;
        y = y * scene_height / output_height;
        width = right - x;
        height = top - y;
    }
    glViewport(x, y, width, height);
}

void
Hyena_CullFace(qboolean back)
{
    glCullFace(back ? GL_BACK : GL_FRONT);
}

void
Hyena_ClearColor(float r, float g, float b, float a)
{
    glClearColor(r, g, b, a);
}

void
Hyena_Clear(qboolean color, qboolean depth, qboolean stencil)
{
    glClear((color ? GL_COLOR_BUFFER_BIT : 0) | (depth ? GL_DEPTH_BUFFER_BIT : 0) |
            (stencil ? GL_STENCIL_BUFFER_BIT : 0));
}

void
Hyena_DepthBounds(float n, float f)
{
    gldepthmin = n;
    gldepthmax = f;
}

void
Hyena_Finish(void)
{
    glFinish();
}

qboolean
Hyena_ReadPixels(int x, int y, int width, int height, byte * rgba)
{
    glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return true;
}

void
Hyena_SelectDrawBuffer(qboolean front)
{
#ifndef __EMSCRIPTEN__
    glDrawBuffer(front ? GL_FRONT : GL_BACK);
#else
    (void) front;
#endif
}

void
Hyena_SelectReadBuffer(qboolean front)
{
#ifndef __EMSCRIPTEN__
    glReadBuffer(front ? GL_FRONT : GL_BACK);
#else
    (void) front;
#endif
}

void
Hyena_PerspectiveCorrection(qboolean enabled)
{
    (void) enabled;
}

size_t
Hyena_StaticVertexBudget(void)
{
    return 1024 * 1024;
}

qboolean
Hyena_NeedsColorArray(void)
{
    return false;
}

qboolean
Hyena_PackedArraysSupported(void)
{
    return false;
}

qboolean
Hyena_SeparateArrays(void)
{
    return true;
}

qboolean
Hyena_HardwareClipping(void)
{
    return true;
}

qboolean
Hyena_SeparateViewMatrix(void)
{
    return false;
}

void
Hyena_ClipFrustum(float fovy, float aspect, float near_value)
{
    (void) fovy;
    (void) aspect;
    (void) near_value;
}

void
Hyena_SetPalette(const unsigned int * rgba, int count)
{
    (void) rgba;
    (void) count;
}

void
Hyena_MorphWeight(int index, float weight)
{
    Sys_Error("Hyena: packed morphs unavailable");
}

void *
Hyena_AllocateTransient(size_t size)
{
    Sys_Error("Hyena: packed allocation unavailable");
    return NULL;
}

void
Hyena_DrawPacked(int mode, int format, int morphs, int count, const void * vertices, const unsigned short * indices,
                 unsigned int flags)
{
    Sys_Error("Hyena: packed arrays unavailable");
}

void
Hyena_RotationMatrix(float * matrix, float x, float y, float z)
{
    Sys_Error("Hyena: separate view matrix unavailable");
}

qboolean
Hyena_DrawMorphMesh(const hyena_morph_mesh_t * mesh, const byte * first, const byte * second, float blend)
{
    (void) mesh;
    (void) first;
    (void) second;
    (void) blend;
    return false;
}

void
Hyena_AddLightTime(double seconds)
{
    (void) seconds;
}

void
Hyena_InitTextureStorage(void)
{
}

size_t
Hyena_TextureBudget(void)
{
    return 0;
}

int
Hyena_PreferredPaletteBits(void)
{
    return 8;
}

qboolean
Hyena_MorphMeshesSupported(void)
{
    return false;
}

void *
Hyena_AllocateTexturePixels(size_t bytes)
{
    return malloc(bytes);
}

void
Hyena_FreeTexturePixels(void * pixels)
{
    free(pixels);
}

int
Hyena_PreferredLightmapSize(void)
{
    return 256;
}

hyena_texture_format_t
Hyena_PreferredLightmapFormat(void)
{
    return HYE_TEXTURE_RGBA8;
}

unsigned *
Hyena_LightmapScratch(int count)
{
    (void) count;
    return NULL;
}

qboolean
Hyena_AccumulateLightmap(unsigned * dest, const byte * source, int count, unsigned scale, qboolean add)
{
    (void) dest;
    (void) source;
    (void) count;
    (void) scale;
    (void) add;
    return false;
}

void
Hyena_PrepareTextureUpdate(int texture)
{
    (void) texture;
}

void
Hyena_ClipArrays(const hyena_arrays_t * source, hyena_arrays_t * clipped)
{
    *clipped = *source;
}

void
Hyena_BeginModelClipping(void)
{
}

void
Hyena_EndModelClipping(void)
{
}

void
Hyena_ClearMorphMeshes(void)
{
}

static void
Hyena_GLFreeScene(void)
{
    if (scene_framebuffer)
        qglDeleteFramebuffers(1, &scene_framebuffer);
    if (scene_depth)
        qglDeleteRenderbuffers(1, &scene_depth);
    if (scene_texture)
        glDeleteTextures(1, &scene_texture);
    scene_framebuffer = scene_depth = scene_texture = 0;
    scene_width = scene_height = 0;
    scene_active = false;
    Hyena_InvalidateTextureBinding();
}

static qboolean
Hyena_GLCreateScene(int width, int height)
{
    GLenum status;
    GLenum depth_format = GL_DEPTH_COMPONENT16;

    Hyena_GLFreeScene();
    glGenTextures(1, &scene_texture);
    glBindTexture(GL_TEXTURE_2D, scene_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    if (packed_depth_stencil) {
#ifdef __EMSCRIPTEN__
        depth_format = GL_DEPTH_STENCIL_OES;
#else
        depth_format = GL_DEPTH24_STENCIL8;
#endif
    }
    qglGenRenderbuffers(1, &scene_depth);
    qglBindRenderbuffer(GL_RENDERBUFFER, scene_depth);
    qglRenderbufferStorage(GL_RENDERBUFFER, depth_format, width, height);
    qglGenFramebuffers(1, &scene_framebuffer);
    qglBindFramebuffer(GL_FRAMEBUFFER, scene_framebuffer);
    qglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene_texture, 0);
#ifdef __EMSCRIPTEN__
    qglFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, scene_depth);
#else
    qglFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, scene_depth);
    if (packed_depth_stencil)
        qglFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, scene_depth);
#endif
    status = qglCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status == GL_FRAMEBUFFER_COMPLETE) {
        scene_width = width;
        scene_height = height;
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }
    qglBindFramebuffer(GL_FRAMEBUFFER, 0);
    qglBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, white_texture);
    Hyena_InvalidateTextureBinding();

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        Con_Printf("Could not create %dx%d scene framebuffer (0x%x). Using 100%% resolution.\n", width, height, status);
        Hyena_GLFreeScene();
        return false;
    }
    return true;
}

void
Hyena_GLBeginScene(int width, int height)
{
    float scale = vid_render_scale.value;
    int render_width, render_height;

    if (width < 1 || height < 1) {
        if (scene_framebuffer)
            Hyena_GLFreeScene();
        return;
    }
    if (!isfinite(scale))
        scale = 100;
    scale = bound(VID_RENDER_SCALE_MIN, scale, VID_RENDER_SCALE_MAX);
    if (scale != vid_render_scale.value)
        Cvar_SetValue(vid_render_scale.name, scale);

    output_width = width;
    output_height = height;
    if (scale == 100 || envmap) {
        if (scene_framebuffer)
            Hyena_GLFreeScene();
        return;
    }
    if (!framebuffer_supported) {
        Con_Printf("3D resolution scaling requires framebuffer object support. Using 100%% resolution.\n");
        Cvar_SetValue(vid_render_scale.name, 100);
        return;
    }
    if (!scene_size_limit) {
        GLint texture_limit, renderbuffer_limit;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &texture_limit);
        glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &renderbuffer_limit);
        scene_size_limit = texture_limit < renderbuffer_limit ? texture_limit : renderbuffer_limit;
    }
    scale *= 0.01f;
    if (width * scale > scene_size_limit)
        scale = (float) scene_size_limit / width;
    if (height * scale > scene_size_limit)
        scale = (float) scene_size_limit / height;
    render_width = (int) (width * scale + 0.5f);
    render_height = (int) (height * scale + 0.5f);
    if (render_width < 1)
        render_width = 1;
    if (render_height < 1)
        render_height = 1;
    if (render_width != scene_width || render_height != scene_height) {
        if (!Hyena_GLCreateScene(render_width, render_height)) {
            Cvar_SetValue(vid_render_scale.name, 100);
            return;
        }
    }
    qglBindFramebuffer(GL_FRAMEBUFFER, scene_framebuffer);
    scene_active = true;
}

static void
Hyena_GLPresentScene(void)
{
    static const float uv[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };
    float positions[4][3] = { { 0, 0, 0 }, { vid.width, 0, 0 }, { vid.width, vid.height, 0 }, { 0, vid.height, 0 } };
    hyena_arrays_t arrays = { 0 };
    float saved_uv[4], saved_alpha = hyena_blend_alpha;
    qboolean saved_textured = textured, saved_alpha_test = alpha_test;
    qboolean saved_fog = fog_enabled, saved_modulate = modulate;
    GLboolean blend = glIsEnabled(GL_BLEND);
    GLint filter = r_retro.value && scene_width < output_width ? GL_NEAREST : GL_LINEAR;

    memcpy(saved_uv, texture_transform, sizeof(saved_uv));
    Hyena_TextureTransform(1, 1, 0, 0);
    textured = true;
    alpha_test = fog_enabled = modulate = false;
    hyena_blend_alpha = 1;
    glDisable(GL_BLEND);
    glBindTexture(GL_TEXTURE_2D, scene_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    arrays.position.data = positions;
    arrays.position.stride = sizeof(positions[0]);
    arrays.uv.data = uv;
    arrays.uv.stride = sizeof(uv[0]);
    arrays.count = 4;
    Hyena_DrawArrays(HYE_QUADS, &arrays, 4);

    glBindTexture(GL_TEXTURE_2D, white_texture);
    Hyena_InvalidateTextureBinding();
    if (blend)
        glEnable(GL_BLEND);
    textured = saved_textured;
    alpha_test = saved_alpha_test;
    fog_enabled = saved_fog;
    modulate = saved_modulate;
    hyena_blend_alpha = saved_alpha;
    memcpy(texture_transform, saved_uv, sizeof(saved_uv));
}
