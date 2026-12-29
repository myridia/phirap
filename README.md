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

Each system has its own section below and its own build file: `cmake/linux.cmake`, `cmake/macos.cmake` and `cmake/windows.cmake`. `cmake/common.cmake` holds what they share.

On every system, `./ask.sh` opens a menu: task **8** installs everything Phirap needs, task **4** builds and starts it, task **6** cleans up. `./build.sh` builds and starts it directly, `./run.sh` starts an existing build. To use Telegram, copy `telegram-app.example.json` to `telegram-app.json` first and fill in your own app key.

XMPP, Telegram and WhatsApp are optional: when a library or Go is missing, Phirap still builds without that part, and the build output says so.

| Option | Meaning |
|---|---|
| `-DPHIRAP_ENABLE_XMPP=OFF`, `..._OTR=OFF`, `..._TELEGRAM=OFF`, `..._WHATSAPP=OFF` | Leave this part out |
| `-DPHIRAP_REQUIRE_XMPP=ON`, `..._OTR=ON`, `..._TELEGRAM=ON`, `..._WHATSAPP=ON` | Stop with an error when this part cannot be built |
| `NAPPGUI_DIR=/path/to/nappgui` (environment) | NAppGUI is in another folder |

The setup tasks keep the sources of NAppGUI and TDLib in `~/.cache/phirap/`, outside this folder.

### Linux

```bash
# Debian/Ubuntu
sudo apt install build-essential git cmake pkg-config libgtk-3-dev mesa-common-dev libglu1-mesa-dev libstrophe-dev libotr5-dev libssl-dev libexpat1-dev zlib1g-dev libcurl4-openssl-dev libcjson-dev gperf libwebp-dev libenchant-2-dev golang-go

# Fedora
sudo dnf install gcc gcc-c++ git cmake pkgconf-pkg-config gtk3-devel mesa-libGL-devel mesa-libGLU-devel libstrophe-devel libotr-devel openssl-devel expat-devel zlib-devel libcurl-devel cjson-devel gperf libwebp-devel enchant2-devel golang
```

- NAppGUI goes to `/usr/local/nappgui` (task **3**)
- Debian and Ubuntu have no TDLib package, so task **8** builds it from source, which takes a while
- Result: `build/Release/bin/phirap`
- Release, for Ubuntu 22.04, Debian 12 or newer:
  - `phirap_0.1.0-1_amd64.deb`: install it with `sudo apt install ./phirap_0.1.0-1_amd64.deb`; it adds a menu entry
  - `phirap-linux-x86_64.tar.gz`: unpack it and start `phirap`; it needs GTK 3

### macOS

```bash
brew install cmake git pkgconf openssl@3 expat libstrophe libotr tdlib webp go
```

- Xcode is needed too, and NAppGUI goes to `/usr/local/nappgui` (task **2**)
- Result: `build/Release/bin/phirap.app`
- Release: `phirap-macos-arm64.dmg` for Macs with an Apple chip and macOS 15 or newer. All libraries are inside, Homebrew is not needed
- The app is not registered with Apple. macOS therefore blocks the first start; allow it under **System Settings → Privacy & Security → Open Anyway**
- Not on macOS yet: spell checking, dropping files into a chat, the icon near the clock and the theme setting

### Windows

