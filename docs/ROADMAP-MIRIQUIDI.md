# What we take from Miriquidi

[Miriquidi](https://github.com/floooh/llm-arzgebirg-1) by Andre Weissflog: a walk through the Ore Mountains around 1450, C and sokol, WebGL2, a download of 1.1 MB, everything but the heights made at the start. Its code is under **The Unlicense** (public domain), so we may copy it. Two things in it are not: the elevation data (GeoSN, dl-de/by-2-0; Copernicus) and some of the pictures in its `docs/images` (CC BY, CC BY-SA). Neither is used here.

Studied in Dec/2026, all of `src/` and `docs/spec/`. What we bring over is turned into C2 recipes and baked offline, as all our assets are.

## The two side by side

| | Miriquidi | gpu2 | Better |
|---|---|---|---|
| Broadleaf trees | leaves first, then a branch grown to each twig; 11 kinds with a form for the open and one for the wood | branches first, leaves at their ends: round balls, wider than high | theirs: **taken** |
| Spruce, fir | boughs like the ridge of a roof; an old fir's flat top | whorls of crossed fans, denser | both: fir and wood spruce taken, ours kept |
| Leaf pictures | 512 px, leaf by leaf, with ribs, fold, shade, which way each faces | 256 px, flat ovals | theirs: **taken** |
| Barks, walls, roofs | 26 surfaces with colour, height, shade | 20, some like drawings | theirs for bark, field stone, thatch, shingles: **taken** |
| Grass | painted tufts on three cards, 6 for each square metre, to 55 m | single blades bent by the wind near by, cards further out | ours near by; their tufts and flowers **added** |
| Where plants grow | a table of habitats: light, damp, height, soil | noise and wood density | theirs: **taken** |
| Forest edge | first 9 m a closed row of wide trees, bushes 5 m to both sides | the same | theirs: **taken** |
| Far trees | 4 sides x 2 heights, with normals | 8 sides x 2 heights, with normals and shade | ours |
| Sun's shade | 3 shadow maps and a map of far shadows made on the CPU | map of the crowns, baked shade of the land | each fits its own GPU budget |
| Haze | light and shade in the air in 32 slices | mist, shafts in the resolve | theirs is more exact, ours cheaper |
| Night sky | 6683 real stars of 1450, planets, the moon's true path | made up stars, Milky Way, the moon and planets on the zodiac; their catalogue as a switch | theirs: **taken** |
| Foot of walls and trunks | the ground's colour runs 10 to 30 cm up them (`fs_soil`) | the same, and less light in the corner | theirs: **taken** |
| Towns, history | real places, plans of houses, gardens, graveyards, gallows, hop poles | castle, abbey, harbour, mine, tavern, interiors | theirs: **taken** |
| Water, caves, sea, weather, seasons, animals, sound, walking | brooks | all of it | ours |
| Resolution | 1.9 million pixels, 4x MSAA, a laptop's GPU | 320 x 240 rebuilt to 640 x 480, UHD 630 | a different goal |

## Done

- [x] `core/foliage`: all 28 sprays, grasses, corn and flowers.
- [x] `core/surface`: all 26 surfaces. In use: barks of oak, beech, birch, pine, spruce, fir, maple, aspen; field stone, thatch, shingles. (Its straw on our haycocks looked like corduroy: ours stayed.)
- [x] `vegetation/crown`: 30 trees and shrubs. In use: oak, beech, birch, pine, fir, spruce of the wood, linden, maple, aspen, rowan, alder, willow, hazel, goat willow, blackthorn, each with its winter form.
- [x] `vegetation/tuft`: grass, sedge, knapweed, harebell, yarrow, goldenrod, bilberry, and where each grows (`FF_TUFT` in `src/flora.c`, by the undergrowth's dial).
- [x] Habitats: which tree stands where, by brook, ravine, dry rock, beech wood, spruce wood, clearing and edge, by light and height, each kind in groups (`fl__habitat` in `src/flora.c`). Oak, birch, maple and linden have a form for the inside of a wood.
- [x] The way each leaf faces, as light on it near by (`tree.frag`, baked by `bumps()` in `library/scene/flora.c2`).

## Done, second round

- [x] `library/farm/field.c2`: sheaves in shocks on the fields that are cut, stones picked off the land, faggots, dung heaps, a bread oven in the hamlet and one in the village, four kinds of graves by the chapel and the monastery's church with a roofed cross among them, a herb garden (thirteen herbs, sixteen beds, as on the plan of St. Gall), and the court's hill: gallows, wheels on poles, a stone table. `library/scene/field.c2` shows them in a row. Places `harvest`, `herbs`, `graves`, `gallows`.
- [x] Leaves lean to blue green or to yellow green from stand to stand, and differ more from tree to tree (`tree_vs.glsl`, after their `leaf_tint`).

## Done, third round

- [x] Rock, split: thin layers cut into blocks, each a flat face of its own light, dark under a layer's edge (`terrain.glsl`, after their `crags.c`), in two sizes, near and far; the near cliffs' steps are deeper.
- [x] Forest edge: a belt of bushes on both sides of the first trees, and the first row is a full one (`src/flora.c`, after `is_forest_edge`).
- [x] `library/farm/logs.c2`: a long house (parlour of logs, hall of clay between timbers, stable of boards, one low thatched roof with half hips, no chimney) and a store for grain on posts. In the hamlet and by the farm.
- [x] The Bright Star Catalogue (`src/stars.c`, `assets/stars.bin`, its source and its doubtful licence in `assets/stars.txt`): off; `--real-stars`, or `stars 1` in a ticket.

## Done, fourth round

- [x] Ground: forest floor, soil, road and pebbles (`library/scene/ground.c2`, baked into `assets/ground.bin`, four more layers beside grass, rock, sand and snow). `terrain.glsl` knows each ground by the tone the land was painted in; the colour stays the land's, the pattern is theirs.
- [x] Foot of walls, trunks and rocks: earth thrown up by the rain, in the ground's own colour, and less light in the corner (`tree.frag`, `rock.vert`; the colour comes along in 16 bits from `plant.comp`).
- [x] Basalt: no pillar has six equal sides any more, joints of different width, each its own grey, some rusty, pale crusts on top (`library/place/stone.c2`).

## Done, fifth round (`library/farm/work.c2`)

- [x] A great barn with its threshing floor, doors on both sides (`threshing`), a hammer mill with a wheel, two hammers and a hearth (`hammer`), hops on poles, a lime kiln with its ramp (`limekiln`), a weir above each mill, a windlass with its heap of ore at the mine, a charnel house by each churchyard. Cutwaters on the stone bridge.
- [x] Fields: strips with their own brightness and a line of grass between them; the corn keeps its height into the distance (blocks of it, past 58 m).

## Done, sixth round

- [x] Of each tree's mesh more trees: half of them mirrored, from 14% narrower to 16% wider, near and far and in the shade they throw (`vary` in `plant.glsl`).
- [x] Far trees: some of a ball's light over the leaves' own.
- [x] Night: with a date (`r_night.date`) the moon and Venus, Jupiter and Mars go along the zodiac and each season has its own stars; shooting stars with a green head, a tail that glows on, and now and then a big one.
- [x] Their darker, browner palette was tried as a choice and taken out again (Dec/2026).

## Next: lush places

The idea came from a gorge full of green seen in a video: hardly a bare surface near the camera, three layers in each view, spots of colour.

- [x] Hanging ivy, ferns and moss on near cliffs, round the mouths of caves, in the cenote and the gorge (`library/vegetation/hang.c2`, `fl__on_rock` and `fl__walls_make` in `src/flora.c`; there is room for 384 plants now, 269 are used).
- [x] The same on what people have built: the aqueduct, the ruined keep, the abbey (`fl__ruins_make`).
- [x] Plants on ledges of rock: tufts of grass, harebells, ferns, campion, now and then a small spruce; further off turf on the ledges in the ground's paint.
- [x] Green banks on brooks (marsh marigolds, forget-me-nots, ferns) and on stretches of the lakes' shores (`shaders/bank.glsl`), sand between them.
- [x] Petals (in autumn leaves) that drift together on still water; six more flowers in patches of their own: daisies, buttercups, poppies by fields and roads, red campion where a wood begins, marigolds, forget-me-nots.

Not taken: the elevation data and its places, their renderer, the map and its texts.

## Later (from the comments on the shots, Dec/2026)

- [x] Storm: longer waves, rough backs, torn rows of foam, sliders.
- [x] Storm, further: spray torn off along whole crests, lightning.
- [x] Bushes: the light mesh is made of the near mesh's own sprays.

- [x] Fire: better flames, embers and light.
- [x] A desert like the Namib as a place of its own (`desert`, `pan`), with red rocks in the sand (`redrock`) and an `oasis`.
- [x] The inside of the glacier looks grown: scooped hollows, layers, bubbles, a brook on gravel.
- [x] Stained glass: windows with pictures, and the same pictures as light on the floor (`stained.glsl`).
- [x] Rock pools (`shelf`) are the slowest place on the coast. Why: the near rock, 7 of 18 ms in the main pass on the UHD 630, about 3 of them its chips (`ground 5`). Their slow parts are worked out once for a pixel now (`fine_at`): 214 to 162 ms on the software renderer.
- [x] Where houses, roads and trails are put, kept on disk (`src/keep.c`).

Their code, read for its tricks: [STUDY-MIRIQUIDI-CODE.md](STUDY-MIRIQUIDI-CODE.md).
- [x] Spider webs in a corner between two things: a fence's post and its rails, a bush's twigs.
