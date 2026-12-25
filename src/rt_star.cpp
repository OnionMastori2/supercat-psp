// Starling display list, events, tweens, textures, touch input.
#include "rt.h"
#include <stdio.h>

Str *Event::TRIGGERED, *Event::TOUCH, *Event::ENTER_FRAME, *Event::ADDED_TO_STAGE, *Event::REMOVED_FROM_STAGE, *Event::COMPLETE, *Event::REMOVE_FROM_JUGGLER, *KeyboardEvent::KEY_DOWN, *KeyboardEvent::KEY_UP, *FlKeyboardEvent::KEY_DOWN, *FlKeyboardEvent::KEY_UP, *TouchEvent::TOUCH,
  *TouchPhase::BEGAN, *TouchPhase::MOVED, *TouchPhase::ENDED, *TouchPhase::HOVER, *TouchPhase::STATIONARY, *TextureSmoothing::NONE, *TextureSmoothing::BILINEAR, *ButtonState::UP, *ButtonState::DOWN, *ButtonState::OVER, *ButtonState::DISABLED,
  *Align::LEFT, *Align::RIGHT, *Align::CENTER, *Align::TOP, *Align::BOTTOM, *Transitions::LINEAR, *Transitions::EASE_IN, *Transitions::EASE_OUT, *Transitions::EASE_IN_OUT, *Transitions::EASE_IN_BACK, *Transitions::EASE_OUT_BACK, *Transitions::EASE_OUT_BOUNCE, *Transitions::EASE_OUT_ELASTIC;
Starling* Starling::cur_; Juggler* Starling::jug_; bool Starling::multitouchEnabled; static P<NativeApplication> napp; bool rt_exit;
static P<Touch> tch; static P<Array> chain; static bool tdown, tcancel;
static int frame_no; int getTimer() { return (int)((long long)frame_no * 1000 / 60) + 1000; }
// ---- events
void EventDispatcher::addEventListener(Str* t, Fn* f) { for (int i = 0; i < nl; i++) if (seq(ls[i].t, t) && fneq(ls[i].f, f)) return; if (nl == cl) { cl = cl ? cl * 2 : 2; ls = (L*)realloc(ls, cl * sizeof(L)); } ls[nl++] = { t, f }; gcs(t); gcs(f); }
void EventDispatcher::removeEventListener(Str* t, Fn* f) { for (int i = 0; i < nl; i++) if (seq(ls[i].t, t) && fneq(ls[i].f, f)) { for (nl--; i < nl; i++) ls[i] = ls[i + 1]; return; } }
void EventDispatcher::removeEventListeners(Str* t) { int j = 0; for (int i = 0; i < nl; i++) if (t && !seq(ls[i].t, t)) ls[j++] = ls[i]; nl = j; }
bool EventDispatcher::hasEventListener(Str* t) { for (int i = 0; i < nl; i++) if (seq(ls[i].t, t)) return true; return false; }
void EventDispatcher::invoke(Event* e) { Fn* f[16]; int n = 0; for (int i = 0; i < nl && n < 16; i++) if (seq(ls[i].t, e->type)) f[n++] = ls[i].f; if (n) e->cur = this;
  for (int i = 0; i < n; i++) { try { callfn(f[i], { Var(e) }); } catch (AsError&) { p_log("script error in %s listener", class_names[cid__]); } } }
void EventDispatcher::dispatchEvent(Event* e) { if (!e->target) e->target = this; invoke(e);
  if (e->bubbles && isa(this, CID_DisplayObject, CIDE_DisplayObject)) for (DisplayObject* p = ((DisplayObject*)this)->par_; p && !e->stopped; p = p->par_) if (p->nl) p->invoke(e); }
void EventDispatcher::dispatchEventWith(Str* t, bool b, Var d) { Event* e = mk<Event>(); e->type = t; e->bubbles = b; e->data = d; dispatchEvent(e); }
// ---- display objects
void DisplayObject::gc__() { EventDispatcher::gc__(); gcm(par_); gcm(name_); gcm(filt_); gcm(mask_); }
void DisplayObject::upd() { dirty_ = false;
  if (rot_ == 0) mat_ = { sx_, 0, 0, sy_, x_ - px_ * sx_, y_ - py_ * sy_ };
  else { Num q = cosf(rot_), s = sinf(rot_), a = sx_ * q, b = sx_ * s, c = -sy_ * s, d = sy_ * q; mat_ = { a, b, c, d, x_ - px_ * a - py_ * c, y_ - px_ * b - py_ * d }; } }
void DisplayObject::set_rotation(Num v) { if (v != v) v = 0; v = fmodf(v, 6.28318531f); if (v < -3.14159265f) v += 6.28318531f; else if (v > 3.14159265f) v -= 6.28318531f; if (v != rot_) { rot_ = v; dirty_ = true; } }
Stage* DisplayObject::get_stage() { DisplayObject* p = this; while (p->par_) p = p->par_; return p->cid__ == CID_Stage ? (Stage*)p : nullptr; }
void Bounds::box(const Mat& m, Num ax, Num ay, Num bx, Num by) { pt(m.a * ax + m.c * ay + m.tx, m.b * ax + m.d * ay + m.ty); pt(m.a * bx + m.c * by + m.tx, m.b * bx + m.d * by + m.ty); if (m.b != 0 || m.c != 0) { pt(m.a * bx + m.c * ay + m.tx, m.b * bx + m.d * ay + m.ty); pt(m.a * ax + m.c * by + m.tx, m.b * ax + m.d * by + m.ty); } }
Mat DisplayObject::toSpace(DisplayObject* t) { if (t == this) return { 1, 0, 0, 1, 0, 0 }; if (t == par_) return mat(); Mat m = mat(); DisplayObject* p = par_; while (p && p != t) { m = mul(m, p->mat()); p = p->par_; } if (p == t) return m;
  Mat w = { 1, 0, 0, 1, 0, 0 }; for (DisplayObject* q = t; q; q = q->par_) w = mul(w, q->mat()); Mat i; if (!inv(w, i)) i = { 1, 0, 0, 1, 0, 0 }; return mul(m, i); }
