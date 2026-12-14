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
  Program Folder) Could Not Be Opened - The File Is Missing Or No PDF Viewer Is Installed."
- **SplashScreen:** the author's picture (1400x800), borderless and centred, for 3000 ms at start.
- **PopUpDialog** ("Information", OK, "Dont Show This Message Again"): shown by ConnectButton_Click while not
  dismissed, with the TOPDON/P2 TCView driver notice; the flag is the session file's index 76.

## Decided

- `HelpController` (app, UI-neutral): `openUserGuide(folder)`, `openLink(url)`, the notice text, the persisted
  `help/driverNoticeDismissed`, `driverNoticeDue` (Windows only: the TCView drivers do not exist on Linux).
- Rail → **ABOUT** screen with the splash picture, the links and USER GUIDE. The manual is not in the repository (the
  original's file share); without it the error line is written, as the original.
- The splash picture is extracted unchanged from `src/SplashScreen.resx` (`app/resources/splash.png`).
- The splash window opens from `main()` only (not in tests), 3 s, over the main window.
- The driver notice is a dialog on the Settings screen; OK continues the connect.
- The Windows session file's "don't show" is imported with the rest (ADR-032).

## Approaches

1. **External PDF viewer (chosen):** as the original; no PDF library to ship.
2. Qt PDF viewer in-app: one more Qt module, and the manual is not shipped anyway.
