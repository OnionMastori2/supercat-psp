// PSP: GU renderer, MP3 music on the Media Engine, software-mixed effects, Memory Stick files, main loop.
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspctrl.h>
#include <pspaudio.h>
#include <pspmp3.h>
#include <psputility.h>
#include <psppower.h>
#include <psprtc.h>
#include <malloc.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "rt.h"
#include "glue.h"
#include "input.h"
PSP_MODULE_INFO("SuperCat", 0, 1, 0); PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU); PSP_MAIN_THREAD_STACK_SIZE_KB(256); PSP_HEAP_SIZE_KB(-1536);
static char root[256]; static volatile bool quit;
static const char* path(char* b, const char* a, const char* n) { snprintf(b, 320, "%s%s%s", root, a, n); return b; }
void p_log(const char* f, ...) { char b[256]; va_list a; va_start(a, f); int n = vsnprintf(b, 254, f, a); va_end(a); if (n > 253) n = 253; b[n++] = '\n';
#ifdef DEVLOG
  static SceUID h = -1; char p[320]; if (h < 0) h = sceIoOpen(path(p, "", "log.txt"), PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); sceIoWrite(h, b, n);
#endif
  sceIoWrite(2, b, n); }
// ---------------------------------------------------------------- files
static void* rd(const char* p, size_t* sz) { SceUID h = sceIoOpen(p, PSP_O_RDONLY, 0); if (h < 0) return nullptr; int n = sceIoLseek32(h, 0, PSP_SEEK_END); sceIoLseek32(h, 0, PSP_SEEK_SET); char* d = (char*)malloc(n + 1); int g = 0; while (d && g < n) { int r = sceIoRead(h, d + g, n - g); if (r <= 0) break; g += r; } sceIoClose(h); if (g < n) { free(d); return nullptr; } *sz = n; return d; }
void* p_load(const char* n, size_t* s) { char b[320]; return rd(path(b, "data/", n), s); }
void* p_loadsave(const char* n, size_t* s) { char b[320], c[64]; void* d = rd(path(b, "", n), s); if (!d) { snprintf(c, 64, "%s.bak", n); d = rd(path(b, "", c), s); } return d; }
static struct { char* d; int n; char name[32]; } sv; static SceUID svsem; static volatile bool svbusy;
static int save_thread(SceSize, void*) { for (;;) { sceKernelWaitSema(svsem, 1, nullptr); if (!sv.d) continue; char a[320], b[320], c[320], t[64]; path(a, "", sv.name); snprintf(t, 64, "%s.tmp", sv.name); path(b, "", t); snprintf(t, 64, "%s.bak", sv.name); path(c, "", t);
    scePowerLock(0); SceUID h = sceIoOpen(b, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); if (h >= 0) { int w = sceIoWrite(h, sv.d, sv.n); sceIoClose(h); if (w == sv.n) { sceIoRemove(c); sceIoRename(a, c); sceIoRename(b, a); } } scePowerUnlock(0); free(sv.d); sv.d = nullptr; svbusy = false; } return 0; }
