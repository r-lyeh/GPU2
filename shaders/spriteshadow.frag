#version 450
// a sprite's place in the near map of the plants' shade (canopy.glsl): it takes all of the sun, and says how high it hangs
layout(location = 0) in vec2 v_uv;
layout(location = 1) in float v_h;
layout(set = 2, binding = 0) uniform sampler2D s_img;
layout(location = 0) out vec4 o_c;
void main() { if (textureLod(s_img, v_uv, 0.0).a < 0.5) discard; o_c = vec4(1.0, v_h, 0.0, 1.0); }
