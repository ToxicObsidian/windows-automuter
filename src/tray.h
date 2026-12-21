#pragma once

#include <windows.h>

void initializeTray(HWND window);
bool handleTrayMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
void removeTray(HWND window);