bool p_save(const char* n, const void* d, size_t s) { if (svbusy) return false; char* c = (char*)malloc(s); if (!c) return false; memcpy(c, d, s); sv.d = c; sv.n = s; snprintf(sv.name, 32, "%s", n); svbusy = true; sceKernelSignalSema(svsem, 1); return true; }
// ---------------------------------------------------------------- graphics
#define VR(a) ((void*)(a))
enum { FB0 = 0, FB1 = 0x88000, SURF = 0x110000, MID = SURF + 512 * SCR_H * 4 };       // two screens, the 320x182 game surface, a half-scaled step
static unsigned __attribute__((aligned(64))) dl[2][32768]; static int dlc; static uint32_t __attribute__((aligned(64))) tmpc[24][256]; static int ntmp;
struct SV { uint16_t u, v; uint32_t c; int16_t x, y, z, p; }; struct TV { float u, v; uint32_t c; float x, y, z; };
enum { MAXS = 6144, MAXT = 1536 }; static SV __attribute__((aligned(64))) vs_[2][MAXS]; static TV __attribute__((aligned(64))) vt_[2][MAXT]; static SV* vs; static TV* vt; static int ns, nt, bs, bt, mode; static TexPage* ct; static const uint32_t* cc; static int disp_mode; static bool running; long nquads;
void* p_texalloc(size_t n) { return memalign(64, (n + 63) & ~63); } void p_texfree(void* p) { if (p) { sceGuSync(0, 0); free(p); } else sceKernelDcacheWritebackAll(); }
uint32_t* p_tmpclut() { return ntmp < 24 ? tmpc[ntmp++] : nullptr; }
static void flush() { if (mode == 1 && ns > bs) { sceKernelDcacheWritebackRange(vs + bs, (ns - bs) * sizeof(SV)); sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, ns - bs, 0, vs + bs); bs = ns; } else if (mode == 2 && nt > bt) { sceKernelDcacheWritebackRange(vt + bt, (nt - bt) * sizeof(TV)); sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, nt - bt, 0, vt + bt); bt = nt; } }
static void state(TexPage* t, const uint32_t* c, int m) { if (t != ct || c != cc || m != mode) { flush(); mode = m; if (t != ct) { if (!t) sceGuDisable(GU_TEXTURE_2D); else { if (!ct) sceGuEnable(GU_TEXTURE_2D); sceGuTexMode(GU_PSM_T8, 0, 0, 1); sceGuTexImage(0, t->w, t->h, t->w, t->px); } ct = t; } if (t && c != cc) { if (c >= tmpc[0] && c < tmpc[24]) sceKernelDcacheWritebackRange(c, 1024); sceGuClutMode(GU_PSM_8888, 0, 0xff, 0); sceGuClutLoad(32, c); cc = c; } } }
void p_quad(TexPage* t, const Vtx* q, uint32_t col, const uint32_t* clut) { nquads++;
  if (q[0].y == q[1].y && q[0].x == q[2].x) { if (ns + 24 > MAXS) return; state(t, clut, 1); int x0 = (int)q[0].x, x1 = (int)q[3].x, y0 = (int)q[0].y, y1 = (int)q[3].y, u0 = q[0].u, u1 = q[3].u, w = x1 - x0, du = u1 - u0;
    if (t && w > 64 && (du == w || du == -w) && w <= 704) { int s = du > 0 ? 1 : -1; for (int o = 0; o < w; o += 64) { int e = o + 64 < w ? o + 64 : w; if (x0 + e <= 0 || x0 + o >= SCR_W) continue; vs[ns++] = { (uint16_t)(u0 + s * o), (uint16_t)q[0].v, col, (int16_t)(x0 + o), (int16_t)y0, 0, 0 }; vs[ns++] = { (uint16_t)(u0 + s * e), (uint16_t)q[3].v, col, (int16_t)(x0 + e), (int16_t)y1, 0, 0 }; } return; }      // narrow strips keep the texture cache happy
    if (x0 < -2000) x0 = -2000; if (y0 < -2000) y0 = -2000; if (x1 > 2500) x1 = 2500; if (y1 > 2500) y1 = 2500; vs[ns++] = { (uint16_t)u0, (uint16_t)q[0].v, col, (int16_t)x0, (int16_t)y0, 0, 0 }; vs[ns++] = { (uint16_t)u1, (uint16_t)q[3].v, col, (int16_t)x1, (int16_t)y1, 0, 0 }; return; }
  if (nt + 6 > MAXT) return; state(t, clut, 2); static const uint8_t o[6] = { 0, 1, 2, 2, 1, 3 }; for (int i = 0; i < 6; i++) { const Vtx& p = q[o[i]]; vt[nt++] = { (float)p.u, (float)p.v, col, p.x, p.y, 0 }; } }