static void getb(DisplayObject* o, const Mat& m, Num& x, Num& y, Num& w, Num& h) { Bounds b; o->bnd(m, b); if (b.x1 < b.x0) { x = m.tx; y = m.ty; w = h = 0; } else { x = b.x0; y = b.y0; w = b.x1 - b.x0; h = b.y1 - b.y0; } }
Num DisplayObject::get_width() { Num x, y, w, h; getb(this, mat(), x, y, w, h); return w; }
Num DisplayObject::get_height() { Num x, y, w, h; getb(this, mat(), x, y, w, h); return h; }
void DisplayObject::set_width(Num v) { Num a; if (sx_ == 0) { set_scaleX(1); a = get_width(); } else a = fabsf(get_width() / sx_); if (nb(a)) set_scaleX(v / a); }
void DisplayObject::set_height(Num v) { Num a; if (sy_ == 0) { set_scaleY(1); a = get_height(); } else a = fabsf(get_height() / sy_); if (nb(a)) set_scaleY(v / a); }
Rectangle* DisplayObject::getBounds(DisplayObject* t, Rectangle* r) { if (!r) r = New<Rectangle>(); getb(this, t ? toSpace(t) : mat(), r->x, r->y, r->width, r->height); return r; }
Rectangle* DisplayObject::get_bounds() { return getBounds(par_); }
Point* DisplayObject::globalToLocal(Point* p, Point* r) { Mat m = toSpace(nullptr), i; if (!r) r = New<Point>(); if (!inv(m, i)) return r; Num x = p->x, y = p->y; r->x = i.a * x + i.c * y + i.tx; r->y = i.b * x + i.d * y + i.ty; return r; }
Point* DisplayObject::localToGlobal(Point* p, Point* r) { Mat i = toSpace(nullptr); if (!r) r = New<Point>(); Num x = p->x, y = p->y; r->x = i.a * x + i.c * y + i.tx; r->y = i.b * x + i.d * y + i.ty; return r; }
void DisplayObject::removeFromParent(bool d) { if (par_) par_->removeChild(this, d); else if (d) dispose(); }
DisplayObject* DisplayObject::hit(Num, Num) { return nullptr; }
void DisplayObject::stageEvent(Str* t) { if (nl) dispatchEventWith(t); }
DisplayObject* DisplayObjectContainer::addChildAt(DisplayObject* c, int i) { NN(c); if (i < 0 || i > nk) as_throw("addChildAt"); if (c->par_ == this) { setChildIndex(c, i >= nk ? nk - 1 : i); return c; }
  c->removeFromParent(); if (nk == ck) { ck = ck ? ck * 2 : 4; k = (DisplayObject**)realloc(k, ck * sizeof(*k)); } for (int j = nk; j > i; j--) k[j] = k[j - 1]; k[i] = c; gcs(c); nk++; c->par_ = this; if (c->nl && get_stage()) c->stageEvent(Event::ADDED_TO_STAGE); return c; }
int DisplayObjectContainer::getChildIndex(DisplayObject* c) { for (int i = 0; i < nk; i++) if (k[i] == c) return i; return -1; }
DisplayObject* DisplayObjectContainer::removeChild(DisplayObject* c, bool d) { int i = c && c->par_ == this ? getChildIndex(c) : -1; if (i >= 0) return removeChildAt(i, d); return nullptr; }
DisplayObject* DisplayObjectContainer::removeChildAt(int i, bool d) { if ((unsigned)i >= (unsigned)nk) as_throw("removeChildAt"); DisplayObject* c = k[i]; for (nk--; i < nk; i++) k[i] = k[i + 1]; c->par_ = nullptr; if (d) c->dispose(); return c; }
void DisplayObjectContainer::removeChildren(int a, int b, bool d) { if (b < 0 || b >= nk) b = nk - 1; for (int i = a; i <= b; i++) removeChildAt(a, d); }
DisplayObject* DisplayObjectContainer::getChildAt(int i) { if (i < 0) i += nk; if ((unsigned)i >= (unsigned)nk) as_throw("getChildAt"); return k[i]; }
void DisplayObjectContainer::setChildIndex(DisplayObject* c, int i) { int j = getChildIndex(c); if (j < 0) as_throw("setChildIndex"); if (i >= nk) i = nk - 1; if (i < 0) i = 0; for (; j < i; j++) k[j] = k[j + 1]; for (; j > i; j--) k[j] = k[j - 1]; k[i] = c; }
void DisplayObjectContainer::swapChildren(DisplayObject* a, DisplayObject* b) { int i = getChildIndex(a), j = getChildIndex(b); if (i < 0 || j < 0) as_throw("swapChildren"); k[i] = b; k[j] = a; }
bool DisplayObjectContainer::contains(DisplayObject* c) { for (; c; c = c->par_) if (c == this) return true; return false; }
void DisplayObjectContainer::dispose() { for (int i = 0; i < nk; i++) k[i]->dispose(); DisplayObject::dispose(); }
void DisplayObjectContainer::bnd(const Mat& m, Bounds& b) { for (int i = 0; i < nk; i++) k[i]->bnd(mul(k[i]->mat(), m), b); }
void DisplayObjectContainer::stageEvent(Str* t) { DisplayObject::stageEvent(t); }
DisplayObject* DisplayObjectContainer::hit(Num x, Num y) { if (!vis_ || !touch_) return nullptr;
  if (mask_) { Mat i; if (!mask_->par_ && inv(mask_->mat(), i)) { Bounds b; mask_->bnd({ 1, 0, 0, 1, 0, 0 }, b); Num mx = i.a * x + i.c * y + i.tx, my = i.b * x + i.d * y + i.ty; if (mx < b.x0 || my < b.y0 || mx >= b.x1 || my >= b.y1) return nullptr; } }
  for (int n = nk - 1; n >= 0; n--) { DisplayObject* c = k[n]; if (c->ism_ || !c->vis_ || !c->touch_) continue; Mat i; if (!inv(c->mat(), i)) continue; DisplayObject* h = c->hit(i.a * x + i.c * y + i.tx, i.b * x + i.d * y + i.ty); if (h) return group_ ? this : h; } return nullptr; }
