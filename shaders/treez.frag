#version 450
#extension GL_GOOGLE_include_directive : require
// the plants' depth alone, before their light (tree.frag): the pixels between the leaves are thrown away here. In a crown ten leaves lie behind each other
layout(location = 0) in vec4 o0;                        // (tree_vs.glsl says what is in them)
layout(location = 1) in vec4 o1;
layout(location = 2) flat in vec4 o2;
layout(location = 3) flat in vec4 o3;
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
layout(set = 2, binding = 0) uniform sampler2DArray s_tile;
layout(set = 2, binding = 1) uniform sampler2DArray s_pic;
layout(set = 3, binding = 1) uniform T { vec4 tr, eye; } t;
void main() {
    vec3 v_wp = o0.xyz, v_uv = o1.xyz; vec4 v_fade = o2; v_fade.y = mod(v_fade.y, 8.0); vec2 v_pic = o3.xy; const float kind_ = o1.w;
    o_col = o_alb = vec4(0.0);
    if (v_fade.x > 0.02) {                              // between two levels: the new one comes in over the old, then the old one goes from behind it, so there are never holes to the sky. Other pixels every frame: the TAA blends them
        float d = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 5.588238 * floor(v_fade.y), vec2(0.06711056, 0.00583715))));
        if (v_fade.x < 1.0 ? d < v_fade.x * 2.0 - 1.0 : d >= v_fade.x * 2.0 - 2.0) discard;
    }
    float leaf = kind_; if (leaf <= 0.5) return;
    float cut = v_fade.z > 9.5 && v_fade.z < 10.5 ? 0.06 + 0.88 * fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))) + 0.61803399 * floor(v_fade.y)) : 0.42;
    const vec3 V = normalize(t.eye.xyz - v_wp);
    if (leaf > 1.5) {
        float rnd_ = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 5.588238 * floor(v_fade.y), vec2(0.06711056, 0.00583715))) + 0.37);
        vec3 at_ = vec3(v_uv.xy, rnd_ < smoothstep(0.12, 0.88, v_pic.y) ? v_pic.x : v_uv.z);
        if (texture(s_pic, at_).a < (v_fade.z > 9.5 && v_fade.z < 10.5 ? cut : 0.68)) discard;      // (more than the tiles': the pictures are soft at their edges, and at 0.42 a crown grew by a quarter when it became one)
    } else {
        float al = texture(s_tile, v_uv).a;
        vec3 fn = cross(dFdx(v_wp), dFdy(v_wp)); float facing = abs(dot(fn, V)) / max(length(fn), 1e-9);
        if (leaf > 0.5 && al < cut + 0.75 * (1.0 - smoothstep(0.20, 0.52, facing)) * (v_fade.z < 0.5 ? 0.85 - 0.85 * step(0.12, fract(v_uv.z + 0.02)) : step(v_fade.z, 9.5))) discard;      // (a card seen nearly edge on is a smear of its leaves: only the middles of the leaves are left of it, and then nothing. Each card is folded, spray() in library/vegetation/tree.c2: its other half is seen from the front then)
    }
}
