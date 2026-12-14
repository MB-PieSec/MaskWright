#include <stdio.h>
#include <string.h>

#include "daemon_client.h"
#include "ui.h"

static void profiles_add(profiles_state *profiles)
{
    mw_profile *p;
    unsigned n = 1;
    int i;

    if (profiles->set.count >= MW_PROFILE_MAX)
        return;
    p = &profiles->set.items[profiles->set.count];
    memset(p, 0, sizeof *p);
    /* A fresh row gets a unique name so it stays valid without editing. */
    for (;;) {
        (void)snprintf(p->name, sizeof p->name, "profile%u", n);
        for (i = 0; i < (int)profiles->set.count; i++) {
            if (strcmp(profiles->set.items[i].name, p->name) == 0)
                break;
        }
        if (i == (int)profiles->set.count)
            break;
        n++;
    }
    p->tz_mode = MW_TZ_FOLLOW_IP;
    profiles->set.count++;
}

static void profiles_remove(profiles_state *profiles, size_t index)
{
    size_t i;

    if (index >= profiles->set.count)
        return;
    for (i = index; i + 1 < profiles->set.count; i++)
        profiles->set.items[i] = profiles->set.items[i + 1];
    profiles->set.count--;
}

void draw_profiles(cui_ctx *ui, const char *socket_path,
                   dashboard_state *dashboard)
{
    profiles_state *profiles = &dashboard->profiles;
    const char *tz_items[] = { text.tz_follow_ip, text.tz_system,
                               text.tz_custom };
    size_t delete_at = SIZE_MAX; /* SIZE_MAX means "none" */
    size_t i;

    cui_scroll(ui, .id = "profiles", .height = CUI_PX(480),
               .width = CUI_FILL) {
        cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
            cui_heading(ui, text.profiles, 2);
            cui_secondary(ui, text.profiles_description);

            if (!profiles->ok) {
                cui_alert(ui, text.profiles_unavailable,
                          .tone = CUI_TONE_DANGER);
            } else {
                /* The actions sit at the top: a long list pushes a trailing
                 * button out of the scroll view. */
                bool can_add = profiles->set.count < MW_PROFILE_MAX;

                cui_row(ui, .gap = 8, .width = CUI_FILL) {
                    if (cui_button(ui, text.profiles_save,
                                   .variant = CUI_BUTTON_PRIMARY)) {
                        int rc = write_profiles(socket_path, &profiles->set);

                        profiles->notice = rc == 1 ? text.profiles_saved :
                                           rc < 0 ? text.profiles_invalid :
                                                    text.profiles_unavailable;
                        profiles->notice_tone = rc == 1 ? CUI_TONE_INFO :
                                                          CUI_TONE_DANGER;
                        if (rc == 1)
                            (void)read_profiles(socket_path, profiles);
                    }
                    if (can_add &&
                        cui_button(ui, text.profiles_add,
                                   .variant = CUI_BUTTON_SECONDARY))
                        profiles_add(profiles);
                }
                if (profiles->notice)
                    cui_alert(ui, profiles->notice,
                              .tone = profiles->notice_tone);

                if (profiles->set.count == 0)
                    cui_secondary(ui, text.profiles_empty);

                for (i = 0; i < profiles->set.count; i++) {
                    mw_profile *p = &profiles->set.items[i];
                    char card[16];
                    char id[32];
                    int mode = (int)p->tz_mode;

                    (void)snprintf(card, sizeof card, "p%u", (unsigned)i);
                    cui_card(ui, .id = card, .pad = 12, .gap = 8,
                             .width = CUI_FILL) {
                        (void)snprintf(id, sizeof id, "p%u_name", (unsigned)i);
                        cui_input(ui, id, p->name, sizeof p->name,
                                  .label = text.profile_name);
                        (void)snprintf(id, sizeof id, "p%u_ip", (unsigned)i);
                        cui_input(ui, id, p->expect_ip, sizeof p->expect_ip,
                                  .label = text.profile_expect_ip,
                                  .placeholder = "203.0.113.7");
                        (void)snprintf(id, sizeof id, "p%u_cc", (unsigned)i);
                        cui_input(ui, id, p->country, sizeof p->country,
                                  .label = text.profile_country,
                                  .placeholder = "DE");
                        (void)snprintf(id, sizeof id, "p%u_mode", (unsigned)i);
                        if (cui_select(ui, id, tz_items, 3, &mode,
                                       .label = text.profile_tz_mode))
                            p->tz_mode = (mw_tz_mode)mode;
                        if (p->tz_mode == MW_TZ_CUSTOM) {
                            (void)snprintf(id, sizeof id, "p%u_tz",
                                           (unsigned)i);
                            cui_input(ui, id, p->tz, sizeof p->tz,
                                      .label = text.profile_tz,
                                      .placeholder = "Europe/Berlin");
                        }
                        (void)snprintf(id, sizeof id, "p%u_locale",
                                       (unsigned)i);
                        cui_input(ui, id, p->locale, sizeof p->locale,
                                  .label = text.profile_locale,
                                  .placeholder = "en_US.UTF-8");
                        (void)snprintf(id, sizeof id, "%s###p%u",
                                       text.profiles_remove, (unsigned)i);
                        if (cui_button(ui, id,
                                       .variant = CUI_BUTTON_SECONDARY))
                            delete_at = i;
                    }
                }
            }
        }
    }

    /* Outside the CUI blocks: removing mid-frame would shift the widget ids. */
    if (delete_at != SIZE_MAX)
        profiles_remove(profiles, delete_at);
}
