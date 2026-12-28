#!/bin/sh
# Publish this local git repository to your GitHub account.
#
# Option A (with GitHub CLI `gh` authenticated):
#   gh repo create thinkpad-t23-netbsd-savage --public --source=. --remote=origin --push
#
# Option B (plain git after creating an empty repo on github.com):
#   GITHUB_USER=your-username ./scripts/push-to-github.sh

set -eu

REPO_NAME="${REPO_NAME:-thinkpad-t23-netbsd-savage}"
GITHUB_USER="${GITHUB_USER:-}"

if command -v gh >/dev/null 2>&1; then
    echo "Creating and pushing GitHub repository via gh..."
    exec gh repo create "$REPO_NAME" --public --source=. --remote=origin --push
fi

if [ -z "$GITHUB_USER" ]; then
    echo "Set GITHUB_USER=<your-github-username> (or install gh CLI)." >&2
    echo "Example: GITHUB_USER=elija $0" >&2
    exit 1
fi

REMOTE_URL="https://github.com/${GITHUB_USER}/${REPO_NAME}.git"
if git remote get-url origin >/dev/null 2>&1; then
    git remote set-url origin "$REMOTE_URL"
else
    git remote add origin "$REMOTE_URL"
fi

git push -u origin main
