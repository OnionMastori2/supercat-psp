// Runtime for the transpiled game: AS3 object model, a small mark & sweep GC, and the parts of Flash / Starling the game uses.
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <new>
#include <initializer_list>
#include <utility>
#include "cids.h"
#include "platform.h"
typedef float Num; typedef unsigned int uint;
struct AsError {};
[[noreturn]] void npe(); [[noreturn]] void as_throw(const char* where);
struct Str; struct Var; struct Array;
template<class T> inline T* NN(T* p) { if (__builtin_expect(!p, 0)) npe(); return p; }

// ---------------------------------------------------------------- objects + GC
struct Obj { uint16_t cid__ = 0; uint8_t mark__ = 0, big__ = 0; Obj* next__ = nullptr; virtual void gc__() {} virtual ~Obj() {} };
#define CLS(T) enum { CID = CID_##T, CIDE = CIDE_##T };
extern Obj* gc_all; extern size_t gc_bytes, gc_live; extern int gc_objects;
// The collector is incremental: gc_step() does a little marking or sweeping between frames, when no script is running. While it is marking, every pointer stored
// into an object goes through a barrier (P<T>, Var::operator= or gcs()), so nothing reachable can be missed.
extern bool gc_marking; void gc_push(Obj* o); void gc_collect(); void gc_step(int objects); void* gc_alloc(size_t n);
inline void gcm(Obj* o) { if (o && !o->mark__) gc_push(o); }
inline void gcs(Obj* o) { if (__builtin_expect(gc_marking, 0)) gcm(o); }
template<class T> struct P { T* p; operator T*() const { return p; } T* operator->() const { return p; } P& operator=(T* v) { gcs(v); p = v; return *this; } P& operator=(const P& v) { return *this = v.p; } };
template<class T> inline T* NN(const P<T>& p) { if (__builtin_expect(!p.p, 0)) npe(); return p.p; }
template<class T> T* mk() { T* o = new (gc_alloc(sizeof(T))) T(); o->cid__ = T::CID; o->mark__ = gc_marking; o->next__ = gc_all; gc_all = o; return o; }
template<class T, class... A> T* New(A&&... a) { T* o = mk<T>(); o->ctor(std::forward<A>(a)...); return o; }

// ---------------------------------------------------------------- strings (UTF-16)
struct Str : Obj { CLS(Str) int len = 0; const char16_t* p = nullptr; mutable uint hash = 0; uint8_t own = 0, wasted = 0;
  uint h() const { if (!hash) { uint x = 2166136261u; for (int i = 0; i < len; i++) x = (x ^ p[i]) * 16777619u; hash = x ? x : 1; } return hash; }
  Str* charAt(int i); int charCodeAt(int i); int indexOf(Str* s); Str* substr(int a, int n = 0x7fffffff); Str* substring(int a, int b = 0x7fffffff);
  Array* split(Str* s); Str* toLowerCase(); Str* toUpperCase(); Str* toLocaleLowerCase() { return toLowerCase(); } Str* concat(Str* s); Str* toString() { return this; } Str* replace(Str* a, Str* b);
  ~Str(); };
extern Str LIT[]; extern const char16_t* const lit_text[]; extern const int lit_count;
#define S(n) (&LIT[n])
Str* mkstr(const char16_t* p, int n); Str* mkstr(const char* s); Str* permstr(const char* s); void str_ascii(Str* s, char* out, int cap);
bool seq_slow(Str* a, Str* b);
inline bool seq(Str* a, Str* b) { return a == b || (a && b && a->len == b->len && seq_slow(a, b)); }
inline bool sb(Str* s) { return s && s->len; }

