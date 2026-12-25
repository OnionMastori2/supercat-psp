// Turns PSP buttons into what the game expects: left/right keys in levels, and a pointer (nub, or D-pad jumping between buttons) everywhere else.
#include "rt.h"
#include "glue.h"
#include "input.h"
#include <stdio.h>
static float px = SCR_W / 2, py = SCR_H / 2; static int show; static P<Button> foc; static unsigned prev; static int kL, kR, rep, seqd, seqt; static bool tdn;
void in_roots() { gcm(foc); }
static void key(int code, int& st, int v) { if (st != v) { st = v; rt_key(code, v != 0); } }
static bool center(Button* b, float& x, float& y) { Bounds q; b->bnd(b->toSpace(nullptr), q); if (q.x1 <= q.x0) return false; x = (q.x0 + q.x1) * 0.5f; y = (q.y0 + q.y1) * 0.5f; return true; }
static bool usable(Button* b, float& x, float& y) { if (!b->get_stage()) return false; for (DisplayObject* p = b; p; p = p->par_) if (!p->vis_ || p->alpha_ < 0.05f || !p->touch_) return false; if (!b->en || !center(b, x, y)) return false; return Starling::cur_->stage->hit(x, y) == b; }
struct Pick { Button* b; float s, x, y; };
static void scan(DisplayObject* o, int dx, int dy, Pick& best) { if (!o->vis_ || !o->touch_) return;
  if (isa(o, CID_Button, CIDE_Button)) { Button* b = (Button*)o; float x, y; if (glue_playing()) for (int k = 0; k < 4; k++) if (b == glue_icon(k)) return; if (b == foc || !center(b, x, y)) return; float ax = x - px, ay = y - py, along = ax * dx + ay * dy, off = fabsf(ax * dy) + fabsf(ay * dx); if (along < 3 || y < 0 || y >= SCR_H || x < -160 || x > SCR_W + 160) return; float s = along + off * 2.2f; if (s < best.s && usable(b, x, y)) best = { b, s, x, y }; return; }
  if (isa(o, CID_DisplayObjectContainer, CIDE_DisplayObjectContainer)) { auto* c = (DisplayObjectContainer*)o; for (int i = 0; i < c->nk; i++) scan(c->k[i], dx, dy, best); } }
static void step(int dx, int dy) { Pick p = { nullptr, 1e9f, 0, 0 }; scan(Starling::cur_->stage, dx, dy, p); show = 240; if (p.b) { foc = p.b; px = p.x; py = p.y; } else if (dx) glue_map_scroll(-dx * 5.0f); }
void in_update(unsigned b, float nx, float ny) {
  glue_hide_pause();
  unsigned hit = b & ~prev, held = b; prev = b; bool play = glue_playing() && glue_input_free();
  if (hit & IN_BACK) rt_back();
  static const unsigned icon_key[4] = { IN_START, IN_TRIANGLE, IN_TRIANGLE, IN_UP }; bool used = false; float ix, iy;
  for (int k = 0; k < 4 && !tdn; k++) if ((hit & icon_key[k]) && (k < 2 || play)) { Button* i = glue_icon(k); if (i && usable(i, ix, iy)) { i->dispatchEventWith(Event::TRIGGERED, true); used = true; } }
  if ((hit & IN_START) && !used) rt_back();
  if (play) { foc = nullptr; show = 0; if (tdn) { tdn = false; rt_touch(0, px, py); }
    bool l = held & (IN_LEFT | IN_SQUARE | IN_L) || nx < -0.5f, r = held & (IN_RIGHT | IN_CROSS | IN_R) || nx > 0.5f; if (l && r) { if (hit & (IN_LEFT | IN_SQUARE | IN_L)) r = false; else if (hit & (IN_RIGHT | IN_CROSS | IN_R)) l = false; else { l = kL; r = kR && !kL; } }
    key(37, kL, l); key(39, kR, r); return; }
  key(37, kL, 0); key(39, kR, 0);
  if (Button* d = glue_map_default()) { foc = d; show = 240; }
  if (nx || ny) { px += nx * 4; py += ny * 4; foc = nullptr; show = 240; float s = 0; if (px < 4) { s = px - 4; px = 4; } if (px > SCR_W - 4) { s = px - (SCR_W - 4); px = SCR_W - 4; } py = py < 4 ? 4 : py > SCR_H - 4 ? SCR_H - 4 : py; if (s) glue_map_scroll(-s * 1.5f); }
  if (foc) { float x, y; if (usable(foc, x, y)) { px = x; py = y; if (x < 60) glue_map_scroll((60 - x) * 0.15f); else if (x > SCR_W - 60) glue_map_scroll((SCR_W - 60 - x) * 0.15f); } else if (!tdn) { foc = nullptr; show = 0; } }
  if (held & (IN_L | IN_R)) glue_map_scroll(held & IN_L ? 6.0f : -6.0f);
  unsigned d = held & (IN_LEFT | IN_RIGHT | IN_UP | IN_DOWN); if (!d) rep = 0; else if (!tdn) { if (rep == 0 || (rep > 16 && rep % 5 == 0)) step(d & IN_LEFT ? -1 : d & IN_RIGHT ? 1 : 0, d & (IN_LEFT | IN_RIGHT) ? 0 : d & IN_UP ? -1 : 1); rep++; }
  bool t = held & IN_CROSS; if (t || tdn) { px = px < 1 ? 1 : px > SCR_W - 2 ? SCR_W - 2 : px; rt_touch(t, px, py); } tdn = t; if (show) show--; }
