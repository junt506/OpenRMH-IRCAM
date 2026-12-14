<!-- SPDX-License-Identifier: MIT -->
# About, user guide, splash and driver notice — design

Date: 2026-12-14. The owner asked for development to continue and for every feature of the original to be kept. These
are the original's remaining "information" windows: WelcomeScreen (About), the user guide, the splash screen and the
pop-up shown before Connect.

## What the original does

- **AboutMenuButton** docks the WelcomeScreen ("About And General Information"): the author's picture, "Visit My
  Website: https://rmg-engineering.com/", "Any Questions Or Suggestions?", "Visit My Discord Server:" and the link
  https://discord.gg/3zq3zXFA8B (linkLabel1, Arial 20 bold, opens the browser).
- **UserGuideButton** opens `IRCAMSoftwareManual.pdf` from the program folder in the default PDF viewer (the
  UserGuideViewerGUI form is a shell around that). Missing: "Error: The User Manual (IRCAMSoftwareManual.pdf In The
  Program Folder) Could Not Be Opened - The File Is Missing Or No PDF Viewer Is Installed." then "The User Manual Is
  Also Available At: https://github.com/Cyclotronic/OpenRMH-IRCAM/tree/main/docs/manual".
- **SplashScreen:** the author's picture (1400x800), borderless and centred, for 3000 ms at start.
- **PopUpDialog** ("Information", OK, "Dont Show This Message Again"): shown by ConnectButton_Click while not
  dismissed, with the TOPDON/P2 TCView driver notice; the flag is the session file's index 76.

## Decided

- `HelpController` (app, UI-neutral): `openUserGuide(folder)`, `openLink(url)`, the notice text, the persisted
  `help/driverNoticeDismissed`, `driverNoticeDue` (Windows only: the TCView drivers do not exist on Linux).
- Rail → **ABOUT** screen with the splash picture, the links and USER GUIDE. The manual is `docs/manual/manual.md`,
  built by `scripts/build-manual.py` to `build/manual/IRCAMSoftwareManual.pdf`; the build copies it beside
  `ircam-viewfinder` when it exists (packaging ships it in Phase 8). Without it the original's two lines are written
  and shown on the About screen too (final review: the status lines are not visible there).
- The splash picture is extracted unchanged from `src/SplashScreen.resx` (`app/resources/splash.png`).
- The splash is an overlay inside the main window (final review: Wayland ignores a separate window's position and
  could stack it behind), shown when `main()` asks for it, for 3 s of wall-clock time after the window shows.
- The driver notice is a dialog on the Settings screen; OK continues the connect (it has no cancel, as the original).
- The Windows session file's "don't show" is imported with the rest (ADR-032).

## Approaches

1. **External PDF viewer (chosen):** as the original; no PDF library to ship.
2. Qt PDF viewer in-app: one more Qt module, and the manual is not shipped anyway.