// ---------------------------------------------------------------- dynamic values
enum { V_UNDEF, V_INT, V_NUM, V_BOOL, V_OBJ };
inline int toint(Num f) { return (f > -2147483000.0f && f < 2147483000.0f) ? (int)f : 0; }   // false for NaN
inline bool nan_(Num f) { return f != f; }
inline bool nb(Num f) { return f != 0.0f && f == f; }
Num str2num(Str* s);
struct Fn;
struct Var { uint8_t t; union { int iv; float fv; bool bv; Obj* ov; };
  Var() : t(V_UNDEF), iv(0) {} Var(int i) : t(V_INT), iv(i) {} Var(uint i) : t(V_INT), iv((int)i) { if (i > 0x7fffffffu) { t = V_NUM; fv = (float)i; } }
  Var(float f) : t(V_NUM), fv(f) {} Var(bool b) : t(V_BOOL), iv(0) { bv = b; } Var(Obj* o) : t(V_OBJ), iv(0) { ov = o; }
  Var(const Var& v) : t(v.t), iv(v.iv) { ov = v.ov; } Var& operator=(const Var& v) { t = v.t; ov = v.ov; if (t == V_OBJ) gcs(ov); return *this; }
  Num n_() const; int i_() const; Str* s_() const;
  Num n() const { return t == V_NUM ? fv : t == V_INT ? (Num)iv : n_(); }
  int i() const { return t == V_INT ? iv : t == V_NUM ? toint(fv) : i_(); }
  bool b() const { return t == V_BOOL ? bv : t == V_INT ? iv != 0 : t == V_NUM ? nb(fv) : t == V_OBJ ? (ov && (ov->cid__ != CID_Str || ((Str*)ov)->len)) : false; }
  Obj* o() const { return t == V_OBJ ? ov : nullptr; }
  Str* s() const { return (t == V_OBJ && (!ov || ov->cid__ == CID_Str)) ? (Str*)ov : t == V_UNDEF ? nullptr : s_(); }
  bool isnull() const { return t == V_UNDEF || (t == V_OBJ && !ov); } };
inline void gcm(const Var& v) { if (v.t == V_OBJ) gcm(v.ov); }
inline bool isa(Obj* o, int lo, int hi) { return o && o->cid__ >= lo && o->cid__ <= hi; }
template<class T> inline T* as_(Obj* o) { return isa(o, T::CID, T::CIDE) ? (T*)o : nullptr; }
template<> inline Obj* as_<Obj>(Obj* o) { return o; }
#ifdef CHECKCAST
[[noreturn]] void badcast(Obj* o, int cid);
template<class T> inline T* cast(Obj* o) { if (o && !isa(o, T::CID, T::CIDE)) badcast(o, T::CID); return (T*)o; }
template<> inline Obj* cast<Obj>(Obj* o) { return o; }
#else
template<class T> inline T* cast(Obj* o) { return (T*)o; }
#endif
bool veq(const Var& a, const Var& b);
inline bool veq_n(const Var& a, Num b) { return (a.t == V_UNDEF || a.t == V_OBJ) ? (a.o() && a.o()->cid__ == CID_Str && str2num((Str*)a.o()) == b) : a.n() == b; }
Var vadd(const Var& a, const Var& b); Var vidx(const Var& o, const Var& i); Var& vref(const Var& o, const Var& i); Var dbad(Obj* o, const char* what);
inline Var vpostinc(Var& v, int d) { Var o = v.t == V_INT ? v : Var(v.n()); v = o.t == V_INT ? Var(o.iv + d) : Var(o.fv + d); return o; }
inline Var vpreinc(Var& v, int d) { vpostinc(v, d); return v; }
inline bool vis_int(const Var& v) { return v.t == V_INT; } inline bool vis_Number(const Var& v) { return v.t == V_INT || v.t == V_NUM; }
inline bool vis_Boolean(const Var& v) { return v.t == V_BOOL; } inline bool vis_String(const Var& v) { return v.o() && v.o()->cid__ == CID_Str; }
Str* tostr(int i); Str* tostr(uint i); Str* tostr(Num f); Str* tostr(bool b); Str* tostr(const Var& v); Str* tostr(Str* s); Str* tostr(Obj* o); Str* cat(Str* a, Str* b); Str* chr(int c);

// ---------------------------------------------------------------- math
Num frand(); int getTimer();
inline int ifloor(Num f) { int i = toint(f); return i - (f < (Num)i); }
inline int iceil(Num f) { int i = toint(f); return i + (f > (Num)i); }
inline int iround(Num f) { return ifloor(f + 0.5f); }
inline Num ffloor(Num f) { return fabsf(f) < 8388608.0f ? (Num)ifloor(f) : f; }
inline Num fceil(Num f) { return fabsf(f) < 8388608.0f ? (Num)iceil(f) : f; }
inline Num fround(Num f) { return ffloor(f + 0.5f); }
inline int imod(int a, int b) { return b ? a % b : 0; }
inline int iabs(int a) { return a < 0 ? -a : a; } inline int imin(int a, int b) { return a < b ? a : b; } inline int imax(int a, int b) { return a > b ? a : b; }
inline Num fmin_(Num a, Num b) { return a < b ? a : b; } inline Num fmax_(Num a, Num b) { return a > b ? a : b; }
inline Num m_sin(Num a) { return sinf(a); } inline Num m_cos(Num a) { return cosf(a); } inline Num m_tan(Num a) { return tanf(a); } inline Num m_sqrt(Num a) { return sqrtf(a); }
inline Num m_pow(Num a, Num b) { return powf(a, b); } inline Num m_atan2(Num a, Num b) { return atan2f(a, b); } inline Num m_atan(Num a) { return atanf(a); }
inline Num m_asin(Num a) { return asinf(a); } inline Num m_acos(Num a) { return acosf(a); } inline Num m_exp(Num a) { return expf(a); } inline Num m_log(Num a) { return logf(a); }

