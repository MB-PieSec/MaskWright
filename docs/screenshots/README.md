# UI screenshots

Generated, never hand-edited:

    scripts/ui_shots.sh

Each image renders one fixed state from `src/ui/demo.c` selected by
`MW_UI_DEMO_STATE`, and CUI writes it with `CUI_SCREENSHOT`. In that mode the UI
opens no daemon socket, so the pictures do not need a running daemon.

The data is made up: every address comes from the documentation ranges
(RFC 5737) and the event lines are invented.

These are the "before" pictures for the redesign work in `DESIGN.md`. Re-run the
script after any UI change and look at the diff before committing.
