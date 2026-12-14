/* The palette is the one place gradient colors live (DESIGN.md §4). Guard the
 * parts a call site depends on: a real pair per role, darker light variants,
 * no out-of-range reads, and the spacing scale. */
#include <cui/cui.h>

#include "mw_test.h"
#include "../src/ui/palette.h"

static int brightness(cui_color c)
{
    return (int)c.r + (int)c.g + (int)c.b;
}

int main(void)
{
    int role;
    mw_ui_gradient pair, light;
    mw_ui_glow glow;
    cui_color solid;

    MW_CHECK(MW_UI_SPACE_1 == 4);
    MW_CHECK(MW_UI_SPACE_2 == 8);
    MW_CHECK(MW_UI_SPACE_3 == 12);
    MW_CHECK(MW_UI_SPACE_4 == 16);
    MW_CHECK(MW_UI_SPACE_5 == 24);
    MW_CHECK(MW_UI_SPACE_6 == 32);

    for (role = 0; role < MW_UI_ROLE_COUNT; role++) {
        pair = mw_ui_gradient_of((mw_ui_role)role, 0);
        light = mw_ui_gradient_of((mw_ui_role)role, 1);

        MW_CHECK(pair.from.a == 255 && pair.to.a == 255);
        MW_CHECK(pair.from.r != pair.to.r || pair.from.g != pair.to.g ||
                 pair.from.b != pair.to.b);
        MW_CHECK(brightness(light.from) < brightness(pair.from));
        MW_CHECK(brightness(light.to) < brightness(pair.to));

        solid = mw_ui_solid((mw_ui_role)role, 0);
        MW_CHECK(solid.a == 255);
        MW_CHECK(solid.r != 0 || solid.g != 0 || solid.b != 0);

        /* One ladder per theme: the fill fades downward, and the light theme
         * is never stronger than the dark one. */
        {
            mw_ui_glow dark = mw_ui_glow_of((mw_ui_role)role, 0);
            mw_ui_glow lit = mw_ui_glow_of((mw_ui_role)role, 1);

            MW_CHECK(dark.edge.a > 0 && dark.edge.a < 255);
            MW_CHECK(dark.top.a >= dark.bottom.a);
            MW_CHECK(dark.glow.a > 0);
            MW_CHECK(lit.top.a <= dark.top.a);
            MW_CHECK(lit.edge.a > 0);
        }
    }

    /* Same for the ladder. */
    glow = mw_ui_glow_of((mw_ui_role)-1, 0);
    MW_CHECK(glow.edge.a == 0 && glow.glow.a == 0 && glow.top.a == 0 &&
             glow.bottom.a == 0);
    glow = mw_ui_glow_of(MW_UI_ROLE_COUNT, 1);
    MW_CHECK(glow.edge.a == 0 && glow.top.a == 0);

    /* One past the end and one before it must come back empty, not read the
     * neighbouring table row. */
    pair = mw_ui_gradient_of((mw_ui_role)-1, 0);
    MW_CHECK(pair.from.a == 0 && pair.to.a == 0);
    pair = mw_ui_gradient_of(MW_UI_ROLE_COUNT, 0);
    MW_CHECK(pair.from.a == 0 && pair.to.a == 0);

    return mw_test_failures ? 1 : 0;
}
