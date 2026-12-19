#version 450
// the whole picture as one triangle, with the ray through each corner (sdf.frag)
layout(set = 1, binding = 0) uniform U { mat4 vp; vec4 cam; } u;
layout(location = 0) out vec3 v_dir;
void main() {
    vec2 c = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
    // straight from the matrix's rows (right and up with their scale, forward), not by its inverse: far from the world's middle, with a near plane at 16 cm, that is wrong by up to half a pixel, by another half
    // each time the camera turns by a hair, and the rocks trembled against all the rest
    vec3 r = vec3(u.vp[0][0], u.vp[1][0], u.vp[2][0]), t = vec3(u.vp[0][1], u.vp[1][1], u.vp[2][1]), f = vec3(u.vp[0][3], u.vp[1][3], u.vp[2][3]); float jx = dot(r, f), jy = dot(t, f); r -= f * jx; t -= f * jy;
    v_dir = f + r * ((c.x - jx) / dot(r, r)) + t * ((c.y - jy) / dot(t, t));
    gl_Position = vec4(c, u.cam.w, 1.0);                        // (as near as anything of this grid can be: where something nearer is drawn already, the pixel is not even begun)
}
