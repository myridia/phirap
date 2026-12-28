# Phirap plan

## Goal

Build a basic desktop messenger with the classic Pidgin-style buddy list, using NAppGUI. The GUI is custom C code and talks only to `backend.h`.

Decisions that must stay fixed:

- No `libpurple3`.
- No GTK, Libadwaita or Finch code.
- NAppGUI is the only GUI toolkit.
- Backends are added one by one behind `backend.h`.
- The first real protocol target is XMPP, not a Pidgin backend.
- Raw ActivityPub comes after the Mastodon-compatible API path.

## Current state

Implemented:

- NAppGUI CMake project following `hello_c_nappgui`.
- `osmain_sync` app ticker.
- Classic buddy list window with search/filter.
- One conversation window per buddy.
- Several accounts online at the same time, all contacts in one list.
- Manage accounts dialog and Add Buddy dialog.
- Status menu: Available, Away, Busy, Offline.
- Contacts menu: online-only/all buddies.
- About dialog and platform-style menus.
- XMPP backend with buddies, presence and sent messages through libstrophe.
- WhatsApp through the Go helper `phirap-whatsapp` (whatsmeow): link by code, contacts, groups, text messages, photos, videos and files both ways. Next for WhatsApp: recording voice messages, stickers. After that: Nostr.
- Linux, macOS and Windows GitHub Actions workflows with release uploads, one build file per system in `cmake/`, packages with all libraries inside. The new packages are not tested yet.
- README logo, `AGENTS.md`, build scripts, `ask.sh` and project-map entry.
- `ask.sh` fallbacks for missing `ask.d/` scripts.
- macOS build support in `build.sh` and `run.sh`, including `.app` bundles.
- Local persistence of account name, own status, buddies and recent messages in text state files under the user config directory.
- Optional XMPP backend with libstrophe: TLS/SASL login, roster, presence, direct messages, worker thread and event queue.
- Permanent `account.json` for a list of XMPP accounts with marker, JID, password, server and auto-connect checkbox, with credentials prefilled in the XMPP account dialog, a connection test button and a single **Manage account** menu entry that opens a table with Add, Edit, Delete and Close buttons.
- Setup task for the full SDK/backend dependency set, including TDLib and the HTTP/JSON libraries needed later.
- Optional Telegram backend with TDLib's JSON C API: phone/bot-token/code/2FA login, chats, text messages, worker thread and event queue.

Verified by the user:

- Linux CMake configure and build succeeded.
- App launched with the GTK3/X11 NAppGUI backend.
- macOS build succeeded before the XMPP changes.
- Windows CI build succeeded before the XMPP changes.
- Linux XMPP-enabled build succeeded after changing `target_link_libraries()` to the plain signature.
- CMake reported `XMPP backend: enabled (PkgConfig::PC_STROPHE)` on Linux and macOS.
- XMPP login succeeded; outgoing direct messages were sendable.
- Incoming direct messages did not appear before the XMPP receive fixes.

Not verified yet:

- The XMPP receive fixes: stanza handlers registered on connect, bare/case-insensitive JID matching, larger event queue and full chat refresh.
- `account.json` persistence for multiple marked accounts, migration from older XMPP state credentials, checkbox-controlled automatic connect, the XMPP connection test button, and double-click account switching from the Manage accounts table.
- macOS rebuild with the updated `src/CMakeLists.txt`.
- Manual UI checks on macOS and Windows.
- Full GitHub Actions release uploads.
- Telegram backend build, login, chats and messages.

## Architecture

```text
src/main.c       osmain_sync entry point
src/gui.c        NAppGUI windows, buddy list, conversations, dialogs, menus
src/backend.c    messenger model and state files
src/backend.h    only interface the GUI is allowed to use
src/xmpp.c       optional libstrophe worker thread and event queue
src/xmpp.h       private interface between backend.c and the XMPP backend
src/theme.c      light or dark theme at start, restart
src/link.c       checks web links and opens them in the browser
src/text.c       text of any length, shared by all files
src/telegram.c   optional TDLib JSON worker thread and event queue
src/telegram.h   private interface between backend.c and the Telegram backend
```

