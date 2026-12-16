/* Windows timezone backend: reads the active zone from
 * GetDynamicTimeZoneInformation and changes it with
 * SetDynamicTimeZoneInformation, which needs SeTimeZonePrivilege (the service
 * runs as LocalSystem). It never touches the clock or the time service: only
 * the zone key and the daylight-saving flag change. */

#include <mw/tz.h>
#include <windows.h>
#include <string.h>

#define MW_TZ_KEY "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones\\"

static void wide_to_utf8(const WCHAR *in, char *out, size_t cap)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, in, -1, out, (int)cap, NULL, NULL);

    if (n <= 0 && cap > 0)
        out[0] = '\0';
}

static int utf8_to_wide(const char *in, WCHAR *out, size_t cap)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, in, -1, out, (int)cap);

    return n > 0;
}

/* Layout of the TZI registry value (REG_TZI_FORMAT): the biases and the two
 * SYSTEMTIME rules; the display names are separate Std/Dlt values. */
typedef struct {
    LONG bias;
    LONG standard_bias;
    LONG daylight_bias;
    SYSTEMTIME standard_date;
    SYSTEMTIME daylight_date;
} tzi_reg;

/* Reads the zone named by id into tzi. Returns MW_ERR_NOTFOUND for an
 * unknown zone and MW_ERR_IO for a present but unreadable one. */
static mw_err read_zone(const char *id, DYNAMIC_TIME_ZONE_INFORMATION *tzi)
{
    WCHAR key[256];
    HKEY h;
    DWORD size = sizeof(tzi_reg);
    DWORD name_size;
    tzi_reg reg;
    LONG rc;

    memset(tzi, 0, sizeof *tzi);
    if (!utf8_to_wide(id, tzi->TimeZoneKeyName,
                     sizeof tzi->TimeZoneKeyName / sizeof(WCHAR)) ||
        !utf8_to_wide(MW_TZ_KEY, key, sizeof key / sizeof(WCHAR)) ||
        wcscat_s(key, sizeof key / sizeof(WCHAR), tzi->TimeZoneKeyName) != 0)
        return MW_ERR_INVALID;

    rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_QUERY_VALUE, &h);
    if (rc == ERROR_FILE_NOT_FOUND)
        return MW_ERR_NOTFOUND;
    if (rc != ERROR_SUCCESS)
        return MW_ERR_IO;

    rc = RegQueryValueExW(h, L"TZI", NULL, NULL, (BYTE *)&reg, &size);
    if (rc != ERROR_SUCCESS || size != sizeof reg) {
        RegCloseKey(h);
        return MW_ERR_IO;
    }
    tzi->Bias = reg.bias;
    tzi->StandardBias = reg.standard_bias;
    tzi->DaylightBias = reg.daylight_bias;
    tzi->StandardDate = reg.standard_date;
    tzi->DaylightDate = reg.daylight_date;
    /* A too-long name is truncated by the API; keep the strings terminated. */
    name_size = sizeof tzi->StandardName;
    if (RegQueryValueExW(h, L"Std", NULL, NULL, (BYTE *)tzi->StandardName,
                         &name_size) != ERROR_SUCCESS)
        tzi->StandardName[0] = L'\0';
    tzi->StandardName[31] = L'\0';
    name_size = sizeof tzi->DaylightName;
    if (RegQueryValueExW(h, L"Dlt", NULL, NULL, (BYTE *)tzi->DaylightName,
                         &name_size) != ERROR_SUCCESS)
        tzi->DaylightName[0] = L'\0';
    tzi->DaylightName[31] = L'\0';
    RegCloseKey(h);
    return MW_OK;
}

/* A zone id is one registry key name under the Time Zones key: only the
 * characters that occur in Windows zone key names are accepted, so it can
 * never address another key or smuggle a control character. */
static int id_shape_ok(const char *id)
{
    size_t i;

    if (!id || !id[0])
        return 0;
    for (i = 0; id[i]; i++) {
        char c = id[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == '(' ||
              c == ')' || c == '-' || c == '+' || c == '_' || c == '\'' ||
              c == '&' || c == ','))
            return 0;
    }
    return 1;
}

mw_err mw_tz_validate(const char *id)
{
    WCHAR key[256];
    size_t used;
    HKEY h;
    LONG rc;

    if (!id_shape_ok(id))
        return MW_ERR_INVALID;
    if (!utf8_to_wide(MW_TZ_KEY, key, sizeof key / sizeof(WCHAR)))
        return MW_ERR_INVALID;
    used = wcslen(key);
    if (!utf8_to_wide(id, key + used, sizeof key / sizeof(WCHAR) - used))
        return MW_ERR_INVALID;
    rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_QUERY_VALUE, &h);
    if (rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND)
        return MW_ERR_NOTFOUND;
    if (rc != ERROR_SUCCESS)
        return MW_ERR_IO;
    RegCloseKey(h);
    return MW_OK;
}

static mw_err tz_get(char *buf, size_t len)
{
    DYNAMIC_TIME_ZONE_INFORMATION tzi;

    if (!buf)
        return MW_ERR_INVALID;
    if (GetDynamicTimeZoneInformation(&tzi) == TIME_ZONE_ID_INVALID)
        return MW_ERR_IO;
    wide_to_utf8(tzi.TimeZoneKeyName, buf, len);
    return MW_OK;
}

static mw_err enable_timezone_privilege(void)
{
    HANDLE token;
    TOKEN_PRIVILEGES tp;
    LUID luid;

    if (!OpenProcessToken(GetCurrentProcess(),
                          TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return MW_ERR_IO;
    if (!LookupPrivilegeValueA(NULL, SE_TIME_ZONE_NAME, &luid)) {
        CloseHandle(token);
        return MW_ERR_IO;
    }
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (!AdjustTokenPrivileges(token, FALSE, &tp, sizeof tp, NULL, NULL) ||
        GetLastError() == ERROR_NOT_ALL_ASSIGNED) {
        CloseHandle(token);
        return MW_ERR_IO;
    }
    CloseHandle(token);
    return MW_OK;
}

static mw_err tz_set(const char *id)
{
    DYNAMIC_TIME_ZONE_INFORMATION tzi;
    mw_err rc;

    rc = mw_tz_validate(id);
    if (rc != MW_OK)
        return rc;
    rc = enable_timezone_privilege();
    if (rc != MW_OK)
        return rc;
    if (read_zone(id, &tzi) != MW_OK)
        return MW_ERR_NOTFOUND;
    if (!SetDynamicTimeZoneInformation(&tzi))
        return MW_ERR_IO;
    return MW_OK;
}

const mw_tz_backend mw_tz_backend_win32 = {
    .name = "win32",
    .get = tz_get,
    .set = tz_set,
};