DisplayObject* Quad::hit(Num x, Num y) { return vis_ && touch_ && x >= 0 && y >= 0 && x < w_ && y < h_ ? this : nullptr; }
// ---- rendering
static ColorMatrixFilter* gf; static struct { TexPage* p; uint32_t* c; } gfc[16]; static int ngfc;
static const uint32_t* fclut(TexPage* p) { for (int i = 0; i < ngfc; i++) if (gfc[i].p == p) return gfc[i].c; uint32_t* c = p_tmpclut(); if (!c || ngfc == 16) return p->clut; const Num* m = gf->m;
  for (int i = 0; i < 256; i++) { uint32_t s = p->clut[i]; Num v[4] = { (Num)(s & 255), (Num)(s >> 8 & 255), (Num)(s >> 16 & 255), (Num)(s >> 24) }; uint32_t o = s & 0xff000000u; for (int k = 0; k < 3; k++) { Num r = m[k * 5] * v[0] + m[k * 5 + 1] * v[1] + m[k * 5 + 2] * v[2] + m[k * 5 + 3] * v[3] + m[k * 5 + 4]; int q = r < 0 ? 0 : r > 255 ? 255 : (int)r; o |= (uint32_t)q << (k * 8); } c[i] = o; }
  gfc[ngfc].p = p; gfc[ngfc++].c = c; return c; }
static inline uint32_t abgr(uint c, Num a) { return ((uint32_t)(a * 255.0f + 0.5f) << 24) | ((c & 255) << 16) | (c & 0xff00) | (c >> 16 & 255); }
void draw_tex(Texture* t, const Mat& m, uint col, Num alpha, int pal) {
  if (t->cid__ == CID_RenderTexture) { RenderTexture* r = (RenderTexture*)t; for (int i = 0; i < r->nq; i++) { uint c = r->q[i].col; if (col != 0xffffff) c = col; draw_tex(r->q[i].t, mul(r->q[i].m, m), c, alpha * r->q[i].a, pal); } return; }
  TexPage* p = t->page; if (!p || !p->px) return;
  Vtx q[4]; short u0 = t->u, v0 = t->v, u1 = u0 + t->w, v1 = v0 + t->h; Num ax = t->fx, ay = t->fy, bx = ax + t->w, by = ay + t->h;
  if (m.b == 0 && m.c == 0) { Num x0 = m.a * ax + m.tx, x1 = m.a * bx + m.tx, y0 = m.d * ay + m.ty, y1 = m.d * by + m.ty;
    if (x0 > x1) { Num s = x0; x0 = x1; x1 = s; short w = u0; u0 = u1; u1 = w; } if (y0 > y1) { Num s = y0; y0 = y1; y1 = s; short w = v0; v0 = v1; v1 = w; }
    if (x1 <= 0 || y1 <= 0 || x0 >= SCR_W || y0 >= SCR_H) return; x0 = ffloor(x0 + 0.5f); y0 = ffloor(y0 + 0.5f); x1 = ffloor(x1 + 0.5f); y1 = ffloor(y1 + 0.5f); if (x1 <= x0 || y1 <= y0) return;
    q[0] = { x0, y0, u0, v0 }; q[1] = { x1, y0, u1, v0 }; q[2] = { x0, y1, u0, v1 }; q[3] = { x1, y1, u1, v1 };
  } else { Num X[4] = { ax, bx, ax, bx }, Y[4] = { ay, ay, by, by }; short U[4] = { u0, u1, u0, u1 }, V[4] = { v0, v0, v1, v1 }; Bounds b; for (int i = 0; i < 4; i++) { q[i] = { m.a * X[i] + m.c * Y[i] + m.tx, m.b * X[i] + m.d * Y[i] + m.ty, U[i], V[i] }; b.pt(q[i].x, q[i].y); } if (b.x1 <= 0 || b.y1 <= 0 || b.x0 >= SCR_W || b.y0 >= SCR_H) return; }
  p_quad(p, q, abgr(col, alpha), pal ? fclut(p) : p->clut); }
void Image::render(const RCtx& c) { if (tex_) draw_tex(tex_, c.m, col_, c.alpha, c.pal); }
void Quad::render(const RCtx& c) { if (tex_) return; const Mat& m = c.m; Vtx q[4]; Num X[4] = { 0, w_, 0, w_ }, Y[4] = { 0, 0, h_, h_ }; for (int i = 0; i < 4; i++) q[i] = { m.a * X[i] + m.c * Y[i] + m.tx, m.b * X[i] + m.d * Y[i] + m.ty, 0, 0 }; if (m.b == 0 && m.c == 0) for (int i = 0; i < 4; i++) { q[i].x = ffloor(q[i].x + 0.5f); q[i].y = ffloor(q[i].y + 0.5f); } p_quad(nullptr, q, abgr(col_, c.alpha), nullptr); }
struct Clip { int x, y, w, h; }; static Clip clip;
static void set_clip(const Clip& c) { clip = c; p_scissor(c.x, c.y, c.w, c.h); }
void DisplayObjectContainer::render(const RCtx& c) {
  for (int i = 0; i < nk; i++) { DisplayObject* o = k[i]; if (!o->vis_ || o->alpha_ <= 0 || o->sx_ == 0 || o->sy_ == 0 || o->ism_) continue; RCtx r = { mul(o->mat(), c.m), c.alpha * o->alpha_, c.pal };
    if (__builtin_expect(!o->filt_ && !o->mask_, 1)) { o->render(r); continue; }
    ColorMatrixFilter* sf = gf; Clip sc = clip; if (o->filt_) { gf = o->filt_; ngfc = 0; r.pal = 1; }
    if (o->mask_) { Bounds b; DisplayObject* k = o->mask_; k->bnd(k->par_ ? k->toSpace(nullptr) : mul(k->mat(), r.m), b); int x0 = imax(sc.x, iround(b.x0)), y0 = imax(sc.y, iround(b.y0)), x1 = imin(sc.x + sc.w, iround(b.x1)), y1 = imin(sc.y + sc.h, iround(b.y1)); set_clip({ x0, y0, imax(0, x1 - x0), imax(0, y1 - y0) }); if (x1 > x0 && y1 > y0) o->render(r); set_clip(sc); } else o->render(r);
    if (o->filt_) { gf = sf; ngfc = 0; } } }
