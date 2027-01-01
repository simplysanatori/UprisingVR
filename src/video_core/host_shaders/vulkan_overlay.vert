// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#version 450 core
#extension GL_ARB_separate_shader_objects : enable

layout (push_constant, std140) uniform PushConstants {
    vec4 box; // left, top, right, bottom in clip space
    vec4 colour;
    vec4 across; // x of what lies at x, y: a factor for each and what is added
    vec4 down;
};

layout (location = 0) out vec2 uv;

void main() {
    uv = vec2(float(gl_VertexIndex & 1), float(gl_VertexIndex >> 1));
    vec3 at = vec3(mix(box.xy, box.zw, uv), 1.0);
    gl_Position = vec4(dot(across.xyz, at), dot(down.xyz, at), 0.0, 1.0);
}
