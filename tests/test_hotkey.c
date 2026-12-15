/* Panic hotkey (M11.5): the combo parser. The grab itself needs a live X
 * display and is verified by hand under Xephyr; what must never happen is
 * accepting a combo with no modifier (it would swallow a plain keypress
 * system-wide). */
#define main hotkey_main_unused
#include "../src/hotkey/main.c"
#undef main

#include "mw_test.h"

int main(void)
{
    unsigned mods;
    KeySym ks;

    MW_CHECK(parse_combo("Super+Shift+P", &mods, &ks) == 1);
    MW_CHECK(mods == (Mod4Mask | ShiftMask));
    MW_CHECK(ks == (KeySym)'P');

    MW_CHECK(parse_combo("super+shift+p", &mods, &ks) == 1);
    MW_CHECK(mods == (Mod4Mask | ShiftMask));
    MW_CHECK(ks == (KeySym)'p');

    MW_CHECK(parse_combo(" Ctrl + Alt + Delete ", &mods, &ks) == 1);
    MW_CHECK(mods == (ControlMask | Mod1Mask));
    MW_CHECK(ks == XK_Delete);

    MW_CHECK(parse_combo("Alt+F5", &mods, &ks) == 1);
    MW_CHECK(mods == Mod1Mask);
    MW_CHECK(ks == XK_F5);

    MW_CHECK(parse_combo("Control+Shift+Escape", &mods, &ks) == 1);
    MW_CHECK(mods == (ControlMask | ShiftMask));
    MW_CHECK(ks == XK_Escape);

    /* No modifier: refused, always. */
    MW_CHECK(parse_combo("P", &mods, &ks) == 0);
    MW_CHECK(parse_combo("F5", &mods, &ks) == 0);

    MW_CHECK(parse_combo("", &mods, &ks) == 0);
    MW_CHECK(parse_combo(NULL, &mods, &ks) == 0);
    MW_CHECK(parse_combo("Super+", &mods, &ks) == 0);
    MW_CHECK(parse_combo("+P", &mods, &ks) == 0);
    MW_CHECK(parse_combo("Super++P", &mods, &ks) == 0);
    MW_CHECK(parse_combo("Hyper+P", &mods, &ks) == 0);
    MW_CHECK(parse_combo("Super+NoSuchKeyXYZ", &mods, &ks) == 0);
    MW_CHECK(parse_combo("Super+Shift+", &mods, &ks) == 0);

    return mw_test_failures ? 1 : 0;
}