Rules:

- GUI code must not know which backend is active.
- Backend events are polled in `phirap_update()` on the 0.25s ticker.
- Network work in real backends must run off the GUI thread.
- Real backends push events into a queue; the GUI drains that queue.
- Do not block NAppGUI callbacks.

## Roadmap

1. Test Windows manually. Done: CI build passes; manual UI check still pending.
   - Check buddy list, search, add buddy, conversations, menus and close.

2. Test macOS manually. Done: build passes; manual UI check still pending.
   - Check buddy list, conversations, Apple menu and Quit.

3. Add local persistence. Done.
   - Account name, own status, buddies and recent messages are saved as text.
   - `account.json` under `~/.config/phirap` on Linux/macOS or `%APPDATA%\Phirap` on Windows holds a list of accounts with name, protocol, JID/identity, password/code, server and auto-connect flag. Telegram app ID/hash are baked at build time and are never written there. Each account has its own state file: `state-xmpp.txt` / `state-xmpp-NAME.txt` or `state-telegram.txt` / `state-telegram-NAME.txt`, holding status, buddies and recent messages. Secrets are plain text with user-only permissions on Unix.

4. Add XMPP core with libstrophe. Implemented, not verified by the user yet.
   - Marked JID/password accounts in the Manage accounts dialog, with one **Manage account** menu entry and account switching by double-clicking a table row.
   - TLS/SASL login through libstrophe.
   - Roster, presence and own status.
   - Direct messages.
   - Worker thread plus event queue.
   - Optional build: the app builds without libstrophe but cannot connect.

5. Add IRC.
   - Server/nick/channel account model.
   - Channels as conversations.
   - Simple send/receive.

6. Add Telegram with TDLib. Implemented, optional build.
   - Use the TDLib JSON C API.
   - Poll updates on a worker/ticker boundary.
   - Login in steps: phone number or bot token, code, and the two-step password only if Telegram asks for it.
   - Contacts, chats and text messages; other kinds are shown as one line.
   - Temporary real connection test with a separate per-identity TDLib test database.
   - Optional build: the app builds without `tdjson` but cannot connect to Telegram.

7. Add ActivityPub via Mastodon-compatible API.
   - Actor handle as buddy.
   - Follow/following list.
   - Direct messages as `direct` visibility statuses.
   - Timelines as optional conversation views.

8. Add raw ActivityPub later.
   - WebFinger.
   - Actor JSON.
   - Inbox/outbox.
   - `Create`, `Follow`, `Accept`, `Like`, `Announce`.
   - HTTP signatures and local key storage.
   - Only do this after the Mastodon API backend works.

9. Add Nostr private chat.
   - Account is a Nostr key pair: create a new key or import an `nsec`; show the `npub`.
   - Relay list per account, with several relays connected at once.
   - Contacts from the follow list (NIP-02), names from profiles and NIP-05 addresses.
   - Private one-to-one messages with NIP-17 (NIP-44 encryption, NIP-59 gift wrap); no sending with the older NIP-04.
   - Remove duplicate messages that arrive from more than one relay.
   - No online/offline presence in Nostr; needs a new "unknown" buddy status in `backend.h`.
   - Store the private key in the system keyring, not in plain text: a leaked Nostr key cannot be reset.
   - Optional build like the other backends: libsecp256k1, a WebSocket library, OpenSSL and cJSON.
   - Public channels and groups later.
   - Order relative to IRC and ActivityPub is still open.

10. Packaging later.
   - Debian package after Linux backend work settles.
   - MSIX after Windows build is stable.
   - Optional macOS Intel workflow after ARM is stable.

## Explicitly out of scope