// ---------------------------------------------------------------- functions, arrays, dictionaries
typedef Var (*RawFn)(Obj* self, int n, Var* a);
struct Fn : Obj { CLS(Fn) P<Obj> self{}; RawFn f = nullptr; void gc__() override { gcm(self); } };
Fn* mkfn(Obj* self, RawFn f); Var callfn(Fn* f, std::initializer_list<Var> a);
inline bool fneq(Fn* a, Fn* b) { return a == b || (a && b && a->self == b->self && a->f == b->f); }
struct Array : Obj { CLS(Array) Var* d = nullptr; int len = 0, cap = 0;
  void need(int n); void gc__() override { for (int i = 0; i < len; i++) gcm(d[i]); } ~Array() { free(d); }
  Var at(int i) const { return (unsigned)i < (unsigned)len ? d[i] : Var(); } Var& ref(int i);
  int push(const Var& v) { if (len == cap) need(len + 1); d[len++] = v; return len; }
  Var pop() { return len ? d[--len] : Var(); } Var shift(); int unshift(const Var& v); Array* splice(int i, int n = 0x7fffffff); int indexOf(const Var& v); Array* concat(const Var& v = Var());
  Array* slice(int a = 0, int b = 0x7fffffff); Array* reverse(); Str* join(Str* s = nullptr); Var removeAt(int i); int get_length() const { return len; } void set_length(int n); };
Array* mkarr(std::initializer_list<Var> l); Array* mkvec(int n, const Var& v);
struct Dictionary : Obj { CLS(Dictionary) struct E { Var k, v; }; E* e = nullptr; int n = 0, cap = 0; void ctor(bool weak = false) {}
  void gc__() override { for (int i = 0; i < n; i++) { gcm(e[i].k); gcm(e[i].v); } } ~Dictionary() { free(e); }
  Var get(const Var& k); Var& ref(const Var& k); void put(const Var& k, const Var& v) { ref(k) = v; } };
Var mkobj(std::initializer_list<Var> l);

// ---------------------------------------------------------------- flash.*
struct Point : Obj { CLS(Point) Num x, y; void ctor(Num x_ = 0, Num y_ = 0) { x = x_; y = y_; } Point* clone() { return New<Point>(x, y); } Num get_length() { return sqrtf(x * x + y * y); }
  Point* add(Point* p) { return New<Point>(x + p->x, y + p->y); } Point* subtract(Point* p) { return New<Point>(x - p->x, y - p->y); } void setTo(Num a, Num b) { x = a; y = b; }
  void normalize(Num n) { Num l = get_length(); if (l > 0) { x *= n / l; y *= n / l; } } static Num distance(Point* a, Point* b) { return sqrtf((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y)); } };
struct Rectangle : Obj { CLS(Rectangle) Num x, y, width, height; void ctor(Num a = 0, Num b = 0, Num c = 0, Num d = 0) { x = a; y = b; width = c; height = d; }
  Num get_left() { return x; } Num get_right() { return x + width; } Num get_top() { return y; } Num get_bottom() { return y + height; }
  void set_left(Num v) { width += x - v; x = v; } void set_right(Num v) { width = v - x; } void set_top(Num v) { height += y - v; y = v; } void set_bottom(Num v) { height = v - y; }
  Rectangle* clone() { return New<Rectangle>(x, y, width, height); } bool contains(Num a, Num b) { return a >= x && a < x + width && b >= y && b < y + height; } bool containsPoint(Point* p) { return contains(NN(p)->x, p->y); }
  bool containsRect(Rectangle* r) { return r->x >= x && r->y >= y && r->x + r->width <= x + width && r->y + r->height <= y + height; }
  bool intersects(Rectangle* r) { NN(r); return width > 0 && height > 0 && r->width > 0 && r->height > 0 && r->x < x + width && x < r->x + r->width && r->y < y + height && y < r->y + r->height; }
  Rectangle* intersection(Rectangle* r) { if (!intersects(r)) return New<Rectangle>(); Num l = fmax_(x, r->x), t = fmax_(y, r->y); return New<Rectangle>(l, t, fmin_(x + width, r->x + r->width) - l, fmin_(y + height, r->y + r->height) - t); }
  void setTo(Num a, Num b, Num c, Num d) { ctor(a, b, c, d); } void inflate(Num a, Num b) { x -= a; y -= b; width += 2 * a; height += 2 * b; } void offset(Num a, Num b) { x += a; y += b; } };
