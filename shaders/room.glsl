// A room behind a small pane, where there is none: the eye's ray goes on through the glass into a box with a floor of boards, beams over it, a hearth or a shelf on the wall across, and a table with a candle. No texture, no mesh (library/farm/dress.c2: pane says where on the glass we are).
// q: where on the pane, in metres, from the middle of its sill; d: the ray, x along the wall, y up, z into the room; h: the room's chance; lit: 0..1; day: the light that falls on the outside of the glass; px: how large a pixel is there
float room_h(float x) { return fract(sin(x * 91.17 + 4.1) * 4373.3); }
vec3 chamber(vec2 q, vec3 d, float h, float lit, vec3 day, float T, float px) {
    const float h1 = room_h(h), h2 = room_h(h + 1.7), h3 = room_h(h + 3.1), FL = -0.76, CE = 1.60, lo = -1.0 - 1.1 * h1, hi = 1.0 + 1.1 * h2, D = 2.9 + 1.0 * h3;
    // the glass: small panes on their points, set in lead, no two quite in one plane
    vec2 g = vec2(q.x / 0.15 + q.y / 0.20, q.x / 0.15 - q.y / 0.20), c = floor(g), e = abs(fract(g) - 0.5); float soft = px / 0.12, fine = 1.0 - smoothstep(0.15, 0.45, soft);
    float lead = mix(0.17, smoothstep(0.455 - soft, 0.455 + soft, max(e.x, e.y)), fine); vec2 til = vec2(moss_h(c), moss_h(c + 17.0)) - 0.5; d.xy += til * 0.07 * fine; d.z = max(d.z, 0.03);
    // the box
    vec3 o = vec3(q, 0.0), a = vec3(((d.x > 0.0 ? hi : lo) - o.x) / (abs(d.x) < 1e-4 ? 1e-4 : d.x), ((d.y > 0.0 ? CE : FL) - o.y) / (abs(d.y) < 1e-4 ? 1e-4 : d.y), D / d.z); a = mix(a, vec3(1e3), lessThan(a, vec3(0.0)));
    float t = min(a.x, min(a.y, a.z)); vec3 p = o + d * t, n, alb; float glow = 0.0; const bool hearth = h3 > 0.35; const float fx = mix(lo + 0.85, hi - 0.85, h2);
    const float flick = 0.86 + 0.28 * moss_n(vec2(T * 1.9 + h * 40.0, h * 9.0));
    if (t == a.z) {
        n = vec3(0.0, 0.0, -1.0); alb = vec3(0.50, 0.42, 0.31) * (0.85 + 0.3 * moss_n(p.xy * 5.0)); vec2 w = vec2(p.x - fx, p.y - FL);
        if (hearth) {
            if (abs(w.x) < 0.85) alb = vec3(0.30, 0.27, 0.24) * (0.7 + 0.6 * moss_h(floor(vec2(w.x * 4.0 + 0.5 * mod(floor(w.y * 7.0), 2.0), w.y * 7.0))));      // (its stones)
            if (abs(w.x) < 0.52 && w.y < 0.92) { alb = vec3(0.03, 0.025, 0.02); float f = moss_n(vec2(w.x * 7.0, w.y * 5.0 - T * 2.6)) * 0.7 + moss_n(vec2(w.x * 17.0 + 5.0, w.y * 11.0 - T * 4.3)) * 0.3; glow = smoothstep(0.25, 0.75, f + 0.55 - w.y * 1.35 - abs(w.x) * 1.1); }
            if (abs(w.x) < 0.80 && abs(w.y - 1.02) < 0.08) alb = vec3(0.13, 0.075, 0.04);
        } else {
            for (int i = 0; i < 2; i++) { float y = w.y - 1.05 - 0.42 * float(i); if (abs(w.x) > 0.8) break; if (y > -0.05 && y < 0.0) alb = vec3(0.15, 0.085, 0.045); float k = floor(w.x / 0.24), r = 0.07 + 0.04 * moss_h(vec2(k, float(i) + h * 50.0)); vec2 m = vec2(w.x - (k + 0.5) * 0.24, y - r); if (dot(m, m) < r * r) alb = moss_h(vec2(k + 3.0, float(i))) < 0.5 ? vec3(0.42, 0.44, 0.45) : vec3(0.46, 0.20, 0.09); }      // pewter and clay
        }
    } else if (t == a.y) {
        n = vec3(0.0, d.y > 0.0 ? -1.0 : 1.0, 0.0);
        if (d.y > 0.0) { float b = abs(fract(p.x / 0.62) - 0.5); alb = b < 0.14 ? vec3(0.075, 0.045, 0.027) : vec3(0.21, 0.14, 0.085); } else { float b = p.z / 0.21; alb = vec3(0.24, 0.155, 0.09) * (0.65 + 0.5 * moss_h(vec2(floor(b), 3.0))) * (abs(fract(b) - 0.5) > 0.46 ? 0.4 : 1.0); }
    } else { n = vec3(d.x > 0.0 ? -1.0 : 1.0, 0.0, 0.0); alb = vec3(0.50, 0.42, 0.31) * (0.85 + 0.3 * moss_n(p.zy * 5.0)); if (abs(fract(p.z / 1.1) - 0.5) < 0.07 || abs(p.y - 0.35) < 0.06) alb = vec3(0.10, 0.06, 0.035); }
    // the table and what stands on it
    const float zt = 1.15 + 0.6 * h1, xt = mix(lo + 0.9, hi - 0.9, h3), TY = FL + 0.74; const vec3 wick = vec3(xt + 0.25 * (h2 - 0.5), TY + 0.20, zt); float halo = 0.0;
    if (d.y < 0.0) { float s = (TY - o.y) / d.y; vec3 w = o + d * s; if (s < t && abs(w.x - xt) < 0.62 && abs(w.z - zt) < 0.36) { t = s; p = w; n = vec3(0.0, 1.0, 0.0); alb = vec3(0.30, 0.18, 0.095) * (0.8 + 0.3 * moss_n(vec2(w.x * 2.0, w.z * 22.0))); glow = 0.0; } }
    for (int i = 0; i < 2; i++) { float s = (zt + (i == 0 ? -0.36 : 0.0)) / d.z; if (s > t) continue; vec3 w = o + d * s; vec2 m = vec2(w.x - xt, w.y - TY); bool on = false; vec3 k = vec3(0.17, 0.10, 0.055);
        if (i == 0) on = (abs(m.x) < 0.62 && m.y < 0.0 && m.y > -0.07) || (abs(abs(m.x) - 0.55) < 0.035 && m.y < 0.0);
        else { vec2 j = vec2(w.x - wick.x, m.y); if (abs(j.x) < 0.014 && j.y > 0.0 && j.y < 0.16) { on = true; k = vec3(0.75, 0.66, 0.48); } j = vec2(m.x + 0.34 * sign(h2 - 0.5), m.y - 0.10); if (length(j * vec2(1.0, 0.8)) < 0.085 || (abs(j.x) < 0.035 && j.y > 0.0 && j.y < 0.16)) { on = true; k = vec3(0.34, 0.13, 0.06); } }
        if (on) { t = s; p = w; n = vec3(0.0, 0.0, -1.0); alb = k; glow = 0.0; } }
    { float s = zt / d.z; if (s <= t + 0.01) { vec2 w = (o + d * s).xy - wick.xy; halo = exp(-dot(w * vec2(1.6, 0.8), w * vec2(1.6, 0.8)) * 2600.0) * 7.0 + 0.010 / (dot(w, w) + 0.02); } }
    // its light: the candle's, the fire's, and by day what comes in at the window
    vec3 v = wick - p; float r2 = dot(v, v); vec3 E = vec3(1.0, 0.50, 0.17) * 0.36 * (0.14 + 0.86 * max(dot(n, v) * inversesqrt(r2), 0.0)) / (r2 + 0.16);
    if (hearth) { v = vec3(fx, FL + 0.42, D - 0.45) - p; r2 = dot(v, v); E += vec3(1.0, 0.36, 0.085) * 0.60 * flick * (0.14 + 0.86 * max(dot(n, v) * inversesqrt(r2), 0.0)) / (r2 + 0.25); }
    vec3 col = 0.72 * lit * (alb * E + vec3(1.0, 0.62, 0.24) * halo * 0.30 + vec3(1.5, 0.50, 0.08) * glow * flick) + alb * day * 0.34 / (1.0 + 0.9 * p.z * p.z);
    if (h1 < 0.3) {                                     // in some a curtain of linen, half drawn
        float w = abs(q.x + 0.1 * (h2 - 0.5)) - 0.13 - 0.10 * h3 - 0.03 * sin(q.y * 5.0); float f = 0.5 + 0.5 * sin(q.x * 85.0 + 2.0 * sin(q.y * 4.0)); vec3 k = lit * vec3(1.0, 0.57, 0.24) * (0.038 + 0.034 * f) + vec3(0.42, 0.37, 0.29) * day * (0.14 + 0.08 * f); col = mix(col, k, smoothstep(-px, px + 0.004, w)); }
    return mix(col * vec3(0.90, 0.97, 0.88) * (1.0 + 0.12 * (til.x + til.y) * fine), vec3(0.012) * day, lead);
}
