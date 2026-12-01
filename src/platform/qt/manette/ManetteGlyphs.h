/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// Button icons drawn as vectors, in the style of the controller in use: Xbox (coloured A B X Y),
// PlayStation (cross, circle, square, triangle) or Nintendo (Switch layout and names).
#pragma once

#include <QRectF>
#include <QString>

#include "ManettePad.hpp"

class QPainter;

namespace ManetteGlyphs
{
// Names used by the menus:
//   A B X Y            face buttons, by the letter printed on the controller
//   Start-Pause Start  start / menu / options / +
//   Select             back / view / share / -
//   L R                shoulders          Z ZR   triggers
//   Guide              home / PS button
//   D-Pad, D-Pad-U/D/L/R/LR/UD             directional cross
//   Control_Stick, Control_Stick-…         left stick
//   C-Stick, C-Stick-…                     right stick
//   L3 R3              stick clicks
void Draw(QPainter& painter, const QString& name, const QRectF& rect, ManettePad::Style style);
// Text for a button in a sentence ("Appuie sur ✕"), in the controller's own names
QString Label(const QString& name, ManettePad::Style style);
}  // namespace ManetteGlyphs
