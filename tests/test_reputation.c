#define _POSIX_C_SOURCE 200809L
/* IP reputation verdicts (M11.4 revision 2): the three reply shapes
 * (IPFighter score block, Scamalytics fraud score, plain clean/flagged
 * text), URL validation, and multi-source aggregation. Live answers are
 * not exercised (they need network and real services); the fixtures mirror
 * the markup those pages actually served when this was written. */
#include "mw_test.h"
#include <mw/reputation.h>
#include <stdlib.h>
#include <string.h>

static const char ipf_cleanc[] =
    "<div><span>IP reputation score</span></div>"
    "<div class=\"ipl-score-card\"><div class=\"ipl-score-num good\">90%</div>"
    "<div class=\"ipl-score-label\">Good reputation</div>"
    "<table><tr><th>Threat blacklist</th>"
    "<td><span class=\"ipl-badge ok\">Clean</span></td></tr></table>";

static const char ipf_low[] =
    "<div><span>IP reputation score</span></div>"
    "<div class=\"ipl-score-card\"><div class=\"ipl-score-num bad\">35%</div>"
    "<table><tr><th>Threat blacklist</th>"
    "<td><span class=\"ipl-badge ok\">Clean</span></td></tr></table>";

static const char ipf_huge[] =
    "<div><span>IP reputation score</span></div>"
    "<div class=\"ipl-score-card\"><div class=\"ipl-score-num good\">4294967380%</div>"
    "<table><tr><th>Threat blacklist</th>"
    "<td><span class=\"ipl-badge ok\">Clean</span></td></tr></table>";

static const char ipf_listed[] =
    "<div><span>IP reputation score</span></div>"
    "<div class=\"ipl-score-card\"><div class=\"ipl-score-num warn\">85%</div>"
    "<table><tr><th>Threat blacklist</th>"
    "<td><span class=\"ipl-badge bad\">Listed</span></td></tr></table>";

static const char sca_low[] =
    "<div class=\"panel_title high_risk\">Low Risk</div>"
    "<div class=\"score\">Fraud Score: 0</div>";

static const char sca_med[] =
    "<div class=\"panel_title high_risk\">Medium Risk</div>"
    "<div class=\"score\">Fraud Score: 50</div>";

static const char sca_high[] =
    "<div class=\"panel_title\">High Risk</div>"
    "<div>Lowest Risk</div><div>Highest Risk</div>"
    "<div class=\"score\">Fraud Score: 87</div>";

