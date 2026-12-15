#include <stdio.h>
#include <string.h>

#include "daemon_client.h"
#include "palette.h"
#include "ui.h"

static void rules_add(rules_state *rules)
{
    mw_rule *r;

    if (rules->set.count >= MW_RULE_MAX)
        return;
    r = &rules->set.items[rules->set.count];
    memset(r, 0, sizeof *r);
    r->match = MW_RULE_SITE;
    r->action = MW_RULE_BLOCK;
    rules->row_id[rules->set.count] = rules->next_id++;
    rules->set.count++;
    rules->dirty = 1;
}

static void rules_remove(rules_state *rules, size_t index)
{
    size_t i;

    if (index >= rules->set.count)
        return;
    for (i = index; i + 1 < rules->set.count; i++) {
        rules->set.items[i] = rules->set.items[i + 1];
        rules->row_id[i] = rules->row_id[i + 1];
    }
    rules->set.count--;
    rules->dirty = 1;
}

/* Order is the rule's meaning (first match wins), so moving is a plain swap. */
static void rules_move(rules_state *rules, size_t index, int delta)
{
    size_t other;
    mw_rule tmp;
    unsigned id;

    if (delta < 0 ? index == 0 : index + 1 >= rules->set.count)
        return;
    other = delta < 0 ? index - 1 : index + 1;
    tmp = rules->set.items[index];
    rules->set.items[index] = rules->set.items[other];
    rules->set.items[other] = tmp;
    id = rules->row_id[index];
    rules->row_id[index] = rules->row_id[other];
    rules->row_id[other] = id;
    rules->dirty = 1;
}

/* First read of the rule list (DESIGN 7). */
static void rules_loading(cui_ctx *ui)
{
    cui_card(ui, .id = "rules-loading", .pad = MW_UI_SPACE_4,
             .gap = MW_UI_SPACE_3, .width = CUI_FILL) {
        cui_skeleton_group(ui, .dither = true) {
            cui_skeleton(ui, CUI_PCT(30), 20);
            cui_skeleton(ui, CUI_FILL, 12);
            cui_skeleton(ui, CUI_FILL, 36);
            cui_skeleton(ui, CUI_FILL, 36);
        }
        cui_secondary(ui, text.loading);
    }
}

