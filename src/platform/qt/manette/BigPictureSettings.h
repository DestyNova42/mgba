/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// Settings of mGBA (and of the controller mode itself) as a controller-navigable list.

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <QColor>
#include <QString>
#include <QStringList>

#include "Manette.hpp"

struct BigPictureSettingItem
{
  enum class Kind
  {
    Toggle,
    Choice,
    Action,
  };

  QString label;
  QString help;
  Kind kind = Kind::Choice;
  std::function<QString()> value;   // Choice: current value, shown between arrows
  std::function<bool()> is_on;      // Toggle: current state
  std::function<void(int)> change;  // Left/Right (-1/+1). Toggles flip.
  std::function<void()> activate;   // A button (actions; toggles flip; choices step forward)
  std::function<void()> clear;      // X button (optional), e.g. unmap a control
  // Optional swatches drawn next to the value (Game Boy palettes)
  std::function<std::vector<QColor>()> colors;
};

struct BigPictureSettingCategory
{
  QString name;
  std::vector<BigPictureSettingItem> items;
};

// What the settings need from the controller-mode window.
struct BigPictureSettingsHost
{
  std::function<void(const QString&)> notify;  // short message on screen
  std::function<void()> open_classic;
  std::function<void()> interface_changed;  // a controller-mode preference changed
  std::function<void()> device_diagnostic;
  std::function<void()> test_controller;
  std::function<void()> refresh_library;
  std::function<void()> choose_rom_directory;
  std::function<void(int)> remap;  // button mapping of a player (0-3)
  std::function<bool()> in_game;
  std::function<void()> apply_config;           // an mGBA option changed: apply it now
  std::function<void(const QString&)> set_shader;  // empty: no shader
  std::function<void()> quit;
};

// Controller-mode preferences (Manette.ini).
namespace BigPicturePrefs
{
enum class View
{
  Covers,
  List,
};
enum class Effect
{
  Halo,
  Particles,
  Cubes,
  Waves,
  None,
  Cube3D,
};
// Night, then the colours of the Game Boy Advance models
enum class Theme
{
  Night,
  Indigo,
  Glacier,
  Fuchsia,
  Orange,
  Black,
  Platinum,
  Spice,
  Gold,
  GameColor,
};
enum class IntroStyle
{
  Console,
  Minimal,
};
enum class Transition
{
  Fade,
  Slide,
  Zoom,
  None,
};
// Button icons
enum class Glyphs
{
  Auto,
  Xbox,
  PlayStation,
  Nintendo,
};

View GetView();
Effect GetEffect();
Theme GetTheme();
IntroStyle GetIntroStyle();
bool CheckUpdatesOnStart();
Transition GetTransition();
bool IntroEnabled();
bool MusicEnabled();
int MusicVolume();  // 0-100
int SfxVolume();    // 0-100
bool SwapMenuButtons();
int MenuButton();   // 0 auto, 1 Guide, 2 Select, 3 L3+R3, 4 START+SELECT
bool ResumeEnabled();
bool StartInControllerMode();
Glyphs GetGlyphs();
bool Cartridge3D();
// Classic box art instead of the cartridges
bool ShowBoxArt();
QStringList RomDirectories();
void SetRomDirectories(const QStringList& dirs);
bool RecursiveScan();
}  // namespace BigPicturePrefs

std::vector<BigPictureSettingCategory> BuildBigPictureSettings(const BigPictureSettingsHost& host);

// Short list for the pause menu.
std::vector<BigPictureSettingCategory> BuildBigPictureQuickSettings(const BigPictureSettingsHost& host);

// Writes changed settings to disk.
void SaveBigPictureSettings();
