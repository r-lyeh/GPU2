// bank.glsl: where turf comes down to a lake's water, in stretches of some fifty metres, and sand between them: how many metres the grass begins lower there. The ground's paint (vt_bake.frag) and its material (terrain.glsl) both ask. Not by the sea
float green_bank(vec2 p) {
    float in_ = 1.0 - smoothstep(1300.0, 1400.0, max(abs(p.x), abs(p.y)));
    return in_ <= 0.0 ? 0.0 : 2.5 * in_ * smoothstep(0.44, 0.56, 0.75 * vnoise(p * 0.020 + 77.0) + 0.25 * vnoise(p * 0.11 + 12.0));
}
