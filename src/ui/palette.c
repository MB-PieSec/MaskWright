/* Starting values from DESIGN.md §4, in one place. Tune them by eye against
 * docs/screenshots/, never by editing colors at a call site. */
#include <string.h>

#include "palette.h"

typedef struct mw_ui_oklch {
    float l, c, h;
} mw_ui_oklch;

static const mw_ui_oklch pairs[MW_UI_ROLE_COUNT][2] = {
    /* from                       to */
    { { 0.66f, 0.20f, 285.0f }, { 0.68f, 0.16f, 235.0f } }, /* BRAND */
    { { 0.78f, 0.18f, 155.0f }, { 0.74f, 0.13f, 200.0f } }, /* ACTIVE */
    { { 0.80f, 0.16f, 85.0f }, { 0.75f, 0.16f, 55.0f } },   /* PAUSED */
    { { 0.70f, 0.20f, 28.0f }, { 0.64f, 0.22f, 5.0f } },    /* BLOCKED */
    { { 0.62f, 0.02f, 265.0f }, { 0.48f, 0.02f, 265.0f } }, /* INACTIVE */
};

/* Darkening for the light theme: the same hues, lower lightness, so text over
 * a gradient keeps contrast on a light background. */
#define MW_UI_LIGHT_DROP 0.18f
#define MW_UI_LIGHT_FLOOR 0.30f

static cui_color resolve(const mw_ui_oklch *v, int light)
{
    float l = light ? v->l - MW_UI_LIGHT_DROP : v->l;

    if (l < MW_UI_LIGHT_FLOOR)
        l = MW_UI_LIGHT_FLOOR;
    return cui_oklch(l, v->c, v->h, 1.0f);
}

mw_ui_gradient mw_ui_gradient_of(mw_ui_role role, int light)
{
    mw_ui_gradient g;
    const mw_ui_oklch *p;

    memset(&g, 0, sizeof g);
    if (role < 0 || role >= MW_UI_ROLE_COUNT)
        return g;
    p = pairs[role];
    g.from = resolve(&p[0], light);
    g.to = resolve(&p[1], light);
    return g;
}

cui_color mw_ui_solid(mw_ui_role role, int light)
{
    mw_ui_gradient g = mw_ui_gradient_of(role, light);

    return cui_mix(g.from, g.to, 0.5f);
}

/* The ladder the hero card was tuned with (see docs/screenshots). Weak enough
 * that the gradient headline keeps its contrast on top of the fill. The light
 * theme needs a much fainter fill: the same alpha over white reads as a solid
 * pastel card. */
static const float ladder[2][4] = {
    /* edge, glow, top, bottom */
    { 0.40f, 0.20f, 0.20f, 0.03f }, /* dark */
    { 0.40f, 0.10f, 0.12f, 0.02f }, /* light */
};

mw_ui_glow mw_ui_glow_of(mw_ui_role role, int light)
{
    mw_ui_glow v;
    mw_ui_gradient g = mw_ui_gradient_of(role, light);
    const float *a = ladder[light ? 1 : 0];

    v.edge = cui_alpha(g.from, a[0]);
    v.glow = cui_alpha(g.from, a[1]);
    v.top = cui_alpha(g.from, a[2]);
    v.bottom = cui_alpha(g.to, a[3]);
    return v;
}
