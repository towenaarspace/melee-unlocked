<!-- Template for port/mac/launcher/ci-release.sh: {VERSION}, {BASE}, {COMMIT}, {SHA256}. -->
[Download Melee Unlocked Launcher {VERSION} for Apple Silicon](https://github.com/towenaarspace/melee-unlocked-macos-native/releases/download/mac-launcher-v{VERSION}/Melee-Unlocked-Launcher-macos-arm64-{VERSION}.zip)

**Based on the official [Melee Unlocked {BASE}](https://github.com/hero88go/melee-unlocked/releases/tag/v{BASE}) release.** A version with a fourth number (for example 1.0.89.2) is a Mac-only fix build on top of that release; the game itself is the same.

The official Melee Unlocked launcher, running natively on Apple Silicon Macs. It's the same launcher as Windows and Linux, built from the Linux version (Qt 6). It has the lobby, Play unranked / ranked / 2v2, public and friends rooms, Spectate, Replays, Mods, chat and the friends list.

If your previous Mac launcher crashes at startup, quit it and replace the launcher app in Applications with the copy in this ZIP. Keep your game and settings.

### Requirements

- Apple Silicon Mac, macOS 15 or later, with Rosetta installed
- A complete Melee Unlocked Mac install at `/Applications/MeleeUnlocked.app`. The launcher starts that game through Rosetta.
- Your own uncompressed NTSC 1.02 ISO

The download has the launcher only. The game, emulator and disc image are not included. **Keep `MeleeUnlocked.app` (the game) in Applications next to the launcher; the launcher doesn't replace it.** If the game is missing, Play says so.

### Setup

1. Unzip and open **Melee Unlocked Launcher.app**. It isn't notarized, so macOS blocks the first open: go to **System Settings → Privacy & Security**, click **Open Anyway**, and confirm.
2. Choose your ISO on the **Game** page.
3. Click **Sign in** (bottom left). yougame.co/link opens with your code; approve it there, and the launcher stays signed in.
4. Press **Play Melee**, or join a queue or room.

The launcher keeps its settings, replays and logs in `~/Library/Application Support/MeleeUnlocked`, the same folder the Mac game already uses. It uses the game's existing memory card (`GC/CardA`), so your saves carry over.

### GameCube adapter / Orca

Quit Dolphin and Slippi Dolphin first. With an official-mode adapter (`057e:0337`) plugged in, the launcher lets go of it when the game starts and passes its reports to the game. The game then reaches YouGame through the launcher, so keep the launcher open while you play. Rumble is unavailable.

### Known limitations

- **Game version:** the installed Mac game is 1.0.19. Players on newer Windows and Linux builds may not be able to match with it.
- **Updates:** the launcher updates itself from these releases: it asks first, or installs right away when "Install updates automatically" is on. A new release is built here a few hours after each official Melee Unlocked release. The Mac game (`MeleeUnlocked.app`) is not updated.
- **Unsigned:** the app is ad hoc signed and not notarized by Apple.

### Source

Branch [`mac-launcher-port`](https://github.com/towenaarspace/melee-unlocked-macos-native/tree/mac-launcher-port) (`{COMMIT}`). Build with `bash port/mac/launcher/package-launcher.sh`, which needs Homebrew `qt`, `sdl2`, `sdl3` (for sdl2-compat), `curl`, `openssl@3`, `libusb`, `cmake` and `ninja`. Qt 6 is linked dynamically under the LGPLv3 (source at qt.io). The project's LICENSE and NOTICE are in `Contents/Resources`.

**ZIP SHA-256**  
`{SHA256}`
