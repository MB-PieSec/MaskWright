# Geo lookup

The app can turn the current public IP into a country, region, city,
approximate coordinates and IANA timezone. **Nothing is looked up unless you
configure a source**, and the source is only queried **when the public IP
changes** (not on every poll).

Two modes exist; pick one. The user will be able to pick it in Settings later;
today it is a daemon flag.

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

## Offline mode (available)

Point the daemon at a MaxMind DB file (MMDB):

```
maskwright-daemon --endpoint https://api.ipify.org \
    --geo-db ~/GeoLite2-City.mmdb
```

**You** download the database from MaxMind (free GeoLite2 account). It is not
bundled or redistributed with the app: the GeoLite2 license does not allow that
without MaxMind's permission. The file is opened read-only and memory-mapped,
and no network request is made for lookups.

GeoLite2-City provides country, region, city, coordinates and an IANA timezone
for IPv4 and IPv6. Other MMDB files work too but may leave fields empty:
a Country-only database has no city, and a timezone-less database leaves
`timezone` blank.

An IP with no database entry produces no geo fields; the daemon logs
`geo lookup failed: not found`. `--geo-db` and `--geo-url` cannot be combined.

Building the daemon now needs `libmaxminddb-dev` (Apache-2.0) on top of
libcurl; it is only used to open and query the file.
