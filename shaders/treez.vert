#version 450
#extension GL_GOOGLE_include_directive : require
// the plants' depth alone, before their light: tree_vs.glsl
#define DEPTH_ONLY 1
#include "tree_vs.glsl"
