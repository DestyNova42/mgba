/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ManetteCore.h"

#include <QDir>
#include <QFileInfo>

#include "ConfigController.h"
#include "CoreController.h"

#include <mgba/core/core.h>
#include <mgba/core/thread.h>

using namespace QGBA;

namespace {
std::shared_ptr<CoreController> s_controller;
ConfigController* s_config = nullptr;
bool s_started = false;
int s_slot = 1;
// mGBA pauses at the end of the current frame: the menus count the request at once
bool s_pause_wanted = false;
}

namespace ManetteCore {
void SetController(std::shared_ptr<CoreController> controller) {
	s_controller = std::move(controller);
	s_pause_wanted = false;
	if (!s_controller) {
		s_started = false;
	}
}

CoreController* Controller() {
	return s_controller.get();
}

void SetConfig(ConfigController* config) {
	s_config = config;
}

ConfigController* Config() {
	return s_config;
}

void SetStarted(bool started) {
	s_started = started;
}
}

bool CoreIsEmulationRunning() {
	return s_controller && s_started && !s_pause_wanted && !s_controller->isPaused();
}

bool CoreIsEmulationPaused() {
	return s_controller && s_started && (s_pause_wanted || s_controller->isPaused());
}

bool CorePauseEmulation() {
	if (!s_controller) {
		return false;
	}
	s_pause_wanted = true;
	s_controller->setPaused(true);
	return true;
}

bool CoreResumeEmulation() {
	if (!s_controller) {
		return false;
	}
	s_pause_wanted = false;
	s_controller->setPaused(false);
	return true;
}

bool CoreResetEmulation() {
	if (!s_controller) {
		return false;
	}
	s_controller->reset();
	return true;
}

bool CoreSaveState(const std::filesystem::path& file) {
	if (!s_controller) {
		return false;
	}
	QDir().mkpath(QFileInfo(QString::fromStdWString(file.wstring())).absolutePath());
	s_controller->saveState(QString::fromStdWString(file.wstring()));
	return true;
}

bool CoreLoadSaveState(const std::filesystem::path& file) {
	if (!s_controller || !QFileInfo::exists(QString::fromStdWString(file.wstring()))) {
		return false;
	}
	s_controller->loadState(QString::fromStdWString(file.wstring()));
	return true;
}

bool CoreSetSaveStateSlot(int slot) {
	s_slot = slot;
	return true;
}

bool CoreSaveState() {
	if (!s_controller) {
		return false;
	}
	s_controller->saveState(s_slot);
	return true;
}

bool CoreLoadSaveState() {
	if (!s_controller) {
		return false;
	}
	s_controller->loadState(s_slot);
	return true;
}

bool CoreGetSaveStatePath(int slot, std::filesystem::path& path) {
	if (!s_controller) {
		return false;
	}
	mCore* core = s_controller->thread()->core;
	if (!core) {
		return false;
	}
	// <states folder or the game's folder>/<game>.ss<slot>, as mGBA names them
	QString dir;
	if (s_config) {
		dir = s_config->getOption("savestatePath");
	}
	if (dir.isEmpty()) {
		// (path() is only the file name; the folder of the game is baseDirectory())
		dir = s_controller->baseDirectory();
		if (dir.isEmpty() || !QFileInfo(dir).isDir()) {
			dir = QFileInfo(s_controller->path()).absolutePath();
		}
	}
	const QString name = QString::fromUtf8(core->dirs.baseName) + QStringLiteral(".ss%1").arg(slot);
	path = std::filesystem::path(QDir(dir).filePath(name).toStdWString());
	return true;
}

QImage CoreGetFrame() {
	if (!s_controller) {
		return {};
	}
	return s_controller->getPixels();
}

std::filesystem::path CoreGetUserDataDirectory() {
	return std::filesystem::path(ConfigController::configDir().toStdWString());
}

std::filesystem::path CoreGetScreenshotDirectory() {
	QString dir;
	if (s_config) {
		dir = s_config->getOption("screenshotPath");
	}
	if (dir.isEmpty()) {
		dir = QDir(ConfigController::configDir()).filePath(QStringLiteral("screenshots"));
	}
	QDir().mkpath(dir);
	return std::filesystem::path(dir.toStdWString());
}