void p_scissor(int x, int y, int w, int h) { flush(); if (w <= 0 || h <= 0) w = h = 0; sceGuScissor(x, y, w, h); }
void p_begin(uint32_t bg) { dlc ^= 1; vs = vs_[dlc]; vt = vt_[dlc]; ns = nt = bs = bt = mode = 0; ct = nullptr; cc = nullptr; ntmp = 0; nquads = 0; sceGuStart(GU_DIRECT, dl[dlc]); sceGuDrawBufferList(GU_PSM_8888, VR(SURF), 512); sceGuDisable(GU_TEXTURE_2D); sceGuScissor(0, 0, SCR_W, SCR_H); sceGuClearColor(bg & 0xffffff); sceGuClear(GU_COLOR_BUFFER_BIT); sceGuEnable(GU_BLEND); sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0); sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA); sceGuTexFilter(GU_NEAREST, GU_NEAREST); sceGuEnable(GU_ALPHA_TEST); sceGuAlphaFunc(GU_GREATER, 0, 0xff); }
static int back = FB1;
struct FV { float u, v; int16_t x, y, z, p; };
static void blit() { flush(); sceGuDisable(GU_BLEND); sceGuDisable(GU_ALPHA_TEST); sceGuEnable(GU_TEXTURE_2D); sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB); sceGuTexMode(GU_PSM_8888, 0, 0, 0); const int vt = GU_TEXTURE_32BITF | GU_VERTEX_16BIT | GU_TRANSFORM_2D; char* vram = (char*)sceGeEdramGetAddr();
  if (disp_mode == 0) { // every 2 game pixels become 3 screen pixels: A, the mix of A and B, B. First across, then down.
    sceGuDrawBufferList(GU_PSM_8888, VR(MID), 512); sceGuScissor(0, 0, 480, SCR_H); sceGuTexImage(0, 512, 256, 512, vram + SURF); sceGuTexFilter(GU_LINEAR, GU_NEAREST); sceGuTexFlush(); FV* v = (FV*)sceGuGetMemory(320 * sizeof(FV)); for (int i = 0; i < 160; i++) { v[i * 2] = { i * 2 + 0.25f, 0, (int16_t)(i * 3), 0, 0, 0 }; v[i * 2 + 1] = { i * 2 + 1.75f, SCR_H, (int16_t)(i * 3 + 3), SCR_H, 0, 0 }; } sceGuDrawArray(GU_SPRITES, vt, 320, 0, v);
    sceGuDrawBufferList(GU_PSM_8888, VR(back), 512); sceGuScissor(0, 0, 480, 272); sceGuTexImage(0, 512, 256, 512, vram + MID); sceGuTexFilter(GU_LINEAR, GU_LINEAR); sceGuTexFlush(); const int ny = SCR_H / 2; v = (FV*)sceGuGetMemory(ny * 2 * 8 * sizeof(FV)); int n = 0; for (int x = 0; x < 480; x += 64) { int e = x + 64 > 480 ? 480 : x + 64; for (int i = 0; i < ny; i++) { v[n++] = { (float)x, i * 2 + 0.25f, (int16_t)x, (int16_t)(i * 3), 0, 0 }; v[n++] = { (float)e, i * 2 + 1.75f, (int16_t)e, (int16_t)(i * 3 + 3), 0, 0 }; } } sceGuDrawArray(GU_SPRITES, vt, n, 0, v);
  } else { sceGuDrawBufferList(GU_PSM_8888, VR(back), 512); sceGuScissor(0, 0, 480, 272); sceGuClearColor(0); sceGuClear(GU_COLOR_BUFFER_BIT); sceGuTexImage(0, 512, 256, 512, vram + SURF); sceGuTexFlush(); sceGuTexFilter(disp_mode == 1 ? GU_LINEAR : GU_NEAREST, disp_mode == 1 ? GU_LINEAR : GU_NEAREST); FV* v = (FV*)sceGuGetMemory(20 * sizeof(FV)); int n = 0; for (int x = 0; x < 320; x += 32) { float s = disp_mode == 1 ? 1.5f : 1.0f; int ox = disp_mode == 1 ? 0 : 80, oy = disp_mode == 1 ? 0 : 45; v[n++] = { (float)x, 0, (int16_t)(ox + x * s), (int16_t)oy, 0, 0 }; v[n++] = { (float)x + 32, SCR_H, (int16_t)(ox + (x + 32) * s), (int16_t)(oy + SCR_H * s), 0, 0 }; } sceGuDrawArray(GU_SPRITES, vt, n, 0, v); } }
