#ifndef MW_UI_PALETTE_H
#define MW_UI_PALETTE_H

#include <cui/cui.h>

/* The only spacing values allowed (DESIGN.md §3.3). Card and control corners
 * come from the theme's radius_surface / radius_control, not from here. */
enum {
    MW_UI_SPACE_1 = 4,
    MW_UI_SPACE_2 = 8,
    MW_UI_SPACE_3 = 12,
    MW_UI_SPACE_4 = 16,
    MW_UI_SPACE_5 = 24,
    MW_UI_SPACE_6 = 32
};

/* The one place gradient colors live (DESIGN.md §4). Every role is a pair so
 * gradient text, edges and tints all come from the same values. */
typedef enum mw_ui_role {
    MW_UI_BRAND = 0, /* wordmark, accents */
    MW_UI_ACTIVE,    /* protected, armed */
    MW_UI_PAUSED,    /* paused by user */
    MW_UI_BLOCKED,   /* blocked, panic */
    MW_UI_INACTIVE,  /* off, not armed */
    MW_UI_ROLE_COUNT
} mw_ui_role;

typedef struct mw_ui_gradient {
    cui_color from;
    cui_color to;
} mw_ui_gradient;

/* One alpha ladder for every glowing surface, so a card's fill, edge and glow
 * can never disagree (DESIGN.md §4). Alphas are part of the palette; a call
 * site never picks its own. */
typedef struct mw_ui_glow {
    cui_color edge;   /* 1px border */
    cui_color glow;   /* soft shadow behind the surface */
    cui_color top;    /* gradient fill, top edge */
    cui_color bottom; /* gradient fill, bottom edge */
} mw_ui_glow;

/* light != 0 gives the darker variants the light theme needs. */
mw_ui_gradient mw_ui_gradient_of(mw_ui_role role, int light);
mw_ui_glow mw_ui_glow_of(mw_ui_role role, int light);
/* The pair's midpoint, for icons, dots and borders that take one color. */
cui_color mw_ui_solid(mw_ui_role role, int light);

#endif /* MW_UI_PALETTE_H */
