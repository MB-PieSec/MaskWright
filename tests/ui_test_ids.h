#ifndef MW_UI_TEST_IDS_H
#define MW_UI_TEST_IDS_H

#include <cui/cui_render.h>

/* CUI derives a switch's interactive widget id with a private salt. Probe a
 * throwaway frame so tests use the id the widget actually registers instead
 * of copying that salt. */
static cui_id ui_switch_id(const char *label)
{
    cui_sw_renderer *sw = cui_sw_create();
    cui_ctx *ui = cui_create(&(cui_ctx_desc){ .renderer = cui_sw_iface(sw) });
    bool value = false;
    cui_id id = 0;

    if (ui) {
        cui_begin_frame(ui, 1.0f / 60.0f);
        (void)cui_switch_ex(ui, label, &value, NULL);
        id = cui_last_id(ui);
        cui_end_frame(ui);
        cui_destroy(ui);
    }
    if (sw)
        cui_sw_destroy(sw);
    return id;
}

#endif /* MW_UI_TEST_IDS_H */
