<img src="phirap.svg" alt="Phirap Messenger" width="120">

# Phirap Messenger

Phirap (พิราบ) is Thai for pigeon, the bird that carried messages long before the internet. Say *pee-RAHP*.

A basic desktop messenger with the classic Pidgin-style buddy list, written in C with NAppGUI. Phirap uses its own backend interface and does not include `libpurple3`, GTK or Libadwaita.

Phirap uses XMPP through libstrophe for TLS login, roster, presence and direct messages, and Telegram through TDLib's JSON C API. Several XMPP and Telegram accounts can be online at the same time, with all contacts in one list; account details, buddies and recent messages are saved between runs. Credentials live in a permanent `account.json` file.

## Stack

- C17-style C source
- NAppGUI 1.7
- CMake
- Cross-platform: Linux, macOS, Windows

## Build and run

NAppGUI must be installed first. The `ask.sh` tasks can install it and build the app:

```bash
./ask.sh
```

Direct build and run:

```bash
./build.sh
```

Run an existing build:

```bash
./run.sh
```

Clean the build output:

```bash
./ask.sh
```

Choose task **6**, or remove `build/` and `dist/` directly.

The binary is written to `build/Release/bin/phirap`.

Backends are enabled only when their libraries are found. Windows CI installs TDLib through vcpkg, downloads the externpro libstrophe/libexpat/OpenSSL static packages into `vendor/windows-deps`, and passes that prefix to CMake. On a local Windows build, choose task **7** or **8** in `./ask.sh` to install those packages, or supply your own libstrophe through `CMAKE_PREFIX_PATH` or `STROPHE_INCLUDE_DIR`/`STROPHE_LIBRARY`. `tdjson.dll` plus its OpenSSL/zlib DLLs are copied next to `phirap.exe`.

NAppGUI is expected in `/usr/local/nappgui` on Linux/macOS and `C:/nappgui` on Windows. Override the SDK location with `NAPPGUI_DIR=/path/to/nappgui`. Setup tasks clone the NAppGUI source into `~/.cache/phirap/nappgui_src`, outside the repository, so the project stays clean.

The XMPP and Telegram backends are optional at build time. CMake detects libstrophe and `tdjson` through `pkg-config` or a normal library search. Detected library directories are added to the executable's RPATH so the build can run without extra `LD_LIBRARY_PATH` settings. Without a backend library, Phirap still builds but that protocol cannot connect.

Run task **7** in `./ask.sh` to install only the XMPP dependencies, or task **8** to install everything Phirap needs. Task 8 installs NAppGUI plus libstrophe, TDLib, libcurl, cJSON, OpenSSL, Expat, zlib, pkg-config and the build tools for the current platform. IRC needs no extra library.

Manual equivalents:

```bash
# Debian/Ubuntu
sudo apt install build-essential git cmake pkg-config libgtk-3-dev mesa-common-dev libglu1-mesa-dev libstrophe-dev libssl-dev libexpat1-dev zlib1g-dev libcurl4-openssl-dev libcjson-dev gperf libwebp-dev libenchant-2-dev

# Fedora
sudo dnf install gcc gcc-c++ git cmake pkgconf-pkg-config gtk3-devel mesa-libGL-devel mesa-libGLU-devel libstrophe-devel openssl-devel expat-devel zlib-devel libcurl-devel cjson-devel gperf libwebp-devel enchant2-devel

# macOS
brew install cmake git pkg-config openssl@3 expat libstrophe curl cjson tdlib
```

Ubuntu and Debian do not ship TDLib as a normal development package, so task 8 builds TDLib from source into `~/.cache/phirap/tdlib_src` and installs `libtdjson` when it is not already available.

On Windows, install the vcpkg packages:

```text
vcpkg install libstrophe:x64-windows openssl:x64-windows expat:x64-windows zlib:x64-windows curl:x64-windows cjson:x64-windows tdlib:x64-windows
```

Then pass `-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake`. Use `-DPHIRAP_ENABLE_XMPP=OFF` or `-DPHIRAP_ENABLE_TELEGRAM=OFF` to disable that protocol's detection; the app will build but that protocol cannot connect. If a library is missing but you want configuration to fail instead of disabling the backend, pass `-DPHIRAP_REQUIRE_XMPP=ON` or `-DPHIRAP_REQUIRE_TELEGRAM=ON`.

### WhatsApp

