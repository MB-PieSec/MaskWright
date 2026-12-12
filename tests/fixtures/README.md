# Test fixtures

## `GeoLite2-City-Test.mmdb`

Synthetic MaxMind test database, not real GeoIP data. Taken from
<https://github.com/maxmind/MaxMind-DB/tree/main/test-data>
(`GeoLite2-City-Test.mmdb`), licensed Apache-2.0 (see the repository's
`LICENSE-APACHE`). SHA-256:
`8b6b4983c0d6c61d293f6da4a01f037c22b7c4457621e64289220dc86cd2506f`.

It is used only by `test_geodb`. Real GeoLite2 databases are **not** committed
or distributed with the app; users download their own file.