void rt_render() { Stage* s = Starling::cur_->stage; uint c = s->color; p_begin(0xff000000u | (c & 255) << 16 | (c & 0xff00) | (c >> 16 & 255)); set_clip({ 0, 0, SCR_W, SCR_H }); s->render({ { 1, 0, 0, 1, 0, 0 }, 1, 0 }); }
void ColorMatrixFilter::reset() { for (int i = 0; i < 20; i++) m[i] = i % 6 == 0 ? 1 : 0; }
void ColorMatrixFilter::concat(const Num* k) { Num t[20]; for (int y = 0; y < 4; y++) for (int x = 0; x < 5; x++) t[y * 5 + x] = k[y * 5] * m[x] + k[y * 5 + 1] * m[x + 5] + k[y * 5 + 2] * m[x + 10] + k[y * 5 + 3] * m[x + 15] + (x == 4 ? k[y * 5 + 4] : 0); memcpy(m, t, sizeof t); }
void ColorMatrixFilter::adjustBrightness(Num v) { v *= 255; Num k[20] = { 1, 0, 0, 0, v, 0, 1, 0, 0, v, 0, 0, 1, 0, v, 0, 0, 0, 1, 0 }; concat(k); }
void ColorMatrixFilter::tint(uint c, Num a) { Num r = (c >> 16 & 255) / 255.0f, g = (c >> 8 & 255) / 255.0f, b = (c & 255) / 255.0f, i = 1 - a, R = a * r, G = a * g, B = a * b, lr = 0.299f, lg = 0.587f, lb = 0.114f; Num k[20] = { i + R * lr, R * lg, R * lb, 0, 0, G * lr, i + G * lg, G * lb, 0, 0, B * lr, B * lg, i + B * lb, 0, 0, 0, 0, 0, 1, 0 }; concat(k); }
void RenderTexture::add(DisplayObject* o, const Mat& m, Num a) { if (!o->vis_ || a <= 0) return; if (isa(o, CID_Mesh, CIDE_Mesh)) { Mesh* k = (Mesh*)o; if (!k->tex_) return; if (nq == cq) { cq = cq ? cq * 2 : 9; q = (Q*)realloc((void*)q, cq * sizeof(Q)); } gcs(k->tex_); q[nq++] = { k->tex_, m, k->col_, a }; } else if (isa(o, CID_DisplayObjectContainer, CIDE_DisplayObjectContainer)) { auto* c = (DisplayObjectContainer*)o; for (int i = 0; i < c->nk; i++) add(c->k[i], mul(c->k[i]->mat(), m), a * c->k[i]->alpha_); } }
void RenderTexture::draw(DisplayObject* o, Matrix* m, Num a) { NN(o); add(o, m ? Mat{ m->a, m->b, m->c, m->d, m->tx, m->ty } : o->mat(), a * o->alpha_); }
// ---- movie clips
void MovieClip::ctor(Array* t, Num fps) { NN(t); if (!t->len) as_throw("empty clip"); Image::ctor((Texture*)t->at(0).o()); def_ = 1 / fps; nf = t->len; fr = (F*)malloc(nf * sizeof(F)); for (int i = 0; i < nf; i++) fr[i] = { (Texture*)t->at(i).o(), def_, def_ * i }; for (int i = 0; i < nf; i++) gcs(fr[i].t); }
void MovieClip::starts() { Num s = 0; for (int i = 0; i < nf; i++) { fr[i].start = s; s += fr[i].dur; } }
void MovieClip::setFrameDuration(int i, Num d) { if ((unsigned)i >= (unsigned)nf) as_throw("frame id"); fr[i].dur = d; starts(); }
void MovieClip::set_fps(Num v) { Num d = 1 / v, a = d / def_; ct_ *= a; def_ = d; for (int i = 0; i < nf; i++) fr[i].dur *= a; starts(); }
void MovieClip::set_currentFrame(int v) { if ((unsigned)v >= (unsigned)nf) as_throw("frame id"); ct_ = fr[v].start; curf = v; while (curf < nf - 1 && fr[curf + 1].start <= ct_) curf++; tex_ = fr[curf].t; }
void MovieClip::set_currentTime(Num v) { ct_ = v; curf = 0; while (curf < nf - 1 && fr[curf + 1].start <= v) curf++; tex_ = fr[curf].t; }
void MovieClip::advanceTime(Num t) { if (!play_) return; wasStopped = false; Num tot = get_totalTime(); if (ct_ == tot) { if (!loop_) return; ct_ = 0; curf = 0; tex_ = fr[0].t; }
  Num rest = fr[curf].dur - ct_ + fr[curf].start; int prev = curf;
  while (t >= rest - 0.0001f) { t -= rest; if (t < 0) t = 0; ct_ = fr[curf].start + fr[curf].dur;
    if (curf == nf - 1) { bool c = nl && hasEventListener(Event::COMPLETE); if (!loop_ || c) { ct_ = tot; tex_ = fr[curf].t; if (c) { dispatchEventWith(Event::COMPLETE); } if (!loop_) return; } if (tot <= 0) return; ct_ = 0; curf = 0; } else curf++;
    rest = fr[curf].dur; }
  if (prev != curf) tex_ = fr[curf].t; ct_ += t; }
