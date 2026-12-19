#version 450
layout(location = 0) in vec3 v_p;
layout(location = 1) in vec3 v_b;
layout(location = 2) flat in vec4 v_c;
layout(location = 0) out vec4 o_col;
void main() {
    vec3 n = normalize(cross(dFdx(v_p), dFdy(v_p))); if (dot(n, v_p) > 0.0) n = -n;
    vec3 w = fwidth(v_b), e = smoothstep(vec3(0.0), w * 1.2, v_b); float line = 1.0 - min(e.x, min(e.y, e.z)), d = length(v_p), fine = max(w.x, max(w.y, w.z));
    vec3 c = v_c.rgb * (0.45 + 0.35 * n.y + 0.20 * abs(n.x)) + 0.05; c = mix(c, v_c.rgb * 0.30, line * v_c.a * smoothstep(0.55, 0.2, fine)); o_col = vec4(mix(c, vec3(0.10, 0.11, 0.13), smoothstep(20.0, 46.0, d) * 0.8), 1.0);
}
