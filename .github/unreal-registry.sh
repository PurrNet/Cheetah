#!/usr/bin/env bash
# Only these two steps can read the registry token. Never mount Docker's credentials into the editor.
set -euo pipefail
if [[ -z ${GH_TOKEN:-} ]]; then
    echo "::error::Set UNREAL_GHCR_TOKEN to a classic GitHub token with read:packages for an Epic-linked account."
    exit 1
fi

config=$(mktemp -d)
trap 'rm -rf "$config"' EXIT
export DOCKER_CONFIG="$config"
user=$(gh api user --jq .login)
printf '%s\n' "$GH_TOKEN" | docker login ghcr.io -u "$user" --password-stdin
case "$1" in
    check)
        if ! docker manifest inspect "$UNREAL_IMAGE" >/dev/null; then
            echo "::error::Can't read $UNREAL_IMAGE. Check that Epic has published it, and the token's EpicGames membership and read:packages access."
            exit 1
        fi ;;
    pull) docker pull "$UNREAL_IMAGE" ;;
    *) exit 2 ;;
esac
