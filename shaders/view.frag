#version 450
#extension GL_GOOGLE_include_directive : require
// the debug views (src/view.c): what is drawn in place of a program that is being looked at. The pipeline adds these up, each times a constant of its own
// a triangle's edge wakes whole squares of 2 x 2 pixels, though only n of the four are in it: the others are worked out and thrown away. So a pixel here stands for 4 / n of them
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
#include "view.glsl"
void main() { o_col = view_say(); o_alb = vec4(0.0); }
