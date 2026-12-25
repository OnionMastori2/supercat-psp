#pragma once
void glue_start(); void glue_save(); bool glue_in_level(); bool glue_playing(); const char* glue_state(); bool glue_map_scroll(float dx); void glue_goto_level(int n); void glue_hero(float* x, float* y);
bool glue_input_free(); void glue_cat_button(); void glue_helper_button();
bool glue_state_changed();
struct Button; Button* glue_map_default();
Button* glue_icon(int k);
void glue_hide_pause();
