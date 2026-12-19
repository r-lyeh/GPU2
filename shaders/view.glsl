// view.glsl: how a pixel answers a debug view (src/view.c): 1 / n, 1, 1 / n - 1 / 4, where n of its square of 2 x 2 pixels are in the triangle
vec4 view_say() {
    float h = gl_HelperInvocation ? 1.0 : 0.0, x = abs(dFdxFine(h)), y = abs(dFdyFine(h)), m = abs(dFdxFine(dFdyFine(h)));      // x, y: 1 when the pixel beside it, the one above or below it is out
    float n = clamp(4.0 - x - y - (x + y < 0.5 ? m : x + y - m), 1.0, 4.0);                 // (and the one across: m = |it - x - y|)
    return vec4(1.0 / n, 1.0, 1.0 / n - 0.25, 1.0);
}
