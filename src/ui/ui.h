#ifndef MW_UI_H
#define MW_UI_H

#include <cui/cui.h>

#include "state.h"

#define MW_UI_MAX_EVENT_LINES 24
#define MW_UI_SETTINGS_REQUEST_MAX 2048

typedef struct ui_strings {
    const char *dashboard;
    const char *daemon_unreachable;
    const char *daemon_unreachable_description;
    const char *current_ip;
    const char *ip_unknown;
    const char *location;
    const char *tunnel;
    const char *tunnel_yes;
    const char *tunnel_no;
    const char *kill_switch;
    const char *kill_switch_not_armed;
    const char *pause_button;
    const char *panic_button;
    const char *resume_button;
    const char *pause_title;
    const char *pause_description;
    const char *pause_confirm;
    const char *resume_title;
    const char *resume_description;
    const char *resume_confirm;
    const char *cancel;
    const char *paused_alert;
    const char *paused_description;
    const char *pause_remaining_format;
    const char *action_failed;
    const char *panic_alert;
    const char *panic_description;
    const char *resume_notice;
    const char *event_log;
    const char *event_log_description;
    const char *refresh;
    const char *no_events;
    const char *events_unavailable;
    const char *settings;
    const char *settings_description;
    const char *settings_interval;
    const char *settings_interval_hint;
    const char *settings_endpoints;
    const char *settings_endpoint_format;
    const char *settings_endpoints_hint;
    const char *settings_endpoint_defaults;
    const char *settings_endpoint_filled;
    const char *settings_save;
    const char *settings_saved;
    const char *settings_invalid;
    const char *settings_unavailable;
    const char *settings_interfaces;
    const char *settings_interfaces_hint;
    const char *settings_no_interfaces;
    const char *iface_tunnel;
    const char *iface_physical;
    const char *iface_other;
    const char *ks_settings;
    const char *ks_settings_description;
    const char *ks_arm;
    const char *ks_expected;
    const char *ks_allow_lan;
    const char *ks_allow_ipv6;
    const char *ks_ifaces;
    const char *ks_iface_format;
    const char *ks_ifaces_hint;
    const char *ks_auto_resume;
    const char *ks_pins;
    const char *ks_pin_format;
    const char *ks_save;
    const char *ks_saved;
    const char *ks_invalid;
    const char *ks_unavailable;
    const char *profiles;
    const char *profiles_description;
    const char *profiles_empty;
    const char *profiles_add;
    const char *profiles_remove;
    const char *profiles_save;
    const char *profiles_saved;
    const char *profiles_invalid;
    const char *profiles_unavailable;
    const char *profile_name;
    const char *profile_expect_ip;
    const char *profile_country;
    const char *profile_tz_mode;
    const char *profile_tz;
    const char *profile_locale;
    const char *tz_follow_ip;
    const char *tz_system;
    const char *tz_custom;
    const char *dns_settings;
    const char *dns_description;
    const char *dns_unavailable;
    const char *dns_enable;
    const char *dns_takeover;
    const char *dns_listen;
    const char *dns_upstream;
    const char *dns_doh;
    const char *dns_dot;
    const char *dns_mode_plain;
    const char *dns_mode_doh;
    const char *dns_mode_dot;
    const char *dns_save;
    const char *dns_saved;
    const char *dns_invalid;
    const char *geo_settings;
    const char *geo_description;
    const char *geo_unavailable;
    const char *geo_mode_off;
    const char *geo_mode_online;
    const char *geo_mode_offline;
    const char *geo_url;
    const char *geo_path;
    const char *geo_invalid;
    const char *section_protection;
    const char *section_tools;
    const char *section_system;
    const char *status_connected;
    const char *status_unreachable;
    const char *hero_protected;
    const char *hero_paused;
    const char *hero_blocked;
    const char *hero_protected_description;
    const char *hero_blocked_ip_description;
    const char *hero_blocked_net_description;
    const char *hero_inactive_description;
    const char *hero_start_format;
    const char *tunnel_present;
    const char *tunnel_explainer;
    const char *timezone;
    const char *metric_since;
    const char *since_now;
    const char *since_min;
    const char *since_hour;
    const char *since_day;
    const char *settings_tab_ks;
    const char *settings_tab_dns;
    const char *settings_tab_network;
    const char *settings_ip_checks;
    const char *settings_stored_format;
    const char *unsaved;
    const char *ks_expected_hint;
    const char *ks_allow_lan_hint;
    const char *ks_allow_ipv6_hint;
    const char *ks_auto_resume_hint;
    const char *dns_enable_hint;
    const char *dns_mode_hint;
    const char *dns_takeover_hint;
    const char *dns_takeover_off_hint;
    const char *settings_tab_appearance;
    const char *appearance_description;
    const char *appearance_theme;
    const char *appearance_theme_hint;
    const char *appearance_light;
    const char *appearance_dark;
    const char *appearance_system;
    const char *appearance_accent;
    const char *appearance_motion;
    const char *appearance_motion_hint;
    const char *appearance_save;
    const char *appearance_saved;
    const char *appearance_invalid;
    const char *appearance_unavailable;
    const char *appearance_accent_neutral;
    const char *appearance_accent_violet;
    const char *appearance_accent_blue;
    const char *appearance_accent_green;
    const char *appearance_accent_amber;
    const char *appearance_accent_orange;
    const char *appearance_accent_coral;
    const char *appearance_accent_rose;
    const char *profiles_unnamed;
    const char *profile_tz_hint;
    const char *rules;
    const char *rules_description;
    const char *rules_empty;
    const char *rules_add;
    const char *rules_remove;
    const char *rules_move_up;
    const char *rules_move_down;
    const char *rules_save;
    const char *rules_saved;
    const char *rules_invalid;
    const char *rules_unavailable;
    const char *rule_title_format;
    const char *rule_match;
    const char *rule_match_site;
    const char *rule_match_domain;
    const char *rule_match_app;
    const char *rule_match_cgroup;
    const char *rule_action;
    const char *rule_action_profile;
    const char *rule_action_ip;
    const char *rule_action_block;
    const char *rule_action_direct;
    const char *rule_pattern;
    const char *rule_pattern_hint;
    const char *rule_target;
    const char *rule_target_profile_hint;
    const char *rule_target_ip_hint;
    const char *rules_enforced_hint;
    const char *history;
    const char *history_description;
    const char *history_unavailable;
    const char *history_locked_banner;
    const char *history_create_hint;
    const char *history_create;
    const char *history_passphrase;
    const char *history_passphrase_hint;
    const char *history_unlock;
    const char *history_lock;
    const char *history_wrong_passphrase;
    const char *history_create_failed;
    const char *history_locked_toast;
    const char *history_unlocked_toast;
    const char *history_created_toast;
    const char *history_sites_format;
    const char *loading;
    const char *status_checking;
    const char *no_events_description;
    const char *export_button;
    const char *export_title;
    const char *export_name_format;
    const char *export_saved;
    const char *export_failed;
    const char *log_tab;
    const char *unsafe_tab;
    const char *no_unsafe_moments;
    const char *no_unsafe_moments_description;
    const char *unsafe_unavailable;
    const char *unsafe_cause_paused;
    const char *unsafe_cause_unarmed;
    const char *unsafe_ongoing;
    const char *unsafe_started_format;
    const char *unsafe_duration_format;
    const char *mismatch_title;
    const char *mismatch_description;
    const char *mismatch_seen_format;
    const char *mismatch_seen_ip_format;
    const char *mismatch_now_format;
    const char *mismatch_now_ip_format;
    const char *mismatch_why;
    const char *mismatch_hint;
    const char *mismatch_close;
    const char *mismatch_allow_once;
    const char *mismatch_remember;
    const char *mismatch_block;
    const char *mismatch_allowed_toast;
    const char *mismatch_remembered_toast;
    const char *mismatch_blocked_toast;
    const char *history_sites_heading;
    const char *history_sites_loading;
    const char *history_sites_empty;
    const char *history_forget;
    const char *history_forgot_toast;
    const char *history_export_name_format;
    const char *history_export_hint;
    const char *history_export_saved;
    const char *history_export_failed;
    const char *history_wipe;
    const char *history_wipe_title;
    const char *history_wipe_description;
    const char *history_wipe_confirm;
    const char *history_wiped_toast;
} ui_strings;

