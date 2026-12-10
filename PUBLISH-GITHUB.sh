#!/usr/bin/env bash
# YAFX - build and publish on GitHub, from macOS or Linux (the Windows tool is PUBLISH-GITHUB.bat).
# Puts the committed version on GitHub, in three steps:
#   1. the source: pushes main (never forced) and the tag vNN on it
#   2. the release vNN: the .fwsc packages + the newest CHANGELOG entry as notes (created, or updated if it exists)
#   3. the web installer / editor on GitHub Pages: branch gh-pages = docs/ with the packages; older packages already on
#      gh-pages are kept, so links to earlier builds keep working
# Usage: ./PUBLISH-GITHUB.sh [--dry-run] [--source-only] [--skip-build] [--test] [--repo OWNER/NAME]
#   --dry-run      run every check, build, and print what would be pushed; nothing leaves this machine
#   --source-only  step 1 only (no build, no release, no installer)
#   --skip-build   use the packages already in docs/firmware (they must match the version)
#   --test         run the host tests (make test) before publishing
# Needs: git, gh (logged in: gh auth login), node 18+, and Docker for the build. Commit your work first: only committed
# files are published, and the version (firmware/openpocket.c) must be bumped as in CLAUDE.md "Version bump".
set -euo pipefail
cd "$(dirname "$0")"

DRY=0; SOURCE_ONLY=0; SKIP_BUILD=0; RUN_TESTS=0; REPO=""
while [ $# -gt 0 ]; do
  case "$1" in
    --dry-run) DRY=1 ;;
    --source-only) SOURCE_ONLY=1 ;;
    --skip-build) SKIP_BUILD=1 ;;
    --test) RUN_TESTS=1 ;;
    --repo) REPO="${2:?--repo needs OWNER/NAME}"; shift ;;
    -h|--help) sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "unknown option: $1 (see --help)" >&2; exit 2 ;;
  esac
  shift
done

step() { printf '\n\033[36m== %s\033[0m\n' "$*"; }
fail() { printf '\n\033[31mERROR: %s\033[0m\n' "$*" >&2; exit 1; }
run()  { if [ "$DRY" = 1 ]; then echo "  (dry run) $*"; else "$@"; fi; }

# ---- checks: nothing is pushed until all of them pass ----
step "Checks"
for t in git gh node; do command -v "$t" >/dev/null || fail "$t is not installed (brew install $t)"; done
gh auth status >/dev/null 2>&1 || fail "gh is not logged in: run  gh auth login"
if [ -z "$REPO" ]; then
  url="$(git remote get-url origin)"
  REPO="$(printf '%s' "$url" | sed -E 's#^(https://github.com/|git@github.com:)##; s#\.git$##')"
fi
OWNER="${REPO%%/*}"; NAME="${REPO#*/}"
PAGES="https://${OWNER}.github.io/${NAME}/"
[ "$(git rev-parse --abbrev-ref HEAD)" = main ] || fail "not on main"
[ -z "$(git status --porcelain --untracked-files=no)" ] || fail "uncommitted changes: commit them first (only committed files are published)"
git fetch -q origin
if git rev-parse -q --verify origin/main >/dev/null; then
  git merge-base --is-ancestor origin/main HEAD || fail "GitHub's main has commits this folder does not: pull (git pull --rebase) first; nothing is ever forced"
fi
VER="$(sed -nE 's/^#define OP_VERSION_NUM "([0-9]+\.[0-9]+\.[0-9]+)".*/\1/p' firmware/openpocket.c | head -1)"
[ -n "$VER" ] || fail "OP_VERSION_NUM not found in firmware/openpocket.c"
BUILD="$VER"; TAG="v$VER"   # the packages are PocketX_X.Y.Z.fwsc (0.9.0 on)
echo "repository $REPO, version $TAG, commit $(git rev-parse --short HEAD)"
remote_tag="$(git ls-remote --tags origin "refs/tags/$TAG^{}" | cut -f1)"
[ -n "$remote_tag" ] || remote_tag="$(git ls-remote --tags origin "refs/tags/$TAG" | cut -f1)"
if [ -n "$remote_tag" ] && [ "$remote_tag" != "$(git rev-parse HEAD)" ]; then
  fail "the tag $TAG on GitHub points at another commit ($remote_tag): bump the version (CLAUDE.md 'Version bump') for a new release"
fi