void draw_rules(cui_ctx *ui, const char *socket_path,
                dashboard_state *dashboard)
{
    rules_state *rules = &dashboard->rules;
    const char *match_items[] = { text.rule_match_site,
                                  text.rule_match_domain,
                                  text.rule_match_app,
                                  text.rule_match_cgroup };
    const char *action_items[] = { text.rule_action_profile,
                                   text.rule_action_ip,
                                   text.rule_action_block,
                                   text.rule_action_direct };
    size_t delete_at = SIZE_MAX;
    size_t move_at = SIZE_MAX;
    int move_delta = 0;
    size_t i;

    cui_column(ui, .pad = MW_UI_SPACE_5, .gap = MW_UI_SPACE_3,
               .width = CUI_FILL) {
        cui_row(ui, .width = CUI_FILL, .gap = MW_UI_SPACE_3,
                .align = CUI_ALIGN_CENTER) {
            cui_heading(ui, text.rules, 2);
            if (rules->dirty)
                cui_badge(ui, text.unsaved, .tone = CUI_TONE_WARNING);
            cui_spacer(ui);
            if (rules->ok && rules->set.count < MW_RULE_MAX) {
                if (cui_button(ui, text.rules_add,
                               .variant = CUI_BUTTON_SECONDARY))
                    rules_add(rules);
            }
        }
        cui_secondary(ui, text.rules_description);

        if (!rules->checked) {
            rules_loading(ui);
        } else if (!rules->ok) {
            cui_alert(ui, text.rules_unavailable, .tone = CUI_TONE_DANGER);
        } else {
            if (rules->set.count == 0 &&
                cui_empty_state(ui, text.rules_empty,
                                .icon = CUI_ICON_FILTER,
                                .action = text.rules_add))
                rules_add(rules);

            for (i = 0; i < rules->set.count; i++) {
                mw_rule *r = &rules->set.items[i];
                unsigned rid = rules->row_id[i];
                char card[24];
                char id[64];
                char title[32];
                int match = (int)r->match;
                int action = (int)r->action;

                (void)snprintf(card, sizeof card, "rule-%u", rid);
                (void)snprintf(title, sizeof title, text.rule_title_format,
                               i + 1);
                cui_card(ui, .id = card, .pad = MW_UI_SPACE_4,
                         .gap = MW_UI_SPACE_3, .width = CUI_FILL) {
                    cui_row(ui, .width = CUI_FILL, .gap = MW_UI_SPACE_2,
                            .align = CUI_ALIGN_CENTER) {
                        cui_heading(ui, title, 3);
                        cui_spacer(ui);
                        (void)snprintf(id, sizeof id, "%s###up-%u",
                                       text.rules_move_up, rid);
                        if (cui_button(ui, id, .variant = CUI_BUTTON_OUTLINE,
                                       .disabled = i == 0)) {
                            move_at = i;
                            move_delta = -1;
                        }
                        (void)snprintf(id, sizeof id, "%s###down-%u",
                                       text.rules_move_down, rid);
                        if (cui_button(ui, id, .variant = CUI_BUTTON_OUTLINE,
                                       .disabled = i + 1 == rules->set.count)) {
                            move_at = i;
                            move_delta = 1;
                        }
                        (void)snprintf(id, sizeof id, "%s###rule-%u",
                                       text.rules_remove, rid);
                        if (cui_button(ui, id, .variant = CUI_BUTTON_OUTLINE))
                            delete_at = i;
                    }
                    cui_label(ui, text.rule_match);
                    (void)snprintf(id, sizeof id, "r%u_match", rid);
                    if (cui_segmented(ui, id, match_items, 4, &match,
                                      .full_width = true)) {
                        r->match = (mw_rule_match)match;
                        rules->dirty = 1;
                    }
                    (void)snprintf(id, sizeof id, "r%u_pattern", rid);
                    if (cui_input(ui, id, r->pattern, sizeof r->pattern,
                                  .label = text.rule_pattern,
                                  .placeholder = text.rule_pattern_hint) &
                        CUI_CHANGED)
                        rules->dirty = 1;
                    cui_label(ui, text.rule_action);
                    (void)snprintf(id, sizeof id, "r%u_action", rid);
                    if (cui_segmented(ui, id, action_items, 4, &action,
                                      .full_width = true)) {
                        r->action = (mw_rule_action)action;
                        rules->dirty = 1;
                    }
                    if (r->action == MW_RULE_REQUIRE_PROFILE ||
                        r->action == MW_RULE_REQUIRE_IP) {
                        (void)snprintf(id, sizeof id, "r%u_target", rid);
                        if (cui_input(ui, id, r->target,
                                      sizeof r->target,
                                      .label = text.rule_target,
                                      .placeholder =
                                          r->action == MW_RULE_REQUIRE_PROFILE
                                              ? text.rule_target_profile_hint
                                              : text.rule_target_ip_hint) &
                            CUI_CHANGED)
                            rules->dirty = 1;
                    }
                    /* The profile's timezone mode is this site's timezone
                     * setting (M8.4); per-site application is the browser
                     * extension's job (M10.3). Shown read-only here. */
                    if (r->action == MW_RULE_REQUIRE_PROFILE &&
                        rules->profiles_ok) {
                        size_t pi;

                        for (pi = 0; pi < rules->profiles.set.count; pi++) {
                            const mw_profile *p =
                                &rules->profiles.set.items[pi];

                            if (strcmp(p->name, r->target) == 0) {
                                char line[192];
                                const char *what =
                                    p->tz_mode == MW_TZ_CUSTOM
                                        ? p->tz
                                        : p->tz_mode == MW_TZ_SYSTEM
                                              ? text.tz_system
                                              : text.tz_follow_ip;

                                (void)snprintf(line, sizeof line,
                                               text.rule_tz_format, what);
                                cui_secondary(ui, line);
                                break;
                            }
                        }
                    }
                }
            }

            cui_secondary(ui, text.rules_enforced_hint);
            if (rules->notice)
                cui_alert(ui, rules->notice, .tone = rules->notice_tone);
            if (rules->set.count > 0 || rules->dirty) {
                cui_row(ui, .justify = CUI_JUSTIFY_END) {
                    if (cui_button(ui, text.rules_save,
                                   .variant = CUI_BUTTON_PRIMARY,
                                   .disabled = !rules->dirty)) {
                        int rc = write_rules(socket_path, &rules->set);

                        if (rc == 1) {
                            cui_toast(ui, text.rules_saved,
                                      .tone = CUI_TONE_SUCCESS);
                            rules->notice = NULL;
                            (void)read_rules(socket_path, rules);
                        } else {
                            rules->notice =
                                rc < 0 ? text.rules_invalid
                                       : text.rules_unavailable;
                            rules->notice_tone = CUI_TONE_DANGER;
                        }
                    }
                }
            }
        }
    }

    /* Outside the CUI blocks: changing the list mid-frame shifts widget ids. */
    if (move_at != SIZE_MAX)
        rules_move(rules, move_at, move_delta);
    if (delete_at != SIZE_MAX)
        rules_remove(rules, delete_at);
}
