/* Windows build smoke test (M12.1): proves CUI opens a window on Windows
 * (native or MinGW-w64 cross-build) before the full UI is ported. The real
 * framed UI (src/ui) stays Linux-only until the Windows backends land
 * (M12.2+); this target exists so the Windows toolchain path is exercised
 * from the first Windows milestone on. */
#include <cui/cui_app.h>
#include <mw/branding.h>

static void frame(cui_ctx *ui, void *user)
{
    (void)user;
    cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
        cui_heading(ui, MW_PRODUCT_NAME, 1);
        cui_secondary(ui, "Windows build smoke test (M12.1).");
        cui_secondary(ui,
                      "CUI opened this window. The full application "
                      "follows with the Windows backends.");
        if (cui_button(ui, "Close"))
            cui_app_quit(NULL);
    }
}

int main(void)
{
    return cui_app_run(&(cui_app_desc){ .title = MW_PRODUCT_NAME,
                                        .width = 900,
                                        .height = 600 },
                       frame, NULL);
}
