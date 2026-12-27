#!/usr/bin/env bash
# Usage: build_files.sh {restore|save}
# Keeps the "out" folder of the last build of each branch in the
# {repository}-build-files package (Packages on GitHub), so that the next build
# compiles only what changed since then. A branch without its own files starts
# from the files of the default branch.
#
# Runs in the folder that contains tdesktop, needs GH_TOKEN, GH_REPO, BRANCH,
# DEFAULT_BRANCH, LIBRARIES_KEY and BUILD_FILES_SECRET. The project files have
# the API hash in them, so everything is encrypted.
set -euo pipefail

ORAS_VERSION=1.5.0
ORAS_SHA256=251dd31946534b14b771f965ec96ebe6547e8e07d85a232754ce3ff9e966a643

GH_REPO=${GH_REPO,,}
OWNER=${GH_REPO%/*}
PACKAGE=${GH_REPO#*/}-build-files
IMAGE=ghcr.io/$GH_REPO-build-files
KEY_NAME=fork.build.key
TIMES=tdesktop/out/file_times.json
SCRIPTS=tdesktop/.github/scripts
WORK=$(cygpath -u "$RUNNER_TEMP")/build-files

# Everything is compiled again if any of these is different.
build_key() {
  {
    echo 1
    echo "$LIBRARIES_KEY"
    echo "${VCToolsInstallDir:?}"
    echo "${WindowsSDKVersion:?}"
    cl.exe 2>&1 | head -n 1
    cmake --version | head -n 1
  } | tr -d '\r' | sha256sum | cut -d ' ' -f 1
}

# Tags can't have slashes and are at most 128 characters long.
tag() {
  printf '%s' "$1" | tr -c 'A-Za-z0-9._-' '-' | sed 's/^[.-]/_/' | cut -c 1-128
}

crypt() {
  openssl enc -aes-256-ctr -pbkdf2 -pass env:BUILD_FILES_SECRET "$@"
}

login() {
  if ! command -v oras > /dev/null; then
    curl -fsSL --retry 3 -o "$WORK/oras.zip" \
      "https://github.com/oras-project/oras/releases/download/v$ORAS_VERSION/oras_${ORAS_VERSION}_windows_amd64.zip"
    echo "$ORAS_SHA256 *$WORK/oras.zip" | sha256sum --check --quiet
    7z x "-o$(cygpath -m "$WORK/oras")" "$(cygpath -m "$WORK/oras.zip")" > /dev/null
    PATH=$WORK/oras:$PATH
  fi
  oras login ghcr.io --username "$OWNER" --password-stdin <<< "$GH_TOKEN"
}

restore() {
  local branch manifest='' key image
  for branch in "$BRANCH" "$DEFAULT_BRANCH"; do
    image=$IMAGE:$(tag "$branch")
    if manifest=$(oras manifest fetch "$image"); then
      break
    fi
  done
  if [ -z "$manifest" ]; then
    echo "No files of a previous build, everything will be compiled."
    return
  fi
  key=$(jq -r --arg name "$KEY_NAME" '.annotations[$name]' <<< "$manifest" | tr -d '\r')
  if [ "$key" != "$(build_key)" ]; then
    echo "$image was built with other tools or libraries, everything will be compiled."
    return
  fi
  echo "Continuing from $image."
  (cd "$WORK" && oras pull --no-tty "$image")
  cat "$WORK"/out.[0-9]* | crypt -d | zstd -d --long=30 | tar -x
  python "$SCRIPTS/file_times.py" restore "$TIMES" tdesktop DesktopPrivate
}

save() {
  local key
  key=$(build_key)
  python "$SCRIPTS/file_times.py" save "$TIMES" tdesktop DesktopPrivate
  du -sh tdesktop/out
  # The posix format keeps fractions of a second in the file times. An upload
  # of one file is limited to 10 minutes, so there are several.
  tar -c --format=posix \
    --exclude=tdesktop/out/Release/portable \
    --exclude=tdesktop/out/Release/release \
    tdesktop/out | zstd -T0 --long=30 | crypt | split -b 500M -d -a 3 - "$WORK/out."
  ls -lh "$WORK"
  (cd "$WORK" && oras push --no-tty "$IMAGE:$(tag "$BRANCH")" \
    --artifact-type application/vnd.fork.build-files \
    --annotation "$KEY_NAME=$key" \
    --annotation "org.opencontainers.image.source=https://github.com/$GH_REPO" \
    out.[0-9]*)
  remove_old
}

# The files that a newer build has replaced lose their tag. Those from the
# last hour are left for the builds that may be downloading them.
remove_old() {
  local branches versions
  versions=users/$OWNER/packages/container/$PACKAGE/versions
  branches=$(gh api --paginate "repos/$GH_REPO/branches?per_page=100" --jq '.[].name' \
    | tr -d '\r' | while read -r branch; do tag "$branch"; echo; done)
  gh api --paginate "$versions?per_page=100" --jq '.[]
      | select((.updated_at | fromdate) < now - 3600)
      | "\(.id) \(.metadata.container.tags[0] // "")"' \
    | tr -d '\r' | while read -r id name; do
      if [ -z "$name" ] || ! grep -qxF -- "$name" <<< "$branches"; then
        echo "Deleting old files ${name:-without a branch} ($id)."
        gh api -X DELETE "$versions/$id" < /dev/null
      fi
    done
}

rm -rf "$WORK"
mkdir -p "$WORK"
trap 'rm -rf "$WORK"' EXIT
case "${1:-}" in
  restore) login; restore ;;
  save) login; save ;;
  *) sed -n '2,6p' "$0"; exit 1 ;;
esac
