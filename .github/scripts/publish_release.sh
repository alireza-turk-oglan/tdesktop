#!/usr/bin/env bash
# Usage: publish_release.sh {version} {fork version} {commit} {files}
# Publishes {files} as the v{version}-{fork version} release, the latest one of
# the repository in GH_REPO. The earlier releases stay, only the same version
# from a repeated run is replaced.
set -euo pipefail

VERSION=$1
FORK_VERSION=$2
COMMIT=$3
TAG=v$VERSION-$FORK_VERSION
shift 3

releases() {
  gh api "repos/$GH_REPO/releases?per_page=100" \
    --jq ".[] | select(.prerelease | not) | $1"
}

# Drafts are left by a run that failed here.
for id in $(releases 'select(.draft) | .id'); do
  gh api -X DELETE "repos/$GH_REPO/releases/$id"
done
old=$(releases "select((.draft | not) and .tag_name == \"$TAG\") | .tag_name")

sed "s/{version}/$VERSION/g; s/{fork_version}/$FORK_VERSION/g" .github/release_notes.md > notes.txt
gh release create "draft-$COMMIT" "$@" \
  --repo "$GH_REPO" \
  --draft \
  --target "$COMMIT" \
  --title "Version $FORK_VERSION – Telegram Desktop $VERSION" \
  --notes-file notes.txt
id=$(releases "select(.draft and .tag_name == \"draft-$COMMIT\") | .id")
[ -n "$id" ]

for tag in $old; do
  gh release delete "$tag" --repo "$GH_REPO" --yes --cleanup-tag
done

gh api -X PATCH "repos/$GH_REPO/releases/$id" \
  -f tag_name="$TAG" \
  -f target_commitish="$COMMIT" \
  -F draft=false \
  -f make_latest=true \
  --jq .html_url
