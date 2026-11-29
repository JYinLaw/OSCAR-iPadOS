# Changes in the unofficial OSCAR for iPadOS port

This branch (`classic-ui`, tag `v2.1.1-ipados-classic`) is based on official OSCAR 2.1.1 (`v2.1.1`, commit `4f146246`). It is a modified version of that release, dated November 2026. See [NOTICE-ipados.md](NOTICE-ipados.md).

The native iPadOS-style UI is not on this branch; it is on `main` (`v2.1.1-ipados-native`).

## Added

- `oscar/mobile/` helpers, compiled only when `OSCAR_MOBILE` is defined (iOS builds, or a desktop build with `CONFIG+=oscar_mobile_sim`):
  - Fixed data folder at `Documents/OSCAR_Data`, recomputed on every launch because the sandbox path changes when the app is re-signed or reinstalled
  - SD-card import through `UIDocumentPickerViewController` (folder mode, security-scoped access, copy via `NSFileCoordinator` into `Documents/SD Card Imports`, skipping unchanged files)
  - Auto-detection of card-like folders in Documents, `Documents/SD Card Imports` and `Documents/OSCAR_Data/SD Card Imports` (including walking up from `DATALOG` / `SETTINGS` to the card root)
  - A fix so the document picker's **Open** button confirms the highlighted folder, and so the picker delegate is retained across Qt's nested event loop (previously Open could do nothing)
  - Share sheet for CSV exports; file picker for oximetry files
  - “Please reopen OSCAR” instead of a self-restart (`QProcess` is not available on iOS)
  - Touch pass: larger scroll bars, menu rows, check boxes and buttons; kinetic scrolling; long-press treated as right-click
- `oscar/mobile/serialport_stub/`: a small QtSerialPort stub so oximeter code still compiles (there are no serial ports on iOS)
- `oscar/SleepLib/thirdparty/botan_ios.h`: Botan configuration header for iOS (used to decrypt Philips DreamStation 2 data)
- `Building/iOS/`: `Info.plist`, app icon asset catalogue, `build-ipados.sh` and `BUILD-MAC.md`

## Changed

- Graphs on iOS use OSCAR's existing non-OpenGL renderer (`NoGL`, QPainter on QWidget)
- Qt file dialogs use Qt's own dialogs (not the native ones) and browse the app's own folder
- Update checks are disabled (`NO_CHECKUPDATES`); they would download desktop installers. Two upstream compile errors in that build option are fixed in `checkupdates.cpp` and `profileimporter.cpp`
- `oscar/oscar.pro`: iOS scope (bundle data, Info.plist, asset catalogue, frameworks, the qsqlite plugin, host `lrelease`, Botan compiled as ordinary sources)
- Minor wiring in `main.cpp`, `mainwindow.cpp`, graph view, profiles, common paths, translation, oximeter import and report export so the mobile helpers can run

## Not changed

- CPAP/oximeter loaders, scoring, statistics, reports and other OSCAR 2.1.1 analysis features
- The upstream licence file (`COPYING`) and existing copyright headers
