# UI screenshots

Generated, never hand-edited:

    scripts/ui_shots.sh

Each image renders one fixed state from `src/ui/demo.c` selected by
`MW_UI_DEMO_STATE`, and CUI writes it with `CUI_SCREENSHOT`. In that mode the UI
opens no daemon socket, so the pictures do not need a running daemon.

The data is made up: every address comes from the documentation ranges
(RFC 5737/3849) and the event lines are invented.

Captures, since R9 (the full matrix of observability):

- 45 demo states × {1280x800 dark, 1280x800 light, 900x600 dark, 900x600 light}
  = 180 images (plus the two hand-made hero images below). Names: `<state>.png`, `<state>-light.png`, `<state>-min.png`,
  `<state>-min-light.png`.
- States: the eight dashboard states (including `dashboard-loading` and
  `dashboard-reduced-motion`), the event log normal/empty/loading/unsafe,
  settings kill-switch/DNS/network/appearance/timezone/unsaved/loading/unreachable,
  profiles normal/empty/loading/unsaved, rules normal/empty/loading/unsaved,
  apps normal/empty/loading/unsaved, browser normal/empty/loading/unsaved,
  and history normal/empty/loading/unlocked/unreachable/list/mismatch
  (`eventlog-unsafe-empty` and `settings-network-unsaved` are also rendered).

The shell default is 1100 x 720 (R4); the script sizes the window per capture
via `MW_UI_WINDOW_SIZE`. On a display smaller than 1280x800 the script starts
a nested Xephyr (1600x1000) for the run; set `MW_UI_SHOTS_NESTED=0` to use the
current display as-is. Re-run the script after any UI change and look at the
diff before committing.

`hero-c-dark.png` and `hero-c-light.png` are the only hand-made ones: the option C
hero surface (R3, the chosen gradient approach), rendered by a throwaway program in
`/tmp`, not by the script above. They record the tuned alphas in
`src/ui/palette.c`; R5 replaces them with real screenshots of the dashboard.
