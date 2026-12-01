/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

class QWidget;

namespace ManetteWin
{
// Windows: an OpenGL window that covers the whole screen is shown directly by the graphics
// driver, and other windows (the pause menu) are no longer seen over it. A thin border, as Qt
// advises for fullscreen OpenGL windows, keeps it composited. Elsewhere: nothing.
void KeepOverlaysVisible(QWidget* window);
// Windows: puts a window above every other (topmost) and gives it the focus.
void BringToFront(QWidget* window);
}