static void box(int x, int y, int w, int h, uint32_t c) { float a = x, b = y, d = x + w, e = y + h; Vtx q[4] = { { a, b, 0, 0 }, { d, b, 0, 0 }, { a, e, 0, 0 }, { d, e, 0, 0 } }; p_quad(nullptr, q, c, nullptr); }
// PSP button name under each corner icon, in the game's own small font on a dark tag
static void labels() { static Texture* f[5]; static bool init; static const char* s = "start"; static const uint32_t DARK = 0xe6302028, GREEN = 0xff9ee04a, WHITE = 0xfff0f8ff;
  if (!init) { init = true; for (int i = 0; i < 5; i++) { char n[32]; snprintf(n, 32, "whiteSmallFontChar_%d", s[i]); f[i] = TextureManager::hudTextureAtlas->getTexture(mkstr(n)); } }
  for (int k = 0; k < 4; k++) { Button* b = glue_icon(k); float cx, cy; if (!b || !usable(b, cx, cy)) continue; Bounds q; b->bnd(b->toSpace(nullptr), q); if (q.y1 < 12) continue;
    int w = 9, y = iround(q.y1) + 1; if (k == 0) { w = 3; for (Texture* t : f) if (t) w += t->w - 1; } int x = iround(cx) - w / 2; if (x + w > SCR_W - 1) x = SCR_W - 1 - w; if (x < 1) x = 1;
    box(x, y + 1, w, 9, DARK); box(x + 1, y, w - 2, 11, DARK);
    if (k == 0) { int p = x + 1; for (Texture* t : f) if (t) { draw_tex(t, { 1, 0, 0, 1, (float)(p - t->fx), (float)(y - 7) }, 0xffffff, 1, 0); p += t->w - 1; } }
    else if (k == 3) { box(x + 4, y + 3, 1, 1, WHITE); box(x + 3, y + 4, 3, 1, WHITE); box(x + 2, y + 5, 5, 1, WHITE); box(x + 4, y + 6, 1, 3, WHITE); }      // up arrow
    else { box(x + 4, y + 2, 1, 2, GREEN); box(x + 3, y + 4, 1, 2, GREEN); box(x + 5, y + 4, 1, 2, GREEN); box(x + 2, y + 6, 1, 2, GREEN); box(x + 6, y + 6, 1, 2, GREEN); box(x + 1, y + 8, 7, 1, GREEN); } } }      // triangle
void in_draw() { labels(); if (!show) return; int x = iround(px) - 1, y = iround(py) - 1; static const uint8_t arrow[] = { 1, 2, 3, 4, 5, 6, 7, 8, 5, 2 };      // a small pointer, drawn from solid rows
  for (int pass = 0; pass < 2; pass++) for (int i = 0; i < 10; i++) { int o = pass ? 0 : 1; float x0 = x + (i > 7 ? 2 : 0) - o, x1 = x0 + arrow[i] + 2 * o, y0 = y + i - o, y1 = y0 + 1 + 2 * o; Vtx q[4] = { { x0, y0, 0, 0 }, { x1, y0, 0, 0 }, { x0, y1, 0, 0 }, { x1, y1, 0, 0 } }; p_quad(nullptr, q, pass ? 0xffffffff : 0xff302028, nullptr); } }
