// The only file that knows both the runtime and the transpiled game: start-up, saving, and state queries for the input layer.
#include "gen.h"
#include "glue.h"
#include <stdio.h>
#include <string>
static P<SharedObject> so; static P<Game> game; static std::string lastsave; bool save_dirty;
void in_roots(); void save_roots() { gcm(so); gcm(game); in_roots(); }
// ---- save file: tagged values
static void w(std::string& o, const void* p, int n) { o.append((const char*)p, n); }
static void wstr(std::string& o, Str* s) { uint16_t n = s->len; w(o, &n, 2); w(o, s->p, n * 2); }
static void wv(std::string& o, const Var& v) {
  if (v.t == V_INT) { if (v.iv >= -100 && v.iv <= 100) { o += 'c'; o += (char)v.iv; } else { o += 'i'; w(o, &v.iv, 4); } } else if (v.t == V_NUM) { o += 'n'; w(o, &v.fv, 4); } else if (v.t == V_BOOL) o += v.bv ? 't' : 'f'; else if (v.isnull()) o += 'u';
  else if (v.ov->cid__ == CID_Str) { o += 's'; wstr(o, (Str*)v.ov); } else if (v.ov->cid__ == CID_Array) { Array* a = (Array*)v.ov; o += 'a'; w(o, &a->len, 4); for (int i = 0; i < a->len; i++) wv(o, a->d[i]); }
  else if (v.ov->cid__ == CID_Dictionary) { Dictionary* d = (Dictionary*)v.ov; o += 'd'; w(o, &d->n, 4); for (int i = 0; i < d->n; i++) { wv(o, d->e[i].k); wv(o, d->e[i].v); } } else if (v.ov->cid__ == CID_Date) { o += 'D'; w(o, &((Date*)v.ov)->ms, 8); }
  else if (v.ov->cid__ == CID_GameSlot) { GameSlot* g = (GameSlot*)v.ov; o += 'G'; Obj* f[] = { g->levelUnlocked, g->levelSeqUnlocked, g->doorUnlocked, g->levelTime, g->levelItems, g->gameProgression, g->gameVariables, g->playerInventory, g->gameDate, g->gameDateAds1, g->gameDateAds2, g->gameDateAds3 }; for (Obj* x : f) wv(o, Var(x)); } else o += 'u'; }
static bool rd(const char*& p, const char* e, void* d, int n) { if (e - p < n) { memset(d, 0, n); p = e; return false; } memcpy(d, p, n); p += n; return true; }
static Var rv(const char*& p, const char* e) { char t = 0; rd(p, e, &t, 1); switch (t) { case 'c': { signed char c; rd(p, e, &c, 1); return Var((int)c); } case 'i': { int i; rd(p, e, &i, 4); return Var(i); } case 'n': { float f; rd(p, e, &f, 4); return Var(f); } case 't': return Var(true); case 'f': return Var(false);
  case 's': { uint16_t n; rd(p, e, &n, 2); if (e - p < n * 2) { p = e; return Var(); } char16_t* b = (char16_t*)malloc(n * 2 + 2); memcpy(b, p, n * 2); p += n * 2; Str* s = mkstr(b, n); free(b); return Var(s); }
  case 'a': { int n; rd(p, e, &n, 4); Array* a = mk<Array>(); for (int i = 0; i < n && p < e; i++) a->push(rv(p, e)); return Var(a); } case 'd': { int n; rd(p, e, &n, 4); Dictionary* d = mk<Dictionary>(); for (int i = 0; i < n && p < e; i++) { Var k = rv(p, e); d->put(k, rv(p, e)); } return Var(d); }
  case 'D': { Date* d = mk<Date>(); rd(p, e, &d->ms, 8); return Var(d); }
  case 'G': { GameSlot* g = New<GameSlot>(); P<Array>* f[] = { &g->levelUnlocked, &g->levelSeqUnlocked, &g->doorUnlocked, &g->levelTime, &g->levelItems, &g->gameProgression, &g->gameVariables, &g->playerInventory }; P<Date>* q[] = { &g->gameDate, &g->gameDateAds1, &g->gameDateAds2, &g->gameDateAds3 }; for (auto x : f) { Var v = rv(p, e); if (Array* a = as_<Array>(v.o())) *x = a; } for (auto x : q) { Var v = rv(p, e); if (Date* a = as_<Date>(v.o())) *x = a; } return Var(g); } } return Var(); }
SharedObject* SharedObject::getLocal(Str*) { if (so) return so; so = mk<SharedObject>(); size_t n; char* d = (char*)p_loadsave("save.dat", &n); if (d && n > 8 && !memcmp(d, "SCAT0001", 8)) { const char *p = d + 8, *e = d + n; Var v = rv(p, e); so->data = as_<Dictionary>(v.o()); lastsave.assign(d, n); } free(d); if (!so->data) so->data = New<Dictionary>(); return so; }
void SharedObject::flush() { save_dirty = true; }
void glue_save() { if (!save_dirty || !so) return; save_dirty = false; std::string o = "SCAT0001"; wv(o, Var(so->data)); if (o == lastsave) return; if (p_save("save.dat", o.data(), o.size())) lastsave.swap(o); else save_dirty = true; }
// ---- start-up: what Main.as did on a phone
void glue_start() {
  Utils::IS_BROWSER = Utils::DEBUG = Utils::LOW_RES = false; Utils::IS_ANDROID = Utils::IS_GOOGLE = true; Utils::IS_ON_WINDOWS = true;     // "windows" = keyboard controls and no ads / store / online services
  Utils::VER = 9; Utils::VER_ANDROID = 4; Utils::OS = mkstr("psp"); Utils::MODEL = mkstr("psp"); Utils::__width = SCR_W; Utils::__height = SCR_H; Utils::ratio = (float)SCR_W / SCR_H;
  char l[8]; snprintf(l, 8, "_%s", p_lang()); Utils::Lang = mkstr(l); Utils::EnableFontStrings = Utils::IsLanguageWithNoSpaces = false;
  game = New<Game>(); Starling::cur_->stage->addChild(game); }
