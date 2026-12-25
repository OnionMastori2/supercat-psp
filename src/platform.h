// What the runtime needs from the machine: textures, drawing, sound, files.
#pragma once
#include <stdint.h>
#include <stddef.h>
enum { SCR_W = 320, SCR_H = 182 };            // the game's native pixel-art resolution (GFX_SCALE = 1)
struct TexPage { uint8_t* px = nullptr; uint32_t* clut = nullptr; short w = 0, h = 0; };     // 8-bit indices, 256 x ABGR
struct Vtx { float x, y; short u, v; };
// drawing (into the SCR_W x SCR_H surface). q: 4 corners tl,tr,bl,br. page = null: solid colour. col = ABGR
void p_begin(uint32_t bg); void p_end();
void p_quad(TexPage* page, const Vtx* q, uint32_t col, const uint32_t* clut); void p_scissor(int x, int y, int w, int h);
uint32_t* p_tmpclut();                         // 256-entry palette valid for this frame
void* p_texalloc(size_t n); void p_texfree(void* p);
// data files
void* p_load(const char* name, size_t* size); bool p_save(const char* name, const void* d, size_t n); void* p_loadsave(const char* name, size_t* size);
// sound: ids come from data/sound.bin
int p_play(int id, int loops); void p_vol(int voice, float v); void p_stop(int voice); int p_music(int id, int loops); void p_musicvol(float v); void p_musicstop();
void p_log(const char* fmt, ...); unsigned p_ms(); const char* p_lang(); void p_date(long long* ms_since_epoch);
