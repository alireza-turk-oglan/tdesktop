#!/usr/bin/env bash
# Usage: build_files.sh {restore|save|restore-libraries|save-libraries}
# Keeps the "out" folder of the last successful build in the "build-files"
# pre-release, so that the next build, a release or a test of any branch,
# compiles only what is different from it.
#
# Runs in the folder that contains tdesktop, needs GH_TOKEN, GH_REPO,
# LIBRARIES_KEY and BUILD_FILES_SECRET. The releases are public and the project
# files have the API hash in them, so everything is encrypted.
#
# The files of one build are win64.{run}.{attempt}.{part} and an .index with the
# build key and the checksums. It is uploaded last, so a build without it is
# not complete. The previous build is deleted only after that.
#
# The prepared libraries are there as well, for when their cache is gone. They
# are libs.{key}.{part} with an .index and have nothing secret in them.
set -euo pipefail

TAG=build-files
TIMES=tdesktop/out/file_times.json
SCRIPTS=tdesktop/.github/scripts
WORK=$(cygpath -u "$RUNNER_TEMP")/build-files
LIBRARIES=libs.$(tail -c 17 <<< "$LIBRARIES_KEY")

# Everything is compiled again if any of these is different.
build_key() {
  {
    echo 2
    pwd -P
    echo "$LIBRARIES_KEY"
    echo "${VCToolsInstallDir:?}"
    echo "${WindowsSDKVersion:?}"
    cl.exe 2>&1 | head -n 1
  } | tr -d '\r' | sha256sum | cut -d ' ' -f 1
}

crypt() {
  openssl enc -aes-256-ctr -pbkdf2 -pass env:BUILD_FILES_SECRET "$@"
}

# Prints {id} {name} of every file.
assets() {
  local id
  id=$(gh api "repos/$GH_REPO/releases/tags/$TAG" --jq .id) || return 0
  gh api --paginate "repos/$GH_REPO/releases/$id/assets?per_page=100" \
    --jq '.[] | "\(.id) \(.name)"' | tr -d '\r'
}

# Prints win64.{run}.{attempt} of the newest complete build.
newest() {
  assets | sed -nE 's/^[0-9]+ (win64\.[0-9]+\.[0-9]+)\.index$/\1/p' \
    | sort -t . -k 2,2n -k 3,3n | tail -n 1
}

# The index is uploaded last, see above.
upload() {
  # Never the latest release, that is where installed apps look for updates.
  if ! gh release view "$TAG" > /dev/null 2>&1; then
    gh release create "$TAG" --prerelease --latest=false --title "Build files" \
      --notes "Compiled files of the last successful build, they make the next builds faster. There is nothing to install here. Without them the next build compiles everything and adds them again."
  fi
  gh release upload "$TAG" "$WORK/$1".[0-9]*
  gh release upload "$TAG" "$WORK/$1.index"
}

restore() {
  local name
  name=$(newest)
  if [ -z "$name" ]; then
    echo "No files of a previous build, everything will be compiled."
    return
  fi
  gh release download "$TAG" --pattern "$name.index" --dir "$WORK"
  if [ "$(head -n 1 "$WORK/$name.index")" != "$(build_key)" ]; then
    echo "$name was built with other tools or libraries, everything will be compiled."
    return
  fi
  echo "Continuing from $name."
  gh release download "$TAG" --pattern "$name.[0-9]*" --dir "$WORK"
  (cd "$WORK" && tail -n +2 "$name.index" | sha256sum --check)
  cat "$WORK/$name".[0-9]* | crypt -d | zstd -d --long=30 | tar -x
  python "$SCRIPTS/file_times.py" restore "$TIMES" tdesktop DesktopPrivate
}

save() {
  local name=win64.$GITHUB_RUN_ID.$GITHUB_RUN_ATTEMPT
  if [ "$(printf '%s\n' "$name" "$(newest)" | sort -t . -k 2,2n -k 3,3n | tail -n 1)" != "$name" ]; then
    echo "The files of a newer build are already there."
    return
  fi
  python "$SCRIPTS/file_times.py" save "$TIMES" tdesktop DesktopPrivate
  du -sh tdesktop/out
  # The posix format keeps fractions of a second in the file times. A file in
  # a release has to be under 2 GB.
  tar -c --format=posix \
    --exclude=tdesktop/out/Release/portable \
    --exclude=tdesktop/out/Release/release \
    tdesktop/out | zstd -T0 --long=30 | crypt | split -b 1900M -d -a 3 - "$WORK/$name."
  build_key > "$WORK/$name.new"
  (cd "$WORK" && sha256sum "$name".[0-9]* >> "$name.new" && mv "$name.new" "$name.index")
  ls -lh "$WORK"

  upload "$name"

  # The replaced build and what failed uploads have left.
  assets | while read -r id file; do
    IFS=. read -r kind run attempt _ <<< "$file"
    if [ "$kind" = libs ]; then
      continue
    elif [ "$kind" = out ]; then
      # Builds made before the switch to Ninja, dev uses them until then.
      [ "$GITHUB_REF_NAME" = dev ] || continue
    elif [ "$run" -lt "$GITHUB_RUN_ID" ] \
        || { [ "$run" -eq "$GITHUB_RUN_ID" ] && [ "$attempt" -lt "$GITHUB_RUN_ATTEMPT" ]; }; then
      :
    else
      continue
    fi
    echo "Deleting $file."
    gh api -X DELETE "repos/$GH_REPO/releases/assets/$id" < /dev/null
  done
}

restore_libraries() {
  if ! assets | grep -q " $LIBRARIES.index$"; then
    echo "The release has no $LIBRARIES."
    return 1
  fi
  gh release download "$TAG" --pattern "$LIBRARIES.*" --dir "$WORK"
  (cd "$WORK" && sha256sum --check "$LIBRARIES.index")
  cat "$WORK/$LIBRARIES".[0-9]* | zstd -d --long=30 | tar -x
}

save_libraries() {
  if assets | grep -q " $LIBRARIES.index$"; then
    echo "$LIBRARIES is already there."
    return
  fi
  tar -c --format=posix ThirdParty Libraries/win64 \
    | zstd -T0 --long=30 | split -b 1900M -d -a 3 - "$WORK/$LIBRARIES."
  (cd "$WORK" && sha256sum "$LIBRARIES".[0-9]* > "$LIBRARIES.new" && mv "$LIBRARIES.new" "$LIBRARIES.index")
  ls -lh "$WORK"
  # Parts without an index are left from a failed upload.
  delete_libraries " $LIBRARIES\."
  upload "$LIBRARIES"
  # Other branches may have libraries of their own, only those of dev stay.
  if [ "$GITHUB_REF_NAME" = dev ]; then
    delete_libraries " libs\." " $LIBRARIES\."
  fi
}

# Deletes the files that match the first pattern and not the second one.
delete_libraries() {
  assets | { grep "$1" || true; } | { grep -v "${2:-^$}" || true; } | while read -r id file; do
    echo "Deleting $file."
    gh api -X DELETE "repos/$GH_REPO/releases/assets/$id" < /dev/null
  done
}

rm -rf "$WORK"
mkdir -p "$WORK"
trap 'rm -rf "$WORK"' EXIT
case "${1:-}" in
  restore) restore ;;
  save) save ;;
  restore-libraries) restore_libraries ;;
  save-libraries) save_libraries ;;
  *) sed -n '2,5p' "$0"; exit 1 ;;
esac