void p_end() { blit(); int n = sceGuFinish(); if (n > (int)sizeof(dl[0])) p_log("display list overflow %d", n); running = true; }
static void present() { if (!running) return; sceGuSync(0, 0);
#ifdef SHOTS
  static int sn, sf; if (++sf % SHOTS == 0 && sn < 24) { char b[320], nm[24]; snprintf(nm, 24, "shot%02d.raw", sn++); SceUID h = sceIoOpen(path(b, "", nm), PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); sceIoWrite(h, (char*)sceGeEdramGetAddr() + back, 512 * 272 * 4); sceIoClose(h); }
#endif
  sceDisplaySetFrameBuf((char*)sceGeEdramGetAddr() + back, 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_IMMEDIATE); back = back == FB0 ? FB1 : FB0; running = false; }
// ---------------------------------------------------------------- sound
struct Sfx { int id, off, n; }; static Sfx* sfx; static int nsfx; static int16_t* pcm; enum { NV = 10 }; static struct { const int16_t* p; int n, pos, gen; float vol; } voice[NV]; static int vgen; static SceUID vlock;
int p_play(int id, int) { for (int i = 0; i < nsfx; i++) if (sfx[i].id == id) { int b = -1, old = 0x7fffffff; for (int v = 0; v < NV; v++) { if (!voice[v].p) { b = v; break; } if (voice[v].gen < old) { old = voice[v].gen; b = v; } } sceKernelWaitSema(vlock, 1, nullptr); voice[b] = { pcm + sfx[i].off, sfx[i].n, 0, ++vgen, 0.4f }; sceKernelSignalSema(vlock, 1); return b | (vgen & 0xffffff) << 4; } return -1; }
void p_vol(int h, float v) { if (h >= 0 && (voice[h & 15].gen & 0xffffff) == h >> 4) voice[h & 15].vol = v; }
void p_stop(int h) { if (h >= 0 && (voice[h & 15].gen & 0xffffff) == h >> 4) voice[h & 15].p = nullptr; }
#define FPU_NOTRAP asm volatile("ctc1 %0,$31" :: "r"(0x01000000))      // no exceptions, flush denormals to zero
static int sfx_thread(SceSize, void*) { FPU_NOTRAP; static int16_t __attribute__((aligned(64))) out[2][1024 * 2]; int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 1024, PSP_AUDIO_FORMAT_STEREO), k = 0; static int mix[512]; while (!quit) { memset(mix, 0, sizeof mix); sceKernelWaitSema(vlock, 1, nullptr); for (auto& v : voice) if (v.p) { int g = (int)(v.vol * 1.9f * 256), n = v.n - v.pos; if (n > 512) n = 512; const int16_t* s = v.p + v.pos; for (int i = 0; i < n; i++) mix[i] += s[i] * g; v.pos += n; if (v.pos >= v.n) v.p = nullptr; } sceKernelSignalSema(vlock, 1);
    static int last; int16_t* o = out[k]; for (int i = 0; i < 512; i++) { int s = mix[i] >> 8; s = s > 32767 ? 32767 : s < -32768 ? -32768 : s; int m = (last + s) >> 1; o[0] = o[1] = m; o[2] = o[3] = s; o += 4; last = s; } sceAudioOutputPannedBlocking(ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, out[k]); k ^= 1; } sceAudioChRelease(ch); return 0; }
