/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// The Game Boy Advance cartridge in 3D ("Gameboy Advance Cartridge" by Vxcl, Sketchfab,
// CC BY 4.0), rendered off screen with OpenGL into a picture, with the label of the game.
#pragma once

#include <memory>

#include <QImage>
#include <QSize>

class Cartridge3D
{
public:
  Cartridge3D();
  ~Cartridge3D();

  // False when OpenGL or the model is missing: the 2D cartridge is shown instead.
  bool Available();
  // Label picture, upright, any size (about 2:1). A null image keeps the current one.
  void SetLabel(const QImage& label, const QString& key);
  QString LabelKey() const;
  // Picture of the cartridge, transparent around it. yaw / pitch in degrees, 0 = facing.
  QImage Render(const QSize& size, float yaw, float pitch);

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
