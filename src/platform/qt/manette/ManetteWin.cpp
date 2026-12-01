/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ManetteWin.h"

#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#endif

namespace ManetteWin
{
void KeepOverlaysVisible(QWidget* window)
{
#ifdef _WIN32
  if (!window || !window->isWindow())
    return;
  HWND hwnd = reinterpret_cast<HWND>(window->winId());
  const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
  if (!(style & WS_BORDER))
  {
    SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_BORDER);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  }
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
  SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
  SetForegroundWindow(hwnd);
#else
  (void)window;
#endif
}
}  // namespace ManetteWin
