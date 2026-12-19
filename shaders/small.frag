#version 450
#extension GL_GOOGLE_include_directive : require
#include "film.glsl"
// a small thing's pixel (small.vert): its outline, cut out of a quad. The alpha of the second target tells the resolve how much of this pixel is not to be smoothed over time (taa.frag)
layout(location = 0) in vec2 v_q;
layout(location = 1) in vec4 v_c;
layout(location = 2) flat in ivec2 v_k;
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
void main() {
    vec2 q = v_q; float a = 1.0; int k = v_k.x; vec3 c = v_c.rgb;
    if (k == 11 && v_k.y == 2) {                                // a swan: a white hull with its wings a little raised, the neck an S, an orange bill
        a = 0.0; float y = q.y + 0.50, up = 0.4; vec3 m = vec3(0.62, 0.62, 0.60);
        vec2 b = vec2((q.x + 0.18) / 0.66, (y - 0.06) / (0.33 + 0.10 * smoothstep(0.1, -0.5, q.x))); float r = dot(b, b); if (y > -0.03 && r < 1.0) { a = 1.0; up = b.y * 0.75 + 0.25; vec2 w = (q - vec2(-0.30, -0.24)) / vec2(0.44, 0.20); float f = dot(w, w); if (f < 1.0) up += 0.18 * (1.0 - f) - 0.12 * step(0.5, fract(q.x * 4.0 + y * 6.0)); }
        vec2 tl = vec2(q.x + 0.86, y - 0.20 + 0.35 * (q.x + 0.78)); if (abs(tl.x) < 0.14 && abs(tl.y) < 0.06) { a = 1.0; up = 0.45; }
        float nk = q.x - 0.44 - 0.11 * sin((y - 0.18) * 4.6); if (y > 0.10 && y < 1.18 && abs(nk) < 0.078 - 0.025 * y) { a = 1.0; up = 0.35 - nk * 2.5; }
        vec2 hq = (vec2(q.x, y) - vec2(0.42, 1.19)) / vec2(0.115, 0.082); r = dot(hq, hq); if (r < 1.0) { a = 1.0; up = hq.y * 0.6 + 0.4; if (hq.x > 0.35 && hq.y < 0.45) m = vec3(0.012); }
        float bl = q.x - 0.51; if (bl > 0.0 && bl < 0.15 && abs(y - 1.165 + 0.35 * bl) < 0.040 - 0.14 * bl) { a = 1.0; m = vec3(0.55, 0.20, 0.03); up = 0.3; }
        c *= m * 2.0 * (0.62 + 0.62 * clamp(up, -0.4, 1.0));
    } else if (k == 11 && v_k.y > 2) {                          // a gull that sits on the water or stands on the sand: white, grey wings with black tips, a yellow bill
        a = 0.0; float y = q.y + 0.50, up = 0.4; vec3 m = vec3(0.60, 0.61, 0.62);
        vec2 b = vec2((q.x + 0.06) / 0.56, (y - 0.16 - 0.10 * q.x) / 0.235); float r = dot(b, b); if (y > (v_k.y == 3 ? -0.03 : -9.0) && r < 1.0) { a = 1.0; up = b.y * 0.8 + 0.2; }
        vec2 w = vec2((q.x + 0.26) / 0.56, (y - 0.22 - 0.08 * q.x) / 0.125); if (dot(w, w) < 1.0) { a = 1.0; m = q.x < -0.56 ? vec3(0.02) : vec3(0.30, 0.32, 0.35); up = w.y * 0.7 + 0.35; }
        vec2 nk = vec2((q.x - 0.40) / 0.15, (y - 0.38) / 0.20); if (dot(nk, nk) < 1.0) { a = 1.0; up = nk.y * 0.4 + 0.3; }
        vec2 hq = (vec2(q.x, y) - vec2(0.46, 0.56)) / vec2(0.155, 0.125); r = dot(hq, hq); if (r < 1.0) { a = 1.0; up = hq.y * 0.7 + 0.35; if (length(hq - vec2(0.45, 0.15)) < 0.22) m = vec3(0.01); }
        float bl = q.x - 0.58; if (bl > 0.0 && bl < 0.21 && abs(y - 0.545 + 0.12 * bl) < 0.045 - 0.13 * bl) { a = 1.0; m = vec3(0.62, 0.38, 0.03); up = 0.3; }
        if (v_k.y == 4 && y < 0.02 && (abs(q.x + 0.05) < 0.022 || abs(q.x - 0.08) < 0.022)) { a = 1.0; m = vec3(0.45, 0.25, 0.10); up = 0.2; }
        c *= m * 2.0 * (0.62 + 0.62 * clamp(up, -0.4, 1.0));
    } else if (k == 11) {                                              // a duck from the side, its head to the right: a drake, or the brown one. Body, neck, head and bill are round (each a ball cut out of the quad), and lit as such
        bool he = v_k.y == 0; a = 0.0; vec3 m = vec3(0.0); float y = q.y + 0.50, up = 0.0;      // (y: from the water up)
        vec2 b = vec2((q.x + 0.12) / 0.74, (y - 0.10) / (0.40 - 0.10 * (q.x + 0.12))); float r = dot(b, b);
        if (y > -0.04 && r < 1.0) { a = 1.0; up = b.y * 0.8 + 0.2; float w = length((q - vec2(-0.22, -0.27)) / vec2(0.46, 0.17));      // (its folded wing)
            m = he ? mix(vec3(0.36, 0.35, 0.33), vec3(0.085, 0.036, 0.020), smoothstep(0.16, 0.30, q.x)) : vec3(0.115, 0.092, 0.068) * (0.75 + 0.5 * step(0.5, fract(q.x * 5.0 + y * 7.0)));
            if (w < 1.0) { m = he ? vec3(0.24, 0.21, 0.18) : vec3(0.082, 0.066, 0.050); if (q.x < -0.38 && w > 0.5) m = he ? vec3(0.05, 0.10, 0.34) : vec3(0.40, 0.34, 0.26); up += 0.15 * (1.0 - w); } }
        vec2 tl = vec2(q.x + 0.88, y - 0.22 - 0.30 * -(q.x + 0.78)); if (abs(tl.x) < 0.16 && abs(tl.y) < 0.075 * (1.3 + tl.x * 4.0)) { a = 1.0; m = he ? vec3(0.62) : vec3(0.22, 0.17, 0.11); up = 0.5; if (he && tl.x > 0.02) m = vec3(0.02); }      // (the tail, turned up)
        float nk = q.x - 0.44 - 0.10 * smoothstep(0.25, 0.75, y); if (abs(nk) < 0.135 - 0.03 * y && y > 0.22 && y < 0.78) { a = 1.0; up = 0.25 - nk * 1.5; m = he ? (y < 0.46 ? vec3(0.085, 0.036, 0.020) : y < 0.52 ? vec3(0.70) : vec3(0.010, 0.085, 0.040)) : vec3(0.120, 0.100, 0.078); }
        vec2 hq = (q - vec2(0.57, 0.30)) / vec2(0.185, 0.165); r = dot(hq, hq); if (r < 1.0) { a = 1.0; up = hq.y * 0.8 + 0.2; m = he ? vec3(0.012, 0.105, 0.048) : vec3(0.110, 0.092, 0.072); if (length(q - vec2(0.62, 0.34)) < 0.035) { m = vec3(0.005); up = 0.0; } }
        float bl = q.x - 0.72; if (bl > 0.0 && bl < 0.24 && abs(q.y - 0.265 + 0.10 * bl) < 0.055 - 0.08 * bl) { a = 1.0; up = 0.4; m = he ? vec3(0.55, 0.45, 0.06) : vec3(0.24, 0.14, 0.06); }
        c *= m * 2.0 * (0.62 + 0.62 * clamp(up, -0.4, 1.0));
    } else if (k == 30) {                                       // what floats: a leaf with its rib, a twig, a bit of bark
        float w = v_k.y == 3 ? 0.8 : 0.90 * (1.0 - q.x * q.x) * (1.0 - 0.3 * q.x); a = v_k.y == 3 ? step(abs(q.y + 0.4 * sin(q.x * 3.0)), 0.55) : step(abs(q.y), w); c *= v_k.y == 3 ? 1.0 : 1.0 - 0.4 * smoothstep(0.10, 0.0, abs(q.y)); a *= step(0.15, v_c.a);
    } else if (k == 31) { a = v_k.y == 0 ? 1.0 : step(abs(q.y), 0.55 + 0.45 * smoothstep(-1.0, -0.2, q.x)) * step(q.x, 1.0 - 0.10 * q.y * q.y); c *= 0.80 + 0.35 * q.y + 0.15 * fract(q.y * 3.0 + q.x * 0.7);
    } else if (k == 32) { float t = float(v_k.y) / 255.0, y = q.y * 0.5 + 0.5, x = abs(q.x), arc = 0.25 + 0.65 * y * (0.4 + 0.6 * t); a = max((1.0 - smoothstep(0.05, 0.16, abs(x - arc))) * step(y, 0.85), (1.0 - smoothstep(0.04, 0.13, x)) * step(y, 0.9 * (1.0 - t))) * 0.9;
    } else if (k == 33) { a = (1.0 - q.x * q.x) * smoothstep(1.0, 0.3, abs(q.y));
    } else if (k == 36) {                                       // a seed that flies: rays of hair from one point, the seed below it
        vec2 e = q - vec2(0.0, 0.12); float r = length(e), an = atan(e.y, e.x) * 2.55, f = abs(fract(an + float(v_k.y & 15) * 0.1) - 0.5); a = r < 0.86 ? (1.0 - smoothstep(0.10, 0.10 + 0.22 / max(r * 2.2, 0.2), 0.5 - f)) * 0.75 * (1.0 - 0.45 * r) + 0.30 * smoothstep(0.50, 0.86, r) + 0.12 : 0.0;
        if (q.y < 0.12 && abs(q.x) < 0.045) { a = max(a, 0.8); if (q.y < -0.62) { a = 1.0; c *= vec3(0.35, 0.24, 0.13); } }
    } else if (k == 37) { float r = dot(q, q); a = 1.0 - smoothstep(0.65, 1.0, r); c *= 0.72 + 0.45 * q.y * (1.0 - r) + 0.25 * smoothstep(0.35, 0.0, dot(q - vec2(-0.3, 0.35), q - vec2(-0.3, 0.35)));
    } else if (k == 35) { float r = dot(q, q); a = r < 1.0 ? 1.0 : 0.0; c *= 0.35 + 0.9 * smoothstep(0.55, 1.0, r) + 1.6 * smoothstep(0.10, 0.0, dot(q - vec2(-0.35, 0.4), q - vec2(-0.35, 0.4)));
    } else if (k > 13 && k < 20) {                                        // the smallest animals. pose: 0 at rest, else how far through its leap or run
        a = 0.0; float up = 0.3, pose = float(v_k.y) / 255.0; vec3 m = vec3(0.1); bool go = v_k.y > 0;
        if (k == 14) {                                          // a frog, its head to the right: it squats with its knee up, or is stretched out in the air
            vec3 g = vec3(0.075, 0.120, 0.022), pale = vec3(0.30, 0.31, 0.17);
            if (!go) { vec2 b = q - vec2(-0.05, -0.22); float t = 0.62; b = vec2(b.x * cos(t) + b.y * sin(t), b.y * cos(t) - b.x * sin(t)) / vec2(0.66, 0.36); float r = dot(b, b); if (r < 1.0) { a = 1.0; up = b.y * 0.8 + 0.3; m = mix(pale, g, smoothstep(-0.35, -0.05, b.y)); if (abs(b.y - 0.45) < 0.10) m = vec3(0.16, 0.21, 0.05); }
                vec2 l = (q - vec2(-0.38, -0.36)) / vec2(0.42, 0.25); if (dot(l, l) < 1.0) { a = 1.0; up = l.y * 0.7 + 0.2; m = g * (sin(q.x * 26.0) > 0.35 ? 0.45 : 1.05); } if (q.y < -0.56 && q.y > -0.70 && q.x > -0.70 && q.x < 0.05) { a = 1.0; m = g * 0.8; up = 0.1; } if (abs(q.x - 0.26 + 0.12 * (q.y + 0.4)) < 0.08 && q.y < -0.1 && q.y > -0.70) { a = 1.0; m = g * 0.9; up = 0.2; }
                vec2 e = q - vec2(0.34, 0.34); if (length(e) < 0.13) { a = 1.0; m = length(e) < 0.075 ? vec3(0.008) : vec3(0.34, 0.24, 0.04); up = 0.7; } }
            else { float t = 0.5 - pose; vec2 b = vec2(q.x * cos(t) + q.y * sin(t), q.y * cos(t) - q.x * sin(t)), o = (b - vec2(0.30, 0.0)) / vec2(0.44, 0.20); if (dot(o, o) < 1.0) { a = 1.0; m = mix(pale, g, smoothstep(-0.4, 0.1, o.y)); up = o.y * 0.8 + 0.3; } if (b.x < 0.05 && b.x > -0.95 && abs(b.y + 0.04 * sin(b.x * 9.0)) < 0.075) { a = 1.0; m = g; } }
        } else if (k == 15) {                                   // a crab from in front: a broad shell, eight legs that are never still, two claws
            vec3 g = vec3(0.150, 0.082, 0.036); vec2 b = q / vec2(0.46, 0.26); float r = dot(b, b), w = abs(q.x); if (r < 1.0) { a = 1.0; up = b.y * 0.8 + 0.3; m = g * (0.8 + 0.5 * step(0.55, fract(q.x * 4.3 + q.y * 6.1))); }
            float run = go ? 0.10 * sin(pose * 60.0 + floor(w * 5.0) * 2.1) : 0.0; for (int i = 0; i < 3; i++) { float f = float(i), kx = 0.40 + 0.13 * f, y = w < kx + 0.16 ? mix(-0.02, 0.17 - 0.11 * f, (w - 0.35) / (kx - 0.19)) : 0.17 - 0.11 * f - (w - kx - 0.16) * 2.6; if (w > 0.36 && w < kx + 0.36 && abs(q.y - y + 0.05 - run) < 0.050) { a = max(a, 1.0); if (r >= 1.0) { m = g * 0.75; up = 0.2; } } }
            vec2 c_ = (vec2(w, q.y) - vec2(0.44, -0.24)) / vec2(0.19, 0.13); if (dot(c_, c_) < 1.0) { a = 1.0; m = vec3(0.24, 0.105, 0.040); up = c_.y * 0.7 + 0.4; } if (length(vec2(w - 0.12, q.y - 0.28)) < 0.045) { a = 1.0; m = vec3(0.01); up = 0.3; }
        } else if (k == 16) {                                   // a lizard from above, its head up
            vec3 g = vec3(0.105, 0.098, 0.045); float bend = 0.10 * sin(q.y * 4.2 + (go ? pose * 25.0 : 0.6)) * smoothstep(0.6, -0.9, q.y), x = q.x - bend, w = q.y > 0.78 ? 0.115 * sqrt(max(1.0 - (q.y - 0.78) * (q.y - 0.78) / 0.040, 0.0)) : q.y > 0.55 ? 0.085 + 0.03 * smoothstep(0.55, 0.75, q.y) : q.y > -0.05 ? 0.135 - 0.30 * (q.y - 0.27) * (q.y - 0.27) : 0.095 * smoothstep(-1.0, -0.02, q.y);
            if (abs(x) < w) { a = 1.0; up = 0.6 - 2.5 * abs(x); m = g * (abs(abs(x) - 0.055) < 0.022 ? 0.35 : 1.15); if (abs(x) < 0.018) m = vec3(0.06, 0.10, 0.03); } float ax_ = abs(x), s_ = x > 0.0 ? 1.0 : -1.0, st = go ? 0.12 * sin(pose * 40.0) * s_ : 0.05 * s_;
            if (ax_ < 0.36 && ax_ > 0.06 && (abs(q.y - 0.47 - st - (ax_ - 0.1) * 0.7) < 0.032 || abs(q.y - 0.06 + st + (ax_ - 0.1) * 0.8) < 0.034)) { a = 1.0; m = g * 0.8; up = 0.2; }
        } else if (k == 18) {                                   // a beetle of the sand, from above, its head up: black, on six long legs
            float y = q.y - 0.05, ax_ = abs(q.x), s_ = q.x > 0.0 ? 1.0 : -1.0; vec2 b = vec2(q.x / 0.36, (y + 0.16) / 0.52); float r = dot(b, b); for (int i = 0; i < 3; i++) { float f = float(i) - 1.0, st = go ? 0.13 * sin(pose * 90.0 + 3.14 * mod(f + (s_ > 0.0 ? 1.0 : 0.0), 2.0)) : 0.0; if (ax_ > 0.2 && ax_ < 0.86 && abs(y + 0.10 - 0.34 * f - st - (ax_ - 0.25) * 0.75 * (f == 0.0 ? 0.15 : f)) < 0.045) { a = 1.0; m = vec3(0.020, 0.016, 0.014); up = 0.2; } }
            vec2 h = vec2(q.x / 0.24, (y - 0.42) / 0.20); if (dot(h, h) < 1.0) { a = 1.0; m = vec3(0.016, 0.014, 0.014); up = 0.5; } if (r < 1.0) { a = 1.0; m = mix(vec3(0.014, 0.013, 0.015), vec3(0.16, 0.17, 0.19), smoothstep(0.25, 0.0, length(b - vec2(-0.25, 0.30)))) * (ax_ < 0.02 ? 0.5 : 1.0); up = 0.6; }
        } else {                                                // a grey wagtail, its head to the right: grey above, yellow below, a long tail that bobs
            vec3 grey = vec3(0.185, 0.20, 0.22), yel = vec3(0.60, 0.46, 0.045); vec2 b = (q - vec2(0.12, -0.12)); b = vec2(b.x + 0.25 * b.y, b.y - 0.22 * b.x) / vec2(0.42, 0.24); float r = dot(b, b); if (r < 1.0) { a = 1.0; up = b.y * 0.8 + 0.3; m = mix(yel, grey, smoothstep(-0.05, 0.15, b.y)); if (!go && b.x < 0.25 && abs(b.y - 0.22 - 0.2 * b.x) < 0.20) m = b.y < 0.12 ? vec3(0.45) : vec3(0.03); }
            vec2 h = (q - vec2(0.50, 0.17)) / vec2(0.175, 0.150); r = dot(h, h); if (r < 1.0) { a = 1.0; up = h.y * 0.8 + 0.3; m = h.y < -0.35 ? vec3(0.55) : grey; if (abs(h.y - 0.35) < 0.12) m = vec3(0.55); if (length(h - vec2(0.35, 0.10)) < 0.20) m = vec3(0.01); } float bl = q.x - 0.65; if (bl > 0.0 && bl < 0.17 && abs(q.y - 0.165) < 0.030 - 0.12 * bl) { a = 1.0; m = vec3(0.03); up = 0.3; }
            float tl = -(q.x + 0.18); if (tl > 0.0 && tl < 0.80 && abs(q.y + 0.20 + 0.20 * tl) < 0.050) { a = 1.0; m = q.y + 0.20 + 0.20 * tl < -0.020 ? vec3(0.55) : vec3(0.035); up = 0.4; }
            if (!go) { if (q.y < -0.28 && q.y > -0.80 && (abs(q.x - 0.10) < 0.020 || abs(q.x - 0.20) < 0.020)) { a = 1.0; m = vec3(0.16, 0.10, 0.07); up = 0.2; } }
            else { float f = sin(pose * 70.0), y = (q.y - 0.02) * (f > 0.0 ? 1.0 : -1.0); if (y > 0.0 && y < 0.15 + 0.70 * abs(f) && abs(q.x - 0.10 + 0.22 * y) < 0.24 * (1.0 - 0.55 * y)) { a = 1.0; m = y > 0.35 && y < 0.45 ? vec3(0.55) : vec3(0.055, 0.057, 0.06); up = 0.4; } }
        }
        c *= m * 1.35 * (0.62 + 0.62 * clamp(up, -0.4, 1.0));
    } else if (k == 0) { float w = 0.62 * (1.0 - q.y * q.y) * (1.0 - 0.35 * q.y); a = step(abs(q.x), w); c *= 1.0 - 0.35 * smoothstep(0.10, 0.0, abs(q.x)); }
    else if (k == 3) { float r = q.y > -0.05 ? length(vec2(q.x - 0.45, q.y - 0.45) * vec2(1.0, 1.05)) - 0.55 : length(vec2(q.x - 0.38, q.y + 0.42)) - 0.42; a = step(r, 0.0); c *= mix(0.12, 1.0, smoothstep(0.0, -0.13, r)); }
    else if (k == 4) { float w = mix(0.42, 0.06, q.x) , s = q.y + 0.35 * q.x * q.x; a = step(abs(s), w); if (q.x < 0.10) a = max(a, step(abs(q.x), 0.09) * step(abs(q.y), 1.0)); }
    else if (k == 39) {                                          // a moth: two broad wings, paler toward their edge, and a furry body
        float x = abs(q.x), y = q.y + 0.10; a = step(length(vec2((x - 0.46) / 0.50, (y - 0.10 - 0.45 * x) / 0.42)), 1.0); a = max(a, step(length(vec2((x - 0.34) / 0.38, (y + 0.36) / 0.34)), 1.0)); c *= 0.75 + 0.75 * smoothstep(0.35, 0.95, length(q)) - 0.25 * step(0.55, fract(x * 3.1 + y)); if (length(vec2(q.x / 0.13, y / 0.62)) < 1.0) { a = 1.0; c *= 0.55; } }
    else if (k == 38) {                                          // half a rook from above: a broad wing, its end split into fingers, the body, a wedge of a tail, the bill
        float w = mix(0.50, 0.34, smoothstep(0.1, 0.8, q.x)) * (1.0 - smoothstep(0.90, 1.0, q.x)), s = q.y - 0.12 + 0.30 * q.x * q.x - 0.14 * smoothstep(0.0, 0.35, q.x); a = step(abs(s), w); if (q.x > 0.70 && fract((s + 0.5) * 6.0) < 0.38 * smoothstep(0.70, 0.95, q.x)) a = 0.0;
        float b = q.y > 0.0 ? 0.085 * sqrt(max(1.0 - q.y * q.y / 0.90, 0.0)) + 0.015 : 0.085 + 0.075 * smoothstep(-0.55, -1.0, q.y); if (q.x < b) a = 1.0; }
    else if (k == 9) a = step(abs(q.x), q.y > 0.55 ? 1.0 : 0.55);
    else if (k == 10) { float w = abs(q.x); a = step(abs(abs(q.y) - 0.5 + 0.12 * w), 0.36 * (1.0 - 0.35 * w)); }
    else if (k == 5) a = (1.0 - q.x * q.x) * smoothstep(1.0, 0.2, abs(q.y));
    else { float r = dot(q, q); a = r >= 1.0 ? 0.0 : exp(-r * 3.0) - 0.0498; }
    a *= v_c.a;
    if (k == 2) {                                               // a light: added. Its halo is its own, and it stays under what makes the lens bloom: that made petals of it, which came and went from frame to frame
        float r = dot(q, q), e = smoothstep(1.0, 0.5, r), m = exp(-r / max(v_c.a * v_c.a, 1e-4)), g = m + e * (0.040 * exp(-r * 9.0) + 0.010 * exp(-r * 2.0)); if (r >= 1.0 || g < 0.001) discard; c = mix(c, vec3(0.95, 1.0, 0.55) * c.g, 0.7 * m);
        o_col = vec4(hdr_enc(c * g * 1.35), 0.0); o_alb = vec4(vec3(0.0), min(g * 1.5, 1.0)); return; }
    if (a < 0.004) discard;
    o_col = vec4(hdr_enc(c) * a, a); o_alb = vec4(vec3(a), a);
}