static volatile int mreq = -1, mloop, mser; static volatile float mvol = 0.3f; static bool mp3ok;
int p_music(int id, int loops) { mreq = id; mloop = loops; mser = mser + 1; return 0; } void p_musicvol(float v) { mvol = v; } void p_musicstop() { mreq = -1; mser = mser + 1; }
static int music_thread(SceSize, void*) { FPU_NOTRAP; static uint8_t __attribute__((aligned(64))) in[16 * 1024], pc[16 * (1152 / 2) * 2]; static int16_t __attribute__((aligned(64))) st[2][1152 * 2]; static uint8_t __attribute__((aligned(64))) sil[1152 * 4]; int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 1152, PSP_AUDIO_FORMAT_STEREO), k = 0, ser = 0;
  while (!quit) { if (ser == mser || mreq < 0 || !mp3ok) { ser = mreq < 0 ? mser : ser; sceKernelDelayThread(16000); continue; } ser = mser; int id = mreq, loops = mloop; char nm[96], fp[320]; snprintf(nm, 96, "%s.mp3", class_names[id]); path(fp, "data/music/", nm); SceUID f = sceIoOpen(fp, PSP_O_RDONLY, 0); if (f < 0) { p_log("no music %s", nm); continue; } int size = sceIoLseek32(f, 0, PSP_SEEK_END);
    SceMp3InitArg a; memset(&a, 0, sizeof a); a.mp3StreamStart = 0; a.mp3StreamEnd = size; a.mp3Buf = in; a.mp3BufSize = sizeof in; a.pcmBuf = pc; a.pcmBufSize = sizeof pc; int h = sceMp3ReserveMp3Handle(&a); if (h < 0) { p_log("mp3 handle %08x", h); sceIoClose(f); continue; }
    auto feed = [&]() { while (sceMp3CheckStreamDataNeeded(h) > 0) { unsigned char* d; SceInt32 w, p; if (sceMp3GetInfoToAddStreamData(h, &d, &w, &p) < 0) break; if (sceIoLseek32(f, p, PSP_SEEK_SET) < 0) { sceIoClose(f); f = sceIoOpen(fp, PSP_O_RDONLY, 0); sceIoLseek32(f, p, PSP_SEEK_SET); } int r = sceIoRead(f, d, w); if (r < 0) { sceIoClose(f); sceKernelDelayThread(300000); f = sceIoOpen(fp, PSP_O_RDONLY, 0); sceIoLseek32(f, p, PSP_SEEK_SET); r = sceIoRead(f, d, w); } if (sceMp3NotifyAddStreamData(h, r > 0 ? r : 0) < 0 || r <= 0) break; } };
    feed(); int e = sceMp3Init(h); if (e < 0) p_log("mp3 init %08x", e); else { sceMp3SetLoopNum(h, loops > 1 ? -1 : 0); int bad = 0; while (!quit && ser == mser) { feed(); int16_t* d; int n = sceMp3Decode(h, &d); if (n <= 0) { if (loops > 1 && bad++ < 3) { sceMp3ResetPlayPosition(h); continue; } break; } bad = 0; int16_t* o = st[k]; if (n >= 1152 * 4) memcpy(o, d, 1152 * 4); else for (int i = 0; i < 1152; i++) o[i * 2] = o[i * 2 + 1] = i < n / 2 ? d[i] : 0; float g = mvol * 2.4f; int vol = (int)((g > 1 ? 1 : g < 0 ? 0 : g) * PSP_AUDIO_VOLUME_MAX); sceAudioOutputPannedBlocking(ch, vol, vol, o); k ^= 1; } }
    sceAudioOutputPannedBlocking(ch, 0, 0, sil); sceMp3ReleaseMp3Handle(h); sceIoClose(f); } sceAudioChRelease(ch); return 0; }