Install Visual Studio with C++, CMake, Git, Go and [vcpkg](https://vcpkg.io), then in Git Bash:

```bash
vcpkg install openssl:x64-windows expat:x64-windows libwebp:x64-windows tdlib:x64-windows
export VCPKG_INSTALLATION_ROOT=C:/vcpkg
./build.sh
```

- NAppGUI goes to `C:/nappgui` (task **1**)
- libstrophe is not in vcpkg; the build downloads its source and compiles it (`cmake/libstrophe.cmake`)
- `cacert.pem`, the list of trusted certificates for XMPP, is put next to `phirap.exe`
- Result: `build/Release/bin/phirap.exe`
- Release: `phirap-windows-x64.zip`. Unpack the whole folder and start `phirap.exe`; the files belong together
- The program is not signed, so Windows may warn at the first start: **More info → Run anyway**
- Not on Windows yet: OTR encryption, spell checking, dropping files into a chat, the icon near the clock and the theme setting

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
- Log at the bottom of every window, with Copy, Save Log and Clear; hidden at first, **Tools → Show Log** turns it on or off
- About dialog and platform-style app menu
- One state file per protocol and account name (`state-xmpp.txt` / `state-xmpp-NAME.txt` or `state-telegram.txt` / `state-telegram-NAME.txt`, `state-whatsapp-NAME.txt`) for status, buddies and recent messages
- XMPP worker thread with roster, presence and direct-message events
- Telegram worker thread with chats and incoming message events
- Photos, voice messages, files, stickers and other kinds arrive as one line of text, for example "📷 Photo: caption" or "📄 File invoice.pdf"
- **Settings → Message style**: *Rich* shows bubbles with bold and italic text and links that open in the browser; *Plain text* shows simple lines. A right-click on a bubble copies the message or the link
- **Settings → Check spelling** (Linux): wrong words get a red wavy line in the write box, and a right-click offers suggestions and **Add to dictionary**. English, German and Spanish can be checked together; a word is right if one of them knows it. The dictionaries are the installed `hunspell-*` packages, and no text leaves the computer
- **Icon near the clock** (Linux): a click shows or hides the contact list, or opens the chat with a new message (red dot); grey means not connected. Closing the contact list keeps Phirap running; **Quit Phirap** is in the right-click menu. It can be switched off in **Settings**
- **Settings → Theme**: *Automatic*, *Light* or *Dark* (Linux; macOS follows the system), with a **Restart Now** button
- Text in a chat can be marked with the mouse, also over several messages, and copied with Ctrl+C (Cmd+C on macOS) or a right-click. Copies of several messages have the time and name in front of each. Ctrl+A or **Mark Whole Chat** marks everything
- **Delete Message...** in the right-click menu removes a message from Phirap, after a question; with several messages marked, **Delete Marked Messages...** or the Delete key removes them together. Only the copy in Phirap goes away: the other person and the phone keep theirs, and pictures and files stay on the disk
- **Delete for Everyone...** (Telegram and WhatsApp) also removes an own message on the phone and for the other person. WhatsApp allows it for about two days and shows that a message was deleted. It works for messages sent since this was added
- **XMPP** chats send photos and files with **📎 Attach** too, when the XMPP server offers it (HTTP File Upload, XEP-0363). The server sets the size limit. The file lies on that server without end-to-end encryption, and the contact gets a link to it; many programs show a linked photo directly in the chat. Photos up to 10 MB are turned upright, reduced to 2560 pixels and sent without place and camera data; PNG pictures up to 1 MB and larger files go out unchanged
- **XMPP** chats are encrypted end to end with OTR, like with Pidgin's OTR plugin, as soon as the other person's program supports it too. This happens by itself: the first message still goes out readable and carries an invisible offer. While the chat is encrypted, the lock in its header shows **🔒 Encrypted** in green; otherwise it shows **🔓 Not encrypted**, and a click on it asks the other side to start. That request is a visible line for contacts without OTR. For contacts who have used OTR with you before, Phirap sends it by itself when they come online, so their chats are encrypted before the first message. Contacts without OTR notice nothing. Keys are accepted without comparing them; a changed key is reported in the status line. Your own key is made at the first connection; **Tools → Settings** shows its fingerprint, for contacts who want to compare it. OTR encrypts only text, so files cannot be sent in such a chat. The history and the keys (`otr/` in the config folder) are saved unencrypted on this computer
- Check marks on your own messages: ✓ sent, ✓✓ delivered, ✓✓ in green read, as far as the network and the other person's settings tell it. Telegram knows only sent and read; WhatsApp groups show at most delivered; in XMPP the other program must support it
- Menu at the top of every chat window: **Conversation** (send a file, emotions, save the whole conversation as a text file, delete it, close), **Edit** (copy, paste, mark, delete marked messages) and **Options** (bubbles, log, settings)
- The message box shows two lines and scrolls when the text is longer. Enter sends, and on Linux Shift+Enter starts a new line; empty lines before and after the text are left out
- "Anna is writing..." above the message box, also while a voice message is recorded; in groups with the name of the writer. **Settings → Show others when I am writing** sends the same to others; it is off at first
- The contact list shows the app of each contact (WhatsApp, Telegram, XMPP) in its own column; **Settings** turns it off
- WhatsApp contacts and groups show their own pictures. They load slowly one after the other, those with chats first
- Telegram and WhatsApp photos show inside the chat (a click opens them large); **📎 Attach** sends a photo, an MP4 video or any other file up to 2 GB with an optional text; on Linux files can also be dropped into the chat. Received videos, voice messages and files are downloaded with a click. A sent video gets a preview picture: the cover inside the MP4 file or, on Linux and macOS with `ffmpeg` installed, a picture from its start
- The contact list and the tab window remember their size; with separate windows, every contact has their own chat window size
- Messages of any length; Telegram allows about 4000 characters per message, so longer ones are sent in parts

## Structure

- `src/main.c` — `osmain_sync` entry point
- `src/gui.c` / `src/gui.h` — NAppGUI windows, buddy list, conversations, menus and dialogs
- `src/backend.c` / `src/backend.h` — messenger model and text state persistence
- `src/otr.c` / `src/otr.h` — OTR encryption for XMPP chats with libotr
- `src/upload.c` / `src/upload.h` — HTTPS upload with libcurl, for files in XMPP chats
- `src/xmpp.c` / `src/xmpp.h` — libstrophe backend and worker-thread event queue
- `src/telegram.c` / `src/telegram.h` — TDLib JSON backend and worker-thread event queue
- `src/res/` — application icons
- `src/whatsapp.c` / `src/process.c` — connection to the WhatsApp helper and starting it as a program
- `whatsapp/` — the WhatsApp helper in Go
- `CMakeLists.txt` — the shared part of the build
- `cmake/` — one build file per system, the shared functions and libstrophe for Windows
- `tools/package_linux.sh`, `package_macos.sh`, `package_windows.ps1` — pack a finished build with its libraries into `dist/`
- `make_deb/` — the Debian package
- `src/CMakeLists.txt` — desktop app target
- `build.sh` — configure, build and run
- `run.sh` — run an existing build
- `ask.sh` / `ask.d/` — task runner; task 8 installs the full SDK and backend dependency set, task 12 releases a new version
- `.github/workflows/control.yml` — single CI entry point with mcclim-style tag resolution
- `.github/workflows/{linux,debian,mac,windows}.yml` — reusable platform build and release workflows with optional `tag`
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

Open **Accounts → Manage Accounts...** to see the saved accounts in a table. **Add Account...** asks for Telegram, WhatsApp or XMPP and opens its dialog; **Edit** opens the form matching the selected protocol. For XMPP, enter an account name, chat address (JID) and password plus an optional server override. For Telegram, choose your country, enter your phone number as you normally write it (Phirap adds the country code and removes the first 0) and click **Next**, enter the code Telegram sends you, and, only if your account uses two-step verification, your password. A bot token can be pasted into the phone number field instead. The code and password are not saved; the login is kept in TDLib's own database. **Tools → Settings** has a text size for people who need bigger letters: Normal, Large, Very large or Huge. The buddy list shows contact photos where people have one, and details when the mouse is over a name. Telegram app credentials are never shown; builders bake them into the binary with `telegram-app.json`. The log (**Tools → Show Log**) shows each step. In the XMPP dialog, **Save** writes `account.json` and connects, **Delete** removes the selected account, and **Close** returns to the buddy list. Double-click a row to connect or disconnect that account; the **State** column shows how it is doing. Each account has its own roster and recent messages in `state-xmpp-NAME.txt` or `state-telegram-NAME.txt`. The account name, protocol, identity, credentials, optional server and auto-connect flag are kept in `account.json`; Telegram app ID/hash are not stored there. Secrets are stored in plain text with user-only file permissions on Linux/macOS and are not encrypted. Account names are made unique automatically, so an XMPP account and a Telegram account with the same entered name do not overwrite each other. Every account with **Connect automatically on startup** checked connects when Phirap starts. On first run, credentials from an older `state-xmpp.txt` are migrated into `account.json`. Telegram sessions are reused from TDLib's local database after the first successful login; that database is kept under `~/.config/phirap/phirap-telegram-test-<hash>` on Unix or `%APPDATA%\Phirap\tdlib\...` on Windows and is not stored in the project directory.

Builders who distribute Phirap should copy `telegram-app.example.json` to `telegram-app.json` and fill in their own app ID and 32-character hex app hash from `https://my.telegram.org/apps`. CMake validates the file and embeds the values at compile time; `telegram-app.json` is ignored by Git. Keep it private and rotate it by rebuilding if Telegram revokes it. GitHub Actions writes the same file from the repository secrets `API_ID` and `API_HASH` before compiling. Without the file, Telegram login cannot start.

There is no libpurple3 adapter and no plan to add one.

## Former name

This project was called Calantas. On first start, Phirap moves accounts, messages and Telegram sessions from `~/.config/calantas` (`%APPDATA%\Calantas` on Windows) to its own config folder. Existing files are never overwritten.

## License

GPL-3.0. See `LICENSE`.
