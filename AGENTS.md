# AGENTS.md — phirap

Agent7: read Agents7.md first.

## What this is
Phirap is a basic desktop messenger with a classic Pidgin-style buddy list, written in C with NAppGUI. It uses a custom backend interface and does not use libpurple3, GTK or Libadwaita.

## Stack
- C
- NAppGUI 1.7
- CMake
- Cross-platform desktop app: Linux, macOS, Windows

## Build and run
The user builds and runs:

```bash
./ask.sh
./build.sh
./run.sh
```

`build.sh` configures CMake, builds Release and launches `build/Release/bin/phirap`. NAppGUI is expected in `/usr/local/nappgui` on Linux/macOS and `C:/nappgui` on Windows; `NAPPGUI_DIR` overrides the SDK prefix. CMake also defaults `nappgui_DIR` to `<prefix>/cmake`. Setup scripts clone NAppGUI source into `~/.cache/phirap/nappgui_src`, not into the repository. The XMPP backend is built only when libstrophe is detected; set `-DPHIRAP_ENABLE_XMPP=OFF` to disable detection. The Telegram backend is built only when TDLib's `tdjson` is detected; set `-DPHIRAP_ENABLE_TELEGRAM=OFF` to disable detection.

## Structure
- `src/main.c` — `osmain_sync` entry point and 0.25s ticker
- `src/gui.c` / `src/gui.h` — buddy list, conversation windows, menus and dialogs
- `src/backend.c` / `src/backend.h` — account/buddy/message model and text state persistence
- `src/xmpp.c` / `src/xmpp.h` — optional libstrophe backend with worker thread and event queue
- `src/telegram.c` / `src/telegram.h` — optional TDLib JSON backend with worker thread and event queue
- `src/res/` — icons
- `CMakeLists.txt` — NAppGUI package lookup, project setup and private Telegram app credential validation
- `src/CMakeLists.txt` — `nap_desktop_app` and baked Telegram app definitions
- `telegram-app.example.json` — committed template for builder-supplied Telegram app ID/hash
- `telegram-app.json` — gitignored local build config baked into the binary by CMake
- `ask.sh` / `ask.d/` — install/build/run/clean tasks with built-in fallbacks when `ask.d/` is missing; task 6 cleans `build/` and `dist/`; task 7 installs XMPP libraries; task 8 installs NAppGUI plus all XMPP, Telegram and ActivityPub dependencies
- `build.sh` / `run.sh` — direct build and launch, including macOS `.app` bundles
- `.github/workflows/control.yml` — single CI entry point with mcclim-style tag resolution and Linux, macOS and Windows jobs; runs for repository owners `myridia` and `veto8`
- `.github/workflows/linux.yml` — Linux build and release with optional `tag`; writes `telegram-app.json` from `API_ID`/`API_HASH` secrets before compile
- `.github/workflows/mac.yml` — macOS ARM build and DMG release with optional `tag`; writes `telegram-app.json` from `API_ID`/`API_HASH` secrets before compile
- `.github/workflows/windows.yml` — Windows build and release with optional `tag`; installs TDLib through vcpkg, downloads the externpro libstrophe/libexpat/OpenSSL packages into `vendor/windows-deps`, writes `telegram-app.json` from `API_ID`/`API_HASH` secrets before compile, and releases the required runtime DLLs
- `plan.md` — saved implementation plan and roadmap
- `phirap.svg` — README logo

## Architecture
- The GUI depends only on `backend.h`.
- The XMPP backend uses libstrophe on a worker thread; it handles TLS/SASL login, roster, presence and direct messages, and pushes events to the GUI thread.
- The Telegram backend uses TDLib's JSON C API on a worker thread; it handles phone/bot-token/code/2FA login, chats and text messages, and pushes events to the GUI thread. `setTdlibParameters` fields must be inlined for TDLib 1.8.6+; a nested `parameters` object is ignored and produces `api_id = 0`.
- **Add Account...** asks for Telegram or XMPP. The Telegram login is a dialog with three steps (phone number or bot token, code, password only if needed). It runs on its own `CalLogin` worker and is polled by `phirap_update()`, so the window never blocks. After success the account is saved and the normal worker reuses the same TDLib database. Codes and passwords are never saved. A normal connect without a session never requests a code, and unknown numbers are never registered. Telegram app API ID/hash are baked in through a gitignored `telegram-app.json` copied from `telegram-app.example.json`; the API ID must be numeric and the hash 32 hex characters.
- `account.json` keeps a list of accounts with name, protocol, JID/identity, password (XMPP only), server and auto-connect flag; Telegram API ID/hash are baked at build time and are never written there. Account names are made unique automatically so the same name can be used for XMPP and Telegram accounts. All accounts can be connected at the same time: `backend.c` keeps one `Session` per account with its own worker, and every buddy belongs to one session. `cal_backend_create()` loads and `cal_backend_store()` saves status, buddies and recent messages in `state-xmpp.txt` / `state-xmpp-NAME.txt` or `state-telegram.txt` / `state-telegram-NAME.txt` under the user config directory. Secrets are stored in plain text with user-only permissions on Unix.
- TDLib session databases live under `~/.config/phirap/phirap-telegram-test-<hash>` on Unix and `%APPDATA%\Phirap\tdlib\...` on Windows; the suffix is a stable hash of identity plus baked API ID/hash, so the same account and build reuse one database.
- `phirap_update()` polls backend events on the NAppGUI ticker.
- Conversation windows are one per buddy, created on demand; they track the buddy handle so roster reordering does not retarget them.
- Planned backends: IRC, ActivityPub via Mastodon API, then raw ActivityPub; Nostr private chat (NIP-17), order still open.
- No libpurple3 adapter.

## Conventions
- No comments in code unless asked.
- No git commands; the user commits.
- No build, lint or run by the agent; the user builds and verifies.
- Apply `chown -R 1000:33` and `chmod -R g+w` after editing.
