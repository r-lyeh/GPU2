# Study: DASHR (Tom Forsyth, Sep/2026)

Jan/2027. Read; the trunks are built, in another way. Video: https://www.youtube.com/watch?v=-Su9YrcazRk, paper and source: https://github.com/tomforsyth1000/DASHR

## What it is

Relief with real outlines on a mesh that bends. The mesh is drawn swollen by half the relief's depth; the pixel's ray then walks through that
skin and meets a height map. The ray stays straight in the object's own space: at every step a small texture says where on the surface that
place is. That texture is drawn again each frame from the bent mesh (256 x 256 in the demo), which is why bones may move it.
Two more textures take the ray across the seams of the unwrapped mesh. Light: a second ray through the same skin gives the relief's own shadow.

## What we can take

- [x] (done, but baked: a fine net for the nearest trunks, no walking in the pixel: `skin` in `library/scene/flora.c2`) **Trunks and thick roots** (best fit): bark with real depth on the nearest trunks, outlines too. A trunk is a tube, so the place on it is a
  formula (angle, height) and none of the three textures is needed. The wind's lean is a formula as well. Only within some 6 m, with a dial.
- [x] (done: `relief` in `shaders/tree_px.glsl`, 2% of the main pass; corners are real stones, `quoins`) **Walls and columns**: stones that stand out at the corners of a house or a ruin. Flat faces and round columns: again formulas.
- [x] (not needed: 8 to 14 equal steps and a line between the last two are enough for 6 cm) **Step by height**: the ray's step grows with its height over the relief and shrinks near it. Our rock walks by distance already, which is
  the same thought and safer.
- [ ] **Shadow inside the skin only**, the shadow map for the rest. We do the same on rock.
- [ ] **Animals' fur and feathers**: the full method, with its textures. Our animals are tiny and far; not worth it now.

## What speaks against it here

- One height a place: no overhangs, so nothing for the near rock, whose grid of distances does more.
- Every pixel of the swollen skin walks, also those that miss. On the UHD 630 that is what hurts: the trunks are drawn in front of much else.
- It gives no times, and says itself that its demo is not made for measuring.
- The depth has to be written by the pixel, so the early depth test is lost for these things.
