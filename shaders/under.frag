#version 450
// what is drawn so far, for the water to look through (water_px.glsl): the picture, and its depth. Posts, hulls, columns, weed: whatever stands in the water goes on below its surface. Of the ground only what is steep (it says so in its
// albedo, terrain.glsl): it lay a few centimetres over or under the bed that the water works out, came through in patches, and is hardly lit down there
layout(set = 2, binding = 0) uniform sampler2D s_depth;
layout(set = 2, binding = 1) uniform sampler2D s_col;
layout(set = 2, binding = 2) uniform sampler2D s_alb;
layout(location = 0) out float o_d;
layout(location = 1) out vec4 o_c;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy); vec4 a = texelFetch(s_alb, p, 0); float d = texelFetch(s_depth, p, 0).r, b = a.b * 255.0; bool one = a.r > 0.998 && a.g > 0.998;
    o_d = one && (abs(b - 250.0) < 1.5 || abs(b - 245.0) < 1.5) ? -d : d; o_c = texelFetch(s_col, p, 0);      // (below 0: the ground or the near rock: the water takes only the steep parts of it)
}
