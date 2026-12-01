/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ManetteWin.h"

#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#endif

namespace ManetteWin
{
void KeepOverlaysVisible(QWidget* window)
{
#ifdef _WIN32
  if (!window || !window->isWindow())
    return;
  HWND hwnd = reinterpret_cast<HWND>(window->winId());
  // (an earlier version added a border: take it away)
  const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
  if (style & WS_BORDER)
    SetWindowLongPtrW(hwnd, GWL_STYLE, style & ~WS_BORDER);
  MONITORINFO mi{};
  mi.cbSize = sizeof(mi);
  if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi))
    return;
  // One line taller than the screen: the driver no longer takes the screen for itself
  // ("exclusive" fullscreen), so the pause menu can be seen over the game.
  const int w = mi.rcMonitor.right - mi.rcMonitor.left, h = mi.rcMonitor.bottom - mi.rcMonitor.top;
  SetWindowPos(hwnd, nullptr, mi.rcMonitor.left, mi.rcMonitor.top, w, h + 1,
               SWP_NOZORDER | SWP_NOACTIVATE);
  // A window with a region of its own gets no rounded corners (Windows 11)
  SetWindowRgn(hwnd, CreateRectRgn(0, 0, w, h + 1), TRUE);
  // Windows 11 draws a thin frame around windows that are not exactly fullscreen: none here
  const COLORREF none = 0xFFFFFFFE;  // DWMWA_COLOR_NONE
  DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &none, sizeof(none));
  const int square = 1;              // DWMWCP_DONOTROUND
  DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &square, sizeof(square));
#else
  (void)window;
#endif
}

void Restore(QWidget* window)
{
#ifdef _WIN32
  if (window && window->isWindow())
    SetWindowRgn(reinterpret_cast<HWND>(window->winId()), nullptr, TRUE);
#else
  (void)window;
#endif
}

void BringToFront(QWidget* window)
{
#ifdef _WIN32
  if (!window || !window->isWindow() || !window->isVisible())
    return;
  HWND hwnd = reinterpret_cast<HWND>(window->winId());
  SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
  SetForegroundWindow(hwnd);
#else
  (void)window;
#endif
}
}  // namespace ManetteWin
