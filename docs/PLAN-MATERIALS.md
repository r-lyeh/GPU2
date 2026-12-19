# Plan: shine and glow for what the recipes make

Dec/2026. Plants, houses, castles and animals have a colour and a pattern, but iron, wet slate and wood shine alike, and only hot coal glows. Both come into the vertex as it is (20 bytes, `Vert` in `library/scene/flora.c2`), with no G-buffer.

## What is there now

- `library/core/material.c2` gives every material `rough` and `metal`. The bake drops both.
- A tile stands for a *pattern*, not for a material: steel, fur and cloth are all `PLAIN` and share one tile. So a table by tile would make a dog shine like a sword.
- The tile's number has 7 bits: 66 of 128 are used.
- The shade (`n.w`) is a signed byte that only uses 0 to 127.

## Steps

1. [x] **How a thing shines goes where a leaf has its share of the wind.** A wall has none, so that number is free: below zero it is one of fifteen kinds of shine (`shine_of` in `library/scene/flora.c2`, `SHINE` in `shaders/tree.frag`). Simpler than the table first planned: no new format, no new uniform, the tiles stay as they are.
2. [x] **Shine.** `tree.frag`, for what is built, up to 60 m: a highlight of the sun, the sky or the room mirrored, the four nearest fires, by roughness and metal; rain makes it smoother. Iron, steel, slate, wet wood, paint, panes, mosaics. (There is no glazed pot in the library yet.)
3. [x] **Glow.** Shade 0 to 127 as before; -1 to -127: how much it glows (the idea is Sebastian Aaltonen's). In a recipe: `wind` from 1 to 2 on something solid. Iron on the anvil and in the fire at the forge, the mouth of the lime kiln. [ ] Candles, the hammer mill's hearth.
4. [x] **Lit windows** were there already, from dusk on. New: the later it is, the fewer. [ ] A weak light in front of the nearest two or three houses.

## Cost and limits

- Memory and vertices: nothing more. Pixels: a few steps for built things near the camera. Aim: 0.2 ms at most in the village on the UHD 630, else a planner dial.
- Checks: `make test`, village, forge, kiln, church and harbour by day, in rain and by night, before and after; the flicker of small highlights in motion.

## Not in this plan

Deferred shading, normals in a buffer, reflections on wet ground.
