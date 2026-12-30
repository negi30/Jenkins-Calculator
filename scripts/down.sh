#!/usr/bin/env bash
# Stops everything and deletes the cluster. Jenkins jobs and pushed images are
# kept; add --all to delete those too.
set -euo pipefail
cd "$(dirname "$0")/.."

if [[ ${1:-} == --all ]]; then
    docker compose down --volumes
else
    docker compose down
fi
KUBECONFIG="$PWD/.kube/config" kind delete cluster --name calc
