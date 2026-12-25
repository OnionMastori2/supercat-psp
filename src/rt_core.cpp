// Object model: garbage collector, strings, dynamic values, arrays, dates, numbers.
#include "rt.h"
#include <stdio.h>
Obj* gc_all; size_t gc_bytes, gc_live; int gc_objects;
static Obj** stk; static int sp, scap;
#ifdef CHECKCAST
void p_trace(const char* w);        // test build: say where a script error came from
#else
#define p_trace(w)
#endif
[[noreturn]] __attribute__((noinline, cold)) void npe() { p_trace("null"); throw AsError(); }
[[noreturn]] __attribute__((noinline, cold)) void as_throw(const char* w) { p_trace(w); throw AsError(); }
#ifdef CHECKCAST
[[noreturn]] void badcast(Obj* o, int cid) { p_log("BAD CAST %s -> %s", class_names[o->cid__], class_names[cid]); throw AsError(); }
#endif
void* gc_alloc(size_t n) { void* p = calloc(1, n); if (!p) { p_log("out of memory (%d live)", (int)gc_live); abort(); } gc_bytes += n + 8; gc_objects++; return p; }
void gc_push(Obj* o) { o->mark__ = 1; if (sp == scap) { scap = scap ? scap * 2 : 4096; stk = (Obj**)realloc(stk, scap * sizeof(Obj*)); } stk[sp++] = o; }
bool gc_marking; static bool sweeping; static Obj* sweepl;
static void begin() { gc_marking = true; gc_bytes = 0; gen_roots(); rt_roots(); }
static void markdone() { gc_marking = false; sweeping = true; sweepl = gc_all; gc_all = nullptr; gc_live = 0; }
void gc_step(int n) {
  if (gc_marking) { while (n-- > 0) { if (!sp) { markdone(); return; } stk[--sp]->gc__(); } }
  else if (sweeping) { for (n *= 2; n-- > 0;) { Obj* o = sweepl; if (!o) { sweeping = false; return; } sweepl = o->next__; if (o->mark__) { o->mark__ = 0; o->next__ = gc_all; gc_all = o; gc_live++; } else { delete o; gc_objects--; } } }
  else if (gc_bytes > 400000) begin();
}
void gc_collect() { while (sweeping || gc_marking) gc_step(1 << 20); begin(); while (sweeping || gc_marking) gc_step(1 << 20); }
// ---- strings
static Str* str_own(char16_t* p, int n) { Str* s = mk<Str>(); s->p = p; s->len = n; s->own = 1; gc_bytes += n * 2; return s; }
static char16_t* cbuf(int n) { return (char16_t*)malloc((n + 1) * 2); }
Str::~Str() { if (own) free((void*)p); }
Str* mkstr(const char16_t* p, int n) { if (n < 0) n = 0; char16_t* b = cbuf(n); memcpy(b, p, n * 2); return str_own(b, n); }
Str* mkstr(const char* s) { int n = strlen(s); char16_t* b = cbuf(n); for (int i = 0; i < n; i++) b[i] = (unsigned char)s[i]; return str_own(b, n); }
Str* permstr(const char* s) { int n = strlen(s); char16_t* b = cbuf(n); for (int i = 0; i < n; i++) b[i] = (unsigned char)s[i]; Str* r = new Str(); r->cid__ = CID_Str; r->mark__ = 1; r->p = b; r->len = n; return r; }
void str_ascii(Str* s, char* o, int cap) { int n = s ? s->len : 0; if (n >= cap) n = cap - 1; for (int i = 0; i < n; i++) o[i] = s->p[i] < 256 ? (char)s->p[i] : '?'; o[n] = 0; }
bool seq_slow(Str* a, Str* b) { return a->h() == b->h() && !memcmp(a->p, b->p, a->len * 2); }
Str* Str::charAt(int i) { return (unsigned)i < (unsigned)len ? mkstr(p + i, 1) : mkstr(p, 0); }
int Str::charCodeAt(int i) { return (unsigned)i < (unsigned)len ? p[i] : 0; }
int Str::indexOf(Str* s) { NN(s); for (int i = 0; i + s->len <= len; i++) if (!memcmp(p + i, s->p, s->len * 2)) return i; return -1; }
Str* Str::substr(int a, int n) { if (a < 0) a = a + len < 0 ? 0 : a + len; if (a > len) a = len; if (n > len - a) n = len - a; return mkstr(p + a, n); }
Str* Str::substring(int a, int b) { if (a < 0) a = 0; if (b < 0) b = 0; if (a > len) a = len; if (b > len) b = len; if (a > b) { int t = a; a = b; b = t; } return mkstr(p + a, b - a); }
Array* Str::split(Str* s) { Array* r = mk<Array>(); int a = 0; if (!s->len) { for (int i = 0; i < len; i++) r->push(Var(charAt(i))); return r; }
  for (int i = 0; i + s->len <= len;) if (!memcmp(p + i, s->p, s->len * 2)) { r->push(Var(mkstr(p + a, i - a))); i += s->len; a = i; } else i++; r->push(Var(mkstr(p + a, len - a))); return r; }
