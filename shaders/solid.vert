#version 450
// what one walks on and bumps into (src/solid.c): triangles in the world, three corners each
layout(set = 1, binding = 0) uniform U { mat4 vp; vec4 cam; } u;
layout(location = 0) in vec3 a_p;
layout(location = 1) in vec4 a_c;
layout(location = 0) out vec3 v_p;
layout(location = 1) out vec3 v_b;
layout(location = 2) flat out vec4 v_c;
void main() {
    int k = gl_VertexIndex % 3; v_b = vec3(k == 0, k == 1, k == 2); v_p = a_p - u.cam.xyz; v_c = a_c; gl_Position = u.vp * vec4(a_p, 1.0);
}
