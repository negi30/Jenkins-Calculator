#!/usr/bin/env bash
# Sends the tested image $IMAGE to the cloud server, deploys it, and checks that
# $VERSION is live on the public address. Run by Jenkins.
# Needs CLOUD_HOST, CLOUD_HOST_KEY and SSH_KEY (the path of the deploy key).
set -euo pipefail

known_hosts=$(mktemp)
trap 'rm -f "$known_hosts"' EXIT
echo "$CLOUD_HOST $CLOUD_HOST_KEY" > "$known_hosts"

# Only connects if the server proves that it is the one we set up.
cloud() {
    ssh -i "$SSH_KEY" -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=15 \
        -o ServerAliveInterval=15 -o StrictHostKeyChecking=yes \
        -o UserKnownHostsFile="$known_hosts" "deploy@$CLOUD_HOST" "$1"
}

echo "sending $IMAGE"
docker save "$IMAGE" | gzip | cloud import

sed "s|IMAGE_PLACEHOLDER|$IMAGE|" k8s/app.yaml |
    cloud deploy   # rolls back by itself if the new pods don't start

url="http://$CLOUD_HOST"   # redirects to https if the server has a domain
expected="{\"version\":\"$VERSION\"}"
live=""
for _ in {1..20}; do
    live=$(curl -fsSL --max-time 5 "$url/version" || true)
    [[ $live == "$expected" ]] && break
    sleep 2
done
answer=$(curl -fsSL --max-time 5 -H 'Content-Type: text/plain' --data '(2+3)*4' "$url/calculate" || true)

if [[ $live != "$expected" || $answer != '{"result":20}' ]]; then
    echo "the public check failed: version '$live', answer '$answer'"
    cloud undo || true
    exit 1
fi
echo "$VERSION is live at $url"
