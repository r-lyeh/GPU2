#version 450
#extension GL_GOOGLE_include_directive : require
// the sea's lid: a flat grid over the highest crests, around the camera (as water.vert, without the waves). sea.frag walks down from it to the water.
// An eye that is lower than that looks through the waves: then one triangle over the whole picture, and the walk starts at the eye
layout(set = 1, binding = 0) uniform W {
    mat4 view_proj;         // (its inverse for the triangle)
    vec4 cam;               // xyz
    vec4 p;                 // x: the lid's height (m), y: the grid's half size (m), w: 1: the triangle
} w;
layout(location = 0) out vec3 v_top;
const int N = 24;
void main() {
    if (w.p.w > 0.5) {
        vec2 q = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0); gl_Position = vec4(q, 0.0, 1.0);
        if (gl_VertexIndex > 2) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); }
        vec4 a = w.view_proj * vec4(q, 0.0, 1.0); v_top = a.xyz / a.w; return;
    }
    int cell = gl_VertexIndex / 6, corner = gl_VertexIndex % 6;
    const vec2 off[6] = vec2[6](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));
    vec2 u = (vec2(float(cell % N), float(cell / N)) + off[corner]) / float(N) * 2.0 - 1.0;
    vec2 p0 = w.cam.xz + sign(u) * pow(abs(u), vec2(2.2)) * w.p.y;
    v_top = vec3(p0.x, w.p.x, p0.y);
    gl_Position = w.view_proj * vec4(v_top, 1.0);
}