- `libpurple3` adapter.
- Porting Pidgin protocol plugins.
- GTK/Libadwaita UI.
- Full Pidgin feature parity.
- File transfers, plugins and preferences in the first version.
- End-to-end encryption claims for ActivityPub direct messages.

## Build commands

```bash
./ask.sh
./build.sh
./run.sh
```

`ask.sh` task 6 cleans `build/` and `dist/` without removing the saved state file. `ask.d/install_libstrophe.sh` (no menu entry, task 8 includes it) installs libstrophe and its OpenSSL, Expat, zlib and pkg-config dependencies for the XMPP backend. Task 8 installs NAppGUI plus the full dependency set: XMPP/libstrophe, Telegram/TDLib, ActivityPub/libcurl and cJSON, OpenSSL, Expat, zlib, pkg-config and build tools. IRC needs no extra library.

Binary:

```text
build/Release/bin/phirap
```

CMake defaults `nappgui_DIR` to `/usr/local/nappgui/cmake` on Linux/macOS and `C:/nappgui/cmake` on Windows. Set `NAPPGUI_DIR` to override the SDK prefix. Setup scripts clone the NAppGUI source into `~/.cache/phirap/nappgui_src` so the repository stays clean. Each backend is enabled only when its library is found. Use `-DPHIRAP_ENABLE_XMPP=OFF` or `-DPHIRAP_ENABLE_TELEGRAM=OFF` to disable detection, or `-DPHIRAP_REQUIRE_XMPP=ON` / `-DPHIRAP_REQUIRE_TELEGRAM=ON` to make a missing library a configuration error. The app still builds when a backend is absent, but that protocol cannot connect.

## Workflow files

```text
.github/workflows/control.yml
.github/workflows/linux.yml
.github/workflows/mac.yml
.github/workflows/windows.yml
```

`control.yml` is the single entry point and follows the mcclim settings: it accepts an optional `tag` input, uses the pushed tag when present, and falls back to `v0.1.0`. Leaf workflows are reusable with `workflow_call`, accept an optional `tag`, skip release when no tag resolves, and can also be dispatched directly.

## Agent rules for this project

- No git commands; the user commits.
- No build, lint or run by the agent.
- No comments in code unless asked.
- Apply `chown -R 1000:33` and `chmod -R g+w` after edits.
- Keep all responses in English and address the user as Master.

## Session checkpoint — 2026-11-25

Where we stopped:

- All edits are saved in `/home/veto/webs/github/phirap`. Nothing was committed; the user handles git.
- The last user-tested Linux build had XMPP enabled and connected successfully. Outgoing direct messages worked; incoming messages did not appear.
- Cause found: libstrophe `xmpp_handler` callbacks must return `int` and return nonzero to stay registered. The message, presence and IQ handlers were `void`. They were changed to `int` and now return `1`.
- The user then asked to save passwords permanently. Account persistence was added:
  - `account.json` stores a list of accounts with `name` (marker), `jid`, `password`, `server` and `auto_connect` with user-only permissions on Unix.
  - Older `state-xmpp.txt` `J|`, `R|`, `P|` and `C|` values are migrated into `account.json` on first run.
  - `cal_backend_accounts()`, `cal_backend_account_get()`, `cal_backend_account_save()` and `cal_backend_select_account()` expose the account list to the GUI.
  - The XMPP account dialog prefills from the selected account in `account.json`, so the password is not requested again.
  - The Manage accounts dialog lists saved accounts in a table; the active marker is prefixed with `*`. Double-clicking a row switches rosters and connects.
  - Startup auto-connect only when the checkbox is checked and a saved JID/password exist.
  - Password is plain text with `0600` permissions on Unix; no keyring/encryption.
- The CMake mix of keyword and plain `target_link_libraries()` was fixed by using NAppGUI's plain signature:
  ```cmake
  target_link_libraries(phirap ${PHIRAP_XMPP_TARGET})
  ```