struct Mat { Num a, b, c, d, tx, ty; };
inline Mat mul(const Mat& l, const Mat& p) { // child l in parent p
  if (p.b == 0 && p.c == 0) return { l.a * p.a, l.b * p.d, l.c * p.a, l.d * p.d, l.tx * p.a + p.tx, l.ty * p.d + p.ty };
  return { l.a * p.a + l.b * p.c, l.a * p.b + l.b * p.d, l.c * p.a + l.d * p.c, l.c * p.b + l.d * p.d, l.tx * p.a + l.ty * p.c + p.tx, l.tx * p.b + l.ty * p.d + p.ty }; }
bool inv(const Mat& m, Mat& o);
struct Matrix : Obj { CLS(Matrix) Num a, b, c, d, tx, ty; void ctor(Num a_ = 1, Num b_ = 0, Num c_ = 0, Num d_ = 1, Num x = 0, Num y = 0) { a = a_; b = b_; c = c_; d = d_; tx = x; ty = y; } void identity() { ctor(); }
  void scale(Num x, Num y) { a *= x; c *= x; tx *= x; b *= y; d *= y; ty *= y; } void translate(Num x, Num y) { tx += x; ty += y; }
  void rotate(Num r) { Num s = sinf(r), q = cosf(r); Mat m = mul(Mat{ a, b, c, d, tx, ty }, Mat{ q, s, -s, q, 0, 0 }); a = m.a; b = m.b; c = m.c; d = m.d; tx = m.tx; ty = m.ty; } };
struct Date : Obj { CLS(Date) long long ms; void ctor(); void ctor(Num y, Num m = 0, Num d = 1, Num h = 0, Num mi = 0, Num s = 0, Num z = 0); Num get_time(); void set_time(Num v) { ms = (long long)v; } Num getTime() { return get_time(); }
  int part(int k); int get_day() { return part(0); } int get_date() { return part(1); } int get_month() { return part(2); } int get_fullYear() { return part(3); } int get_hours() { return part(4); } int get_minutes() { return part(5); } int get_seconds() { return part(6); } int get_milliseconds() { return (int)(ms % 1000); } void set_milliseconds(int v) { ms = ms - ms % 1000 + v; } };
struct Timer : Obj { CLS(Timer) void ctor(Num d = 0, int n = 0) {} void start() {} void stop() {} void addEventListener(Str*, Fn*, Var = Var(), Var = Var(), Var = Var()) {} void removeEventListener(Str*, Fn*) {} };
struct SharedObject : Obj { CLS(SharedObject) P<Dictionary> data{}; void gc__() override { gcm(data); } static SharedObject* getLocal(Str* n); void flush(); };
struct SoundTransform : Obj { CLS(SoundTransform) Num volume; void ctor(Num v = 1, Num p = 0) { volume = v; } };
struct SoundChannel : Obj { CLS(SoundChannel) int voice; bool music; void ctor() {} void set_soundTransform(SoundTransform* t); SoundTransform* get_soundTransform() { return New<SoundTransform>(); } Num get_position() { return 0; } void stop(); };
struct Sound : Obj { CLS(Sound) int id; bool music; SoundChannel* play(Num pos = 0, int loops = 0, SoundTransform* t = nullptr); }; Sound* newSound(int cid);
struct FlTransform : Obj { CLS(FlTransform) P<Matrix> m{}; Matrix* get_matrix() { return m; } void gc__() override { gcm(m); } };
struct FlDisplayObject : Obj { CLS(FlDisplayObject) Num x, y, width, height, rotation, scaleX, scaleY, ma, mb, mc, md; P<Str> name{}; FlTransform* get_transform(); void gc__() override { gcm(name); } };
struct FlDisplayObjectContainer : FlDisplayObject { CLS(FlDisplayObjectContainer) P<Array> kids{}; int get_numChildren() { return kids ? kids->len : 0; } FlDisplayObject* getChildAt(int i) { return kids ? (FlDisplayObject*)kids->at(i).o() : nullptr; } void gc__() override { FlDisplayObject::gc__(); gcm(kids); } };
struct FlMovieClip : FlDisplayObjectContainer { CLS(FlMovieClip) }; FlMovieClip* newMap(int cid);
struct FlKeyboardEvent : Obj { CLS(FlKeyboardEvent) int keyCode; static Str *KEY_DOWN, *KEY_UP; void preventDefault() {} void stopImmediatePropagation() {} };
struct Keyboard { static const int BACK = 0x1000016; };
struct EventDispatcher;
struct NativeApplication : Obj { CLS(NativeApplication) P<EventDispatcher> ed{}; static NativeApplication* get_nativeApplication(); void addEventListener(Str* t, Fn* f, Var = Var(), Var = Var(), Var = Var()); void removeEventListener(Str* t, Fn* f); void exit(); void gc__() override; };

