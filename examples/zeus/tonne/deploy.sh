#!/usr/bin/env bash
# Publishes Tonne's web app to its own Vercel project. Its analytics go to the shared
# server on Fly.io, which `packages/analytics/deploy.sh server` puts up. It needs `vercel`
# and `curl`, each signed in.
#
#     examples/zeus/tonne/deploy.sh site    build the web app, and publish it to Vercel
#     examples/zeus/tonne/deploy.sh check   test that a deploy could run, and change nothing
#
# The project and URL default to tonne and https://tonne-bigf.vercel.app. Set TONNE_PROJECT
# and TONNE_SITE when Vercel gives it another name. The server must list the URL in
# SITES (packages/analytics/server/fly.toml) before its beacons are kept.
set -euo pipefail

root=$(cd "$(dirname "$0")/../../.." && pwd)
web=$root/examples/zeus/tonne/build/web
project=${TONNE_PROJECT:-tonne}
site=${TONNE_SITE:-https://tonne-bigf.vercel.app}

say() { printf '\ndeploy: %s\n' "$1"; }
die() {
    printf '\ndeploy: FAILED: %s\n' "$1" >&2
    exit 1
}

need_tools() {
    local tool
    for tool in "$@"; do
        command -v "$tool" > /dev/null || die "$tool is not installed"
    done
}

check_site() {
    need_tools vercel curl
    vercel whoami > /dev/null 2>&1 || die "not signed in: run vercel login"
    if pgrep -f 'zeli serve' > /dev/null; then
        die "stop zeli serve first: it rewrites the folder a build uses"
    fi
}

# The page is Tonne's, and a beacon from its origin is kept by the server.
check_live_site() {
    local code id=0123456789abcdef0123456789abcdef
    curl -s -m 20 "$site/" | grep -q 'loader.js' || die "$site is not serving Tonne's page"
    code=$(curl -s -m 20 -o /dev/null -w '%{http_code}' -H "Origin: $site" \
        -H 'Content-Type: text/plain' --data "{\"v\":1,\"vid\":\"$id\",\"events\":[]}" \
        "$site/api/track")
    case $code in
        204) ;;
        403) die "$site is live, but the analytics server does not list it: add tonne=$site to SITES in packages/analytics/server/fly.toml, then run packages/analytics/deploy.sh server" ;;
        *) die "$site/api/track answered $code through Vercel, not 204" ;;
    esac
}

deploy_site() {
    check_site
    cd "$root"
    say "building Tonne's web app"
    ./bin/zeli build examples/zeus/tonne --targets web --release
    say "publishing to Vercel"
    # A build wipes this folder, so it has to be linked again each time.
    cd "$web"
    vercel link --yes --project "$project"
    # Each deploy gets its own URL, and a deploy does not move the site's own URL (an alias),
    # so point the alias at the new deployment.
    deployment=$(vercel deploy --prod --yes | tee /dev/stderr | grep -Eo "https://${project}-[a-z0-9]{9}-[a-z0-9-]+\.vercel\.app" | sed -n 1p)
    [ -n "$deployment" ] || die "could not read the new deployment's URL from vercel"
    say "pointing ${site#https://} at $deployment"
    vercel alias set "$deployment" "${site#https://}"
    say "checking $site"
    check_live_site
    say "live: $site"
}

case ${1:-} in
    site) deploy_site ;;
    check)
        check_site
        say "ready: $project would publish to $site"
        ;;
    *)
        sed -n 2,11p "$0" | sed 's/^# \{0,1\}//'
        exit 1
        ;;
esac
