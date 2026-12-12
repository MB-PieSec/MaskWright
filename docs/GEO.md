# Geo lookup

The app can turn the current public IP into a country, region, city,
approximate coordinates and IANA timezone. **Nothing is looked up unless you
configure a source**, and the online source is queried **only when the public
IP changes** (not on every poll).

Two modes are planned; **only the online mode exists today**. The user picks one
in Settings later.

## Online mode (available)

Pass an `https://` URL template containing `{ip}`:

```
maskwright-daemon --endpoint https://api.ipify.org \
    --geo-url 'https://ipinfo.io/{ip}/json'
```

Only the first `{ip}` is replaced. The response must be a flat JSON object
(strings and non-negative integers, same subset as the IPC protocol). Keys:

| Key | Meaning |
|---|---|
| `country` | ISO 3166-1 alpha-2, e.g. `DE` |
| `region` | state/province name |
| `city` | city name |
| `loc` | `"latitude,longitude"` as a string |
| `timezone` | IANA id, e.g. `Europe/Berlin` |

Unknown keys are ignored. Missing keys are fine; at least one usable field is
required. Values are truncated to 63 bytes, and quotes, backslashes and control
characters are dropped because the values are re-emitted over IPC.

`https://ipinfo.io/{ip}/json` matches this shape without changes (free tier is
rate-limited; add your token if you have one).

**Privacy:** whichever service you choose sees your public IP and the request
headers each time the IP changes. There is no default endpoint. Use your own
server if that matters.

Limits: 4 KiB response, 5s connect, 10s total, TLS verified, redirects refused,
proxy environment variables ignored.

## Offline mode (planned, M2.4b)

Read a local GeoLite2-City database (MMDB) that **you** download from MaxMind
(free account required). The data is not bundled with the app because the
GeoLite2 license does not allow redistribution without MaxMind's permission;
the app will only read the file. GeoLite2 provides IANA timezones and both IPv4
and IPv6 ranges. Exact scope is set when M2.4b starts.
