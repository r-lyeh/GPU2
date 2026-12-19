#version 450
// a debug view (src/view.c): one colour for all that is drawn alike, with only so much shade that its shape can be seen (from how fast the distance changes from pixel to pixel)
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
void main() { float d = 1.0 / gl_FragCoord.w; vec3 n = normalize(vec3(-dFdx(d), dFdy(d), 0.0) * (240.0 / d) + vec3(0.0, 0.0, 1.0)); o_col = vec4(vec3(0.45 + 0.55 * max(dot(n, vec3(0.35, 0.60, 0.72)), 0.0)), 1.0); o_alb = vec4(0.0); }
