#!/usr/bin/env bash
# Deploys $IMAGE, checks that $VERSION is live at $APP_URL, and otherwise
# returns to the previous version. Run by Jenkins.
set -euo pipefail

roll_back() {
    echo "deployment failed: $1"
    kubectl -n calculator get pods
    kubectl -n calculator logs -l app=calculator --tail=20 --prefix || true
    if kubectl -n calculator rollout undo deployment/calculator; then
        kubectl -n calculator rollout status deployment/calculator --timeout=120s || true
    else
        echo "there is no previous version to return to"
    fi
    exit 1
}

kubectl apply -f k8s/namespace.yaml
sed "s|IMAGE_PLACEHOLDER|$IMAGE|" k8s/app.yaml | kubectl apply -f -
kubectl -n calculator rollout status deployment/calculator --timeout=120s \
    || roll_back "the new pods did not become ready"

live=""
for _ in {1..15}; do
    live=$(curl -fsS --max-time 3 "$APP_URL/version" || true)
    [[ $live == "{\"version\":\"$VERSION\"}" ]] && break
    sleep 2
done
[[ $live == "{\"version\":\"$VERSION\"}" ]] || roll_back "expected $VERSION, got '$live'"

answer=$(curl -fsS --max-time 3 -H 'Content-Type: text/plain' --data '(2+3)*4' "$APP_URL/calculate" || true)
[[ $answer == '{"result":20}' ]] || roll_back "wrong answer: '$answer'"

echo "$VERSION is live and answering correctly"