// ---- buttons + touch
Var btn_touch(Obj* o, int, Var* a) { ((Button*)o)->onTouch((TouchEvent*)a[0].o()); return Var(); }
void Button::ctor(Texture* up, Str*, Texture* down, Texture*, Texture* dis) { up_ = NN(up); down_ = down; dis_ = dis; st = ButtonState::UP; swd = down ? 1.0f : 0.9f; awd = dis ? 1.0f : 0.5f; body = New<Image>(up); cont = New<Sprite>(); cont->addChild(body); addChild(cont); group_ = true; addEventListener(TouchEvent::TOUCH, mkfn(this, btn_touch)); }
void Button::set_enabled(bool v) { if (en == v) return; en = v; set_state(v ? ButtonState::UP : ButtonState::DISABLED); }
void Button::set_state(Str* s) { st = s; cont->set_x(0); cont->set_y(0); cont->set_scaleX(1); cont->set_scaleY(1); cont->set_alpha(1); if (seq(s, ButtonState::DOWN)) { body->tex_ = down_ ? down_ : up_; cont->set_alpha(adn); if (swd != 1) { cont->set_scaleX(swd); cont->set_scaleY(swd); cont->set_x((1 - swd) / 2 * body->get_width()); cont->set_y((1 - swd) / 2 * body->get_height()); } } else if (seq(s, ButtonState::DISABLED)) { body->tex_ = dis_ ? dis_ : up_; cont->set_alpha(awd); } else body->tex_ = up_; }
void Button::onTouch(TouchEvent* e) { Touch* t = e->getTouch(this); if (!en) return; if (!t) { set_state(ButtonState::UP); return; } bool isdn = seq(st, ButtonState::DOWN);
  if (t->phase == TouchPhase::BEGAN && !isdn) { trig = Bounds(); bnd(toSpace(nullptr), trig); trig.x0 -= 17; trig.y0 -= 17; trig.x1 += 17; trig.y1 += 17; set_state(ButtonState::DOWN); }
  else if (t->phase == TouchPhase::MOVED) { bool in = !chk || (t->globalX >= trig.x0 && t->globalX < trig.x1 && t->globalY >= trig.y0 && t->globalY < trig.y1); if (isdn && !in) set_state(ButtonState::UP); else if (!isdn && in) set_state(ButtonState::DOWN); }
  else if (t->phase == TouchPhase::ENDED && isdn) { set_state(ButtonState::UP); if (!tcancel) dispatchEventWith(Event::TRIGGERED, true); } }
void Touch::gc__() { gcm(phase); gcm(target); }
Point* Touch::getLocation(DisplayObject* s) { Point p; p.x = globalX; p.y = globalY; return NN(s)->globalToLocal(&p); }
Point* Touch::getPreviousLocation(DisplayObject* s) { Point p; p.x = previousGlobalX; p.y = previousGlobalY; return NN(s)->globalToLocal(&p); }
Array* TouchEvent::getTouches(DisplayObject* t, Str* phase) { Array* r = mk<Array>(); if (chain) for (int i = 0; i < chain->len; i++) if (chain->d[i].ov == t) { if (!phase || seq(phase, tch->phase)) r->push(Var(tch)); break; } return r; }
Touch* TouchEvent::getTouch(DisplayObject* t, Str* phase) { return (Touch*)getTouches(t, phase)->at(0).o(); }
static void tdispatch(Str* phase) { tch->phase = phase; TouchEvent* e = mk<TouchEvent>(); e->type = TouchEvent::TOUCH; e->bubbles = true; e->target = tch->target; Array* c = chain; for (int i = 0; i < c->len && !e->stopped; i++) { auto* d = (EventDispatcher*)c->d[i].ov; if (d->nl) d->invoke(e); } }
void rt_touch(int down, Num x, Num y) { if (!tch) { tch = mk<Touch>(); tch->globalX = x; tch->globalY = y; } tch->previousGlobalX = tch->globalX; tch->previousGlobalY = tch->globalY; tch->globalX = x; tch->globalY = y;
  if (down && !tdown) { tdown = true; tcancel = false; Stage* s = Starling::cur_->stage; DisplayObject* h = s->hit(x, y); if (!h) h = s; tch->target = h; chain = mk<Array>(); for (DisplayObject* p = h; p; p = p->par_) chain->push(Var(p)); tch->previousGlobalX = x; tch->previousGlobalY = y; tdispatch(TouchPhase::BEGAN); }
  else if (!down && tdown) { tdown = false; tdispatch(TouchPhase::ENDED); } else if (down && (tch->previousGlobalX != x || tch->previousGlobalY != y)) tdispatch(TouchPhase::MOVED); }
void TouchProcessor::cancelTouches() { if (tdown) { tcancel = true; tdown = false; tdispatch(TouchPhase::ENDED); } }
void rt_key(int code, bool down) { KeyboardEvent* e = mk<KeyboardEvent>(); e->type = down ? KeyboardEvent::KEY_DOWN : KeyboardEvent::KEY_UP; e->keyCode = code; Starling::cur_->stage->dispatchEvent(e); }
void rt_back() { FlKeyboardEvent* k = mk<FlKeyboardEvent>(); k->keyCode = Keyboard::BACK; EventDispatcher* d = napp->ed; for (int i = 0; i < d->nl; i++) if (seq(d->ls[i].t, FlKeyboardEvent::KEY_DOWN)) { try { callfn(d->ls[i].f, { Var(k) }); } catch (AsError&) { p_log("script error in back handler"); } return; } }
NativeApplication* NativeApplication::get_nativeApplication() { return napp; }
void NativeApplication::gc__() { gcm(ed); } void NativeApplication::exit() { rt_exit = true; }
void NativeApplication::addEventListener(Str* t, Fn* f, Var, Var, Var) { ed->addEventListener(t, f); } void NativeApplication::removeEventListener(Str* t, Fn* f) { ed->removeEventListener(t, f); }
// ---- tweens
static Str* trn[8];
static Num tease(int k, Num r) { Num i; switch (k) { case 1: return r * r * r; case 2: i = r - 1; return i * i * i + 1; case 3: return r < 0.5f ? 0.5f * tease(1, r * 2) : 0.5f * tease(2, (r - 0.5f) * 2) + 0.5f; case 4: return r * r * (2.70158f * r - 1.70158f); case 5: i = r - 1; return i * i * (2.70158f * i + 1.70158f) + 1;
  case 6: { const Num s = 7.5625f, p = 2.75f; if (r < 1 / p) return s * r * r; if (r < 2 / p) { r -= 1.5f / p; return s * r * r + 0.75f; } if (r < 2.5f / p) { r -= 2.25f / p; return s * r * r + 0.9375f; } r -= 2.625f / p; return s * r * r + 0.984375f; }
  case 7: if (r == 0 || r == 1) return r; return powf(2, -10 * r) * sinf((r - 0.075f) * 6.28318531f / 0.3f) + 1; } return r; }
