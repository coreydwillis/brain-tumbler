#!/usr/bin/env bash
# Writes skip=true when the commit just pushed to main has exactly the files of a
# merged pull request that already passed the workflow named in $1. Squash merges
# and merge commits both work. Any doubt, like a failed API call, means skip=false.
set -u
skip=false
repo=$GITHUB_REPOSITORY
head=$(gh api "repos/$repo/commits/$GITHUB_SHA/pulls" \
    --jq "map(select(.merge_commit_sha == \"$GITHUB_SHA\")) | .[0].head.sha // empty") || head=
if [ -n "$head" ]; then
    tested=$(gh api "repos/$repo/git/commits/$head" --jq .tree.sha) || tested=
    if [ "$tested" = "$(git rev-parse 'HEAD^{tree}')" ]; then
        passed=$(gh api "repos/$repo/actions/workflows/$1/runs?head_sha=$head&event=pull_request&status=success" --jq .total_count) || passed=0
        if [ "$passed" -gt 0 ]; then skip=true; fi
    fi
fi
echo "Skip: $skip"
echo "skip=$skip" >> "$GITHUB_OUTPUT"
