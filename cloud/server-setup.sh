#!/usr/bin/env bash
# Runs on the server as root, started by cloud/setup.sh.
# Installs k3s (a small Kubernetes) and a "deploy" user that can only deploy the
# calculator.
set -euo pipefail

# Everything is in a function so that bash reads the whole script before it
# starts, because the script itself arrives through standard input.
main() {
    local deploy_key=$1

    echo "==> Installing Kubernetes (k3s)"
    if ! command -v k3s >/dev/null; then
        # metrics-server is optional and would use scarce memory.
        curl -sfL https://get.k3s.io |
            INSTALL_K3S_CHANNEL=stable sh -s - server --disable metrics-server
    fi

    echo "==> Waiting for Kubernetes"
    wait_for "the node" k3s kubectl wait --for=condition=Ready node --all --timeout=5s
    wait_for "the web entry point" \
        k3s kubectl -n kube-system rollout status deployment/traefik --timeout=5s

    echo "==> Creating the calculator namespace and its limited account"
    k3s kubectl apply -f - <<'YAML'
apiVersion: v1
kind: Namespace
metadata:
  name: calculator
  labels:
    pod-security.kubernetes.io/enforce: restricted
---
apiVersion: v1
kind: ServiceAccount
metadata:
  name: deployer
  namespace: calculator
---
apiVersion: v1
kind: Secret
metadata:
  name: deployer-token
  namespace: calculator
  annotations:
    kubernetes.io/service-account.name: deployer
type: kubernetes.io/service-account-token
---
apiVersion: rbac.authorization.k8s.io/v1
kind: Role
metadata:
  name: deployer
  namespace: calculator
rules:
  - apiGroups: [apps]
    resources: [deployments]
    verbs: [get, list, watch, create, update, patch]
  - apiGroups: [apps]
    resources: [replicasets]
    verbs: [get, list, watch]
  - apiGroups: [""]
    resources: [services]
    verbs: [get, list, create, update, patch]
  - apiGroups: [""]
    resources: [pods, pods/log]
    verbs: [get, list, watch]
  - apiGroups: [networking.k8s.io]
    resources: [ingresses]
    verbs: [get, list, create, update, patch]
---
apiVersion: rbac.authorization.k8s.io/v1
kind: RoleBinding
metadata:
  name: deployer
  namespace: calculator
roleRef:
  apiGroup: rbac.authorization.k8s.io
  kind: Role
  name: deployer
subjects:
  - kind: ServiceAccount
    name: deployer
    namespace: calculator
YAML

    echo "==> Creating the deploy user"
    id deploy >/dev/null 2>&1 || useradd --create-home --shell /bin/bash deploy
    install -d -m 700 -o deploy -g deploy /home/deploy/.ssh /home/deploy/.kube
    # This key can run calc-deploy and nothing else: no shell, no tunnels.
    echo "restrict,command=\"/usr/local/bin/calc-deploy\" $deploy_key" \
        > /home/deploy/.ssh/authorized_keys
    chown deploy:deploy /home/deploy/.ssh/authorized_keys
    chmod 600 /home/deploy/.ssh/authorized_keys
    write_kubeconfig
    write_deploy_command

    echo "==> Done. CLOUD_HOST_KEY, the server's identity for Jenkins, is:"
    cut -d' ' -f1,2 /etc/ssh/ssh_host_ed25519_key.pub
}

# Tries a command for up to 5 minutes.
wait_for() {
    local what=$1 deadline=$((SECONDS + 300))
    shift
    until "$@" >/dev/null 2>&1; do
        if (( SECONDS > deadline )); then
            echo "timed out waiting for $what"
            "$@" || true
            exit 1
        fi
        sleep 2
    done
}

token() {
    k3s kubectl -n calculator get secret deployer-token -o "jsonpath={.data.$1}"
}

token_ready() { [[ -n $(token token) ]]; }

# Logs in as the limited account, not as the cluster administrator.
write_kubeconfig() {
    local ca bearer
    wait_for "the account token" token_ready
    ca=$(token 'ca\.crt')
    bearer=$(token token | base64 -d)
    install -m 600 -o deploy -g deploy /dev/null /home/deploy/.kube/calculator
    cat > /home/deploy/.kube/calculator <<YAML
apiVersion: v1
kind: Config
current-context: calculator
contexts:
  - name: calculator
    context: { cluster: local, user: deployer, namespace: calculator }
clusters:
  - name: local
    cluster:
      server: https://127.0.0.1:6443
      certificate-authority-data: $ca
users:
  - name: deployer
    user:
      token: $bearer
YAML
}

write_deploy_command() {
    cat > /usr/local/bin/calc-deploy <<'SCRIPT'
#!/usr/bin/env bash
# The only command that the Jenkins key may run. Installed by server-setup.sh.
set -euo pipefail
export KUBECONFIG=/home/deploy/.kube/calculator

kube() { /usr/local/bin/k3s kubectl -n calculator "$@"; }

undo() {
    if kube rollout undo deployment/calculator; then
        kube rollout status deployment/calculator --timeout=120s
    else
        echo "there is no previous version to return to"
    fi
}

case "${SSH_ORIGINAL_COMMAND:-}" in
    import)   # standard input: a compressed image from "docker save"
        gunzip | sudo -n /usr/local/bin/k3s ctr images import -
        ;;
    deploy)   # standard input: Kubernetes files
        kube apply -f -
        if ! kube rollout status deployment/calculator --timeout=120s; then
            echo "the new pods did not become ready"
            kube get pods || true
            kube logs -l app=calculator --tail=20 --prefix || true
            undo || true
            exit 1
        fi
        ;;
    undo)
        undo
        ;;
    *)
        echo "this key can only be used to deploy the calculator" >&2
        exit 2
        ;;
esac
SCRIPT
    chmod 755 /usr/local/bin/calc-deploy
    # Loading an image needs root, so allow exactly that one command.
    echo 'deploy ALL=(root) NOPASSWD: /usr/local/bin/k3s ctr images import -' \
        > /etc/sudoers.d/calc-deploy
    chmod 440 /etc/sudoers.d/calc-deploy
    visudo -cqf /etc/sudoers.d/calc-deploy
}

main "$@" </dev/null
