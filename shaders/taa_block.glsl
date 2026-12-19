    mat4 inv_vp;            // this frame's, without the jitter
    mat4 prev_vp;           // last frame's, without the jitter
    vec4 p;                 // xy: texel size, z: blend toward the current frame, w: 1 when the history is valid
    vec4 q;                 // x: 1 when the ambient occlusion applies, y: near, z: far, w: show the AO (1 blurred, 2 raw)
    vec4 sun;               // xyz: toward the sun, w: the sky's brightness
    vec4 sunc;              // the sun's colour
    vec4 sky_h;             // the look (see r_look): horizon rgb
    vec4 sky_z;             // zenith rgb, w: its power
    vec4 sky_g;             // x: the sun glow's strength, y: its tightness
    vec4 cl;                // the clouds (cloud.glsl)
    vec4 cl2;
    vec4 d;                 // x: 1 for the demodulated history (the light is blended, the albedo is this frame's own), 0: the colour is blended; y: the eye adaptation's exposure, z: the frame's number, w: the clouds' steps + 100 x the shafts'
    vec4 air0, air1;        // the air (air.glsl)
    vec4 amb;               // the sky's light on the clouds; w: how much haze there is (r__haze in src/gpu.c)
    vec4 can0, can1;        // the canopy map
    vec4 mist;              // x: how thick the air of the woods is (1/m; 0: no shafts), y: how far it is walked through (m), z: the height it lies under (m), w: how fast it thins out above
    vec4 fog;               // the mist that lies in the valleys: x: how thick (1/m; 0: none), y: how high its top is (m), z: its drift (m), w: steps
    vec4 mlo, mhi;          // the model's box (mlo.w: 1 when there is one): no mist in a house. mhi.w: how torn the mist is
    vec4 uw;                // the eye is under water: x: how thick it is (1/m; 0: it is not), y: its level, z: the time, w: how much light goes in
    vec4 usea;              // the sea over the eye (src/sea.c): the way the wind blows, how high (m) its waves and its chop are here; none: a pool
    vec4 cling;             // the cloud that hangs on the slopes: x: how thick (1/m; 0: none), y: how high its middle is, z: half its depth (m), w: steps
    vec4 lens;              // x: 1 when the water's surface stands before the lens, y: how far in front of the eye the lens is, zw: how high the water stands there, in the middle, and how that changes to the right
    vec4 more;              // x: 1: the net of light on the bed is the one that was followed through waves (caustic.glsl), zw: how large the ambient occlusion is drawn
    vec4 sq[4];             // the open sea's square in its three sizes (water_px.glsl); [3]: how large this picture and the last one are drawn (pixels)
    vec4 bolt;              // lightning: how bright it is now (0: none), where it stands (x, z), its number
    vec4 lean;              // the wind by the ground (x, z: m/s), the time
