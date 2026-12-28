# Agents7.md — phirap

Project facts (stack, structure, architecture) are in `AGENTS.md`, the roadmap and checkpoints in `plan.md`.

- `pages/public/index.html` is the static project page, with its assets in `pages/public/img/`. Keep it in sync with `README.md`, mainly the protocol table.
- `pages/public/img/phirap.svg` is a copy of the root `phirap.svg`; change both together.
- The project was called Calantas until 2026-12-28. The old name stays on purpose in `i_old_config_dir()`, `i_move_entry()` (`src/backend.c`), `i_migrate_database()` (`src/telegram.c`) and `.gitignore`; the C prefixes `cal_` / `CAL_` are unchanged.
- `i_move_old_config()` runs first in `cal_backend_create()`. NAppGUI creates the new config folder itself for `log.txt`, so the move works per file: it never overwrites, and moves `account.json` last, which marks the move as finished.
- `src/res/logo48.ico`, `logo256.ico` (BMP entries) and `logo.icns` are made from `phirap.svg`; change them together.
- Every window except About gets the shared log through `i_layout_with_log()` (`src/gui.c`); call `i_release_log()` before `window_destroy()`. Write to it with `i_log()`, or with `i_set_status()` for the status line plus the log. Never log passwords, codes, tokens or message text.
- `settings.txt` in the config folder holds `show_log=0|1`; the log is on when the file is missing.
