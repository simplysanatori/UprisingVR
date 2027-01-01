// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#version 450 core
#extension GL_ARB_separate_shader_objects : enable

layout (location = 0) in vec2 uv;
layout (location = 0) out vec4 color;

#ifdef PICTURE
layout (set = 0, binding = 0) uniform sampler2D picture;
#else
layout (push_constant, std140) uniform PushConstants {
    vec4 box;
    vec4 colour;
};
#endif

void main() {
#ifdef PICTURE
    color = texture(picture, uv);
#else
    color = colour;
#endif
}
