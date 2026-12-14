#include <stdio.h>
#include <string.h>

#include "daemon_client.h"
#include "ui.h"

void draw_event_log(cui_ctx *ui, const char *socket_path,
                    dashboard_state *dashboard)
{
    char lines[MW_JSON_STR_MAX];
    char *line;
    size_t count = 0;

    (void)socket_path;

    (void)snprintf(lines, sizeof lines, "%s", dashboard->events);
    line = lines;

    cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
        cui_heading(ui, text.event_log, 2);
        cui_secondary(ui, text.event_log_description);
        if (cui_button(ui, text.refresh, .variant = CUI_BUTTON_SECONDARY))
            dashboard->refresh_now = 1;

        if (!dashboard->events_ok) {
            cui_alert(ui, text.events_unavailable, .tone = CUI_TONE_DANGER);
        } else {
            cui_scroll(ui, .id = "events", .height = CUI_PX(360),
                       .width = CUI_FILL, .gap = 4, .fade_edges = true) {
                while (line && *line && count < MW_UI_MAX_EVENT_LINES) {
                    char *nl = strchr(line, '\n');

                    if (nl)
                        *nl = '\0';
                    if (line[0]) {
                        cui_secondary(ui, line);
                        count++;
                    }
                    if (!nl)
                        break;
                    line = nl + 1;
                }
                if (count == 0)
                    cui_secondary(ui, text.no_events);
            }
        }
    }
}