- `ask.sh` task 8 was added: full dependency install for NAppGUI, libstrophe, TDLib, libcurl, cJSON, OpenSSL, Expat, zlib, pkg-config and build tools. `ask.d/install_all.sh` handles apt, dnf, pacman, Homebrew and vcpkg.
- macOS still has a stale `src/CMakeLists.txt`: its configure output showed the old `PRIVATE` link error. The Linux file is correct; the user must copy the updated files to `/Users/veto/webs/calantas`.

Next steps when returning:

1. On Linux, run task **6 Clean** then task **4 Build & run**. Confirm configure still shows:
   ```text
   XMPP backend: enabled (PkgConfig::PC_STROPHE)
   ```
2. With **Connect automatically on startup (XMPP)** checked in the XMPP account dialog, restart the app. It should connect with the active saved JID/password and show `Connecting to XMPP`, then `XMPP connected`. Save a second account with a different marker from **Accounts → Manage account** and double-click rows to switch between them to verify separate rosters.
3. Open the conversation window for the test buddy. Send from the other XMPP client and verify Phirap shows the incoming message and status line.
4. Verify roster and presence again after the handler fix.
5. On macOS, copy these updated files from Linux before rebuilding:
   ```text
   src/CMakeLists.txt
   src/xmpp.c
   src/backend.c
   src/backend.h
   src/gui.c
   ask.sh
   ask.d/
   README.md
   AGENTS.md
   plan.md
   ```
   Then run task **6**, then task **4**.
6. If incoming messages still fail, next investigation points are:
   - confirm the other client sends to the Phirap JID and roster subscription is accepted both ways;
   - confirm the status line changes to `Message received`;
   - add a temporary libstrophe logger to `xmpp.c` if needed;
   - check `~/.config/phirap/account.json` for the account list with `name`, `jid`, `password`, `server` and `auto_connect`, and `state-xmpp.txt` / `state-xmpp-MARKER.txt` for buddy records.
7. After successful tests, update the "Verified by the user" and "Not verified yet" lists near the top of this file.

## Telegram checkpoint — 2026-11-26

- `CMakeLists.txt` detects `tdjson` through `pkg-config` or library search and exposes `PHIRAP_ENABLE_TELEGRAM`, `PHIRAP_REQUIRE_TELEGRAM` and `PHIRAP_TELEGRAM_TARGET`.
- `src/telegram.c` / `src/telegram.h` use the TDLib JSON C API on a worker thread, with auth-state handling, chats, incoming text messages, outgoing sends and a connection test client.
- `CalAccount` gained `protocol`; legacy `api_id` and `api_hash` fields are only read to migrate old saved Telegram accounts and are cleared on write; existing XMPP accounts default to XMPP and keep their old state paths.
- Telegram state lives in `state-telegram.txt` or `state-telegram-NAME.txt`; XMPP state paths are unchanged.
- **Add Account...** asks for the protocol first. Telegram has its own login dialog: phone number or bot token, then the code, then the password only if two-step verification is enabled. Codes and passwords are not saved.
- There is no Telegram test button: the login dialog and the normal connection use the same TDLib database, one after the other.

Verification when returning:

1. Clean and rebuild. Configure should show `Telegram backend: enabled (...)` when `tdjson` is installed.
2. After the builder sets `telegram-app.json`, add a Telegram account: enter the phone number, click **Next**, enter the code, click **Log In**. The dialog closes and the status line should show the account as connected.
3. With two-step verification, the dialog asks for the password after the code. A wrong code or password shows a message and can be entered again.
4. Verify chats appear in the buddy list, incoming text messages open/update conversations and outgoing messages are sent.
5. Add an XMPP account and switch between the two accounts from the Manage accounts table to confirm separate rosters and messages.
6. If the bot-token flow is used, put `123456:TOKEN` in the identity field and leave the password field empty.
