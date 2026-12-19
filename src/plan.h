// plan.h: the frame planner. Each frame it takes how long the last one took on the GPU (and, later, what the view looks like)
// and answers: which passes run, at what quality. It never touches the GPU, and it is a pure function of its inputs plus its own
// state, so a recorded session replays to the same decisions. SDL-free: tests/test.c drives it with a made-up cost model.
//
// The controller: the user's scalability file is the ceiling; the planner keeps a second copy (cur) under it and moves one dial
// at a time. Over budget (ema > 1.05 * budget for 6 frames): drop the dial whose next step loses least of the picture for each ms it saves (plan.c, pl_knobs), if it has room. Well under
// (for 60 frames: ema plus what the next dial back cost last time still fits the budget): raise it. Both wait a cooldown after any move, and a dial that was
// raised and then had to be dropped again soon after is locked for a while, so it cannot flicker.
// The resolution is not one of those dials: it follows the frame time by itself, in sixteenths of the base (320 -> 340 -> 360 ..), down within a few frames and up more calmly (Planner.side), from half the base to
// twice, and a little under what the dial `res` allows. So a heavier view costs pixels at once, and whether something else should go instead is settled after: while the resolution is lower than its dial says a dial is
// dropped, and while it is higher than the base the time that this costs counts as time to spare for the dials that are down.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "scal.h"

typedef struct FramePlan {
    int   internal_w, internal_h;   // the 3D passes' size (the blit to the window scales it)
    bool  taa, ao, ibl, shadows;
    bool  lens;                     // the lens's and the shutter's blur
    bool  upscale;                  // the picture is made at twice the size it is drawn in
    int   ao_div;                   // AO at 1/ao_div of the internal size: 1, 2 or 4
    int   detail_taps;              // the terrain's detail layers: 2 taps per layer, or 1
    int   shadow_pages;             // shadow page updates this frame, at most
    int   probes_per_frame;         // light probes refreshed this frame, at most
    float lod_error;                // geometry LOD threshold in pixels (bigger: coarser)
    float veg_error;                // the same for the plants alone: 1 (finest) to 4
    float ground;                   // the distance field's share of its reach (0: none)
    float water;                    // how finely water is looked at: 0..1
    float under;                    // the share of the woods' undergrowth
    float decor;                    // the share of the small moving things
    int   cloud_steps, shaft_steps; // steps through the clouds, and through the lit air of the woods
    int   level;                    // 0..100: how much of the user's ceiling is in use
} FramePlan;

typedef struct ViewStats {          // what the last frame showed (later: sky fraction, depth range, dynamic light coverage...)
    int props_in_view;              // triangles of the model drawn: 0 = none in view (the shadow and probe dials cost nothing then, so they are neither dropped nor left low)
    bool moving;                    // the camera moved or turned: every edge on the screen moves then anyway, and nobody sees the picture grow
} ViewStats;

#define PL_LAST 5
#define PL_KNOBS 15                 // (knob 0 is the resolution above the base: dropped first, raised last)
typedef struct Planner {
    Scalability ceil, cur;          // the user's values, and the ones in use (cur <= ceil)
    int   base_w, base_h;
    float budget_ms, ema_ms;
    int   over, under, cooldown;    // consecutive frames over/under, frames to wait after a move
    int   lock[PL_KNOBS];           // frames before a dial may be raised again
    int   last_raised, since_raise; // the dial raised last (-1: none), and how many frames ago
    float est[PL_KNOBS];            // what each dial is worth in ms (learned from how the frame time moved after it was moved)
    int   pend, pend_wait;          // the dial whose move is still settling (-1: none), and frames left
    float pend_ema;                 // the frame time when it was moved
    uint32_t frame;
    int   moves;                    // total dial moves (HUD, tests)
    bool  props_hidden;             // the last view showed no props
    int   shed, shed_calm;          // last resort: 1 = the AO pass is off because every dial was already at its floor and the frame was still over budget; frames spent calm since
    int still; float want; bool glide;         // the size that it goes to; glide: a pixel at a time (the renderer sets it: only where another size costs no new pictures), not at once
    float side, fast_ms;            // auto: how large the picture is against the base, 0.5 to 2 (the planner's own); the frame time, smoothed over three frames
    float last[PL_LAST];                // the last frames' times
    int   side_over, side_under, side_wait, side_up, side_moves;      // frames over and under, to wait after a move, how long it has to be under before it grows (longer after it has grown too soon)
    int   manual;                   // 0: the planner moves the dials; 1..9: every dial is held at that step between its lowest and the ceiling
} Planner;

void pl_init(Planner *p, const Scalability *ceiling, int base_w, int base_h, float budget_ms);
void pl_set_manual(Planner *p, int level);       // 0 = auto; 1 = every dial at its lowest .. 9 = every dial at the ceiling (the resolution boost too)
void pl_most(const Planner *p, int *w, int *h);  // the largest picture that auto goes to
void pl_step(Planner *p, float gpu_ms, const ViewStats *vs, FramePlan *out);   // vs may be NULL
void pl_plan(const Planner *p, FramePlan *out);                                // the plan for the current dials