// ---------------------------------------------------------------- starling.events
struct Event : Obj { CLS(Event) P<Str> type{}; P<Obj> target{}; P<Obj> cur{}; Var data; bool bubbles = false, stopped = false;
  static Str *TRIGGERED, *TOUCH, *ENTER_FRAME, *ADDED_TO_STAGE, *REMOVED_FROM_STAGE, *COMPLETE, *REMOVE_FROM_JUGGLER;
  Obj* get_currentTarget() { return cur; } Var get_data() { return data; } void stopPropagation() { stopped = true; } void stopImmediatePropagation() { stopped = true; } void gc__() override { gcm(type); gcm(target); gcm(cur); gcm(data); } };
struct KeyboardEvent : Event { CLS(KeyboardEvent) int keyCode; static Str *KEY_DOWN, *KEY_UP; };
struct EventDispatcher : Obj { CLS(EventDispatcher) struct L { Str* t; Fn* f; }; L* ls = nullptr; short nl = 0, cl = 0; ~EventDispatcher() { free(ls); }
  void gc__() override { for (int i = 0; i < nl; i++) { gcm(ls[i].t); gcm(ls[i].f); } }
  virtual void addEventListener(Str* t, Fn* f); virtual void removeEventListener(Str* t, Fn* f); void removeEventListeners(Str* t = nullptr); bool hasEventListener(Str* t);
  void invoke(Event* e); void dispatchEvent(Event* e); void dispatchEventWith(Str* t, bool bubbles = false, Var d = Var()); };
struct DisplayObject; struct DisplayObjectContainer; struct Stage; struct Texture; struct Juggler;
struct Touch : Obj { CLS(Touch) Num globalX, globalY, previousGlobalX, previousGlobalY; P<Str> phase{}; int id; P<DisplayObject> target{}; void gc__() override; Point* getLocation(DisplayObject* s); Point* getPreviousLocation(DisplayObject* s); };
struct TouchPhase { static Str *BEGAN, *MOVED, *ENDED, *HOVER, *STATIONARY; };
struct TouchEvent : Event { CLS(TouchEvent) static Str* TOUCH; P<Array> list{}; void gc__() override { Event::gc__(); gcm(list); } Array* getTouches(DisplayObject* t, Str* phase = nullptr); Touch* getTouch(DisplayObject* t, Str* phase = nullptr); };