static void sound_init() { size_t n; char* d = (char*)p_load("sfx.bin", &n); if (d) { nsfx = *(int*)d; sfx = (Sfx*)(d + 4); pcm = (int16_t*)(sfx + nsfx); } vlock = sceKernelCreateSema("v", 0, 1, 1, nullptr); int a = sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC), b = sceUtilityLoadModule(PSP_MODULE_AV_MP3), c = sceMp3InitResource(); mp3ok = c >= 0; if (!mp3ok) p_log("mp3 unavailable %08x %08x %08x", a, b, c);
  sceKernelStartThread(sceKernelCreateThread("sfx", sfx_thread, 0x12, 0x2000, PSP_THREAD_ATTR_USER, nullptr), 0, nullptr); sceKernelStartThread(sceKernelCreateThread("music", music_thread, 0x13, 0x4000, PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU, nullptr), 0, nullptr); }
// ---------------------------------------------------------------- system
unsigned p_ms() { return (unsigned)(sceKernelGetSystemTimeWide() / 1000); }
const char* p_lang() { int l = 1; sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &l); static const char* n[] = { "en", "en", "fr", "es", "de", "it", "en", "pt" }; return l >= 0 && l < 8 ? n[l] : "en"; }
void p_date(long long* m) { u64 t; sceRtcGetCurrentTick(&t); u64 l = t; sceRtcConvertUtcToLocalTime(&t, &l); *m = (long long)(l / 1000) - 62135596800000LL; }
static int on_exit_(int, int, void*) { quit = true; return 0; } static int cb_thread(SceSize, void*) { sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", on_exit_, nullptr)); sceKernelSleepThreadCB(); return 0; }
int main(int argc, char** argv) {
  FPU_NOTRAP; snprintf(root, 256, "%s", argc ? argv[0] : "ms0:/PSP/GAME/SuperCat/"); char* sl = strrchr(root, '/'); if (sl) sl[1] = 0; else root[0] = 0;
  sceKernelStartThread(sceKernelCreateThread("cb", cb_thread, 0x11, 0x800, PSP_THREAD_ATTR_USER, nullptr), 0, nullptr); scePowerSetClockFrequency(333, 333, 166); svsem = sceKernelCreateSema("save", 0, 0, 1, nullptr); sceKernelStartThread(sceKernelCreateThread("save", save_thread, 0x30, 0x4000, PSP_THREAD_ATTR_USER, nullptr), 0, nullptr);
  sceGuInit(); sceGuStart(GU_DIRECT, dl[0]); sceGuDrawBuffer(GU_PSM_8888, VR(FB0), 512); sceGuDispBuffer(480, 272, VR(FB0), 512); sceGuDepthBuffer(VR(0), 512); sceGuOffset(2048 - 240, 2048 - 136); sceGuViewport(2048, 2048, 480, 272); sceGuScissor(0, 0, 480, 272); sceGuEnable(GU_SCISSOR_TEST); sceGuDisable(GU_DEPTH_TEST); sceGuDepthMask(1); sceGuDisable(GU_CULL_FACE); sceGuTexWrap(GU_CLAMP, GU_CLAMP); sceGuClearColor(0); sceGuClear(GU_COLOR_BUFFER_BIT); sceGuFinish(); sceGuSync(0, 0); sceDisplayWaitVblankStart(); sceGuDisplay(GU_TRUE);
  sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG); sound_init(); rt_init(); glue_start(); p_log("started: %d KB free", sceKernelTotalFreeMemSize() / 1024);
  unsigned last = sceDisplayGetVcount(), sel = 0; int fr = 0; 
#ifdef DEVLOG
  try { throw AsError(); } catch (AsError&) { p_log("exceptions ok"); }
  unsigned tl = 0, tr = 0, tg = 0, mx = 0, cnt = 0, gcs = 0; int ren = 0;
#endif
#ifdef AUTOLEVEL
#endif
  while (!quit && !rt_exit) {
    unsigned now = sceDisplayGetVcount(); int n = now - last; if (n <= 0) { sceDisplayWaitVblankStart(); continue; } last = now; if (n > 3) n = 3; present();      // right after vblank, so the flip never tears
#ifdef DEVLOG
    unsigned t0 = sceKernelGetSystemTimeLow();
#endif
    while (n--) { SceCtrlData p; sceCtrlPeekBufferPositive(&p, 1); static const int map[][2] = { { PSP_CTRL_LEFT, IN_LEFT }, { PSP_CTRL_RIGHT, IN_RIGHT }, { PSP_CTRL_UP, IN_UP }, { PSP_CTRL_DOWN, IN_DOWN }, { PSP_CTRL_CROSS, IN_CROSS }, { PSP_CTRL_CIRCLE, IN_BACK }, { PSP_CTRL_SQUARE, IN_SQUARE }, { PSP_CTRL_TRIANGLE, IN_TRIANGLE }, { PSP_CTRL_LTRIGGER, IN_L }, { PSP_CTRL_RTRIGGER, IN_R }, { PSP_CTRL_START, IN_START } }; unsigned b = 0; for (auto& m : map) if (p.Buttons & m[0]) b |= m[1]; float nx = (p.Lx - 128) / 127.0f, ny = (p.Ly - 128) / 127.0f; if (fabsf(nx) < 0.3f) nx = 0; if (fabsf(ny) < 0.3f) ny = 0;
#ifdef AUTOLEVEL
      static int tick, lev = AUTOLEVEL; if (tick++ % AUTOTICKS == 30) { p_log("=== level %d", lev); try { glue_goto_level(lev); } catch (AsError&) { p_log("level start error"); } lev = lev % 54 + 1; }
      static unsigned seed = 1; static unsigned ab; if (tick % 7 == 0) { seed = seed * 1103515245 + 12345; unsigned q = seed >> 16; ab = (q & 15) < 11 ? IN_RIGHT : IN_LEFT; } b = ab; nx = ny = 0;
#endif
      if (p.Buttons & ~sel & PSP_CTRL_SELECT) disp_mode = (disp_mode + 1) % 3; sel = p.Buttons; try { in_update(b, nx, ny); rt_frame(); } catch (AsError&) { p_log("script error"); } fr++; }
#ifdef DEVLOG
    unsigned t1 = sceKernelGetSystemTimeLow();
#endif
    rt_render(); in_draw(); p_end();
#ifdef DEVLOG
    unsigned t2 = sceKernelGetSystemTimeLow(); if (DEVLOG > 1) sceGuSync(0, 0); unsigned t3 = sceKernelGetSystemTimeLow(); tl += t1 - t0; tr += t2 - t1; tg += t3 - t2; if (t3 - t0 > mx) mx = t3 - t0; ren++;
    if (++cnt == 120) { p_log("%s | logic %u render %u ge %u max %u us | %d drawn of %d ticks | quads %ld objs %d used %dK free %dK gc max %uus", glue_state(), tl / cnt, tr / cnt, tg / cnt, mx, ren, fr, nquads, gc_objects, mallinfo().uordblks / 1024, mallinfo().fordblks / 1024, gcs); tl = tr = tg = mx = cnt = ren = fr = gcs = 0; }
#endif
    glue_save(); if (glue_state_changed()) { gc_collect(); last = sceDisplayGetVcount() - 1; }      // full clean-up hidden in the screen change
#ifdef DEVLOG
    unsigned g = sceKernelGetSystemTimeLow(); gc_step(350); g = sceKernelGetSystemTimeLow() - g; if (g > gcs) gcs = g;
#else
    gc_step(350);
#endif
  }
  quit = true; for (int i = 0; i < 100 && svbusy; i++) sceKernelDelayThread(20000); glue_save(); for (int i = 0; i < 100 && svbusy; i++) sceKernelDelayThread(20000); sceGuSync(0, 0); sceKernelExitGame(); return 0; }
