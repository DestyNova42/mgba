/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

class QWidget;

namespace ManetteWin
{
// Windows: a fullscreen OpenGL window is shown directly by the graphics driver, and other
// windows (the pause menu) are not seen over it. Made one line taller than the screen, it
// stays an ordinary window for Windows. Elsewhere: nothing.
void KeepOverlaysVisible(QWidget* window);
// Back to an ordinary window (classic interface)
void Restore(QWidget* window);
// Windows: puts a window above every other (topmost) and gives it the focus.
void BringToFront(QWidget* window);
}
