#pragma once

#include <windows.h>

void initializePseudoSmtc(HWND window, bool locked);
void lockPseudoSmtc(HWND window);
void unlockPseudoSmtc(HWND window);
bool handlePseudoSmtcMessage(HWND window, UINT message, WPARAM wParam);
void stopPseudoSmtc(HWND window);
