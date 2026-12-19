# c2: bugs met while writing the library

Checked in Dec/2026 on Linux x64, first at `94e402c`, again at `5ebece3` and with the copies in `3rd/c2` of then (the second is 1.0.4).

## Open

None known. `3rd/c2` is 1.0.7 (Dec/2026): with no flag, `-O2`, `-O3`, `-g` and `-gg` the plants come out the same byte for byte as with 1.0.5, and so do the 67 sounds and the scenes corner, fort, hamlet, lake and ruins with `-O3`. `-gg` finds nothing. The later 1.0.7 with threads and rpmalloc (Dec/2026) gives the same plants again with `-O3`, with and without `-rpmalloc`; 36.0 s and 35.5 where it was 38.9. `tools/bake.c` does not use rpmalloc: the recipes calculate, they hardly allocate.

## Fixed in 1.0.7

**1.0.6 crashed on a choice between two whole numbers when registers are short** (`library/scene/flora.c2`: "c2 crashed (SIGSEGV) while compiling", with no flag, `-O2` and `-O3`). This program did the same; now it prints -1336664654 with every flag:

```c
// c2 1.0.6 crashes compiling this with no flag, -O2 or -O3 (not with -O0 or -g): x == y ? a : b becomes MIR_SELEQ, and all of its four inputs are spilled
int f(int *p) {
    int a = p[0], b = p[1], c = p[2], d = p[3], e = p[4], g = p[5], h = p[6], i = p[7], j = p[8], k = p[9], l = p[10], m = p[11], n = p[12], o = p[13], q = p[14], r = p[15], s = p[16], t = p[17], u = p[18], v = p[19];
    int z = 0;
    for (int w = 0; w < 10; w++) {
        z += a == b ? c : d; z ^= e == g ? h : i; z += j == k ? l : m; z ^= n == o ? q : r; z += s == t ? u : v;
        a += z; b ^= a; c += b; d ^= c; e += d; g ^= e; h += g; i ^= h; j += i; k ^= j; l += k; m ^= l; n += m; o ^= n; q += o; r ^= q; s += r; t ^= s; u += t; v ^= u;
    }
    return z + a + b + c + d + e + g + h + i + j + k + l + m + n + o + q + r + s + t + u + v;
}
int main() { int p[20]; for (int i = 0; i < 20; i++) p[i] = i * 7 % 5; printf("%d\n", f(p)); return 0; }
```

Why: `x == y ? a : b` is now one instruction, `MIR_SELEQ dst, a, b, x, y`, with four whole-number inputs. When three or more of them have no register, `rewrite_insn` in `3rd/mir-gen.c` finds `rld_in_num > 2` and takes that for an address with a base and an index (`addr_reload_p`). It calls `reload_addr` with `in_mem_op_num` and `out_mem_op_num` both -1 and reads `ops[-1]`. The `gen_assert` at its top says so, but NDEBUG leaves it out: such a build reads whatever is there, so it could also make wrong code without a word. There are only two spare registers (`TEMP_INT_HARD_REG1`, `2`). Ways out: compare first and choose after, so that no more than two are needed at once; or make the choice a branch again where its inputs have no registers. The three others (`MIR_SELLT` and so on) look the same.


## The first working copy (Dec/2026, `compiler.c`)

- Bakes the plants to the same file, byte for byte, with `-O3` and `-gg`; `-gg` finds nothing.
- The same program: 130 s, against 140 with the build before it.
- `#pragma omp parallel for` on the pictures, and one waste taken out of the recipe: 38 s on two cores. The file is the same, and the older c2 still runs it (on one core).

## Fixed upstream the same night

- A nested function couldn't call a private function of its own module.
- A nested function couldn't call another nested function beside it.
- `f"{wide ? 5125 : 5123}"` needed parentheses; it no longer does.
- An unescaped quote inside `{}` in an f-string gave a misleading error; it now says what to write.

The examples were run again on `5ebece3` and pass. The corner scene baked to the same file, byte for byte, on `f63f80a` (the library has changed since, so the file has too), in 4 s instead of 11.

- An array's `count()` was hidden by a field of the same name in its element type.

With the copy in `3rd/c2` the plants bake to the same file, byte for byte, with no flag, `-g`, `-gg`, `-O2` and `-O3`, and `-gg` finds nothing wrong in the recipes. Time on one Linux core: 72 s with no flag (the build before took the same), 72 s with `-O3`, about 100 s with `-g` and with `-gg`.

The second working copy (Dec/2026, `C:\prj\compiler.c`), checked with `flora.c2` without flags: byte for byte the same file again, in 69 s where the one before took about 80 s on the same machine.

The third (Dec/2026) bakes the same file as well (58 s with the recipes as they were). The recipes themselves were the slow part: `open()` in `scene/flora.c2` now walks in cells of its grid, bytes become light through a table, and the tiles of `core/material.c2` are made on all cores. The plants take 19 s instead of 58 on two cores; 87 bytes of 49.6 million change, by 2 at most. The scenes corner, fort, ruins and hamlet are the same byte for byte and take 0.6 to 0.7 of the time.

The fourth (Dec/2026): sounds and the corner as before, and the plants the same as with the third.

The fifth (Dec/2026, 1.0.5; tables that grow, `{...}` by type, integers as pointers need a cast): all recipes compile without a change, and every file baked is the same, byte for byte.

The sixth (Dec/2026, by its `c2.h`): all recipes compile without a change, now that containers own the containers in them, and the plants bake to the same file, byte for byte. A braced default argument (`void f(V v = {1, 2})`) was "expression expected" at the call in the version before, and works in this one.

## Seen once, not reproduced

A crash (SIGSEGV) in a method that used a `map(string, int)` field of a zeroed struct. Three small programs with the same shape run correctly, so the cause may have been in the library's own code. Not to be counted as a c2 bug without a repro.