if [ "$SOURCE_ONLY" = 0 ]; then
  if [ "$SKIP_BUILD" = 0 ]; then
    step "Build (firmware + packages)"
    node tools/op.mjs package
  fi
  for m in PocketX BlackBox; do [ -f "docs/firmware/${m}_${BUILD}.fwsc" ] || fail "docs/firmware/${m}_${BUILD}.fwsc missing: build first (or drop --skip-build)"; done
  node tests/test_version_sync.mjs >/dev/null || { node tests/test_version_sync.mjs | grep FAIL; fail "the version is not bumped everywhere (tests/test_version_sync.mjs)"; }
  if [ "$RUN_TESTS" = 1 ]; then step "Host tests"; make test || fail "make test failed"; fi
fi

# ---- 1. the source ----
step "1. Source: main and the tag $TAG"
run git push origin main
if [ -z "$remote_tag" ]; then
  git rev-parse -q --verify "refs/tags/$TAG" >/dev/null || run git tag -a "$TAG" -m "YAFX $TAG"
  run git push origin "$TAG"
else
  echo "  the tag $TAG is already on this commit"
fi
echo "Source: https://github.com/$REPO/tree/$TAG"
[ "$SOURCE_ONLY" = 1 ] && { echo; echo "Source only: no release, no installer update."; exit 0; }

WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT

# ---- 2. the release ----
step "2. Release $TAG"
NOTES="$WORK/notes.md"
{
  printf 'Yet Another FX (OpenPocket fork) %s\n\n' "$TAG"
  printf 'Install from the browser (Chrome / Edge): %sinstall.html\n' "$PAGES"
  printf 'Preset editor (v32 and newer): %seditor.html\n' "$PAGES"
  printf 'Without internet: INSTALL-OFFLINE.bat in the source.\n\n'
  printf 'Packages: PocketX_%s.fwsc (Donner Pocket X), BlackBox_%s.fwsc (M-VAVE BlackBox).\n' "$BUILD" "$BUILD"
  printf 'Source: https://github.com/%s/tree/%s\n\n' "$REPO" "$TAG"
  awk '/^## /{n++} n==1' docs/CHANGELOG.md     # the newest entry
} > "$NOTES"
PKGS=("docs/firmware/PocketX_${BUILD}.fwsc" "docs/firmware/BlackBox_${BUILD}.fwsc")
if gh release view "$TAG" -R "$REPO" >/dev/null 2>&1; then
  run gh release upload "$TAG" "${PKGS[@]}" -R "$REPO" --clobber
  run gh release edit "$TAG" -R "$REPO" --draft=false --notes-file "$NOTES" --latest
else
  run gh release create "$TAG" "${PKGS[@]}" -R "$REPO" --latest --title "Yet Another FX $TAG" --notes-file "$NOTES"
fi
[ "$DRY" = 1 ] && { echo "  notes:"; sed 's/^/    | /' "$NOTES" | head -12; }

# ---- 3. GitHub Pages ----
step "3. Web installer on GitHub Pages (gh-pages)"
PG="$WORK/pages"; mkdir -p "$PG"
cp -R docs/. "$PG/"
find "$PG" -name .DS_Store -delete
# only this version's packages from docs/firmware (older local builds are left out) ...
find "$PG/firmware" -name '*.fwsc' ! -name "*_${BUILD}.fwsc" -delete
# ... plus every older package already published, so earlier builds stay downloadable
if git fetch -q origin gh-pages 2>/dev/null; then
  git ls-tree -r --name-only origin/gh-pages -- firmware | grep '\.fwsc$' | while read -r f; do
    [ -e "$PG/$f" ] || git show "origin/gh-pages:$f" > "$PG/$f"
  done
fi
touch "$PG/.nojekyll"
echo "  packages: $(cd "$PG/firmware" && ls *.fwsc | tr '\n' ' ')"
GNAME="$(git config user.name)"; GMAIL="$(git config user.email)"
(
  cd "$PG"
  git init -q && git checkout -q -b gh-pages && git add -A
  git -c user.name="$GNAME" -c user.email="$GMAIL" commit -q -m "YAFX $TAG: the web installer"
  if [ "$DRY" = 1 ]; then echo "  (dry run) git push --force https://github.com/$REPO.git gh-pages"
  else git push --force "https://github.com/$REPO.git" gh-pages; fi
)
run gh api -X POST "repos/$REPO/pages" -f "source[branch]=gh-pages" -f "source[path]=/" >/dev/null 2>&1 || true   # (already on: refused, fine)

echo
[ "$DRY" = 1 ] && echo "Dry run: nothing was pushed."
echo "Release:   https://github.com/$REPO/releases/tag/$TAG"
echo "Installer: ${PAGES}install.html   (GitHub Pages takes a minute or two)"
echo "Editor:    ${PAGES}editor.html"
