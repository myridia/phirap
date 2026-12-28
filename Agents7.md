# Agents7.md — phirap

Project facts (stack, structure, architecture) are in `AGENTS.md`, the roadmap and checkpoints in `plan.md`.

- `pages/public/index.html` is the static project page, with its assets in `pages/public/img/`. Keep it in sync with `README.md`, mainly the protocol table.
- `pages/public/img/phirap.svg` is a copy of the root `phirap.svg`; change both together.
- The project was called Calantas until 2026-12-28. The old name stays on purpose in `i_old_config_dir()`, `i_move_entry()` (`src/backend.c`), `i_migrate_database()` (`src/telegram.c`) and `.gitignore`; the C prefixes `cal_` / `CAL_` are unchanged.
- `i_move_old_config()` runs first in `cal_backend_create()`. NAppGUI creates the new config folder itself for `log.txt`, so the move works per file: it never overwrites, and moves `account.json` last, which marks the move as finished.
- `src/res/logo48.ico`, `logo256.ico` (BMP entries) and `logo.icns` are made from `phirap.svg`; change them together.
- Every window except About gets the shared log through `i_layout_with_log()` (`src/gui.c`); call `i_release_log()` before `window_destroy()`. Write to it with `i_log()`, or with `i_set_status()` for the status line plus the log. Never log passwords, codes, tokens or message text.
- `settings.txt` in the config folder holds `show_log=0|1`; the log is on when the file is missing.
- The Accounts menu holds 16 fixed items that `i_refresh_accounts_menu()` fills, shows or hides; call it after any account change. Items are never deleted, because a click handler may still be running on one.
- The entries of the status dropdown are in the same order as `cal_status_t`.
- Telegram login errors are turned into plain sentences in `i_login_error()` (`src/telegram.c`); add new TDLib error names there. Never log raw TDLib JSON: it holds the phone number.
- `i_thread_main()` (`src/telegram.c`) sets TDLib's log level to 1 (errors only) before creating the client. The TDLib default floods the terminal and can show private data; raise it only while debugging.
- The buddy list is our own drawn `View` (`i_OnListDraw()` in `src/gui.c`), not a `TableView`: photo or status icon, name, status text, mouse-over details. Telegram photos come from TDLib's own files; XMPP photos (vCard) are saved in `photos/` in the config folder. Pictures come from other people: always load them through `i_load_photo()`, which checks type, size and completeness first, because NAppGUI does not handle damaged images.
- Text size (`text_size=0..3` in `settings.txt`): create controls with `i_new_label()`, `i_new_button()`, `i_new_check()`, `i_new_edit()`, `i_new_multiline()`, `i_new_table()`, `i_new_textview()`, size windows with `i_window_size()`, and multiply fixed widths and heights by `i_scale`. Menus and dropdowns have no font function in NAppGUI and keep the system size.