Str* Str::toLowerCase() { Str* s = mkstr(p, len); char16_t* q = (char16_t*)s->p; for (int i = 0; i < len; i++) if ((q[i] >= 'A' && q[i] <= 'Z') || (q[i] >= 0xC0 && q[i] <= 0xDE && q[i] != 0xD7)) q[i] += 32; return s; }
Str* Str::toUpperCase() { Str* s = mkstr(p, len); char16_t* q = (char16_t*)s->p; for (int i = 0; i < len; i++) if ((q[i] >= 'a' && q[i] <= 'z') || (q[i] >= 0xE0 && q[i] <= 0xFE && q[i] != 0xF7)) q[i] -= 32; return s; }
Str* Str::concat(Str* s) { return cat(this, s); }
Str* Str::replace(Str* a, Str* b) { int i = indexOf(a); return i < 0 ? this : cat(cat(mkstr(p, i), b), mkstr(p + i + a->len, len - i - a->len)); }
Str* cat(Str* a, Str* b) { if (!a) a = mkstr("null"); if (!b) b = mkstr("null"); int n = a->len + b->len; char16_t* q = cbuf(n); memcpy(q, a->p, a->len * 2); memcpy(q + a->len, b->p, b->len * 2); return str_own(q, n); }
Str* chr(int c) { char16_t x = c; return mkstr(&x, 1); }
Str* tostr(int i) { char b[16]; snprintf(b, 16, "%d", i); return mkstr(b); }
Str* tostr(uint i) { char b[16]; snprintf(b, 16, "%u", i); return mkstr(b); }
Str* tostr(Num f) { if (f != f) return mkstr("NaN"); if (fabsf(f) < 2e9f && f == (Num)(int)f) return tostr((int)f); char b[32]; snprintf(b, 32, "%.7g", (double)f); return mkstr(b); }
Str* tostr(bool b) { return mkstr(b ? "true" : "false"); }
Str* tostr(Str* s) { return s ? s : mkstr("null"); }
Str* tostr(Obj* o) { if (!o) return mkstr("null"); if (o->cid__ == CID_Str) return (Str*)o; if (o->cid__ == CID_Array) return ((Array*)o)->join(); return mkstr(class_names[o->cid__]); }
Str* tostr(const Var& v) { switch (v.t) { case V_INT: return tostr(v.iv); case V_NUM: return tostr(v.fv); case V_BOOL: return tostr(v.bv); case V_OBJ: return tostr(v.ov); } return mkstr("undefined"); }
Num str2num(Str* s) { if (!s) return 0; char b[64]; str_ascii(s, b, 64); char* e; const char* q = b; while (*q == ' ') q++; if (!*q) return 0; Num f = (q[0] == '0' && (q[1] | 32) == 'x') ? (Num)strtoul(q, &e, 16) : strtof(q, &e); return e == q ? NAN : f; }
// ---- dynamic values
Num Var::n_() const { switch (t) { case V_BOOL: return bv; case V_OBJ: return !ov ? 0 : ov->cid__ == CID_Str ? str2num((Str*)ov) : NAN; } return NAN; }
int Var::i_() const { return toint(n_()); }
Str* Var::s_() const { return tostr(*this); }
bool veq(const Var& a, const Var& b) {
  if (a.isnull() || b.isnull()) return a.isnull() && b.isnull();
  if (a.t == V_OBJ && b.t == V_OBJ) { if (a.ov == b.ov) return true; if (a.ov->cid__ == CID_Str && b.ov->cid__ == CID_Str) return seq((Str*)a.ov, (Str*)b.ov); if (a.ov->cid__ == CID_Fn && b.ov->cid__ == CID_Fn) return fneq((Fn*)a.ov, (Fn*)b.ov); return false; }
  if (a.t == V_INT && b.t == V_INT) return a.iv == b.iv;
  return a.n() == b.n(); }
