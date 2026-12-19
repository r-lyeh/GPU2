// smoke.glsl: the way smoke goes from a chimney, as a curve in the air: s seconds after it left. plume.vert puts a square round all of it, plume.frag walks through it as cloud.glsl does through a cloud
// (Z: the chimney's size, W: the wind (m/s, level), life: how many seconds of it are seen)
float smoke_up(float s, float Z) { return (0.80 + 0.35 * Z) * (1.0 - exp(-s * 0.32)) / 0.32 + 0.16 * s; }
float smoke_out(float s) { return 1.05 * s * s / (s + 2.5); }      // (times the wind)
float smoke_wide(float s, float Z) { return Z * (0.17 + 0.135 * s); }
float smoke_life(float Z) { return 11.0 + 3.0 * Z; }
