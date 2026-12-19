// veg_block.glsl: what the plants need to know of the view, the wind, the light (VegBlock in src/gpu.c); = the block in veg.vert and grass.comp
                // = veg.vert's
    mat4 view_proj;
    vec4 cam;
    vec4 hp;                // w: 1 for the pictures
    vec4 wd;                // x: time, z: tree line
    vec4 wind;
    vec4 k;                 // w: 1 when a model stands on the terrain
    vec4 lv[8];
    vec4 cells;
    vec4 blades;
    vec4 cl;
    vec4 cl2;
    vec4 sunv;
    vec4 rk;
    vec4 ring;
    vec4 ring_dt;           // x: seconds since the last frame (0: nothing to tell of how things moved); y: 1 / the side of the near ground's grid (m), z: how far that reaches (0: none there)
    vec4 outer;             // the near ground's second grid: 1 / its side, how far it reaches (0: there is none)
    vec4 boat, boat2;       // the boat that is rowed: its middle (x, z), how far it has turned and risen since the last frame; how far it has moved (x, z), 1 when there is one
    vec4 oar[4];            // its two oars, two to each: where the handle was a frame ago and how it was turned; how it sloped, how long it was, where the handle is now (x, z)
