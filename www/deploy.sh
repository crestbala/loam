#!/usr/bin/env bash
# Deploys the www site to Vercel. Its analytics server is packages/analytics, on
# Fly.io. Run it from anywhere. It needs `vercel` and `curl`, each signed in.
#
#     www/deploy.sh site      build the site, and publish it to Vercel
#     www/deploy.sh all       the analytics server, then the site
#     www/deploy.sh check     test that a deploy could run, and change nothing
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
web=$root/www/build/web
project=loam-lang
site=https://loam-lang.vercel.app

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

# A batch with no events stores nothing, so this leaves no trace in the numbers.
check_live_site() {
    local loader code id=0123456789abcdef0123456789abcdef
    loader=$(basename "$(ls "$web"/_zeus/loader.*.js)")
    curl -s -m 20 "$site/" | grep -q "$loader" || die "$site is not serving this build ($loader)"
    code=$(curl -s -m 20 -o /dev/null -w '%{http_code}' -H "Origin: $site" \
        -H 'Content-Type: text/plain' --data "{\"v\":1,\"vid\":\"$id\",\"events\":[]}" \
        "$site/api/track")
    [ "$code" = 204 ] || die "/api/track answered $code through Vercel, not 204"
    code=$(curl -s -m 20 -o /dev/null -w '%{http_code}' -X POST \
        -H 'Content-Type: application/grpc-web+proto' "$site/Vault/Stats")
    [ "$code" = 200 ] || die "/Vault/Stats answered $code through Vercel, not 200"
}

deploy_site() {
    check_site
    cd "$root"
    say "building the site"
    ./nob.sh
    ./bin/zeli build www --targets web --release
    say "publishing to Vercel"
    # A build wipes this folder, so it has to be linked again each time.
    cd "$web"
    vercel link --yes --project "$project"
    vercel deploy --prod --yes
    say "checking $site"
    check_live_site
    say "live: $site"
}

case ${1:-} in
    site) deploy_site ;;
    all)
        "$root/packages/analytics/deploy.sh" server
        deploy_site
        ;;
    check)
        check_site
        "$root/packages/analytics/deploy.sh" check
        say "ready: www would publish to $site"
        ;;
    *)
        sed -n 2,8p "$0" | sed 's/^# \{0,1\}//'
        exit 1
        ;;
esac
