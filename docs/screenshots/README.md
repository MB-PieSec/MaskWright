# UI screenshots

Generated, never hand-edited:

    scripts/ui_shots.sh

Each image renders one fixed state from `src/ui/demo.c` selected by
`MW_UI_DEMO_STATE`, and CUI writes it with `CUI_SCREENSHOT`. In that mode the UI
opens no daemon socket, so the pictures do not need a running daemon.

The data is made up: every address comes from the documentation ranges
(RFC 5737) and the event lines are invented.

The window is 1100 x 720, the shell default since R4. These are the "before"
pictures for the redesign work in `DESIGN.md`. Re-run the script after any UI
change and look at the diff before committing.

`hero-c-dark.png` and `hero-c-light.png` are the only hand-made ones: the option C
hero surface (R3, the chosen gradient approach), rendered by a throwaway program in
`/tmp`, not by the script above. They record the tuned alphas in
`src/ui/palette.c`; R5 replaces them with real screenshots of the dashboard.