extern const ui_strings text;

/* Page entry points. Each draws from the state it is given and asks
 * daemon_client for any action the user triggers; none owns a connection.
 * The shell calls them through one registry, so the signatures are uniform. */
void draw_dashboard(cui_ctx *ui, const char *socket_path,
                    dashboard_state *dashboard);
void draw_event_log(cui_ctx *ui, const char *socket_path,
                    dashboard_state *dashboard);
void draw_settings(cui_ctx *ui, const char *socket_path,
                   dashboard_state *dashboard);
void draw_profiles(cui_ctx *ui, const char *socket_path,
                   dashboard_state *dashboard);
void draw_rules(cui_ctx *ui, const char *socket_path,
                dashboard_state *dashboard);
void draw_history(cui_ctx *ui, const char *socket_path,
                  dashboard_state *dashboard);
/* The site-mismatch dialog (M7.3), drawn on every frame regardless of tab: it
 * explains a request the resolver refused and closes on its own flag. */
void draw_mismatch_dialog(cui_ctx *ui, const char *socket_path,
                          dashboard_state *dashboard);

/* Fills d with a fixed state from MW_UI_DEMO_STATE (demo.c). 1 when the name
 * was known. Only the screenshot harness sets that variable. */
int demo_apply(dashboard_state *d, const char *name);

#endif /* MW_UI_H */
