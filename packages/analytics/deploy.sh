#!/usr/bin/env bash
# Puts the analytics server on Fly.io. Every site reports to this one server, so a
# deploy changes all of them. It needs `fly`, `gh`, `git`, `file`, `shasum`, and
# `curl`, each signed in.
#
#     packages/analytics/deploy.sh server   put the latest Linux build of the server on Fly
#     packages/analytics/deploy.sh check    test that a deploy could run, and change nothing
#
# The server cannot be built on a Mac. Commit and push, run the analytics server job
# with `gh workflow run analytics-server.yml --ref <branch>`, wait for it, then run
# this. It refuses a build older than the server's code.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
fly_app=loam-analytics
workflow=analytics-server.yml
# What the server binary is built from.
server_code=(packages/analytics/src packages/analytics/server packages/crypto packages/http packages/loam packages/sqlite nob.loam)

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

# Sets `run_id` to the newest passing build whose code matches this checkout.
find_server_build() {
    local branch sha
    need_tools fly gh git file shasum curl
    fly auth whoami > /dev/null 2>&1 || die "not signed in: run fly auth login"
    gh auth status > /dev/null 2>&1 || die "not signed in: run gh auth login"
    cd "$root"
    branch=$(git rev-parse --abbrev-ref HEAD)
    run_id=$(gh run list --workflow "$workflow" --branch "$branch" --status success \
        --limit 1 --json databaseId -q '.[0].databaseId')
    [ -n "$run_id" ] || die "no passing $workflow run on $branch: push, run gh workflow run $workflow --ref $branch, and wait for the job"
    sha=$(gh run view "$run_id" --json headSha -q .headSha)
    git cat-file -e "$sha" 2> /dev/null || die "fetch first: this checkout lacks $sha"
    if ! git diff --quiet "$sha" -- "${server_code[@]}"; then
        git diff --stat "$sha" -- "${server_code[@]}" | tail -8
        die "the server code above is newer than the last build: commit, push, run gh workflow run $workflow --ref $branch, and wait for the job"
    fi
}

deploy_server() {
    local tmp
    find_server_build
    tmp=$(mktemp -d)
    trap 'rm -rf "$tmp"' RETURN
    say "fetching the Linux build from run $run_id"
    gh run download "$run_id" -n analytics-linux-x86_64 -D "$tmp" ||
        die "that build's artifact has expired: run gh run rerun $run_id, then try again"
    say "applying fly.toml"
    (cd "$root/packages/analytics/server" && fly deploy --ha=false --wait-timeout 180s)
    say "putting the server on the volume"
    "$root/packages/analytics/server/put_binary.sh" "$tmp/analytics"
}

case ${1:-} in
    server) deploy_server ;;
    check)
        find_server_build
        say "ready: the server would come from run $run_id"
        ;;
    *)
        sed -n 2,11p "$0" | sed 's/^# \{0,1\}//'
        exit 1
        ;;
esac
