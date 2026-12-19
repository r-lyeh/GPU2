#version 450
#extension GL_GOOGLE_include_directive : require
// the sea: a grid of 96 x 96 cells made from the vertex number alone, centered under the camera, its spacing growing with the distance (fine near, 100 m cells at the far edge, where the waves have faded anyway),
// every vertex lifted by the baked sea's waves (src/sea.c), for worlds that are streamed and have no map of their shores. The pixel stage works out the normal and the foam from the same waves.
layout(set = 0, binding = 0) uniform sampler3D s_sea;
layout(set = 1, binding = 0) uniform W {
    mat4 view_proj;
    vec4 cam;               // xyz
    vec4 p;                 // x: the water level (m), y: the grid's half size (m), z: time (s), w: nothing moves at 0
    vec4 wind;              // xy: the direction the waves travel (unit), zw: how high the swell and the waves are (m)
} w;
layout(location = 0) out vec3 v_wp;
layout(location = 1) out vec2 v_p0;
const int N = 96;
void main() {
    int cell = gl_VertexIndex / 6, corner = gl_VertexIndex % 6;
    const vec2 off[6] = vec2[6](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));
    vec2 u = (vec2(float(cell % N), float(cell / N)) + off[corner]) / float(N) * 2.0 - 1.0;
    vec2 c = floor(w.cam.xz / 2.0) * 2.0;                       // (the grid's center moves in steps)
    vec2 p0 = c + sign(u) * pow(abs(u), vec2(2.2)) * w.p.y;
    vec2 q = vec2(dot(p0, w.wind.xy), dot(p0, vec2(-w.wind.y, w.wind.x))); const float cs = cos(-0.62), sn = sin(-0.62); float far = length(p0 - w.cam.xz);
    float h = textureLod(s_sea, vec3(q / 180.0 + 0.37, fract(w.p.z / 32.0)), 0.0).r * 5.0 * w.wind.w + textureLod(s_sea, vec3(vec2(cs * q.x + sn * q.y, cs * q.y - sn * q.x) / 410.0, fract(w.p.z / 48.3)), 0.0).r * 5.0 * w.wind.z;
    v_p0 = p0;
    v_wp = vec3(p0.x, w.p.x + h * min(w.p.w, 1.0) * (1.0 - smoothstep(150.0, 600.0, far)), p0.y);
    gl_Position = w.view_proj * vec4(v_wp, 1.0);
}