enum { P_X, P_Y, P_SX, P_SY, P_A, P_R, P_PX, P_PY };
void Tween::ctor(Obj* t, Num time, Str* tr) { tgt = t; total = fmax_(0.0001f, time); repeatCount = 1; cycle = -1; trans = 0; if (tr) { trans = -1; for (int i = 0; i < 8; i++) if (seq(tr, trn[i])) trans = i; if (trans < 0) as_throw("transition"); } }
void Tween::gc__() { EventDispatcher::gc__(); gcm(tgt); gcm(onComplete); gcm(onStart); gcm(onUpdate); gcm(onRepeat); gcm(onCompleteArgs); gcm(onUpdateArgs); gcm(onStartArgs); gcm(nextTween); gcm(jug); }
void Tween::add(int pr, Num v, int hint) { if (!tgt || np == 6) return; p[np++] = { (short)pr, (short)hint, NAN, v }; }
void Tween::moveTo(Num x, Num y) { add(P_X, x); add(P_Y, y); } void Tween::scaleTo(Num s) { add(P_SX, s); add(P_SY, s); } void Tween::fadeTo(Num a) { add(P_A, a); } void Tween::rotateTo(Num a, Str*) { add(P_R, a, 1); }
void Tween::animate(Str* s, Num v) { static const char* n[] = { "x", "y", "scaleX", "scaleY", "alpha", "rotation", "pivotX", "pivotY" }; char b[32]; str_ascii(s, b, 32); for (int i = 0; i < 8; i++) if (!strcmp(b, n[i])) { add(i, v); return; } p_log("tween: unknown property %s", b); }
static Num gp(DisplayObject* o, int k) { if (!isa(o, CID_DisplayObject, CIDE_DisplayObject)) { if (o->cid__ == CID_Rectangle) return k == P_X ? ((Rectangle*)(Obj*)o)->x : ((Rectangle*)(Obj*)o)->y; if (o->cid__ == CID_Point) return k == P_X ? ((Point*)(Obj*)o)->x : ((Point*)(Obj*)o)->y; p_log("tween target %s", class_names[o->cid__]); return 0; } switch (k) { case P_X: return o->x_; case P_Y: return o->y_; case P_SX: return o->sx_; case P_SY: return o->sy_; case P_A: return o->alpha_; case P_R: return o->rot_; case P_PX: return o->px_; } return o->py_; }
static void spv(DisplayObject* o, int k, Num v) { if (!isa(o, CID_DisplayObject, CIDE_DisplayObject)) { if (o->cid__ == CID_Rectangle) (k == P_X ? ((Rectangle*)(Obj*)o)->x : ((Rectangle*)(Obj*)o)->y) = v; if (o->cid__ == CID_Point) (k == P_X ? ((Point*)(Obj*)o)->x : ((Point*)(Obj*)o)->y) = v; return; } switch (k) { case P_X: o->set_x(v); break; case P_Y: o->set_y(v); break; case P_SX: o->set_scaleX(v); break; case P_SY: o->set_scaleY(v); break; case P_A: o->set_alpha(v); break; case P_R: o->set_rotation(v); break; case P_PX: o->set_pivotX(v); break; default: o->set_pivotY(v); } }
static void fcall(Fn* f, Array* a) { if (!f) return; if (a) f->f(f->self, a->len, a->d); else callfn(f, {}); }
void Tween::advanceTime(Num t) { if (t == 0 || (repeatCount == 1 && cur == total)) return; Num prev = cur, rest = total - cur, carry = t > rest ? t - rest : 0; cur += t; if (cur <= 0) return; if (cur > total) cur = total; if (cycle < 0 && prev <= 0 && cur > 0) { cycle++; fcall(onStart, onStartArgs); }
  Num r = cur / total; bool rev = reverse && (cycle & 1); Num g = tease(trans, rev ? 1 - r : r); DisplayObject* o = (DisplayObject*)(Obj*)tgt;
  for (int i = 0; i < np; i++) { if (nan_(p[i].a)) { p[i].a = gp(o, p[i].prop); if (p[i].hint) while (fabsf(p[i].b - p[i].a) > 3.1415928f) p[i].b += p[i].a < p[i].b ? -6.28318531f : 6.28318531f; } Num v = p[i].a + g * (p[i].b - p[i].a); if (r == 1 && !rev && trans != 7) v = p[i].b; if (round_) v = fround(v); spv(o, p[i].prop, v); }
  fcall(onUpdate, onUpdateArgs);
  if (prev < total && cur >= total) { if (repeatCount != 1) { cur = -repeatDelay; cycle++; if (repeatCount > 1) repeatCount--; fcall(onRepeat, nullptr); } else { if (jug) { Juggler* j = jug; j->remove(this); if (nextTween) j->add(nextTween); } fcall(onComplete, onCompleteArgs); if (cur == 0) carry = 0; } }
  if (carry > 0) advanceTime(carry); }
bool Juggler::contains(Obj* x) { for (int i = 0; i < n; i++) if (o[i] == x) return true; return false; }
uint Juggler::add(Obj* x) { if (!x || contains(x)) return 0; if (n == cap) { cap = cap ? cap * 2 : 32; o = (Obj**)realloc(o, cap * sizeof(Obj*)); } o[n++] = x; gcs(x); if (x->cid__ == CID_Tween) ((Tween*)x)->jug = this; return 1; }
uint Juggler::remove(Obj* x) { if (!x) return 0; for (int i = 0; i < n; i++) if (o[i] == x) { o[i] = nullptr; if (x->cid__ == CID_Tween) ((Tween*)x)->jug = nullptr; return 1; } return 0; }
void Juggler::removeTweens(Obj* t) { for (int i = 0; i < n; i++) if (o[i] && o[i]->cid__ == CID_Tween && ((Tween*)o[i])->tgt == t) { ((Tween*)o[i])->jug = nullptr; o[i] = nullptr; } }
uint Juggler::delayCall(Fn* f, Num t) { DelayedCall* d = mk<DelayedCall>(); d->f = f; d->left = t; return add(d); }
void Juggler::advanceTime(Num t) { int cnt = n, j = 0, i; for (i = 0; i < cnt; i++) { Obj* x = o[i]; if (!x) continue; if (j != i) { o[j] = x; o[i] = nullptr; } j++;
    if (x->cid__ == CID_Tween) ((Tween*)x)->advanceTime(t); else if (isa(x, CID_MovieClip, CIDE_MovieClip)) ((MovieClip*)x)->advanceTime(t); else if (x->cid__ == CID_DelayedCall) { DelayedCall* d = (DelayedCall*)x; d->left -= t; if (d->left <= 0) { remove(d); callfn(d->f, {}); } } }
  if (j != i) { while (i < n) o[j++] = o[i++]; n = j; } }
