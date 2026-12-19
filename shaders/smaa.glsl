// smaa.glsl: SMAA 1x by Jorge Jimenez and others (3rd/smaa, as they published it), on the finished picture: where the light changes sharply (smaa_edge.frag), how far each such step goes on and what shape it has, so how much of
// the neighbour belongs into the pixel (smaa_weight.frag, by the two tables that come with it), and the mixing (smaa_blend.frag)
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_col;
layout(set = 3, binding = 0) uniform S { vec4 m, f; } u;        // 1 / width, 1 / height, width, height of the pictures; f.xy: the share of them that is drawn (all of it happens in the pictures' own coordinates: src/gpu.c)
#define SMAA_RT_METRICS u.m
#define SMAA_GLSL_4 1
#define SMAA_PRESET_ULTRA 1
#include "../3rd/smaa/SMAA.hlsl"
layout(set = 2, binding = 0) uniform sampler2D s_a;             // the picture | the edges | the picture
#ifndef SMAA_PIXEL_EDGE
layout(set = 2, binding = 1) uniform sampler2D s_b;             // - | the table of areas | the weights
#endif
#ifdef SMAA_PIXEL_WEIGHT
layout(set = 2, binding = 2) uniform sampler2D s_c;             // the table of ends
#endif
void main() {
    vec2 uv_ = v_uv * u.f.xy;
#ifdef SMAA_PIXEL_EDGE
    vec4 o[3]; SMAAEdgeDetectionVS(uv_, o); o_col = vec4(SMAALumaEdgeDetectionPS(uv_, o, s_a), 0.0, 0.0);
#elif defined(SMAA_PIXEL_WEIGHT)
    vec2 p; vec4 o[3]; SMAABlendingWeightCalculationVS(uv_, p, o); o_col = SMAABlendingWeightCalculationPS(uv_, p, o, s_a, s_b, s_c, vec4(0.0));
#else
    vec4 o; SMAANeighborhoodBlendingVS(uv_, o); o_col = SMAANeighborhoodBlendingPS(uv_, o, s_a, s_b);
#endif
}
