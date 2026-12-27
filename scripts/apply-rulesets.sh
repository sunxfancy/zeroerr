#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
repo=${1:-$(gh repo view --json nameWithOwner --jq .nameWithOwner)}
api="repos/$repo/rulesets"
for file in .github/rulesets/{immutable-tags,create-tags,branches}.json; do
    name=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["name"])' "$file")
    id=$(gh api "$api" --paginate --jq ".[] | select(.name == \"$name\") | .id")
    if [[ -n "$id" ]]; then
        gh api --method PUT "$api/$id" --input "$file" --jq '[.name,.enforcement]'
    else
        gh api --method POST "$api" --input "$file" --jq '[.name,.enforcement]'
    fi
done
