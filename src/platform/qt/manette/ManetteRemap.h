/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// The console keys on the controller, through mGBA's own input map (the same as Paramètres >
// Manettes in the classic interface): one button per key, plus a stick or trigger direction.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace QGBA {
class InputController;
}

namespace ManetteRemap
{
struct Input
{
  int key;            // GBA_KEY_*
  const char* label;  // in French
  const char* icon;   // glyph name of a typical button
};
struct Binding
{
  int type = 0;   // 0 button, 1 axis
  int data = 0;   // SDL gamepad button / axis
  int extra = 0;  // axis: +1 / -1
  std::string name;
};

void SetInput(QGBA::InputController* input);
const std::vector<Input>& Inputs();
std::vector<Binding> Get(int key);
// Replaces the button (type 0) or adds / replaces the stick direction (type 1)
void Set(int key, const std::vector<Binding>& bindings);
// mGBA's usual layout; Nintendo controllers: by the letters printed on them
void ApplyDefault(bool nintendo);
void DetectBegin();
std::optional<Binding> DetectPoll();
void Save();
std::string BindingName(const Binding& b);
}  // namespace ManetteRemap
