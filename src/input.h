#pragma once
enum { IN_LEFT = 1, IN_RIGHT = 2, IN_UP = 4, IN_DOWN = 8, IN_CROSS = 16, IN_BACK = 32, IN_SQUARE = 64, IN_TRIANGLE = 128, IN_L = 256, IN_R = 512, IN_START = 1024, IN_SELECT = 2048 };
void in_update(unsigned buttons, float nx, float ny); void in_draw(); void in_roots();
