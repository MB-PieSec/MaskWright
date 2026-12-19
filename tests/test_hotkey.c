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

    /* Detectable auto-repeat (BUG-059): one panic per physical press; held
     * repeat KeyPress events without a release must not fire again. */
    {
        hotkey_press_state press;
        const unsigned want = Mod4Mask | ShiftMask;
        const KeyCode key = 33;
        int detectable = 1;

        /* Fresh-state checks: wrong modifiers/key never fire, while the
         * CapsLock/NumLock extras grabbed alongside still do. */
        memset(&press, 0, sizeof press);
        MW_CHECK(hotkey_key_event(KeyPress, key, Mod4Mask, 1, key, want,
                                  detectable, &press) == 0);
        MW_CHECK(press.pressed == 0);
        MW_CHECK(hotkey_key_event(KeyPress, key + 1, want, 2, key, want,
                                  detectable, &press) == 0);
        MW_CHECK(press.pressed == 0);
        MW_CHECK(hotkey_key_event(KeyPress, key, want | LockMask, 3, key,
                                  want, detectable, &press) == 1);
        MW_CHECK(press.pressed == 1);
        MW_CHECK(hotkey_key_event(KeyRelease, key, want, 4, key, want,
                                  detectable, &press) == 0);
        MW_CHECK(hotkey_key_event(KeyPress, key, want | Mod2Mask, 5, key,
                                  want, detectable, &press) == 1);
        MW_CHECK(hotkey_key_event(KeyRelease, key, want, 6, key, want,
                                  detectable, &press) == 0);
        MW_CHECK(hotkey_key_event(KeyPress, key,
                                  want | LockMask | Mod2Mask, 7, key, want,
                                  detectable, &press) == 1);
        MW_CHECK(hotkey_key_event(KeyRelease, key, want, 8, key, want,
                                  detectable, &press) == 0);

        /* Held repeat KeyPress events without a release do not re-fire. */
        MW_CHECK(hotkey_key_event(KeyPress, key, want, 10, key, want,
                                  detectable, &press) == 1);
        MW_CHECK(press.pressed == 1);
        MW_CHECK(hotkey_key_event(KeyPress, key, want, 20, key, want,
                                  detectable, &press) == 0);
        MW_CHECK(hotkey_key_event(KeyRelease, key, want, 40, key, want,
                                  detectable, &press) == 0);
        MW_CHECK(press.pressed == 0);
        MW_CHECK(hotkey_key_event(KeyPress, key, want, 50, key, want,
                                  detectable, &press) == 1);
    }

    /* Servers without detectable repeat send release+press pairs at the same
     * timestamp; only the initial press and a later physical press fire. */
    {
        hotkey_press_state press;
        const unsigned want = ControlMask;
        const KeyCode key = 50;
        Time t;
        int detectable = 0;

        memset(&press, 0, sizeof press);
        MW_CHECK(hotkey_key_event(KeyPress, key, want, 100, key, want,
                                  detectable, &press) == 1);
        for (t = 200; t < 260; t += 10) {
            MW_CHECK(hotkey_key_event(KeyRelease, key, want, t, key, want,
                                      detectable, &press) == 0);
            MW_CHECK(hotkey_key_event(KeyPress, key, want, t, key, want,
                                      detectable, &press) == 0);
        }
        MW_CHECK(hotkey_key_event(KeyRelease, key, want, 300, key, want,
                                  detectable, &press) == 0);
        MW_CHECK(hotkey_key_event(KeyPress, key, want, 305, key, want,
                                  detectable, &press) == 1);
        MW_CHECK(hotkey_key_event(KeyPress, key, want, 306, key, want,
                                  detectable, &press) == 0);
    }

    printf("hotkey: SKIP live X11 grab/panic delivery (no X display in unit tier; parser and repeat logic covered)\n");
    return mw_test_failures ? 1 : 0;
}