WhatsApp support is a small separate program, `phirap-whatsapp`, in the folder `whatsapp/`. It is written in Go with [whatsmeow](https://github.com/tulir/whatsmeow) (MPL-2.0) and is built together with Phirap when Go 1.21 or newer is installed; Go then downloads the newer version it needs by itself. Without Go, Phirap builds as before and WhatsApp stays off. `-DPHIRAP_ENABLE_WHATSAPP=OFF` turns it off on purpose.

WhatsApp has no official interface for programs like this. Accounts can be limited or blocked by WhatsApp, most of all when they write to many strangers. Phirap uses it like a normal linked device and never sends messages by itself. While a WhatsApp chat is in front and used, Phirap reports the account as online, which is needed to see who is writing; this ends 15 seconds after leaving the chat or after 3 minutes without activity. The link data is kept in `~/.config/phirap/whatsapp/` and works like a password: keep it private.

## Interface

- Narrow buddy list with a status mark and name; the address is in the mouse-over details. A contact with unread messages has a bold name and our dove's head, with a red number from two messages on, and stays in the list even when offline
- **Settings → Contact list column**: *Last chat*, *Last seen*, *Last message*, *Account* or *None*. Last seen comes from Telegram as far as the person allows it; for XMPP it is the last time Phirap saw the person go offline
- Search/filter field
- Click a buddy to chat; **+** adds a buddy
- Conversations open as tabs in one window, with photo, name and status at the top. The dove's head marks a tab with a new message; ✕, the middle mouse button or **Ctrl+W** closes a tab, **Ctrl+Page Up/Page Down** changes it. **Settings → New conversations** switches to separate windows
- Emotions picker with over 1600 pictures in categories and a search box that knows English and German words; name and meaning show on mouse-over, a click adds the picture to the message. The words come from the [Unicode CLDR](https://cldr.unicode.org/) (`LICENSES/Unicode-3.0.txt`). Full colours need an emoji font, on Debian or Ubuntu `fonts-noto-color-emoji`
- Manage accounts dialog with a table of saved accounts and Add, Edit, Delete and Close buttons
- Account dialog with protocol selector, name, identity, credentials, optional server, startup auto-connect and Test/Save buttons
- **WhatsApp**: linked like WhatsApp Web, by scanning a code with the phone (**Accounts → Add Account → WhatsApp**). Text messages with contacts and groups; photos, videos and files can be sent and received, with **📎 Attach** or, on Linux, by dropping them into the chat. Photos load by themselves; videos, voice messages and files load after a click. Messages sent from the phone show too. The phone keeps its notifications and its unread marks
- Several accounts online at the same time; the mouse-over details show which account a contact belongs to
- Accounts menu that lists the saved accounts with a tick at every connected one; a click connects or disconnects it, plus **Add Account...** and **Manage Accounts...**
- Status dropdown below the list: Available, Away, Busy, Offline
- Buddies menu with New Message, Add Buddy and Show Offline Buddies
- Log at the bottom of every window, with Copy, Save Log and Clear; **Tools → Show Log** turns it on or off
- About dialog and platform-style app menu
- One state file per protocol and account name (`state-xmpp.txt` / `state-xmpp-NAME.txt` or `state-telegram.txt` / `state-telegram-NAME.txt`, `state-whatsapp-NAME.txt`) for status, buddies and recent messages
- XMPP worker thread with roster, presence and direct-message events
- Telegram worker thread with chats and incoming message events
- Photos, voice messages, files, stickers and other kinds arrive as one line of text, for example "📷 Photo: caption" or "📄 File invoice.pdf"
- **Settings → Message style**: *Rich* shows bubbles with bold and italic text and links that open in the browser; *Plain text* shows simple lines. A right-click on a bubble copies the message or the link
- **Settings → Check spelling** (Linux): wrong words get a red wavy line in the write box, and a right-click offers suggestions and **Add to dictionary**. English, German and Spanish can be checked together; a word is right if one of them knows it. The dictionaries are the installed `hunspell-*` packages, and no text leaves the computer
- **Icon near the clock** (Linux): a click shows or hides the contact list, or opens the chat with a new message (red dot); grey means not connected. Closing the contact list keeps Phirap running; **Quit Phirap** is in the right-click menu. It can be switched off in **Settings**
- **Settings → Theme**: *Automatic*, *Light* or *Dark* (Linux; macOS follows the system), with a **Restart Now** button
- "Anna is writing..." above the message box, also while a voice message is recorded; in groups with the name of the writer. **Settings → Show others when I am writing** sends the same to others; it is off at first
- The contact list shows the app of each contact (WhatsApp, Telegram, XMPP) in its own column; **Settings** turns it off
- WhatsApp contacts and groups show their own pictures. They load slowly one after the other, those with chats first
- Telegram and WhatsApp photos show inside the chat (a click opens them large); **📎 Attach** sends a photo, an MP4 video or any other file up to 2 GB with an optional text; on Linux files can also be dropped into the chat. Received videos, voice messages and files are downloaded with a click
- The contact list and the tab window remember their size; with separate windows, every contact has their own chat window size
- Messages of any length; Telegram allows about 4000 characters per message, so longer ones are sent in parts

## Structure

- `src/main.c` — `osmain_sync` entry point
- `src/gui.c` / `src/gui.h` — NAppGUI windows, buddy list, conversations, menus and dialogs
- `src/backend.c` / `src/backend.h` — messenger model and text state persistence
- `src/xmpp.c` / `src/xmpp.h` — libstrophe backend and worker-thread event queue
- `src/telegram.c` / `src/telegram.h` — TDLib JSON backend and worker-thread event queue
- `src/res/` — application icons
- `CMakeLists.txt` — top-level NAppGUI project
- `src/CMakeLists.txt` — desktop app target
- `build.sh` — configure, build and run
- `run.sh` — run an existing build
- `ask.sh` / `ask.d/` — task runner; task 8 installs the full SDK and backend dependency set
- `.github/workflows/control.yml` — single CI entry point with mcclim-style tag resolution
- `.github/workflows/{linux,mac,windows}.yml` — reusable platform build and release workflows with optional `tag`
- `plan.md` — saved implementation plan and roadmap
- `phirap.svg` — project logo
- `phirap-small.svg` — the head only, used for the app and tray icons

## Backend plan

The GUI talks only to `backend.h`, so real protocols can be added without changing the interface:

| Backend | Status |
|---|---|
| XMPP + libstrophe | Implemented, optional build |
| IRC | Planned |
| Telegram + TDLib | Implemented, optional build |
| ActivityPub via Mastodon API | Planned |
| Raw ActivityPub | Planned later |
| Nostr private chat (NIP-17) | Planned |

Open **Accounts → Manage Accounts...** to see the saved accounts in a table. **Add Account...** asks for Telegram, WhatsApp or XMPP and opens its dialog; **Edit** opens the form matching the selected protocol. For XMPP, enter an account name, chat address (JID) and password plus an optional server override. For Telegram, enter your phone number and click **Next**, enter the code Telegram sends you, and, only if your account uses two-step verification, your password. A bot token can be pasted into the phone number field instead. The code and password are not saved; the login is kept in TDLib's own database. **Tools → Settings** has a text size for people who need bigger letters: Normal, Large, Very large or Huge. The buddy list shows contact photos where people have one, and details when the mouse is over a name. Telegram app credentials are never shown; builders bake them into the binary with `telegram-app.json`. The log at the bottom shows each step. In the XMPP dialog, **Save** writes `account.json` and connects, **Delete** removes the selected account, and **Close** returns to the buddy list. Double-click a row to connect or disconnect that account; the **State** column shows how it is doing. Each account has its own roster and recent messages in `state-xmpp-NAME.txt` or `state-telegram-NAME.txt`. The account name, protocol, identity, credentials, optional server and auto-connect flag are kept in `account.json`; Telegram app ID/hash are not stored there. Secrets are stored in plain text with user-only file permissions on Linux/macOS and are not encrypted. Account names are made unique automatically, so an XMPP account and a Telegram account with the same entered name do not overwrite each other. Every account with **Connect automatically on startup** checked connects when Phirap starts. On first run, credentials from an older `state-xmpp.txt` are migrated into `account.json`. Telegram sessions are reused from TDLib's local database after the first successful login; that database is kept under `~/.config/phirap/phirap-telegram-test-<hash>` on Unix or `%APPDATA%\Phirap\tdlib\...` on Windows and is not stored in the project directory.

Builders who distribute Phirap should copy `telegram-app.example.json` to `telegram-app.json` and fill in their own app ID and 32-character hex app hash from `https://my.telegram.org/apps`. CMake validates the file and embeds the values at compile time; `telegram-app.json` is ignored by Git. Keep it private and rotate it by rebuilding if Telegram revokes it. GitHub Actions writes the same file from the repository secrets `API_ID` and `API_HASH` before compiling. Without the file, Telegram login cannot start.

There is no libpurple3 adapter and no plan to add one.

## Former name

This project was called Calantas. On first start, Phirap moves accounts, messages and Telegram sessions from `~/.config/calantas` (`%APPDATA%\Calantas` on Windows) to its own config folder. Existing files are never overwritten.

## License

GPL-3.0. See `LICENSE`.