// ---- textures
TextureAtlas *TextureManager::sTextureAtlas, *TextureManager::hudTextureAtlas, *TextureManager::group1TextureAtlas, *TextureManager::introTextureAtlas, *TextureManager::intro2TextureAtlas;
struct AtlasFile { TextureAtlas* a; TexPage pages[8]; Texture* tex; const char** names; int n, np; char* meta; }; static AtlasFile atl[5];
static int cicmp(const char* a, const char* b, int n) { for (int i = 0; i < n; i++) { int x = a[i], y = b[i]; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return x - y; if (!x) return 0; } return 0; }
static void atlas_pixels(int i, bool on) { AtlasFile& f = atl[i]; if (on == (f.pages[0].px != nullptr)) return; if (!on) { for (int k = 0; k < f.np; k++) { p_texfree(f.pages[k].px); f.pages[k].px = nullptr; } return; }
  char nm[32]; for (int k = 0; k < f.np; k++) { snprintf(nm, 32, "tex%d_%d.bin", i, k); size_t sz; void* d = p_load(nm, &sz); if (!d) { p_log("missing %s", nm); continue; } if (!f.pages[k].clut) { f.pages[k].clut = (uint32_t*)p_texalloc(1024); memcpy(f.pages[k].clut, d, 1024); } uint8_t* px = (uint8_t*)p_texalloc(sz - 1024); memcpy(px, (char*)d + 1024, sz - 1024); p_texfree(nullptr); f.pages[k].px = px; free(d); } }
static TextureAtlas* atlas_open(int i) { AtlasFile& f = atl[i]; if (f.a) return f.a; char nm[32]; snprintf(nm, 32, "atlas%d.bin", i); size_t sz; f.meta = (char*)p_load(nm, &sz); if (!f.meta) { p_log("missing %s", nm); abort(); }
  int* h = (int*)f.meta; f.n = h[0]; f.np = h[1]; short* pg = (short*)(h + 2); for (int k = 0; k < f.np; k++) { f.pages[k].w = pg[k * 2]; f.pages[k].h = pg[k * 2 + 1]; } struct R { int name; short page, u, v, w, h, fx, fy, fw, fh, pad; }; R* r = (R*)(pg + f.np * 2); char* nt = (char*)(r + f.n);
  f.names = (const char**)malloc(f.n * sizeof(char*)); f.tex = (Texture*)calloc(f.n, sizeof(Texture)); for (int k = 0; k < f.n; k++) { Texture* t = new (&f.tex[k]) Texture(); t->cid__ = CID_Texture; t->mark__ = 1; t->page = &f.pages[r[k].page]; t->u = r[k].u; t->v = r[k].v; t->w = r[k].w; t->h = r[k].h; t->fx = r[k].fx; t->fy = r[k].fy; t->fw = r[k].fw; t->fh = r[k].fh; f.names[k] = nt + r[k].name; }
  f.a = new TextureAtlas(); f.a->cid__ = CID_TextureAtlas; f.a->mark__ = 1; f.a->first = i; f.a->count = f.n; return f.a; }
static int lower(AtlasFile& f, const char* s, int n) { int a = 0, b = f.n; while (a < b) { int m = (a + b) / 2; if (cicmp(f.names[m], s, n) < 0) a = m + 1; else b = m; } return a; }
Texture* TextureAtlas::getTexture(Str* s) { AtlasFile& f = atl[first]; char b[80]; str_ascii(s, b, 80); for (int i = lower(f, b, 80); i < f.n && !cicmp(f.names[i], b, 80); i++) if (!strcmp(f.names[i], b)) return &f.tex[i]; return nullptr; }
Array* TextureAtlas::getTextures(Str* s) { AtlasFile& f = atl[first]; char b[80]; str_ascii(s, b, 80); int n = strlen(b); Array* r = mk<Array>(); for (int i = lower(f, b, n); i < f.n && !cicmp(f.names[i], b, n); i++) if (!strncmp(f.names[i], b, n)) r->push(Var(&f.tex[i])); if (!r->len) p_log("no textures '%s'", b); return r; }
void TextureManager::Init() { for (int i = 0; i < 5; i++) atlas_open(i); for (int i = 0; i < 5; i++) atlas_pixels(i, true); sTextureAtlas = atl[0].a; hudTextureAtlas = atl[1].a; introTextureAtlas = atl[3].a; intro2TextureAtlas = atl[4].a; }
void TextureManager::LoadTexture() { group1TextureAtlas = atl[2].a; } void TextureManager::UnloadTexture() { group1TextureAtlas = nullptr; }
void TextureManager::LoadIntroTexture() { atlas_pixels(3, true); atlas_pixels(4, true); introTextureAtlas = atl[3].a; intro2TextureAtlas = atl[4].a; }
void TextureManager::UnloadIntroTexture() { atlas_pixels(3, false); atlas_pixels(4, false); introTextureAtlas = intro2TextureAtlas = nullptr; }
// ---- strings
static struct { Str *k, *v; } *stab; static int nstab;
static Str* perm16(const char16_t* p, int n) { Str* r = new Str(); r->cid__ = CID_Str; r->mark__ = 1; r->p = p; r->len = n; return r; }
void StringsManager::Init() { char nm[32]; snprintf(nm, 32, "str_%s.bin", p_lang()); size_t sz; uint16_t* d = (uint16_t*)p_load(nm, &sz); if (!d) d = (uint16_t*)p_load("str_en.bin", &sz); if (!d) { p_log("no strings"); abort(); } nstab = *d++; stab = (decltype(stab))malloc(nstab * sizeof(*stab)); for (int i = 0; i < nstab; i++) { int a = d[0], b = d[1]; stab[i].k = perm16((char16_t*)d + 2, a); stab[i].v = perm16((char16_t*)d + 2 + a, b); d += 2 + a + b; } }
Str* StringsManager::GetString(Str* s) { for (int i = 0; i < nstab; i++) if (seq(stab[i].k, s)) return stab[i].v; return mkstr("STRING NOT FOUND"); }
// ---- level maps, sound
FlTransform* FlDisplayObject::get_transform() { FlTransform* t = mk<FlTransform>(); t->m = New<Matrix>(ma, mb, mc, md, x, y); return t; }
FlMovieClip* newMap(int cid) { char nm[80]; snprintf(nm, 80, "maps/%s.bin", class_names[cid]); size_t sz; char* d = (char*)p_load(nm, &sz); FlMovieClip* m = mk<FlMovieClip>(); m->cid__ = cid; m->kids = mk<Array>(); if (!d) { p_log("missing %s", nm); return m; }
  int n = *(int*)d; struct R { uint16_t cid, name; float x, y, w, h, a, b, c, d; }; R* r = (R*)(d + 4); char* nt = (char*)(r + n); m->kids->need(n); for (int i = 0; i < n; i++) { FlMovieClip* o = mk<FlMovieClip>(); o->cid__ = r[i].cid; o->x = r[i].x; o->y = r[i].y; o->width = r[i].w; o->height = r[i].h; o->ma = r[i].a; o->mb = r[i].b; o->mc = r[i].c; o->md = r[i].d; o->scaleX = sqrtf(r[i].a * r[i].a + r[i].b * r[i].b); o->scaleY = sqrtf(r[i].c * r[i].c + r[i].d * r[i].d); o->rotation = atan2f(r[i].b, r[i].a) * 57.2957795f; o->name = mkstr(nt + r[i].name); m->kids->push(Var(o)); } free(d); return m; }
