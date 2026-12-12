#pragma once
#include "common.h"
#include <objbase.h>

// Intercepts the game's one CoCreateInstance call for the DirectShow
// AMMultiMediaStream (movie player) and wraps it in a forwarding proxy whose
// OpenFile redirects to a transcoded copy when one is present. See
// movieproxy.cpp. Installed through the IAT like the other user32 hooks.
typedef HRESULT(WINAPI* CoCreateInstanceFn)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
extern CoCreateInstanceFn g_realCoCreateInstance;
HRESULT WINAPI MovieHookCoCreateInstance(REFCLSID rclsid, LPUNKNOWN pUnkOuter, DWORD dwClsContext, REFIID riid, LPVOID* ppv);
