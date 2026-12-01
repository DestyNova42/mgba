/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#ifndef MANETTEPAD_HPP
#define MANETTEPAD_HPP

#include <string>
#include <vector>

#include "Manette.hpp"

// The controllers, read directly with SDL for the menus (the game reads them through mGBA's
// own input). Buttons follow the letters printed on the controller.
namespace ManettePad
{
enum Button : u32
{
  BTN_A = 1u << 0,       // accept (PlayStation: cross)
  BTN_B = 1u << 1,       // back (PlayStation: circle)
  BTN_X = 1u << 2,       // options (PlayStation: square)
  BTN_Y = 1u << 3,       // favorite (PlayStation: triangle)
  BTN_START = 1u << 4,
  BTN_L = 1u << 5,       // shoulders
  BTN_R = 1u << 6,
  BTN_Z = 1u << 7,       // left trigger
  BTN_ZR = 1u << 8,      // right trigger
  BTN_UP = 1u << 9,
  BTN_DOWN = 1u << 10,
  BTN_LEFT = 1u << 11,
  BTN_RIGHT = 1u << 12,
  BTN_GUIDE = 1u << 13,
  BTN_BACK = 1u << 14,   // Select / View / Share / -
  BTN_L3 = 1u << 15,
  BTN_R3 = 1u << 16,
};

struct Status
{
  u32 buttons = 0;
  float x = 0, y = 0;    // left stick, -1..1, up = +1
  float cx = 0, cy = 0;  // right stick, up = +1
  bool connected = false;
};

// Starts SDL's gamepad subsystem (once).
void Init();
// Reads every controller and merges them (any controller drives the menus).
Status Read();
// Same, one controller (index in Devices()).
Status ReadDevice(int index);
// Family of the controller: which button icons to show
enum class Style
{
  Xbox,
  PlayStation,
  Nintendo,
};
struct Device
{
  std::string name;
  int type = 0;  // SDL_GamepadType
  Style style = Style::Xbox;
};
std::vector<Device> Devices();
// Name of the controller used last (empty: none)
std::string LastUsedName();
Style LastUsedStyle();
// Every raw input of a controller, for the diagnostic screen: name and value 0..1
std::vector<std::pair<std::string, float>> RawInputs(int index);
// Rumble on every controller, 0..1 for ms milliseconds
void Rumble(float strength, int ms);
}  // namespace ManettePad

#endif  // MANETTEPAD_HPP
