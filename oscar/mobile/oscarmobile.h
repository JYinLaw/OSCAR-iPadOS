/* OSCAR for iPadOS / mobile platform helpers
 *
 * Copyright (c) 2026 The OSCAR Team
 *
 * This file is subject to the terms and conditions of the GNU General Public
 * License. See the file COPYING in the main directory of the source code
 * for more details. */

#ifndef OSCARMOBILE_H
#define OSCARMOBILE_H

// Everything here is only compiled when OSCAR_MOBILE is defined (iOS builds, or a
// desktop build made with CONFIG+=oscar_mobile_sim to exercise the same code paths).

#include <QString>
#include <QStringList>

class QWidget;
class QApplication;

namespace OscarMobile {

//! The app sandbox's Documents folder. It is shown in the Files app as
//! "On My iPad > OSCAR" (UIFileSharingEnabled + LSSupportsOpeningDocumentsInPlace).
QString documentsPath();

//! Fixed OSCAR data folder: <Documents>/OSCAR_Data. Computed on every launch because the
//! sandbox path changes when the app is reinstalled or re-signed by Sideloadly.
QString dataFolder();

//! Re-roots a data folder path recorded in settings under the current Documents folder;
//! falls back to dataFolder().
QString resolveDataFolder(const QString &recorded);

//! Where SD card folders picked with the document picker are copied: <Documents>/SD Card Imports
QString importsFolder();

//! True if path looks like the root of a CPAP data card (DATALOG, STR.edf, Identification.json).
bool looksLikeCpapCard(const QString &path);

//! Folders that may hold CPAP card data: card-like folders in Documents, in
//! Documents/SD Card Imports, and in Documents/OSCAR_Data/SD Card Imports (any
//! subfolder, or the folder itself). Used in place of mounted-volume detection.
QStringList candidateCardFolders();

//! Lets the user pick a folder (e.g. the root of an SD card in a USB-C reader) with the
//! system document picker, copies it into importsFolder() and returns the local copy's
//! path, or an empty string if cancelled or failed. On non-iOS simulation builds this
//! is a plain QFileDialog.
QString pickCardFolder(QWidget *parent, const QString &title);

//! Lets the user pick one file (e.g. an oximetry or journal file) and returns a local
//! readable copy, or an empty string.
QString pickFile(QWidget *parent, const QString &title, const QString &filter);

//! iOS apps cannot relaunch themselves. Tells the user to reopen OSCAR and quits.
void restartApp(QWidget *parent);

//! Opens a file the app produced. On iOS this shows the share sheet so the user can
//! save it to Files, AirDrop it, or open it in Numbers/Excel.
void shareFile(QWidget *parent, const QString &path);

//! Touch friendly defaults: larger scroll bars and menu rows, kinetic scrolling on
//! lists and text views, and long-press acting as a right click (context menus).
void applyTouchDefaults(QApplication &app);
void enableKineticScrolling(QWidget *root);

} // namespace OscarMobile

#endif // OSCARMOBILE_H
