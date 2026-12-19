#version 450
// the depth so far, as a texture: the near ground's rays stop at what is in front of them (terrain.glsl, SDF_MARCH)
layout(set = 2, binding = 0) uniform sampler2D s_depth;
layout(location = 0) out float o_d;
void main() { o_d = texelFetch(s_depth, ivec2(gl_FragCoord.xy), 0).r; }
