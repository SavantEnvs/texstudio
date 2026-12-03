// Shared setup for the TeXstudio harnesses: one headless QApplication (Qt "offscreen" platform),
// created once and kept for the whole process. It holds no per-input state.
#pragma once
#include <QApplication>
#include <QByteArray>
#include <QString>
#include <QTemporaryFile>
#include <QDir>
#include <cstdlib>

static QApplication *txsFuzzApp()
{
	static QApplication *app = nullptr;
	if (!app) {
		setenv("QT_QPA_PLATFORM", "offscreen", 0);
		static int argc = 1;
		static char arg0[] = "texstudio-fuzz";
		static char *argv[] = {arg0, nullptr};
		app = new QApplication(argc, argv);
	}
	return app;
}

// The app-wide ConfigManager (ConfigManagerInterface::getInstance()) with its built-in defaults,
// as the app has before any document is opened; the structure parser reads options from it.
// Created once, never written by the harnesses.
#include "configmanager.h"
static void txsFuzzConfig()
{
	static ConfigManager *cfg = nullptr;
	if (!cfg) {
		cfg = new ConfigManager();
		// readSettings() would apply the registered defaults but needs the main window's managers;
		// set the one option the structure parser reads to its registered default (true).
		cfg->completeUserConstructs = true;
	}
}

// Writes the input to a fresh file in $TMPDIR (default /tmp) with the given suffix, so the
// project's own file-loading entry point reads it. The caller owns the QTemporaryFile.
static QTemporaryFile *txsWriteTemp(const uint8_t *data, size_t size, const char *suffix)
{
	QTemporaryFile *f = new QTemporaryFile(QDir::tempPath() + "/txsfuzz-XXXXXX" + suffix);
	if (!f->open()) { delete f; return nullptr; }
	f->write(reinterpret_cast<const char *>(data), qint64(size));
	f->flush();
	f->close();
	return f;
}
