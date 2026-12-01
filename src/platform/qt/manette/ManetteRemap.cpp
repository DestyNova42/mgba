/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ManetteRemap.h"

#include <array>
#include <cstdlib>

#include <SDL3/SDL.h>

#include <mgba/core/input.h>
#include <mgba/internal/gba/input.h>

#include "InputController.h"
#include "platform/sdl/sdl-events.h"

using QGBA::InputController;

namespace
{
InputController* s_input = nullptr;
std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> s_base_buttons{};
std::array<int, SDL_GAMEPAD_AXIS_COUNT> s_base_axes{};

SDL_Gamepad* Pad()
{
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  SDL_Gamepad* pad = nullptr;
  if (ids && count > 0)
  {
    int index = s_input ? s_input->gamepadIndex(SDL_BINDING_CONTROLLER) : 0;
    if (index < 0 || index >= count)
      index = 0;
    pad = SDL_GetGamepadFromID(ids[index]);
    if (!pad)
      pad = SDL_OpenGamepad(ids[index]);
  }
  SDL_free(ids);
  return pad;
}

mInputMap* Map()
{
  if (!s_input)
    return nullptr;
  return s_input->mapper(SDL_BINDING_CONTROLLER).inputMap();
}
}  // namespace

namespace ManetteRemap
{
void SetInput(InputController* input)
{
  s_input = input;
}

const std::vector<Input>& Inputs()
{
  static const std::vector<Input> inputs = {
      {GBA_KEY_A, "A", "A"},
      {GBA_KEY_B, "B", "B"},
      {GBA_KEY_L, "L", "L"},
      {GBA_KEY_R, "R", "R"},
      {GBA_KEY_START, "Start", "Start"},
      {GBA_KEY_SELECT, "Select", "Select"},
      {GBA_KEY_UP, "Haut", "D-Pad-U"},
      {GBA_KEY_DOWN, "Bas", "D-Pad-D"},
      {GBA_KEY_LEFT, "Gauche", "D-Pad-L"},
      {GBA_KEY_RIGHT, "Droite", "D-Pad-R"},
  };
  return inputs;
}

std::string BindingName(const Binding& b)
{
  if (b.type == 0)
  {
    static const char* names[] = {"Bas (A / ✕)", "Droite (B / ○)", "Gauche (X / □)", "Haut (Y / △)",
                                  "Select", "Guide", "Start", "L3", "R3", "LB / L1", "RB / R1",
                                  "Croix ↑", "Croix ↓", "Croix ←", "Croix →", "Capture",
                                  "Palette 1", "Palette 2", "Palette 3", "Palette 4", "Pavé tactile"};
    if (b.data >= 0 && b.data < int(sizeof(names) / sizeof(*names)))
      return names[b.data];
    return "Bouton " + std::to_string(b.data);
  }
  switch (b.data)
  {
  case SDL_GAMEPAD_AXIS_LEFTX:
    return b.extra > 0 ? "Stick G →" : "Stick G ←";
  case SDL_GAMEPAD_AXIS_LEFTY:
    return b.extra > 0 ? "Stick G ↓" : "Stick G ↑";
  case SDL_GAMEPAD_AXIS_RIGHTX:
    return b.extra > 0 ? "Stick D →" : "Stick D ←";
  case SDL_GAMEPAD_AXIS_RIGHTY:
    return b.extra > 0 ? "Stick D ↓" : "Stick D ↑";
  case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
    return "LT / L2 / ZL";
  case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
    return "RT / R2 / ZR";
  default:
    return "Axe " + std::to_string(b.data);
  }
}

std::vector<Binding> Get(int key)
{
  std::vector<Binding> out;
  mInputMap* map = Map();
  if (!map)
    return out;
  const int button = mInputQueryBinding(map, SDL_BINDING_CONTROLLER, key);
  if (button >= 0)
  {
    Binding b{0, button, 0, {}};
    b.name = BindingName(b);
    out.push_back(b);
  }
  for (int axis = 0; axis < SDL_GAMEPAD_AXIS_COUNT; ++axis)
  {
    const mInputAxis* desc = mInputQueryAxis(map, SDL_BINDING_CONTROLLER, axis);
    if (!desc)
      continue;
    if (desc->highDirection == key)
    {
      Binding b{1, axis, 1, {}};
      b.name = BindingName(b);
      out.push_back(b);
    }
    if (desc->lowDirection == key)
    {
      Binding b{1, axis, -1, {}};
      b.name = BindingName(b);
      out.push_back(b);
    }
  }
  return out;
}

static void ClearAxes(mInputMap* map, int key)
{
  for (int axis = 0; axis < SDL_GAMEPAD_AXIS_COUNT; ++axis)
  {
    const mInputAxis* desc = mInputQueryAxis(map, SDL_BINDING_CONTROLLER, axis);
    if (!desc || (desc->highDirection != key && desc->lowDirection != key))
      continue;
    mInputAxis copy = *desc;
    if (copy.highDirection == key)
      copy.highDirection = GBA_KEY_NONE;
    if (copy.lowDirection == key)
      copy.lowDirection = GBA_KEY_NONE;
    if (copy.highDirection == GBA_KEY_NONE && copy.lowDirection == GBA_KEY_NONE)
      mInputUnbindAxis(map, SDL_BINDING_CONTROLLER, axis);
    else
      mInputBindAxis(map, SDL_BINDING_CONTROLLER, axis, &copy);
  }
}

static void BindAxis(mInputMap* map, int axis, int dir, int key)
{
  mInputAxis desc{GBA_KEY_NONE, GBA_KEY_NONE, 0x4000, -0x4000};
  if (const mInputAxis* old = mInputQueryAxis(map, SDL_BINDING_CONTROLLER, axis))
    desc = *old;
  if (dir > 0)
    desc.highDirection = key;
  else
    desc.lowDirection = key;
  desc.deadHigh = 0x4000;
  desc.deadLow = -0x4000;
  mInputBindAxis(map, SDL_BINDING_CONTROLLER, axis, &desc);
}

void Set(int key, const std::vector<Binding>& bindings)
{
  mInputMap* map = Map();
  if (!map)
    return;
  mInputUnbindKey(map, SDL_BINDING_CONTROLLER, key);
  ClearAxes(map, key);
  for (const Binding& b : bindings)
  {
    if (b.type == 0)
    {
      // a button does one key: take it from another key first
      for (const Input& in : Inputs())
      {
        if (in.key != key && mInputQueryBinding(map, SDL_BINDING_CONTROLLER, in.key) == b.data)
          mInputUnbindKey(map, SDL_BINDING_CONTROLLER, in.key);
      }
      mInputBindKey(map, SDL_BINDING_CONTROLLER, b.data, key);
    }
    else
    {
      BindAxis(map, b.data, b.extra, key);
    }
  }
}

void ApplyDefault(bool nintendo)
{
  mInputMap* map = Map();
  if (!map)
    return;
  for (const Input& in : Inputs())
  {
    mInputUnbindKey(map, SDL_BINDING_CONTROLLER, in.key);
    ClearAxes(map, in.key);
  }
  const auto bind = [map](int button, int key) { mInputBindKey(map, SDL_BINDING_CONTROLLER, button, key); };
  bind(nintendo ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH, GBA_KEY_A);
  bind(nintendo ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST, GBA_KEY_B);
  bind(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, GBA_KEY_L);
  bind(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, GBA_KEY_R);
  bind(SDL_GAMEPAD_BUTTON_START, GBA_KEY_START);
  bind(SDL_GAMEPAD_BUTTON_BACK, GBA_KEY_SELECT);
  bind(SDL_GAMEPAD_BUTTON_DPAD_UP, GBA_KEY_UP);
  bind(SDL_GAMEPAD_BUTTON_DPAD_DOWN, GBA_KEY_DOWN);
  bind(SDL_GAMEPAD_BUTTON_DPAD_LEFT, GBA_KEY_LEFT);
  bind(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, GBA_KEY_RIGHT);
  BindAxis(map, SDL_GAMEPAD_AXIS_LEFTX, 1, GBA_KEY_RIGHT);
  BindAxis(map, SDL_GAMEPAD_AXIS_LEFTX, -1, GBA_KEY_LEFT);
  BindAxis(map, SDL_GAMEPAD_AXIS_LEFTY, 1, GBA_KEY_DOWN);
  BindAxis(map, SDL_GAMEPAD_AXIS_LEFTY, -1, GBA_KEY_UP);
}

void DetectBegin()
{
  SDL_UpdateGamepads();
  SDL_Gamepad* pad = Pad();
  for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
    s_base_buttons[b] = pad && SDL_GetGamepadButton(pad, SDL_GamepadButton(b));
  for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a)
    s_base_axes[a] = pad ? SDL_GetGamepadAxis(pad, SDL_GamepadAxis(a)) : 0;
}

std::optional<Binding> DetectPoll()
{
  SDL_UpdateGamepads();
  SDL_Gamepad* pad = Pad();
  if (!pad)
    return std::nullopt;
  for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
  {
    const bool down = SDL_GetGamepadButton(pad, SDL_GamepadButton(b));
    if (down && !s_base_buttons[b])
    {
      Binding out{0, b, 0, {}};
      out.name = BindingName(out);
      return out;
    }
    if (!down)
      s_base_buttons[b] = false;
  }
  for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a)
  {
    const int v = SDL_GetGamepadAxis(pad, SDL_GamepadAxis(a));
    if (std::abs(v) > 0x5000 && std::abs(s_base_axes[a]) < 0x3000)
    {
      Binding out{1, a, v > 0 ? 1 : -1, {}};
      out.name = BindingName(out);
      return out;
    }
    if (std::abs(v) < 0x3000)
      s_base_axes[a] = 0;
  }
  return std::nullopt;
}

void Save()
{
  if (s_input)
    s_input->saveConfiguration(SDL_BINDING_CONTROLLER);
}
}  // namespace ManetteRemap