Var vadd(const Var& a, const Var& b) {
  if (vis_String(a) || vis_String(b)) return Var(cat(tostr(a), tostr(b)));
  if (a.t == V_INT && b.t == V_INT) return Var(a.iv + b.iv); return Var(a.n() + b.n()); }
Var dbad(Obj* o, const char* what) { p_log("no member %s on %s", what, class_names[o->cid__]); throw AsError(); }
Var vidx(const Var& o, const Var& i) { Obj* x = NN(o.o()); if (x->cid__ == CID_Array) return ((Array*)x)->at(i.i()); if (x->cid__ == CID_Dictionary) return ((Dictionary*)x)->get(i); return dbad(x, "[]"); }
Var& vref(const Var& o, const Var& i) { Obj* x = NN(o.o()); if (x->cid__ == CID_Array) return ((Array*)x)->ref(i.i()); if (x->cid__ == CID_Dictionary) return ((Dictionary*)x)->ref(i); dbad(x, "[]="); static Var z; return z; }
Fn* mkfn(Obj* self, RawFn f) { Fn* x = mk<Fn>(); x->self = self; x->f = f; return x; }
Var callfn(Fn* f, std::initializer_list<Var> a) { NN(f); return f->f(f->self, (int)a.size(), (Var*)a.begin()); }
// ---- arrays
void Array::need(int n) { int c = cap ? cap * 2 : 4; if (c < n) c = n; d = (Var*)realloc((void*)d, c * sizeof(Var)); gc_bytes += (c - cap) * sizeof(Var); cap = c; }
Var& Array::ref(int i) { if (i < 0) as_throw("array index"); if (i >= len) { if (i >= cap) need(i + 1); while (len <= i) d[len++] = Var(); } return d[i]; }
Var Array::shift() { if (!len) return Var(); Var r = d[0]; memmove((void*)d, d + 1, --len * sizeof(Var)); return r; }
int Array::unshift(const Var& v) { Var c = v; push(Var()); memmove((void*)(d + 1), d, (len - 1) * sizeof(Var)); d[0] = c; return len; }
Array* Array::splice(int i, int n) { if (i < 0) i = i + len < 0 ? 0 : i + len; if (i > len) i = len; if (n > len - i) n = len - i; if (n < 0) n = 0; Array* r = mk<Array>(); for (int j = 0; j < n; j++) r->push(d[i + j]); memmove((void*)(d + i), d + i + n, (len - i - n) * sizeof(Var)); len -= n; return r; }
int Array::indexOf(const Var& v) { for (int i = 0; i < len; i++) if (veq(d[i], v)) return i; return -1; }
Array* Array::concat(const Var& v) { Array* r = slice(); if (v.o() && v.o()->cid__ == CID_Array) { Array* b = (Array*)v.o(); for (int i = 0; i < b->len; i++) r->push(b->d[i]); } else if (v.t != V_UNDEF) r->push(v); return r; }
Array* Array::slice(int a, int b) { if (a < 0) a += len; if (b < 0) b += len; if (b > len) b = len; Array* r = mk<Array>(); for (int i = a < 0 ? 0 : a; i < b; i++) r->push(d[i]); return r; }
Array* Array::reverse() { for (int i = 0, j = len - 1; i < j; i++, j--) { Var t = d[i]; d[i] = d[j]; d[j] = t; } return this; }
Str* Array::join(Str* s) { if (!s) s = mkstr(","); Str* r = mkstr(""); for (int i = 0; i < len; i++) { if (i) r = cat(r, s); if (!d[i].isnull()) r = cat(r, tostr(d[i])); } return r; }
Var Array::removeAt(int i) { if (i < 0) i += len; if ((unsigned)i >= (unsigned)len) return Var(); Var r = d[i]; memmove((void*)(d + i), d + i + 1, (len - i - 1) * sizeof(Var)); len--; return r; }
void Array::set_length(int n) { if (n > len) ref(n - 1); else len = n < 0 ? 0 : n; }
Array* mkarr(std::initializer_list<Var> l) { Array* a = mk<Array>(); if (l.size()) a->need(l.size()); for (auto& v : l) a->push(v); return a; }
Array* mkvec(int n, const Var& v) { Array* a = mk<Array>(); if (n > 0) { a->need(n); for (int i = 0; i < n; i++) a->push(v); } return a; }
Var Dictionary::get(const Var& k) { for (int i = 0; i < n; i++) if (veq(e[i].k, k)) return e[i].v; return Var(); }
Var& Dictionary::ref(const Var& k) { for (int i = 0; i < n; i++) if (veq(e[i].k, k)) return e[i].v; if (n == cap) { cap = cap ? cap * 2 : 8; e = (E*)realloc((void*)e, cap * sizeof(E)); } e[n].k = k; e[n].v = Var(); return e[n++].v; }
Var mkobj(std::initializer_list<Var> l) { Dictionary* d = mk<Dictionary>(); const Var* p = l.begin(); for (size_t i = 0; i + 1 < l.size(); i += 2) d->put(p[i], p[i + 1]); return Var(d); }
// ---- math, time
static uint rs = 2463534242u; Num frand() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (Num)(rs >> 8) * (1.0f / 16777216.0f); }
bool inv(const Mat& m, Mat& o) { Num d = m.a * m.d - m.b * m.c; if (d == 0) return false; Num i = 1 / d; o = { m.d * i, -m.b * i, -m.c * i, m.a * i, (m.c * m.ty - m.d * m.tx) * i, (m.b * m.tx - m.a * m.ty) * i }; return true; }
static long long days(long long y, int m, int d) { y -= m <= 2; long long era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return era * 146097 + doe - 719468; }
static const long long BASE = 1767225600000LL;    // 2026-01-01: keeps Date.time precise in 32-bit floats
void Date::ctor() { p_date(&ms); }
void Date::ctor(Num y, Num m, Num d, Num h, Num mi, Num s, Num z) { if (nan_(y)) { p_date(&ms); return; } ms = (days((long long)y, (int)m + 1, (int)d) * 86400LL + (long long)h * 3600 + (long long)mi * 60 + (long long)s) * 1000LL; }
Num Date::get_time() { return (Num)(ms - BASE); }
int Date::part(int k) { long long s = ms / 1000, z = s / 86400; int r = (int)(s - z * 86400); if (r < 0) { r += 86400; z--; } if (k == 0) return (int)(((z + 4) % 7 + 7) % 7); if (k == 4) return r / 3600; if (k == 5) return r / 60 % 60; if (k == 6) return r % 60;
  z += 719468; long long era = z / 146097; unsigned doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153; int d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9; return k == 1 ? d : k == 2 ? m - 1 : (int)(yoe + era * 400 + (m <= 2)); }
