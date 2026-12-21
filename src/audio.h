#pragma once

#include <windows.h>

void initializeAudio(HWND window, bool locked);
void stopAudio(HWND window);
bool handleAudioMessage(HWND window, UINT message, WPARAM wParam);
void onSessionLock();
void onSessionUnlock();
void onSystemSuspend();
void onSystemResume();