// ---------------------------------------------------------------- starling.display
struct ColorMatrixFilter : Obj { CLS(ColorMatrixFilter) Num m[20]; void ctor() { reset(); } void reset(); void adjustBrightness(Num v); void tint(uint c, Num a = 1); void dispose() {} void concat(const Num* k); };
struct Bounds { Num x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; void pt(Num x, Num y) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; } void box(const Mat& m, Num ax, Num ay, Num bx, Num by); };
struct RCtx { Mat m; Num alpha; int pal; };
struct DisplayObject : EventDispatcher { CLS(DisplayObject)
  Num x_ = 0, y_ = 0, px_ = 0, py_ = 0, sx_ = 1, sy_ = 1, rot_ = 0, alpha_ = 1; Mat mat_ = { 1, 0, 0, 1, 0, 0 }; bool dirty_ = false, vis_ = true, touch_ = true, group_ = false, ism_ = false; P<DisplayObjectContainer> par_{};
  P<Str> name_{}; P<ColorMatrixFilter> filt_{}; P<DisplayObject> mask_{};
  void gc__() override; void ctor() {}
#define PROP(n, f) Num get_##n() { return f; } void set_##n(Num v) { if (f != v) { f = v; dirty_ = true; } }
  PROP(x, x_) PROP(y, y_) PROP(pivotX, px_) PROP(pivotY, py_) PROP(scaleX, sx_) PROP(scaleY, sy_)
  Num get_rotation() { return rot_; } void set_rotation(Num v); Num get_alpha() { return alpha_; } void set_alpha(Num v) { alpha_ = v < 0 ? 0 : v > 1 ? 1 : v == v ? v : 0; }
  bool get_visible() { return vis_; } void set_visible(bool v) { vis_ = v; } bool get_touchable() { return touch_; } void set_touchable(bool v) { touch_ = v; }
  Num get_width(); Num get_height(); void set_width(Num v); void set_height(Num v); Str* get_name() { return name_; } void set_name(Str* s) { name_ = s; }
  Rectangle* get_bounds(); Rectangle* getBounds(DisplayObject* t, Rectangle* r = nullptr); ColorMatrixFilter* get_filter() { return filt_; } void set_filter(ColorMatrixFilter* f) { filt_ = f; }
  DisplayObject* get_mask() { return mask_; } void set_mask(DisplayObject* m) { if (mask_) mask_->ism_ = false; mask_ = m; if (m) m->ism_ = true; } DisplayObjectContainer* get_parent() { return par_; } Stage* get_stage(); Str* get_blendMode() { return nullptr; } void set_blendMode(Str*) {}
  const Mat& mat() { if (dirty_) upd(); return mat_; } void upd(); Mat toSpace(DisplayObject* t); Point* globalToLocal(Point* p, Point* r = nullptr); Point* localToGlobal(Point* p, Point* r = nullptr);
  virtual void dispose() { ls ? removeEventListeners() : (void)0; } void removeFromParent(bool d = false);
  virtual void bnd(const Mat& m, Bounds& b) {} virtual void render(const RCtx& c) {} virtual DisplayObject* hit(Num x, Num y); virtual void stageEvent(Str* t); };
struct DisplayObjectContainer : DisplayObject { CLS(DisplayObjectContainer) DisplayObject** k = nullptr; int nk = 0, ck = 0; ~DisplayObjectContainer() { free(k); }
  void gc__() override { DisplayObject::gc__(); for (int i = 0; i < nk; i++) gcm(k[i]); }
  int get_numChildren() { return nk; } DisplayObject* addChild(DisplayObject* c) { return addChildAt(c, nk); } DisplayObject* addChildAt(DisplayObject* c, int i); DisplayObject* removeChild(DisplayObject* c, bool d = false); DisplayObject* removeChildAt(int i, bool d = false);
  void removeChildren(int a = 0, int b = -1, bool d = false); DisplayObject* getChildAt(int i); int getChildIndex(DisplayObject* c); void setChildIndex(DisplayObject* c, int i); bool contains(DisplayObject* c); void swapChildren(DisplayObject* a, DisplayObject* b);
  void dispose() override; void bnd(const Mat& m, Bounds& b) override; void render(const RCtx& c) override; DisplayObject* hit(Num x, Num y) override; void stageEvent(Str* t) override; };
struct Sprite : DisplayObjectContainer { CLS(Sprite) void ctor() {} };
struct Stage : DisplayObjectContainer { CLS(Stage) uint color = 0; uint get_color() { return color; } void set_color(uint c) { color = c; } int get_stageWidth() { return SCR_W; } int get_stageHeight() { return SCR_H; } };
struct Texture : Obj { CLS(Texture) TexPage* page = nullptr; short u, v, w, h, fx, fy, fw, fh; Num get_width() { return fw; } Num get_height() { return fh; } void set_width(Num) {} void set_height(Num) {} void dispose() {} };
struct RenderTexture : Texture { CLS(RenderTexture) struct Q { Texture* t; Mat m; uint col; Num a; }; Q* q = nullptr; int nq = 0, cq = 0; ~RenderTexture() { free(q); } void gc__() override { for (int i = 0; i < nq; i++) gcm(q[i].t); }
  void ctor(int w_, int h_) { fw = w = w_; fh = h = h_; } void draw(DisplayObject* o, Matrix* m = nullptr, Num a = 1); void clear() { nq = 0; } void add(DisplayObject* o, const Mat& m, Num a); };
