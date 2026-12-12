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

static const char hyena_vertex_shader[] =
    "attribute vec3 a_position;\n"
    "attribute vec2 a_uv;\n"
    "attribute vec4 a_color;\n"
    "uniform mat4 u_mvp;\n"
    "uniform mat4 u_modelview;\n"
    "uniform vec4 u_uv;\n"
    "uniform float u_scale;\n"
    "uniform float u_alpha_scale;\n"
    "varying HYE_PRECISION vec2 v_uv;\n"
    "varying HYE_PRECISION vec4 v_color;\n"
    "varying HYE_PRECISION float v_depth;\n"
    "\n"
    "void main() {\n"
    "    vec4 p = vec4(a_position * u_scale, 1.0);\n"
    "    gl_Position = u_mvp * p;\n"
    "    v_uv = a_uv * u_uv.xy + u_uv.zw;\n"
    "    v_color = vec4(a_color.rgb, a_color.a * u_alpha_scale);\n"
    "    v_depth = abs((u_modelview * p).z);\n"
    "}\n";
static const char hyena_fragment_shader[] =
    "uniform sampler2D u_texture;\n"
    "uniform vec4 u_fog_color;\n"
    "uniform vec4 u_params;\n"
    "uniform vec4 u_flags;\n"
    "varying HYE_PRECISION vec2 v_uv;\n"
    "varying HYE_PRECISION vec4 v_color;\n"
    "varying HYE_PRECISION float v_depth;\n"
    "\n"
    "void main() {\n"
    "    vec4 color = v_color;\n"
    "    if (u_params.w > 0.5) {\n"
    "        vec4 texel = texture2D(u_texture, v_uv);\n"
    "        color = u_flags.x > 0.5 ? texel * color : texel;\n"
    "    }\n"
    "    if (u_flags.z > 0.5 && color.a <= u_params.z) discard;\n"
    "    if (u_flags.y > 0.5) {\n"
    "        float visibility = clamp((u_params.y - v_depth) / max(u_params.y - u_params.x, 0.0001), 0.0, 1.0);\n"
    "        color.rgb = mix(u_fog_color.rgb, color.rgb, visibility);\n"
    "    }\n"
    "    gl_FragColor = color;\n"
    "}\n";
