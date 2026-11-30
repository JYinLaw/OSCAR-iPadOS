# OSCAR for iPadOS: build on a Mac and sideload with Sideloadly

This is an unofficial port of OSCAR 2.1.1 to iPadOS. It is the normal OSCAR app, built
with Qt for iOS, with the changes listed under "What is different on iPad" below. It is
not from the OSCAR team and is not on the App Store.

Apple only allows iOS apps to be compiled on a Mac with Xcode, so the build happens on
your Mac. One script does all of it: it checks Xcode, installs Qt for iOS (no Qt account
needed), builds the app, and leaves an `.ipa` on your Desktop for Sideloadly.

## 1. What to install on the Mac (one time)

Tested target: a 2019 Intel MacBook Pro.

| What | Version | Where |
| --- | --- | --- |
| macOS | Sequoia 15.6 or later (Tahoe 26 also fine) | Apple menu > System Settings > General > Software Update |
| Xcode | **26.3** (newest that runs on Sequoia; on Tahoe 26.2+ any 26.x works). Do not use Xcode 27: it does not install on Intel Macs. | Mac App Store, or developer.apple.com/download/all (free Apple ID) |
| iOS platform for Xcode | the one that matches Xcode (iOS 26.2 SDK for Xcode 26.3) | Xcode > Settings > Components > iOS > Get, or `xcodebuild -downloadPlatform iOS` |
| Qt for iOS | **6.10.3** plus the matching macOS Qt (host tools) | installed automatically by the script with `aqtinstall` into `~/Qt-oscar` (about 3 GB). Or use the Qt Online Installer, see below. |
| Sideloadly | latest | https://sideloadly.io |

Free disk space needed: about 15 GB for Xcode and its iOS platform, 3 GB for Qt and
1-2 GB for the build.

After installing Xcode, open it once (accept the licence and let it install its
components), then in Terminal:

```sh
sudo xcode-select -s /Applications/Xcode.app/Contents/Developer
xcodebuild -version        # should print Xcode 26.x
```

You do not need an Apple Developer Program membership, a signing certificate or a
provisioning profile: the app is built unsigned and Sideloadly signs it with your Apple ID.

### Optional: Qt from the Qt Online Installer instead of aqtinstall

If you prefer Qt's own installer (needs a free Qt account): run it, choose
Qt > Qt 6.10.3 > **iOS** and **macOS**, install into `~/Qt`. The script finds
`~/Qt/6.10.3/ios/bin/qmake` by itself. Any other location: `QT_IOS_QMAKE=/path/to/ios/bin/qmake ./build-ipados.sh`.

## 2. Build (one command)

Unzip `oscar-ipados-kit.zip` (for example into your Downloads folder), then in Terminal:

```sh
cd ~/Downloads/oscar-ipados-kit
./build-ipados.sh
```

### From this GitHub repository