struct TextureAtlas : Obj { CLS(TextureAtlas) int first, count; TexPage* pages; Texture* getTexture(Str* n); Array* getTextures(Str* n = nullptr); void dispose() {} };
struct TextureSmoothing { static Str *NONE, *BILINEAR; };
struct Mesh : DisplayObject { CLS(Mesh) uint col_ = 0xffffff; P<Texture> tex_{}; void gc__() override { DisplayObject::gc__(); gcm(tex_); } uint get_color() { return col_; } void set_color(uint c) { col_ = c; } Texture* get_texture() { return tex_; } void set_texture(Texture* t) { tex_ = t; }
  Str* get_textureSmoothing() { return nullptr; } void set_textureSmoothing(Str*) {} bool get_pixelSnapping() { return true; } void set_pixelSnapping(bool) {} uint getVertexColor(int) { return col_; } void setVertexColor(int, uint c) { col_ = c; } Num getVertexAlpha(int) { return alpha_; } void setVertexAlpha(int, Num a) { set_alpha(a); } };
struct Quad : Mesh { CLS(Quad) Num w_ = 0, h_ = 0; void ctor(Num w, Num h, uint c = 0xffffff) { w_ = w; h_ = h; col_ = c; } void readjustSize(Num w = -1, Num h = -1) { if (w > 0) w_ = w; else if (tex_) w_ = tex_->fw; if (h > 0) h_ = h; else if (tex_) h_ = tex_->fh; }
  void bnd(const Mat& m, Bounds& b) override { b.box(m, 0, 0, w_, h_); } void render(const RCtx& c) override; DisplayObject* hit(Num x, Num y) override; };
void draw_tex(Texture* t, const Mat& m, uint col, Num alpha, int pal);
struct Image : Quad { CLS(Image) void ctor(Texture* t) { NN(t); tex_ = t; w_ = t->fw; h_ = t->fh; } void render(const RCtx& c) override; };
struct MovieClip : Image { CLS(MovieClip) struct F { Texture* t; Num dur, start; }; F* fr = nullptr; int nf = 0, curf = 0; Num ct_ = 0, def_ = 0; bool loop_ = true, play_ = true, wasStopped = true; ~MovieClip() { free(fr); }
  void gc__() override { Image::gc__(); for (int i = 0; i < nf; i++) gcm(fr[i].t); } void ctor(Array* t, Num fps = 12); void play() { play_ = true; } void pause() { play_ = false; } void stop() { play_ = false; wasStopped = true; set_currentFrame(0); }
  void starts(); void setFrameDuration(int i, Num d); Num getFrameDuration(int i) { return i < nf ? fr[i].dur : 0; } void setFrameTexture(int i, Texture* t) { if ((unsigned)i < (unsigned)nf) fr[i].t = t; } Texture* getFrameTexture(int i) { return (unsigned)i < (unsigned)nf ? fr[i].t : nullptr; } void advanceTime(Num t);
  int get_numFrames() { return nf; } bool get_loop() { return loop_; } void set_loop(bool v) { loop_ = v; } int get_currentFrame() { return curf; } void set_currentFrame(int v); Num get_totalTime() { return fr[nf - 1].start + fr[nf - 1].dur; } Num get_currentTime() { return ct_; } void set_currentTime(Num v);
  Num get_fps() { return 1 / def_; } void set_fps(Num v); bool get_isPlaying() { return play_ && (loop_ || ct_ < get_totalTime()); } bool get_isComplete() { return !loop_ && ct_ >= get_totalTime(); } };
struct ButtonState { static Str *UP, *DOWN, *OVER, *DISABLED; };
struct Button : DisplayObjectContainer { CLS(Button) P<Texture> up_{}, down_{}, dis_{}; P<Image> body{}; P<Sprite> cont{}; Num swd = 1, awd = 0.5f, adn = 1; bool en = true, chk = true; P<Str> st{}; Bounds trig;
  void ctor(Texture* up, Str* text = nullptr, Texture* down = nullptr, Texture* over = nullptr, Texture* dis = nullptr); void gc__() override { DisplayObjectContainer::gc__(); gcm(up_); gcm(down_); gcm(dis_); gcm(body); gcm(cont); gcm(st); }
  bool get_enabled() { return en; } void set_enabled(bool v); Str* get_state() { return st; } void set_state(Str* s); Num get_scaleWhenDown() { return swd; } void set_scaleWhenDown(Num v) { swd = v; } Num get_alphaWhenDisabled() { return awd; } void set_alphaWhenDisabled(Num v) { awd = v; if (!en) cont->set_alpha(v); }
  Num get_alphaWhenDown() { return adn; } void set_alphaWhenDown(Num v) { adn = v; } Texture* get_upState() { return up_; } void set_upState(Texture* t) { up_ = t; set_state(st); } Texture* get_downState() { return down_; } void set_downState(Texture* t) { down_ = t; set_state(st); }
  Str* get_textureSmoothing() { return nullptr; } void set_textureSmoothing(Str*) {} void disableBoundCheck() { chk = false; } void readjustSize() { body->readjustSize(); } void onTouch(TouchEvent* e); };