Sound* newSound(int cid) { Sound* s = mk<Sound>(); s->id = cid; s->music = !strncmp(class_names[cid], "Music", 5); return s; }
SoundChannel* Sound::play(Num, int loops, SoundTransform*) { SoundChannel* c = mk<SoundChannel>(); c->music = music; c->voice = music ? p_music(id, loops) : p_play(id, loops); return c; }
void SoundChannel::set_soundTransform(SoundTransform* t) { if (!t) return; if (music) p_musicvol(t->volume); else p_vol(voice, t->volume); }
void SoundChannel::stop() { if (music) p_musicstop(); else p_stop(voice); }
// ---- startup
void rt_init() { for (int i = 0; i < lit_count; i++) { LIT[i].cid__ = CID_Str; LIT[i].mark__ = 1; LIT[i].p = lit_text[i]; int n = 0; while (lit_text[i][n]) n++; LIT[i].len = n; }
#define PS(v, s) v = permstr(s)
  PS(Event::TRIGGERED, "triggered"); PS(Event::TOUCH, "touch"); PS(Event::ENTER_FRAME, "enterFrame"); PS(Event::ADDED_TO_STAGE, "addedToStage"); PS(Event::REMOVED_FROM_STAGE, "removedFromStage"); PS(Event::COMPLETE, "complete"); PS(Event::REMOVE_FROM_JUGGLER, "removeFromJuggler"); PS(KeyboardEvent::KEY_DOWN, "keyDown"); PS(KeyboardEvent::KEY_UP, "keyUp"); FlKeyboardEvent::KEY_DOWN = KeyboardEvent::KEY_DOWN; FlKeyboardEvent::KEY_UP = KeyboardEvent::KEY_UP; TouchEvent::TOUCH = Event::TOUCH;
  PS(TouchPhase::BEGAN, "began"); PS(TouchPhase::MOVED, "moved"); PS(TouchPhase::ENDED, "ended"); PS(TouchPhase::HOVER, "hover"); PS(TouchPhase::STATIONARY, "stationary"); PS(TextureSmoothing::NONE, "none"); PS(TextureSmoothing::BILINEAR, "bilinear"); PS(ButtonState::UP, "up"); PS(ButtonState::DOWN, "down"); PS(ButtonState::OVER, "over"); PS(ButtonState::DISABLED, "disabled");
  PS(Align::LEFT, "left"); PS(Align::RIGHT, "right"); PS(Align::CENTER, "center"); PS(Align::TOP, "top"); PS(Align::BOTTOM, "bottom");
  static const char* tn[8] = { "linear", "easeIn", "easeOut", "easeInOut", "easeInBack", "easeOutBack", "easeOutBounce", "easeOutElastic" }; for (int i = 0; i < 8; i++) trn[i] = permstr(tn[i]); Transitions::LINEAR = trn[0]; Transitions::EASE_IN = trn[1]; Transitions::EASE_OUT = trn[2]; Transitions::EASE_IN_OUT = trn[3]; Transitions::EASE_IN_BACK = trn[4]; Transitions::EASE_OUT_BACK = trn[5]; Transitions::EASE_OUT_BOUNCE = trn[6]; Transitions::EASE_OUT_ELASTIC = trn[7];
  Starling::cur_ = mk<Starling>(); Starling::cur_->stage = mk<Stage>(); Starling::cur_->touchProcessor = mk<TouchProcessor>(); Starling::jug_ = mk<Juggler>(); napp = mk<NativeApplication>(); napp->ed = mk<EventDispatcher>(); gen_init(); }
void save_roots();
void rt_roots() { gcm(Starling::cur_); gcm(Starling::jug_); gcm(napp); gcm(tch); gcm(chain); save_roots(); }
void rt_frame() { frame_no++; static Event* e; if (!e) { e = new Event(); e->cid__ = CID_Event; e->mark__ = 1; } e->type = Event::ENTER_FRAME; e->target = nullptr; e->stopped = false; Starling::cur_->stage->invoke(e); e->cur = nullptr; try { Starling::jug_->advanceTime(1.0f / 60.0f); } catch (AsError&) { p_log("script error in juggler"); } }
