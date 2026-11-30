# OSCAR for iPadOS (unofficial port)

> [!WARNING]
> These builds are experimental and not fully tested. They are offered only as an option for people to try. They may have bugs or show incorrect data, and should not be relied on for therapy decisions. The official [OSCAR](https://www.sleepfiles.com/OSCAR/) desktop app remains the reference.
>
> **Tested on:** so far this port has only been used on an M1 iPad Pro, with no obvious issues found. Other devices and iPadOS versions are untested.

**This is an unofficial port of [OSCAR](https://www.sleepfiles.com/OSCAR/) 2.1.1 to iPadOS.** It is not made, affiliated with, endorsed, or supported by the OSCAR team.

- Official OSCAR project and downloads: <https://www.sleepfiles.com/OSCAR/>
- Upstream source (the OSCAR 2.x repository this port is based on): <https://gitlab.com/Seeker4/OSCAR-code>

OSCAR is the Open Source CPAP Analysis Reporter: desktop software for reviewing data from CPAP and related machines used in the treatment of sleep apnea. This repository keeps the full upstream git history and adds the iPadOS port on top of the official `v2.1.1` release (commit `4f146246`).

This repository is the **classic iPadOS port**: the familiar OSCAR desktop interface, with touch-sized controls and a working SD-card document picker. Every OSCAR 2.1.1 feature is still available. This branch also adds a **Compare** tab, next to Statistics, for comparing two periods of therapy data. See [How to use Compare](#how-to-use-compare).

## Modification notice (GNU GPL v3 §5)

This work is a modified version of OSCAR 2.1.1. It was modified in November 2026 to add this unofficial iPadOS port.

The original, unmodified source is [OSCAR-code](https://gitlab.com/Seeker4/OSCAR-code) at tag `v2.1.1`. A list of the port's changes is in [CHANGES-ipados.md](CHANGES-ipados.md). This notice is also in [NOTICE-ipados.md](NOTICE-ipados.md).

iPadOS-specific source lives mainly in `oscar/mobile/` and `Building/iOS/`. Those added files are marked as part of this port. Copyright headers in existing upstream files have been left unchanged. The original project README is in [README-upstream.md](README-upstream.md).

## Medical disclaimer

Please read carefully. This is the same warning given in OSCAR's official About screen (`Htmldocs/about.html`).

OSCAR is **NOT** a substitute for competent medical guidance from your Doctor.

Due to the lack of documentation released by manufacturers regarding file formats, the accuracy of data displayed in OSCAR can not in any way be guaranteed.

All reports generated are for **PERSONAL USE ONLY** and are intended to be as accurate as possible.

OSCAR reports are based on data reported by the CPAP machine. Acceptance of this data for compliance or other purposes is subject to the approval discretion of the reviewing agency.

The use of this software is entirely at your own risk. The authors will not be held liable for anything related to the use or misuse of this software.

OSCAR is free (as in freedom) software, released under the GNU Public License v3, and comes with no warranty, and without ANY claims to fitness for any purpose.

This unofficial iPadOS port is likewise **not a medical device** and is **not for diagnosis or treatment**.

## Features (this branch)

This branch keeps OSCAR's classic desktop layout and adds what iPadOS needs to run it usefully:

- The full OSCAR 2.1.1 feature set (Daily, Overview, Statistics, Insights, reports, imports, and the rest)
- Larger, touch-friendly controls, kinetic scrolling in lists and text panes, and long-press for right-click (including graph menus)
- CPAP SD-card import through the iPadOS document picker, including a fix so **Open** confirms the highlighted card (not only a folder you have already entered), plus auto-detection of card folders you have already copied into the app's Documents folder
- Data stored in the app sandbox (`On My iPad > OSCAR > OSCAR_Data` in the Files app), so it can be backed up or copied in from a desktop OSCAR data folder
- Share sheet for CSV exports; file picker for oximetry files
- Graphs use OSCAR's existing non-OpenGL (`NoGL`) renderer
- A **Compare** tab (next to Statistics) that compares two date ranges of any length: last 7/14/30/90 nights vs the ones before, this month vs last month, a year earlier, before vs after the latest settings change, or custom ranges. It shows hours-weighted per-night means and medians for usage, compliance, AHI and each event index, flow limitation, leak, pressure, respiratory rate, tidal volume, minute ventilation and oximetry (when present), with colour-coded changes, small trend lines, a night-by-night chart and rule-based notes. It can be exported as PDF, HTML or CSV. Calculated on the device; not medical advice

It is the desktop interface, scaled for touch, not a redesigned tablet app. Landscape on an 11-inch or 13-inch iPad is the most comfortable layout; a keyboard or trackpad helps with small controls.

## Screenshots

This is a **screenshot from a Linux desktop test build** of the classic iPadOS port (`CONFIG+=oscar_mobile_sim`, 1366×1024), with an empty example profile and no therapy data. It shows the Welcome screen, not a capture from an iPad.

| | |
| --- | --- |
| Classic UI (desktop test screenshot) | ![Classic Welcome screen](docs/screenshots/classic-welcome-desktop.png) |
| Compare tab, light (desktop test build, **example data**) | ![Compare tab, light](docs/screenshots/classic-compare-light.png) |
| Compare tab, dark (desktop test build, **example data**) | ![Compare tab, dark](docs/screenshots/classic-compare-dark.png) |
| Compare tab, full page (desktop test build, **example data**) | ![Compare tab, full page](docs/screenshots/classic-compare-full-light.png) |

The Compare screenshots use made-up example figures (the yellow banner on the screen says so), not a real therapy record.

## How to use Compare

The Compare tab sits next to Statistics. It compares two date ranges of any length (they do not need to match) and shows hours-weighted per-night averages and medians for usage, compliance, AHI and each event index, flow limitation, leak, pressure, respiratory rate, tidal volume, minute ventilation and oximetry (when you have it). The figures are calculated on the device from data you have already imported. **This is not medical advice** and should not be used to make therapy decisions.

1. Open the **Compare** tab.
2. Pick a preset (last 7, 14, 30 or 90 nights versus the same number of nights before that; this month versus last month; the same dates a year earlier; or before versus after your latest settings change), or set your own **A** and **B** From and To dates. The two periods can be any length.
3. Use the **⇄** button if you want to swap A and B.
4. Tap **Compare**.
5. Read the period cards (night counts and coverage) and the headline tiles. Colour means: **green** better, **red** worse, **grey** little or no change, **blue** changed (for measures that are not simply better or worse, such as pressure).
6. Use the **All measures** table for the full list. Each row shows period A versus period B: the per-night hours-weighted average, the median, the change, and a small trend line.
7. Tap a table row, or pick a measure, to show the **night-by-night** chart. Touch a bar to see that night's date and value. Dots mark nights with no data.
8. Check any warnings (for example if one side has few nights) and the notes under the results.
9. Export as **PDF**, **HTML** or **CSV**. The file is saved to **On My iPad › OSCAR › Reports** and offered in the share sheet. **File › Print** on this tab also makes a PDF.

**Tip:** choose fair periods when you can, so the comparison is easier to read. A good example is the nights before a settings change versus the nights after it, or two stretches with a similar number of nights. Unequal lengths are allowed; the table uses per-night averages, not totals, so a longer period does not automatically look "higher".


## Licence

This port, like OSCAR itself, is released under the **GNU General Public License version 3**. See [COPYING](COPYING) for the full licence text. The upstream licence file and all existing copyright headers have been left unchanged.

If you redistribute this software (including an `.ipa`), you must also make the corresponding source available under GPL-3.0 and keep this modification notice.

Redistributors of derivatives of SleepyHead / OSCAR are also asked, in the original project README, to give due credit to SleepyHead and Mark Watkins (see [README-upstream.md](README-upstream.md)).

## Credits and contributors

- **OSCAR** is copyright (c) 2019–2026 The OSCAR Team.
- OSCAR is a derivative of **SleepyHead**, written by Mark Watkins (Jedimark), copyright (c) 2011–2018.
- The unofficial iPadOS port was made by **Grok Bot**, an AI assistant. This is not an official OSCAR release.

## Requirements and build

Apple only allows iOS / iPadOS apps to be compiled on a Mac with Xcode. This environment cannot produce the `.ipa`; you build it on a Mac.

| What | Version |
| --- | --- |
| macOS | Sequoia **15.6** or later (Tahoe 26 is fine) |
| Xcode | **26.3** (the newest that runs on Sequoia; on Tahoe 26.2+ any 26.x works). Do not use Xcode 27 on Intel Macs. |
| iOS platform / SDK | the one that matches Xcode (iOS 26.2 SDK for Xcode 26.3) |
| Qt for iOS | **6.10.3**, plus the matching macOS Qt host tools |

You do not need a paid Apple Developer Program membership, a signing certificate, or a provisioning profile. The script builds an unsigned app; you sign it when you sideload.

Full step-by-step instructions, including how to install Xcode and optional Qt paths, are in [Building/iOS/BUILD-MAC.md](Building/iOS/BUILD-MAC.md).

There are two ways to get the source onto a Mac.

**From a git clone:**

```sh
git clone https://github.com/JYinLaw/OSCAR-iPadOS.git
cd OSCAR-iPadOS
cd Building/iOS
chmod +x build-ipados.sh
./build-ipados.sh
```

**From a GitHub release Source code zip** (for example the zip named `OSCAR-iPadOS-2.1.1-ipados-classic-compare` under the [Compare release](https://github.com/JYinLaw/OSCAR-iPadOS/releases/tag/v2.1.1-ipados-classic-compare)): unzip it, then:

```sh
cd ~/Downloads/OSCAR-iPadOS-2.1.1-ipados-classic-compare/Building/iOS
chmod +x build-ipados.sh
./build-ipados.sh
```

Skip `git checkout` when you use the zip: that download is already this tree, including the Compare tab. Use the actual folder name if yours is different. The earlier [classic release](https://github.com/JYinLaw/OSCAR-iPadOS/releases/tag/v2.1.1-ipados-classic) is the same port without the Compare tab.

The script checks Xcode, installs Qt 6.10.3 for iOS with `aqtinstall` into `~/Qt-oscar` if needed (about 3 GB), builds for arm64 Release, and writes `~/Desktop/OSCAR-2.1.1-iPadOS.ipa`. The first run also needs around 15 GB free for Xcode and the iOS platform.

This classic route has been confirmed to build on a Mac (macOS 15.6, Xcode 26.3, Qt 6.10.3). The script remaps local paths such as your home directory out of the binary and strips debug symbols, then warns if your username is still present. Do not publish an `.ipa` if that warning appears.

If the build fails, the log is `build-ipados/xcodebuild.log` (next to the generated Xcode project, under the source tree). Search it for `error:`.

## How to sideload

Install the `.ipa` with [Sideloadly](https://sideloadly.io), [SideStore](https://sidestore.io), or [LiveContainer](https://github.com/LiveContainer/LiveContainer).

**Use the same Bundle ID every time** (for example `org.oscar-team.oscar`). OSCAR's data on the iPad is stored per Bundle ID. Changing it installs a second, empty copy of the app and the previous data will not appear.

For Sideloadly: plug the iPad in, drag the IPA onto Sideloadly, enter your Apple ID, set the Bundle ID under Advanced options, and start. On first install, trust the developer in Settings > General > VPN & Device Management, and turn on Developer Mode.

If you run OSCAR inside LiveContainer, turn on **Fix File Picker** for the app (leave the legacy file-picker fix off), then fully close LiveContainer and reopen OSCAR. Otherwise the SD-card picker may do nothing when you tap Open. In the picker, highlight the card itself (the folder that contains `DATALOG` and `STR.edf`) and tap **Open** — do not open the card and then tap Open from inside it.

With a free Apple ID the app stops opening after **7 days**. Re-sign it with the same IPA and the same Bundle ID; your data stays. Deleting the app deletes its data, so back up `On My iPad > OSCAR > OSCAR_Data` from time to time (or use File > Backup inside OSCAR).

## Known issues

These are the issues we know about today. Please treat this list as incomplete: the port is experimental and not fully tested.

- No live oximeter download over USB serial (CMS50 and similar). Importing oximeter **files** works. Viatom / Wellue Bluetooth download is not part of OSCAR 2.1.1.
- The app cannot restart itself. After some settings (language, compress database, switching database) it will ask you to quit and reopen OSCAR.
- Split View and Stage Manager multi-window are off (full screen only). Qt widget dialogs do not cope well with those size changes.
- With a free Apple ID, the sideloaded app stops opening after **7 days**. Re-sign it with the same IPA and the **same Bundle ID**; your data stays. Changing the Bundle ID installs a second, empty copy, and deleting the app deletes its data.
- If you run OSCAR inside LiveContainer, turn on **Fix File Picker** for the app and leave the legacy file-picker fix off, then fully close LiveContainer and reopen OSCAR. Otherwise the SD-card picker may do nothing when you tap Open.
- In the SD-card folder picker, highlight the card itself (the folder that contains `DATALOG` and `STR.edf`) and tap **Open**. Do not open the card and then tap Open from inside it.
- The iPadOS app can only be compiled on a Mac with Xcode. It is not built or tested in CI, and this environment cannot produce an `.ipa`.
- Printing (AirPrint) has not been tried. Saving reports as PDF or PNG and sharing them from the Files app is the expected route.
- Tooltips that need mouse hover only show with a trackpad.
- Update checks are off (they would download desktop installers).
- Landscape on an 11-inch or 13-inch iPad is the most comfortable layout. A keyboard or trackpad still helps for graph tooltips and some dense dialogs.
- This is the desktop interface, scaled for touch, not a redesigned tablet app. Small controls (date pickers, splitters, graph pin icons) can be fiddly by finger.

See [Building/iOS/BUILD-MAC.md](Building/iOS/BUILD-MAC.md) for import tips, LiveContainer notes, and how to bring an existing desktop OSCAR data folder across.
