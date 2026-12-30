# Simplified Chinese fork (branch `zh-cn`)

Fork of [jamesst20/OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu) (`leonida-menu` @ `024b566`, v0.7.0),
maintained in [Savues/OpenLeonidaMenu](https://github.com/Savues/OpenLeonidaMenu/tree/zh-cn).
Rebased onto upstream `eaeed01` (2026-12-30); the old 024b566-based history is in the `archive/zh-cn-024b566` branch (also see PR #82 / #83 on upstream). Commits on top of `eaeed01`:

| Commit | What | Why |
|---|---|---|
| `1be7904` | **English / 简体中文 language switch.** A small lookup layer in `base/` (`ol::Translated`, FNV-1a hash table, `{}` placeholders, numbers as `#`) called at the six places where text is shown (html, help, keyboard, explanation, wheel labels, search). Dictionary in `menu/lang/zh_cn.json` (3,486 entries) compiled by `menu/lang/make_tables.py` into `zh_cn.cpp`. Setting `Settings Menu → Language` = 简体中文 (default) or English. Chinese needs the game itself in Chinese (`$font11`). | Chinese players asked for a translated menu; the fork `charles0568/OpenLeonidaMenu` had one for v0.6.2, this ports it to v0.7.0 (simplified only). |
| `6102546` | **`Police ignore me` no longer stops wanted stars.** `frame()` used to also call `crimesIgnore` (`_SET_DISABLE_PLAYER_WANTED_LEVEL`) every frame while ignoring police; now only `Crimes add no stars` (and `Incognito`) does that. | With the old coupling, crimes never raised stars while the switch was on; Leonida's "Police ignore me" raises stars normally and only keeps police from acting. |
| `cefaebf` | **Loader stays in the background after the game exits**, waiting for the next run and loading into it (fresh `LoaderLock` per visit, no 5/15-minute give-up and no "send it again" toast). Manual handover to a newer build still wins. | Same behaviour as a resident subtitle payload: no need to send the menu again after restarting the game. |
| `78b4996` | **`Open doors (parked cars)` shuts the doors again when switched off.** It used to have only the `if (doorsOpen)` branch; now it is a `TrafficSwitch` with `shutParked` as undo (60 m, once). | Turning the switch off left every door it opened open; Leonida closes them. |

Tests: `make test` (menu 645 tests incl. new ones in `test_language.cpp`, `test_wanted.cpp`, `test_nearby.cpp`;
base 438 incl. `test_translation.cpp`). Build: a PS5 payload SDK plus clang/lld and LLVM tools (`make release PS5_PAYLOAD_SDK=<path>`).
