#!/usr/bin/env bash
# Creates the Kubernetes cluster if needed, then starts Jenkins and the registry.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p .kube/jenkins
chmod 700 .kube
# Keep this cluster's login inside the project, not in ~/.kube/config.
export KUBECONFIG="$PWD/.kube/config"

if ! kind get clusters 2>/dev/null | grep -qx calc; then
    kind create cluster --config k8s/kind.yaml --wait 120s
fi
kind export kubeconfig --name calc
kind get kubeconfig --name calc --internal > .kube/jenkins/config

# To the cluster, "localhost:5001" would mean itself: point it at the registry.
docker exec calc-control-plane mkdir -p /etc/containerd/certs.d/localhost:5001
echo '[host."http://calc-registry:5000"]' |
    docker exec -i calc-control-plane tee /etc/containerd/certs.d/localhost:5001/hosts.toml >/dev/null

docker compose up -d --build
echo "Jenkins is starting at http://localhost:8090"
