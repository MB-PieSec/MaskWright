#include <cui/cui.h>
#include <cui/cui_app.h>
#include <mw/branding.h>
#include <mw/version.h>

int main(void)
{
    cui_app *app = cui_app_create(&(cui_app_desc){
        .title = MW_PRODUCT_NAME, .width = 480, .height = 320 });
    if (!app) return 1;

    while (cui_app_frame(app)) {
        cui_ctx *ui = cui_app_ui(app);
        cui_column(ui, .pad = 32, .gap = 16, .width = CUI_FILL) {
            cui_heading(ui, MW_PRODUCT_NAME, 2);
            cui_secondary(ui, "Hello window.");
            cui_textf(ui, "Version %s", mw_version());
        }
    }
    cui_app_destroy(app);
    return 0;
}