bool glue_in_level() { return game && game->levelState && game->currentState == (Obj*)game->levelState && game->levelState->level; }
bool glue_playing() { return glue_in_level() && game->levelState->stateMachine && game->levelState->stateMachine->currentState && seq(game->levelState->stateMachine->currentState, mkstr("IS_UPDATING_STATE")); }
const char* glue_state() { static char b[64]; Obj* s = game ? (Obj*)game->currentState : nullptr; if (!s) return "-"; if (glue_in_level() && game->levelState->stateMachine) { char a[40]; str_ascii(game->levelState->stateMachine->currentState, a, 40); snprintf(b, 64, "Level%d %s", Utils::CurrentLevel, a); return b; } return class_names[s->cid__]; }
bool glue_map_scroll(float dx) { if (!game || !game->mapState || game->currentState != (Obj*)game->mapState || !game->mapState->worldMap || !game->mapState->worldMap->mapCamera) return false; auto& x = game->mapState->worldMap->mapCamera->x; x = Var(Var(x).n() - dx).n(); return true; }
void glue_goto_level(int n) { Utils::CurrentLevel = n; game->levelState = New<LevelState>(); game->notNull = true; game->fadeState = New<BlackFadeState>(); game->setFadeOut(); game->changeState(game->levelState); }
void glue_hero(float* x, float* y) { *x = *y = 0; if (glue_in_level() && game->levelState->level->hero) { *x = game->levelState->level->hero->xPos; *y = game->levelState->level->hero->yPos; } }
bool glue_input_free() { return !game->levelState->level->BLOCK_INPUT; }
static void press(Button* b) { if (!b || !b->en || !b->vis_ || !b->touch_) return; Bounds q; b->bnd(b->toSpace(nullptr), q); if (q.y1 < 8) return; b->dispatchEventWith(Event::TRIGGERED, true); }     // only when it has slid on screen
void glue_cat_button() { SoundHud* h = game->levelState->level->soundHud; if (h && h->hudPanel) press(h->hudPanel->catButton); }
void glue_helper_button() { SoundHud* h = game->levelState->level->soundHud; if (h && h->hudPanel) press(h->hudPanel->helperButton); }
bool glue_state_changed() { static uint16_t last; static int lev; int c = game && game->currentState ? ((Obj*)game->currentState)->cid__ : 0; bool r = c != last || (c == CID_LevelState && lev != Utils::CurrentLevel); last = c; lev = Utils::CurrentLevel; return r; }
// The level button to start on when the map opens: the one after the level just played if it is unlocked, or the furthest one on the first visit.
Button* glue_map_default() {
  static uint16_t done; static bool booted; int c = game && game->currentState ? ((Obj*)game->currentState)->cid__ : 0; if (c != CID_MapState) { if (!game || !game->currentFadeState) done = 0; return nullptr; } if (done || !game->mapState || !game->mapState->worldMap || game->currentFadeState) return nullptr;
  WorldMap* w = game->mapState->worldMap; if (!w->stateMachine || !w->mapLevels || !seq(w->stateMachine->currentState, mkstr("IS_NORMAL_STATE"))) return nullptr;
  Button* best = nullptr; int bn = 0, want = Utils::CurrentLevel; Array* a = w->mapLevels->buttons; for (int i = 0; i < a->len; i++) { Button* b = (Button*)a->d[i].o(); if (!b || !b->vis_) continue; int n = toint(str2num(b->name_)); int s = booted && (want < 48 || n == want) ? (n == want + 1 && n < 49 ? 1000 : n == want ? 999 : 0) : (n < 49 ? n : 0); if (s > bn) { bn = s; best = b; } }
  done = 1; booted = true; return best; }
// The corner icons that have a PSP button of their own. k: 0 pause, 1 shop, 2 change cat, 3 helper
Button* glue_icon(int k) {
  if (!game || game->currentFadeState) return nullptr;
  if (glue_in_level()) { SoundHud* h = game->levelState->level->soundHud; SoundHudPanel* p = h ? (SoundHudPanel*)h->hudPanel : nullptr; return !p ? nullptr : k == 0 ? (Button*)p->pauseButton : k == 2 ? (Button*)p->catButton : k == 3 ? (Button*)p->helperButton : nullptr; }
  if (game->currentState && ((Obj*)game->currentState)->cid__ == CID_MapState && game->mapState && game->mapState->worldMap && game->mapState->worldMap->mapHud) { MapHud* m = game->mapState->worldMap->mapHud; return k == 0 ? (Button*)m->pauseButton : k == 1 ? (Button*)m->shopButton : nullptr; }
  return nullptr; }
// Levels have no pause icon on screen; Start pauses.
void glue_hide_pause() { if (!glue_in_level()) return; SoundHud* h = game->levelState->level->soundHud; if (h && h->hudPanel && h->hudPanel->pauseButton) h->hudPanel->pauseButton->set_alpha(0); }
