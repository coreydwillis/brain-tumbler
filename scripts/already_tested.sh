#!/usr/bin/env bash
# Writes skip=true when the commit just pushed to main has exactly the files of a
# merged pull request that already passed the workflow named in $1, with its builds.
# Squash merges and merge commits both work. Any doubt, like a failed API call, means skip=false.
set -u
# A run whose builds were held succeeds too, but doesn't have these. scripts/plan_checks.py has the same names.
required='["build-core-linux", "build-linux-preload-x86", "build-macos-x86_64", "build-win32"]'
skip=false
repo=$GITHUB_REPOSITORY
head=$(gh api "repos/$repo/commits/$GITHUB_SHA/pulls" \
    --jq "map(select(.merge_commit_sha == \"$GITHUB_SHA\")) | .[0].head.sha // empty") || head=
if [ -n "$head" ]; then
    tested=$(gh api "repos/$repo/git/commits/$head" --jq .tree.sha) || tested=
    if [ "$tested" = "$(git rev-parse 'HEAD^{tree}')" ]; then
        runs=$(gh api "repos/$repo/actions/workflows/$1/runs?head_sha=$head&event=pull_request&status=success" --jq '.workflow_runs[].id') || runs=
        for run in $runs; do
            missing=$(gh api "repos/$repo/actions/runs/$run/jobs?per_page=100" \
                --jq "$required - [.jobs[] | select(.conclusion == \"success\") | .name] | length") || missing=
            if [ "$missing" = 0 ]; then skip=true; fi
        done
    fi
fi
echo "Skip: $skip"
echo "skip=$skip" >> "$GITHUB_OUTPUT"
