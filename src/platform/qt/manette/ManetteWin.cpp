/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ManetteWin.h"

#include <algorithm>
#include <cmath>

#include <QPalette>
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
  MONITORINFO mi{};
  mi.cbSize = sizeof(mi);
  if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi))
    return;
  // A fullscreen OpenGL window of exactly the size of the screen is taken over by the
  // graphics driver ("exclusive" fullscreen) and the pause menu cannot be seen over it.
  // The window is made a little larger than the screen on every side, so that it stays an
  // ordinary window; what sticks out (with the rounded corners and the frame Windows 11
  // gives such windows) is cut away, and a black margin of the same width keeps the picture
  // of the game exactly on the screen.
  const qreal dpr = window->devicePixelRatioF();
  const int margin = std::max(1, int(std::ceil(9.0 / dpr)));  // Qt units
  const int out = qRound(margin * dpr);                       // pixels
  if (window->contentsMargins().left() != margin)
  {
    QPalette pal = window->palette();
    pal.setColor(QPalette::Window, Qt::black);
    window->setPalette(pal);
    window->setAutoFillBackground(true);
    window->setContentsMargins(margin, margin, margin, margin);
  }
  const int w = mi.rcMonitor.right - mi.rcMonitor.left, h = mi.rcMonitor.bottom - mi.rcMonitor.top;
  SetWindowPos(hwnd, nullptr, mi.rcMonitor.left - out, mi.rcMonitor.top - out, w + 2 * out,
               h + 2 * out, SWP_NOZORDER | SWP_NOACTIVATE);
  SetWindowRgn(hwnd, CreateRectRgn(out, out, out + w, out + h), TRUE);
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
  if (!window || !window->isWindow())
    return;
  SetWindowRgn(reinterpret_cast<HWND>(window->winId()), nullptr, TRUE);
  window->setContentsMargins(0, 0, 0, 0);
  window->setPalette(QPalette());
  window->setAutoFillBackground(false);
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
