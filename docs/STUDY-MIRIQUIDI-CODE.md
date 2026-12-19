# What Miriquidi's code can teach us

Dec/2026. Floooh's `llm-arzgebirg-1` was imported for what it draws ([ROADMAP-MIRIQUIDI.md](ROADMAP-MIRIQUIDI.md)). This is about how it does it: read were its notes (`docs/spec`), all shared shader code, terrain, trees, plants, water, sky, clouds, light in the air, and the C side of the sun map, the tiles and the frame. Not read: map, texts, HUD, and most of the towns' layout.

Theirs is a forward renderer with 4x MSAA and three shadow maps, no frame gathered from others, a laptop's GPU at 1 to 2 million pixels. Ours is forward too, with TAA by choice, baked shadows and light, 77 thousand to 300 thousand pixels. What was tried is measured on the UHD 630; the rest is a judgement.

## Why it is so fast

It draws more than we do: 1.7 to 2.1 million triangles a frame; our glade has 265 thousand. Each piece costs less:

- A tree further off than 80 m is a picture on two triangles, and of the far ones only 30 to 75% are drawn, a little wider. (We have pictures too.)
- A plant of grass is three crossed pictures of a tuft, 6 triangles. Ours are blades.
- A corner of a tree is turned, moved and bent by the wind, no more. Ours worked out roots, haze, tint and motion at each corner, and twice, for depth and for light.
- No rock found by marching, no ambient occlusion, one last pass that only sets the colours.

## Tried

- [x] **A short shader for the corners of what grows** (`tree_lean.glsl`): no textures, no true sines, what is the same for the plant comes from `plant.comp`. The same picture. Main pass at 320 x 240, best tenth of 120 pairs of frames: glade 8.07 to 7.07 ms, forest 9.01 to 6.73 ms.
- [ ] **Outer leaves first** (`sort_from_outside`): nothing, from 0.4 ms worse to 0.2 ms better in glade and forest at both sizes. We draw the depth of the leaves first, so a hidden leaf is never lit, whatever the order. Left out.
- [ ] **One pass for leaves in place of two**, as theirs: 3.6 to 18 ms worse. Our light on a leaf is dear, drawing its depth first is right.

A lesson about timing: with something else at work on the GPU the median of `ab` is worthless (the same scene went from 7 to 29 ms). `ab` prints the best tenth of each side now; that one can be trusted.

## Later

- [x] (done: `shaft.comp`, 96 x 56 x 20; 1.8 ms less in the woods) **Light in the air as 32 slices** (`air.glsl`): a small picture (192 x 108 a slice there; 80 x 60 x 24 would do for our 320 x 240) says how much of the air is in the sun, by distance. Other points of it are looked at each frame and mixed with the last result at the same place in the world, so it does not flicker. Shafts would then be there for all that is drawn, leaves and water too, at a fixed price. Ours: 4 to 9 steps for every pixel.
- [ ] **Cards as wide as what is painted on them** (`foliage_shape`): fewer empty pixels of leaves. In the bake.
- [ ] **The foot of a plant has the ground's own light** (`ground_below`, `fs_plant`): colour and slope of the ground at the foot, the leaf's higher up. Ours takes the colour, not the slope.
- [ ] **Rivers in seconds, not metres** (`init_flow`): the place along a stream is the time to its mouth, so one number moves all of it and nothing is stretched. One look in place of our two that fade over each other.

Not taken: the clouds as a picture of the whole sky. Ours look better.

## Perhaps

- **Positions from the eye** (`to_clip`): the camera is taken off before the matrix, or depth is rounded to centimetres far from the world's middle. We had the same illness in another place this week (the near rocks trembled) and cured it there. For all shaders: many small edits, worth it if thin things flicker far out.
- **The near plane as far away as there is room** (`camera_clearance`): 1 m in the open, 0.18 m at a wall, 5 m in the air. Ours is 0.5 m, on foot 0.16 m. Five lines, better depth far away.
- **A bright colour keeps its hue** (`tonemap` in `post.glsl`): with one curve for each channel orange turns yellow. Fires and sunsets would be redder, but every picture changes: a choice, not a default.
- **The sun map by one sweep** (`sweep`): the height of the shadow goes from row to row along the light, so a map of any size takes one pass; it is spread over 336 frames and blended in 24 strips. Our day repaints the baked light: the same trick would let the sun move at real speed without a cost that is seen.
- **Fields raised to the top of the corn** far away, which sink only where the corn is full grown. Ours are blocks past 58 m; theirs has no edge.

## Have already, or not for us

- The same here: pictures of trees from above as well (ours eight at 45 degrees), HDR in 10 bits through a curve, leaves that fade when seen from their edge, mirrored trees of other widths, two levels that share the pixels by a pattern and never show both, no leaves in a crown's middle, ground drawn after what hides it, water that shows sky and banks, stars by their real light, the eye that gets used to the dark.
- Three shadow maps and MSAA: our sun is baked and our canopy map does the rest, for less.
- One draw call for each kind of thing by reading the vertices from a buffer: they went from 887 to 35 calls. Ours has few calls as it is, and Intel's vertex cache would be lost.
- Noise worked out a row at a time (`noise2_row`): for textures made at each start. Ours are baked.

## Ways of working worth copying

- `optimizations.md`: a table with a line for each change and what it saved, in megabytes read a frame. That number is the same on every machine, unlike a time, and it is right even when a laptop changes its clock.
- How often a pixel is drawn, counted by the samples that pass, for five places. `space` could show ours.
- Each thing left out by turns to time it: we do (`ab`, `tune`).
- A list of what was not tested. Honest, and short.
