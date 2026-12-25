// Headless PC build used for testing: software rasteriser, no sound, scripted input, PPM screenshots.
#include "rt.h"
#include "glue.h"
#include "input.h"
#include <stdio.h>
#include <stdarg.h>
#include <string>
#include <chrono>
static std::string dir = "data/"; static uint32_t fb[SCR_W * SCR_H]; static int cx, cy, cw, ch; static uint32_t tmp[64][256]; static int ntmp; static bool draw_on = true; long nquads;
void p_begin(uint32_t bg) { for (auto& p : fb) p = bg; ntmp = 0; nquads = 0; } void p_end() {} void p_scissor(int x, int y, int w, int h) { cx = x; cy = y; cw = w; ch = h; } uint32_t* p_tmpclut() { return ntmp < 64 ? tmp[ntmp++] : nullptr; }
void p_quad(TexPage* t, const Vtx* q, uint32_t col, const uint32_t* clut) { nquads++; if (!draw_on) return; float ax = q[1].x - q[0].x, ay = q[1].y - q[0].y, bx = q[2].x - q[0].x, by = q[2].y - q[0].y, d = ax * by - ay * bx; if (d == 0) return; float x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; for (int i = 0; i < 4; i++) { x0 = fminf(x0, q[i].x); x1 = fmaxf(x1, q[i].x); y0 = fminf(y0, q[i].y); y1 = fmaxf(y1, q[i].y); }
  int X0 = imax(cx, ifloor(x0)), Y0 = imax(cy, ifloor(y0)), X1 = imin(cx + cw, iceil(x1)), Y1 = imin(cy + ch, iceil(y1)); for (int y = Y0; y < Y1; y++) for (int x = X0; x < X1; x++) { float px = x + 0.5f - q[0].x, py = y + 0.5f - q[0].y, s = (px * by - py * bx) / d, r = (py * ax - px * ay) / d; if (s < 0 || r < 0 || s >= 1 || r >= 1) continue; uint32_t c = 0xffffffff; if (t) { float u = q[0].u + s * (q[1].u - q[0].u), v = q[0].v + r * (q[2].v - q[0].v); c = clut[t->px[imin(t->h - 1, imax(0, (int)v)) * t->w + imin(t->w - 1, imax(0, (int)u))]]; }
    int a = (c >> 24) * (col >> 24) / 255; if (!a) continue; uint32_t& o = fb[y * SCR_W + x], n = 0xff000000; for (int k = 0; k < 24; k += 8) { int sc = (c >> k & 255) * (col >> k & 255) / 255, dc = o >> k & 255; n |= (uint32_t)((sc * a + dc * (255 - a)) / 255) << k; } o = n; } }
void* p_texalloc(size_t n) { return malloc(n); } void p_texfree(void* p) { free(p); }
static void* rdf(const std::string& f, size_t* n) { FILE* h = fopen(f.c_str(), "rb"); if (!h) return nullptr; fseek(h, 0, SEEK_END); *n = ftell(h); rewind(h); void* p = malloc(*n + 1); if (fread(p, 1, *n, h) != *n) {} fclose(h); return p; }
void* p_load(const char* n, size_t* s) { return rdf(dir + n, s); } void* p_loadsave(const char* n, size_t* s) { return rdf(n, s); } bool p_save(const char* n, const void* d, size_t s) { FILE* h = fopen(n, "wb"); if (!h) return false; fwrite(d, 1, s, h); fclose(h); return true; }
static bool vlog; int p_play(int id, int) { if (vlog) printf("  sfx %s\n", class_names[id]); return 0; } void p_vol(int, float) {} void p_stop(int) {} int p_music(int id, int) { if (vlog) printf("  music %s\n", class_names[id]); return 0; } void p_musicvol(float) {} void p_musicstop() {}
void p_log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); putchar('\n'); fflush(stdout); }
unsigned p_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); } const char* p_lang() { const char* l = getenv("GLANG"); return l ? l : "en"; } void p_date(long long* m) { *m = 1782900000000LL; }
#include <execinfo.h>
#include <set>
void p_trace(const char* w) { static std::set<void*> seen; void* b[14]; int n = backtrace(b, 14); if (!seen.insert(b[2]).second) return; printf("SCRIPT ERROR %s:", w); extern char __executable_start; for (int i = 2; i < n && i < 9; i++) printf(" %lx", (long)((char*)b[i] - &__executable_start) - 1); puts(""); }
static void shot(const char* n) { FILE* f = fopen(n, "wb"); fprintf(f, "P6 %d %d 255\n", SCR_W, SCR_H); for (auto c : fb) { fputc(c & 255, f); fputc(c >> 8 & 255, f); fputc(c >> 16 & 255, f); } fclose(f); }
// script: "f<frames>" run, "s<name>" screenshot, "t<x>,<y>" tap, "l0/1 r0/1" keys, "b" back, "L<n>" jump to level, "P" print state, "m<n>" monkey-play n frames, "v" verbose
static int kl, kr; static void key(int c, int& s, int v) { if (s != v) { s = v; rt_key(c, v); } }
static void frame(bool r) { try { rt_frame(); } catch (AsError&) { p_log("script error"); } if (r) { rt_render(); in_draw(); p_end(); } { static int st = getenv("GCSTEP") ? atoi(getenv("GCSTEP")) : 400; gc_step(st); } glue_save(); }
int run(int c, char** v);
int main(int c, char** v) { try { return run(c, v); } catch (AsError&) { p_log("uncaught script error"); return 1; } }
int run(int c, char** v) { if (getenv("DATA")) dir = std::string(getenv("DATA")) + "/"; unsigned t0 = p_ms(); rt_init(); glue_start(); int fr = 0; unsigned seed = 1;
  for (int i = 1; i < c; i++) { const char* a = v[i] + 1; switch (v[i][0]) { case 'f': for (int n = atoi(a); n--; fr++) { if (!kl && !kr) in_update(0, 0, 0); frame(true); } break; case 's': shot(a); break; case 't': { float x, y; sscanf(a, "%f,%f", &x, &y); rt_touch(1, x, y); frame(true); frame(true); rt_touch(0, x, y); frame(true); fr += 3; break; }
      case 'l': key(37, kl, atoi(a)); break; case 'r': key(39, kr, atoi(a)); break; case 'b': rt_back(); break; case 'v': vlog = true; break; case 'L': glue_goto_level(atoi(a)); break; case 'P': { gc_collect(); float x, y; glue_hero(&x, &y); p_log("[%d] %s hero %.0f,%.0f quads %ld objs %d t=%ums", fr, glue_state(), x, y, nquads, gc_objects, p_ms() - t0); break; }
      case 'k': { unsigned m = strtoul(a, nullptr, 10); in_update(m, 0, 0); frame(true); in_update(0, 0, 0); for (int q = 0; q < 8; q++) { in_update(0, 0, 0); frame(true); } fr += 9; break; }
      case 'm': for (int n = atoi(a); n--; fr++) { seed = seed * 1103515245 + 12345; unsigned q = seed >> 16; if (n % 7 == 0) { key(39, kr, (q & 15) < 11); key(37, kl, !kr && (q & 16)); } glue_hide_pause(); frame(n % 4 == 0); } key(39, kr, 0); key(37, kl, 0); break; } } return 0; }
