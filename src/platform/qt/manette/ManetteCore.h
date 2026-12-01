/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// The few things the controller mode asks of the running game, over mGBA's CoreController.
#pragma once

#include <filesystem>
#include <memory>

#include <QImage>
#include <QString>

namespace QGBA {
class ConfigController;
class CoreController;
}

namespace ManetteCore {
// Set by the main window when a game is loaded / unloaded
void SetController(std::shared_ptr<QGBA::CoreController> controller);
QGBA::CoreController* Controller();
void SetConfig(QGBA::ConfigController* config);
QGBA::ConfigController* Config();
// The game showed its first frames
void SetStarted(bool started);
}

bool CoreIsEmulationRunning();
bool CoreIsEmulationPaused();
bool CorePauseEmulation();
bool CoreResumeEmulation();
bool CoreResetEmulation();

// Save states: a file of the controller mode, or the numbered slots of mGBA
bool CoreSaveState(const std::filesystem::path& file);
bool CoreLoadSaveState(const std::filesystem::path& file);
bool CoreSetSaveStateSlot(int slot);
bool CoreSaveState();
bool CoreLoadSaveState();
bool CoreGetSaveStatePath(int slot, std::filesystem::path& path);

// What the game shows right now
QImage CoreGetFrame();

std::filesystem::path CoreGetUserDataDirectory();
std::filesystem::path CoreGetScreenshotDirectory();
