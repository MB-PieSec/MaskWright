# IP-check endpoints

The app learns the public IP by asking an HTTPS endpoint you choose. **Nothing
is contacted by default.** On first run you either paste one or more URLs or
enter your own server.

## Suggestions

These return a bare IP address. Pick one or two and enter them yourself; the
app does not preselect any.

| URL | Notes |
|---|---|
| `https://api.ipify.org` | IPv4 only |
| `https://api64.ipify.org` | IPv4 or IPv6, whichever the endpoint sees |
| `https://ifconfig.co/ip` | plain text IP |
| `https://icanhazip.com` | plain text IP |
| `https://ipinfo.io/ip` | plain text IP, rate-limited |

These are third parties: each one sees your public IP and the request headers.
Use your own server if that matters to you.

## Your own server

Any HTTPS URL that returns a single IPv4 or IPv6 address works. Running one on
a host you control is the most private option.

## Behaviour

- URLs must start with `https://`; plain HTTP is refused.
- Endpoints are tried in order; the first valid answer wins.
- Limits: 5s connect, 10s total per endpoint, 128-byte response, no redirects.
- The response must be exactly one IP literal (surrounding whitespace is
  ignored). HTML, JSON blobs and hostnames are rejected.