int main(void)
{
    mw_reputation_result r;
    const char *body;
    const char *one[1];
    const char *five[5];

    MW_CHECK(mw_reputation_url_valid("https://ipfighter.com/ip-lookup/{ip}") ==
             1);
    MW_CHECK(mw_reputation_url_valid("https://scamalytics.com/ip/{ip}") == 1);
    MW_CHECK(mw_reputation_url_valid("https://example.org/r?ip={ip}&x=1") ==
             1);
    MW_CHECK(mw_reputation_url_valid("http://example.org/{ip}") == 0);
    MW_CHECK(mw_reputation_url_valid("https://example.org/r") == 0);
    MW_CHECK(mw_reputation_url_valid("") == 0);
    MW_CHECK(mw_reputation_url_valid(NULL) == 0);
    MW_CHECK(mw_reputation_url_valid("https://exa mple.org/{ip}") == 0);
    MW_CHECK(mw_reputation_url_valid("https://example.org/\"{ip}") == 0);

    MW_CHECK_STR(mw_reputation_state_name(MW_REPUTATION_OFF), "off");
    MW_CHECK_STR(mw_reputation_state_name(MW_REPUTATION_UNKNOWN), "unknown");
    MW_CHECK_STR(mw_reputation_state_name(MW_REPUTATION_CLEAN), "clean");
    MW_CHECK_STR(mw_reputation_state_name(MW_REPUTATION_FLAGGED), "flagged");
    MW_CHECK_STR(mw_reputation_state_name((mw_reputation_state)99),
                 "unknown");

    /* IPFighter shape: score band decides, blacklist badge can override. */
    MW_CHECK(mw_reputation_parse(ipf_cleanc, strlen(ipf_cleanc), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_CLEAN);
    MW_CHECK_STR(r.detail, "IPFighter 90%");

    MW_CHECK(mw_reputation_parse(ipf_low, strlen(ipf_low), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "IPFighter 35%");

    MW_CHECK(mw_reputation_parse(ipf_listed, strlen(ipf_listed), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "IPFighter 85% (blacklisted)");

    /* Overflowing score digits are not wrapped into a verdict. */
    MW_CHECK(mw_reputation_parse(ipf_huge, strlen(ipf_huge), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_UNKNOWN && r.detail[0] == '\0');
    body = "<div class=\"ipl-score-num good\">101%</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_UNKNOWN && r.detail[0] == '\0');
    body = "<div class=\"ipl-score-num good\">79%</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "IPFighter 79%");
    body = "<div class=\"ipl-score-num good\">80%</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_CLEAN);
    MW_CHECK_STR(r.detail, "IPFighter 80%");
    body = "<style>.ipl-score-num > .x {}</style>"
           "<div class=\"ipl-score-num good\">90%</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_CLEAN);
    MW_CHECK_STR(r.detail, "IPFighter 90%");
    body = "<div class=\"ipl-score-num good\">100%</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_CLEAN);
    MW_CHECK_STR(r.detail, "IPFighter 100%");

    /* Scamalytics shape: fraud score plus the page's own risk label. */
    MW_CHECK(mw_reputation_parse(sca_low, strlen(sca_low), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_CLEAN);
    MW_CHECK_STR(r.detail, "Scamalytics fraud 0 (Low Risk)");

    MW_CHECK(mw_reputation_parse(sca_med, strlen(sca_med), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "Scamalytics fraud 50 (Medium Risk)");

    MW_CHECK(mw_reputation_parse(sca_high, strlen(sca_high), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "Scamalytics fraud 87 (High Risk)");

    /* Score/label conflicts, missing label fallback and Very High. */
    body = "<div class=\"panel_title\">Medium Risk</div>"
           "<div>Fraud Score: 10</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "Scamalytics fraud 10 (Medium Risk)");
    body = "<div class=\"panel_title\">Low Risk</div>"
           "<div>Fraud Score: 60</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "Scamalytics fraud 60 (Low Risk)");
    body = "<div>Fraud Score: 10</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_CLEAN);
    MW_CHECK_STR(r.detail, "Scamalytics fraud 10 (Low Risk)");
    body = "<div>Fraud Score: 50</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "Scamalytics fraud 50 (High Risk)");
    body = "<div class=\"panel_title\">Very High Risk</div>"
           "<div>Fraud Score: 0</div>";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "Scamalytics fraud 0 (Very High Risk)");

    /* Plain-text convention still works for the owner's own endpoint. */
    body = "clean";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_CLEAN);
    MW_CHECK_STR(r.detail, "clean");

    body = "  Flagged: datacenter range\nsecond line is ignored";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "Flagged: datacenter range");

    /* Anything else is unknown and carries no detail. */
    body = "error: unknown address";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_UNKNOWN && r.detail[0] == '\0');

    body = "";
    MW_CHECK(mw_reputation_parse(body, 0, &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_UNKNOWN && r.detail[0] == '\0');

    body = "result: not flagged today";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_UNKNOWN);

    /* Quote, backslash and control bytes never reach the detail. */
    body = "flagged \"x\" \\ \x01tail  ";
    MW_CHECK(mw_reputation_parse(body, strlen(body), &r) == MW_OK);
    MW_CHECK(r.state == MW_REPUTATION_FLAGGED);
    MW_CHECK_STR(r.detail, "flagged x  tail");

    MW_CHECK(mw_reputation_parse(NULL, 0, &r) == MW_ERR_INVALID);
    MW_CHECK(mw_reputation_parse("clean", 5, NULL) == MW_ERR_INVALID);

    /* Aggregation refuses bad input without touching the network... */
    one[0] = "https://127.0.0.1:9/{ip}";
    MW_CHECK(mw_reputation_check(NULL, 1, "203.0.113.7", &r) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_reputation_check(one, 0, "203.0.113.7", &r) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_reputation_check(one, 1, "not-an-ip!", &r) ==
             MW_ERR_INVALID);
    five[0] = five[1] = five[2] = five[3] = five[4] = one[0];
    MW_CHECK(mw_reputation_check(five, 5, "203.0.113.7", &r) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_reputation_check(one, 1, "203.0.113.7", NULL) ==
             MW_ERR_INVALID);

    /* ...and a failing transport is a failed check, not a verdict: the
     * result is filled (unknown, ip recorded) and the error returned. The
     * trust-store override points at a missing file so this never connects. */
    {
        const char *old_ca = getenv("SSL_CERT_FILE");

        MW_CHECK(setenv("SSL_CERT_FILE", "/no/such/reputation-ca.pem", 1) ==
                 0);
        MW_CHECK(mw_reputation_check(one, 1, "203.0.113.7", &r) != MW_OK);
        MW_CHECK(r.state == MW_REPUTATION_UNKNOWN);
        MW_CHECK_STR(r.ip, "203.0.113.7");
        if (old_ca)
            (void)setenv("SSL_CERT_FILE", old_ca, 1);
        else
            (void)unsetenv("SSL_CERT_FILE");
    }

    return mw_test_failures ? 1 : 0;
}
