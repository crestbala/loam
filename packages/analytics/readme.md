# analytics

Site analytics for Zeus apps: one server that counts visits from every site that
sends them, the report it builds, and the owner's dashboard. `www` and `tonne` both use
it. Each site's visits are stored and reported under its own label.

```
packages/analytics/
  loam.toml          the package (entry: src/api.loam)
  src/
    api.loam         the wire contract: messages, status codes, RPC names (wasm-safe)
    vault.loam       the owner's dashboard, a Zeus view (wasm)
    app.loam         the server's routes and config (native)
    auth.loam        sign in and sessions (native)
    db.loam          the SQLite database (native)
    track.loam       checks and stores a beacon's events (native)
    report.loam      the report's queries (native)
  server/
    main.loam        the server binary, read from the environment
    hash_password.loam  makes the owner's password hash
    fly.toml         the Fly.io app: its sites, volume, and health check
    smoke.sh         runs a built server through a beacon, a login, and a report
    put_binary.sh    puts a Linux build on the Fly volume
  deploy.sh          `server`: deploy the Linux build to Fly.io
  tests/server.loam  drives the server over a socket: ./bin/nob test analytics
```

The client half, which records page views and clicks, is `zeus:analytics` in the
Zeus package. An app calls `analytics.start` once.

## Add a site

1. In the app's root builder, call `analytics.start(AnalyticsProps {})`. Pass
   `clicks: false` when the controls show personal data, as Tonne's tabs show file names.
2. In `server/fly.toml`, add the site to `SITES` as `label=origin`, such as
   `tonne=https://tonne.vercel.app`, and deploy the server.
3. In the app's `zeus.toml`, point its beacons at the server:

   ```toml
   backend = "https://loam-analytics.fly.dev"
   backend_paths = "/api/:path*"
   ```

   `zeli` writes these as Vercel rewrites, so the browser stays on the app's origin.

The server keeps a beacon only from a listed origin. A beacon from any other origin is
refused with 403.

## Show the dashboard

Mount the owner's dashboard in an app that should host it. `sites` are the labels the
picker offers, and `chart_w` is the width the charts fill:

```
import "analytics:vault" as vault

fn Page(p: Params) -> Node {
    return vault.Vault([]string { "www", "tonne" }, shell.content_w())
}
```

The dashboard reports one site at a time, and never adds two sites together.

## Deploy the server

The server is built on Linux, not on a Mac:

```
git push origin <branch>
gh workflow run analytics-server.yml --ref <branch>
packages/analytics/deploy.sh server
```

`deploy.sh` refuses a build older than the server's code. The apps are deployed on
their own (`www/deploy.sh site`, `examples/zeus/tonne/deploy.sh site`).

## Environment

| Variable | Meaning |
| --- | --- |
| `PORT`, `HOST` | where to listen (`127.0.0.1:8080` unless set) |
| `DATABASE_PATH` | the SQLite file (`analytics.db` unless set) |
| `SITES` | the sites that send beacons: `label=origin` pairs, comma separated |
| `VAULT_EMAIL`, `VAULT_PASSWORD_HASH`, `VAULT_SESSION_SECRET` | the owner's sign-in; none of them go in the repo |
| `INSECURE_COOKIE` | `1` only to try the dashboard over plain http on localhost |