If you cloned [JYinLaw/OSCAR-iPadOS](https://github.com/JYinLaw/OSCAR-iPadOS) or downloaded a Source code zip from a GitHub release (not a kit zip), the script is in `Building/iOS` inside that tree, not at the top of a kit folder:

```sh
# git clone
cd /path/to/OSCAR-iPadOS
git checkout main
cd Building/iOS
chmod +x build-ipados.sh
./build-ipados.sh

# or, after unzipping a release Source code zip:
cd ~/Downloads/OSCAR-iPadOS-2.1.1-ipados-classic/Building/iOS
chmod +x build-ipados.sh
./build-ipados.sh
```

The script detects that the tree already has the iPadOS changes and builds it directly, without downloading official OSCAR or applying a patch. This classic route has been confirmed to build on a Mac (macOS 15.6, Xcode 26.3, Qt 6.10.3). Release builds remap local paths out of the binary and warn if your username is still present; do not publish an `.ipa` if that warning appears.

The `v2.1.1-ipados-classic` tagged Source code zip was published before this path-stripping fix. Use the `main` branch (or copy `Building/iOS/build-ipados.sh` from it) to rebuild a shareable binary.

What it does, in order:

1. Checks that full Xcode and the iOS SDK are installed.
2. Clones OSCAR v2.1.1 from https://gitlab.com/Seeker4/OSCAR-code into
   `oscar-ipados-kit/OSCAR-code` and applies `oscar-ipados.patch` (the iPadOS changes).
   (If you run the script from `Building/iOS` inside an already patched tree, it uses that tree.)
3. Installs Qt 6.10.3 for iOS with aqtinstall into `~/Qt-oscar` if it is not there yet.
4. Runs qmake to generate `OSCAR.xcodeproj` in `OSCAR-code/build-ipados`.
5. Builds it with `xcodebuild` for arm64, Release, unsigned:
   ```sh
   xcodebuild -project OSCAR.xcodeproj -target OSCAR -configuration Release -sdk iphoneos \
     ARCHS=arm64 CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO CODE_SIGN_IDENTITY="" \
     ENABLE_USER_SCRIPT_SANDBOXING=NO build
   ```
6. Packs `OSCAR.app` into `Payload/` and zips it to `~/Desktop/OSCAR-2.1.1-iPadOS.ipa`.

The first run takes a while (Qt download plus 5-15 minutes of compiling on a 2019 MacBook
Pro). If the build fails, the full log is `OSCAR-code/build-ipados/xcodebuild.log`;
search it for `error:`.

### Doing it by hand (same steps as the script)

```sh
python3 -m venv ~/Qt-oscar/.venv && ~/Qt-oscar/.venv/bin/pip install aqtinstall
~/Qt-oscar/.venv/bin/aqt install-qt mac ios 6.10.3 ios --autodesktop -O ~/Qt-oscar

git clone --branch v2.1.1 https://gitlab.com/Seeker4/OSCAR-code.git
cd OSCAR-code && git checkout -b ipados-port && git am ../oscar-ipados.patch

mkdir build-ipados && cd build-ipados
~/Qt-oscar/6.10.3/ios/bin/qmake ../oscar/oscar.pro CONFIG+=release
xcodebuild -project OSCAR.xcodeproj -target OSCAR -configuration Release -sdk iphoneos \
  ARCHS=arm64 CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO CODE_SIGN_IDENTITY="" \
  ENABLE_USER_SCRIPT_SANDBOXING=NO SYMROOT="$PWD/xcbuild" build
mkdir -p Payload && cp -R xcbuild/Release-iphoneos/OSCAR.app Payload/
zip -qry ~/Desktop/OSCAR-2.1.1-iPadOS.ipa Payload
```

You can also open `build-ipados/OSCAR.xcodeproj` in Xcode, pick your Apple ID team under
Signing & Capabilities and press Run with the iPad plugged in. That installs it directly
(also valid for 7 days with a free Apple ID), and lets you see crash logs in Xcode.

### Rebuilding after a patch update

If you already built once and are given a new `oscar-ipados-kit.zip`, you do **not** need
to delete Qt or re-clone everything. On the Mac:

```sh
cd ~/Downloads
rm -rf oscar-ipados-kit
# unzip the new oscar-ipados-kit.zip here (keep your existing OSCAR-code if you like:
# you can instead copy just oscar-ipados.patch, build-ipados.sh and BUILD-MAC.md
# into the existing oscar-ipados-kit folder, overwriting those three files)
cd oscar-ipados-kit
bash build-ipados.sh
```

The script finds an existing `OSCAR-code` checkout, resets it to official v2.1.1, applies
the new patch, and rebuilds. Qt in `~/Qt-oscar` is reused. The new IPA lands on the
Desktop as before. Reinstall it with the **same Bundle ID** (or replace the guest app in
LiveContainer) so your data is kept.

## 3. Sideload with Sideloadly

1. Plug the iPad into the Mac with a USB-C cable, unlock it and tap **Trust**.
2. Open Sideloadly. Drag `OSCAR-2.1.1-iPadOS.ipa` onto it. Pick the iPad and enter
   your Apple ID.
3. Click **Advanced options** and set **Bundle ID** to a fixed value of your own, for
   example `org.oscar-team.oscar`. **Use the same Bundle ID every time.** The iPad keeps
   OSCAR's data per Bundle ID: a different one installs a second, empty OSCAR.
4. Click **Start** and enter the Apple ID password / 2FA code when asked.
5. On the iPad, the first time only:
   - Settings > General > VPN & Device Management > your Apple ID > **Trust**.
   - Settings > Privacy & Security > **Developer Mode** > On (the iPad restarts).
6. Open OSCAR.

Free Apple ID limits: the app stops opening after **7 days**. Re-run Sideloadly with the
same IPA and the same Bundle ID to refresh it; your data stays. (Sideloadly's
auto-refresh can do this over Wi-Fi when the Mac and iPad are on the same network.) A free
Apple ID can also have only 3 sideloaded apps active on a device at a time.

## 4. Using OSCAR on the iPad

**First launch:** OSCAR asks for a language, then shows the profile screen. Its data
folder is created automatically: in the Files app it is **On My iPad > OSCAR > OSCAR_Data**.
Create a profile as on the Mac.

**If OSCAR is running inside LiveContainer:** long-press the OSCAR card in LiveContainer,
tap Settings, and turn on **Fix File Picker** (under Fixes). Leave **Fix File Picker
(legacy)** off: the legacy option is for single files and can fail or crash when you
pick a folder, which is what the SD card import does. Then fully close LiveContainer
from the app switcher and reopen OSCAR. Without this, Open in the file picker can do
nothing at all.

**Importing from the CPAP SD card** (needs a USB-C SD card reader):

1. Put the CPAP's SD card in the reader and plug it into the iPad.
2. In OSCAR use the CPAP import button on the Welcome page, or Data > Import CPAP Card
   Data. The iPadOS file picker opens after a short reminder. (If OSCAR finds a card
   folder you copied in with the Files app, it offers that first; tap **Specify** to
   use the picker instead.)
3. In the picker, go back until you see the card itself under Locations (often
   **NO NAME** or **Untitled**). Tap the card **once to highlight it** — do not open
   it — then tap **Open**. The folder you want is the one that contains `DATALOG` and
   `STR.edf` (ResMed), not a folder inside it. If you have already gone inside the card
   and Open does nothing, that is expected: tap the back arrow, highlight the card, and
   tap Open again.
4. OSCAR copies the card into **On My iPad > OSCAR > SD Card Imports** (later imports
   only copy new or changed files) and imports from that copy.

Alternative without the picker: in the Files app copy the whole card (the folder that
contains `DATALOG` and `STR.edf`) into any of:

- **On My iPad > OSCAR > SD Card Imports**
- **On My iPad > OSCAR > OSCAR_Data > SD Card Imports**
- **On My iPad > OSCAR** (any folder name)

Then use Import in OSCAR; it will find a folder that looks like a card automatically.

**Bringing your existing OSCAR history from the Mac:** OSCAR 2 keeps everything in its data
folder (`~/Documents/OSCAR_Data` on the Mac, with `oscar.db` inside). Quit OSCAR on the iPad
(swipe it away), then copy the *contents* of the Mac's data folder into
On My iPad > OSCAR > OSCAR_Data, replacing what is there (AirDrop it to the iPad as a zip,
or put it in iCloud Drive, then move it in the Files app). Reopen OSCAR.

**Touch:**
- Tap a graph to zoom in, long-press it to zoom out (like right click), pinch to zoom.
- Drag across a graph to select a time range; drag the left title area to reorder graphs.
- Long-press a graph's title / Y axis for its menu (pin, hide, popout...). Long press
  works as right click everywhere else too.
- Lists and text panes scroll with a finger.
- A Bluetooth or Magic Keyboard / trackpad works like on the Mac (right click included).

**Exports, reports, backups:** they are saved inside OSCAR's folder; get them out through
the Files app (On My iPad > OSCAR). CSV export opens the share sheet (Numbers, Excel,
AirDrop, Save to Files).

**Compare tab:** next to Statistics. This is not medical advice.

1. Open the **Compare** tab.
2. Pick a preset (last 7/14/30/90 nights vs the ones before, this month vs last month,
   a year earlier, or before vs after the latest settings change), or set your own A and B
   From/To dates. The two periods can be any length.
3. Use the ⇄ button to swap A and B if you need to, then tap **Compare**.
4. Read the period cards and headline tiles: green means better, red worse, grey little
   or no change, blue changed (for example pressure).
5. The **All measures** table shows A vs B: per-night hours-weighted average, median,
   change and a small trend line. Tap a row (or pick a measure) for the night-by-night
   chart; touch a bar for that night's date and value; dots mark missing nights.
6. Check any warnings or notes. Export as PDF, HTML or CSV; the file is saved to
   **On My iPad > OSCAR > Reports** and offered in the share sheet. **File > Print**
   on this tab also makes a PDF.

Tip: choose fair periods when you can, such as the nights before a settings change
versus the nights after it. Unequal lengths are allowed; the table uses per-night
averages, not totals.

**Restart prompts:** a few settings (language, compress database, switching database)
need OSCAR to restart. iPadOS does not let apps relaunch themselves, so OSCAR closes and
you tap its icon again.

## 5. What is different on iPad (the patch)

- New `oscar/mobile/` helpers (compiled only with `OSCAR_MOBILE`, i.e. on iOS):
  - fixed data folder `Documents/OSCAR_Data`, re-located on every launch because the
    sandbox path changes on each Sideloadly reinstall; no data-folder or 1.x-migration
    prompts at startup;
  - SD card import through `UIDocumentPickerViewController` (folder mode, security-scoped
    access, NSFileCoordinator copy into `Documents/SD Card Imports`, skipping unchanged
    files and hidden system folders); card auto-detection scans Documents, Documents/SD
    Card Imports and Documents/OSCAR_Data/SD Card Imports for folders that look like a
    card (DATALOG, STR.edf, Identification.json);
  - share sheet for CSV exports; file picker for oximetry files;
  - "please reopen OSCAR" instead of self-restart (`QProcess` does not exist on iOS);
  - touch pass: finger-sized scroll bars, menu rows, check boxes and buttons, kinetic
    scrolling in lists and text panes, long press = right click (incl. graph menus).
- Graphs use OSCAR's existing non-OpenGL renderer (`NoGL`, QPainter on QWidget).
- A **Compare** tab (`oscar/comparetab.*`, `oscar/periodreport.*`) for comparing two date
  ranges of any length: hours-weighted per-night means and medians, colour-coded changes,
  trend lines, a night-by-night chart, rule-based notes and PDF / HTML / CSV export. It only
  reads existing day summaries.
- `QtSerialPort` does not exist on iOS: a small stub keeps the oximeter code compiling.
- Botan (used to decrypt Philips DreamStation 2 data) gets an iOS configuration header.
- Qt file dialogs are Qt's own (not native) and browse OSCAR's own folder.
- Update checks are off (they download desktop installers). Two upstream compile errors
  in OSCAR's `NO_CHECKUPDATES` build option are fixed along the way.
- iOS bundle: `Building/iOS/Info.plist` (Files app sharing, landscape, full screen),
  app icon asset catalogue, translations and help HTML copied into the bundle.

A desktop build with `qmake CONFIG+=oscar_mobile_sim` compiles the same mobile code paths
on Linux/macOS (without the UIKit parts), which is how the patch was compile-tested.

## 6. Known limitations

- Running inside LiveContainer needs **Fix File Picker** turned on for OSCAR (see above).
  The legacy file-picker fix should stay off.
- It is the desktop interface, scaled for touch, not a redesigned tablet app. It is best
  in landscape on an 11" or 13" iPad; small controls (date pickers, splitters, the
  graph "pin" icons) can be fiddly by finger. A keyboard/trackpad helps.
- No live oximeter download over USB serial (CMS50 etc.). Importing oximeter **files**
  works. Viatom/Wellue Bluetooth download is not part of OSCAR 2.1.1.
- Printing (AirPrint) has not been tried; saving reports as PDF/PNG and sharing them from
  the Files app is the expected route.
- Tooltips that need mouse hover only show with a trackpad.
- Split View / Stage Manager windowing is off (full screen only).
- Free Apple ID: re-sign every 7 days; deleting the app deletes its data (back up
  On My iPad > OSCAR > OSCAR_Data to iCloud Drive now and then, or use File > Backup).