struct TextFormat : Obj { CLS(TextFormat) bool bold; P<Str> horizontalAlign{}, verticalAlign{}; void setTo(Str*, Num, uint = 0) {} void gc__() override { gcm(horizontalAlign); gcm(verticalAlign); } };
struct TextField : DisplayObjectContainer { CLS(TextField) P<TextFormat> format{}; bool border; void ctor(int, int, Str* = nullptr) { format = mk<TextFormat>(); } void gc__() override { DisplayObjectContainer::gc__(); gcm(format); } Rectangle* get_textBounds() { return New<Rectangle>(); } bool get_pixelSnapping() { return false; } void set_pixelSnapping(bool) {} };
struct Align { static Str *LEFT, *RIGHT, *CENTER, *TOP, *BOTTOM; };

// ---------------------------------------------------------------- starling.animation / core
struct Tween : EventDispatcher { CLS(Tween) struct TP { short prop; short hint; Num a, b; }; P<Obj> tgt{}; TP p[6]; int np = 0; Num total, cur, delay_, repeatDelay; int trans, repeatCount, cycle; bool round_, reverse; P<Fn> onComplete{}, onStart{}, onUpdate{}, onRepeat{}; P<Array> onCompleteArgs{}, onUpdateArgs{}, onStartArgs{}; P<Tween> nextTween{}; P<Juggler> jug{};
  void ctor(Obj* t, Num time, Str* tr = nullptr); void gc__() override; void animate(Str* p, Num v); void moveTo(Num x, Num y); void scaleTo(Num s); void fadeTo(Num a); void rotateTo(Num a, Str* t = nullptr); void add(int prop, Num v, int hint = 0); void advanceTime(Num t);
  bool get_roundToInt() { return round_; } void set_roundToInt(bool v) { round_ = v; } Num get_delay() { return delay_; } void set_delay(Num v) { cur = cur + delay_ - v; delay_ = v; } bool get_isComplete() { return cur >= total && repeatCount == 1; } };
struct Transitions { static Str *LINEAR, *EASE_IN, *EASE_OUT, *EASE_IN_OUT, *EASE_IN_BACK, *EASE_OUT_BACK, *EASE_OUT_BOUNCE, *EASE_OUT_ELASTIC; };
struct Juggler : Obj { CLS(Juggler) Obj** o = nullptr; int n = 0, cap = 0; ~Juggler() { free(o); } void ctor() {} void gc__() override { for (int i = 0; i < n; i++) gcm(o[i]); }
  uint add(Obj* x); uint remove(Obj* x); void removeTweens(Obj* t); bool contains(Obj* x); void advanceTime(Num t); void purge() { for (int i = 0; i < n; i++) o[i] = nullptr; } uint delayCall(Fn* f, Num t); };
struct DelayedCall : Obj { CLS(DelayedCall) P<Fn> f{}; Num left; void gc__() override { gcm(f); } };
struct TouchProcessor : Obj { CLS(TouchProcessor) void cancelTouches(); };
struct Starling : Obj { CLS(Starling) static Starling* cur_; static Juggler* jug_; static bool multitouchEnabled; P<Stage> stage{}; P<TouchProcessor> touchProcessor{}; static Starling* get_current() { return cur_; } static Juggler* get_juggler() { return jug_; } void start() {} void stop() {} void gc__() override { gcm(stage); gcm(touchProcessor); } };
struct TextureManager { static TextureAtlas *sTextureAtlas, *hudTextureAtlas, *group1TextureAtlas, *introTextureAtlas, *intro2TextureAtlas; static void Init(); static TextureAtlas* GetBackgroundTexture() { return group1TextureAtlas; } static void LoadTexture(); static void UnloadTexture(); static void LoadIntroTexture(); static void UnloadIntroTexture(); };
struct StringsManager { static void Init(); static Str* GetString(Str* s); static void ConfirmChineseLanguage() {} static void ReloadEnglishStrings() {} };
extern const char* const class_names[];
void gen_init(); void gen_roots(); void rt_init(); void rt_roots();
void rt_touch(int down, Num x, Num y); void rt_key(int code, bool down); void rt_back(); void rt_render(); void rt_frame(); extern bool rt_exit;
