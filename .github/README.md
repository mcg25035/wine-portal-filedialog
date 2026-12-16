# Native file dialogs for Wine 9.0, using the XDG Desktop Portal

Makes Windows programs running in Wine use your desktop's own file dialog (KDE, GNOME, ...) instead of
Wine's builtin one. It talks to `org.freedesktop.portal.FileChooser`, so it isn't tied to one desktop.
Written for FL Studio 2025, but not specific to it.

This is Wine 9.0 plus changes to `dlls/comdlg32` only, so you can replace that single module in an
existing Wine 9.0 and keep everything else as it is.

**[See the changes](https://github.com/mcg25035/wine-portal-filedialog/compare/wine-9.0...portal-9.0)** · Issues and pull requests are welcome.

## Status

| | |
|---|---|
| Used daily with | FL Studio 2025, soda-9.0-1 (Bottles runner), KDE Plasma 5.27, X11 |
| Automated tests | Ubuntu 24.04's Wine 9.0, with a fake portal |
| Not tested | GNOME and other desktops, Wayland, running inside the Bottles Flatpak |

Only for Wine 9.0 based versions. Don't copy the files into a different version.

## Install

Work on a **copy** of your Wine or runner. Download the files from the [latest release](https://github.com/mcg25035/wine-portal-filedialog/releases/latest),
or build them as described below, then copy:

- `comdlg32.dll` to `lib/wine/x86_64-windows/` (replace)
- `comdlg32.so` to `lib/wine/x86_64-unix/` (new file)

By default (`auto`) the portal is only used if it supports everything the program asks for. Programs that
add custom controls or listen to events, such as FL Studio, need `always`:

```sh
# all programs in the prefix
wine64 reg add 'HKCU\Software\Wine\X11 Driver' /v FileDialogPortal /d always /f
# or a single program
wine64 reg add 'HKCU\Software\Wine\AppDefaults\FL64.exe\X11 Driver' /v FileDialogPortal /d always /f
# or just once
WINE_FORCE_PORTAL=1 wine64 program.exe
```

Use `never` to turn it off. If the portal isn't available, Wine's dialog is shown.

## Build

Needs `gcc-mingw-w64-x86-64 flex bison libdbus-1-dev` on Debian/Ubuntu.

```sh
mkdir build && cd build
../configure --enable-win64 --disable-tests --without-x --without-freetype
make -j"$(nproc)" dlls/comdlg32/x86_64-windows/comdlg32.dll dlls/comdlg32/comdlg32.so
```

Run the tests with `.github/portal-test/run.sh /path/to/wine64`. They don't open windows or touch your
prefixes. For problems, attach a log made with `WINEDEBUG=+commdlg` (it contains file names).

## Limitations

- 64-bit programs only.
- With `always`, Wine's dialog still runs, hidden, and only the part that chooses the file is replaced by the
  portal. If the program added controls of its own (e.g. FL Studio's Favorites menu, templates of old style
  dialogs), a small dialog follows the portal with the choice, those controls and a button to choose again.
- The portal can't ask the program about each file, so old style dialogs that hide files with
  `CDN_INCLUDEITEM` show all files.
- KDE Plasma 5.27 ignores the start folder when opening files (fixed in Plasma 6), it opens the folder used last.
- Old style dialogs without `OFN_EXPLORER` and `SHBrowseForFolder` (part of shell32) keep using Wine's dialogs.

## Origin

Based on Wine merge request [!10060](https://gitlab.winehq.org/wine/wine/-/merge_requests/10060) by
Alexander Wilms, which was closed without being merged. This is an unofficial fork, please don't report problems with it to WineHQ.

Licensed under the LGPL 2.1 or later, like Wine itself. See [LICENSE](../LICENSE).
