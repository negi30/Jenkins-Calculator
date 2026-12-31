#!/usr/bin/env bash
# Runs on the server as root, started by cloud/setup.sh.
# Installs k3s (a small Kubernetes), Caddy (the web server that handles HTTPS) and
# a "deploy" user that can only deploy the calculator.
set -euo pipefail

# Everything is in a function so that bash reads the whole script before it
# starts, because the script itself arrives through standard input.
main() {
    local deploy_key=$1 domain=${2:-} ip=${3:-}

    allow_pod_traffic
    allow_web_traffic
    add_swap

    echo "==> Installing Kubernetes (k3s)"
    if ! command -v k3s >/dev/null; then
        # Leaves out every add-on that the calculator doesn't use, because they are
        # too heavy for a server with 1 GB of memory.
        curl -sfL https://get.k3s.io |
            INSTALL_K3S_CHANNEL=stable sh -s - server \
            --disable traefik,servicelb,coredns,metrics-server,local-storage \
            --disable-helm-controller
    fi

    echo "==> Waiting for Kubernetes"
    wait_for "the node" k3s kubectl wait --for=condition=Ready node --all --timeout=5s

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

    install_web_server "$domain" "$ip"

    echo "==> Done. CLOUD_HOST_KEY, the server's identity for Jenkins, is:"
    cut -d' ' -f1,2 /etc/ssh/ssh_host_ed25519_key.pub
}

# Oracle's Ubuntu images come with firewall rules that reject all traffic to and
# from pods. This lifts only those: SSH and the rest stay as Oracle set them, and
# the cloud network's own firewall still decides what the internet can reach.
allow_pod_traffic() {
    local rules=/etc/iptables/rules.v4
    local pods=(INPUT -s 10.42.0.0/16 -j ACCEPT)   # the k3s pod network
    local reject=(FORWARD -j REJECT --reject-with icmp-host-prohibited)
    if [[ ! -f $rules ]] || ! grep -q '^-A FORWARD -j REJECT' "$rules"; then
        return   # not an Oracle image, or already done
    fi
    echo "==> Letting Kubernetes traffic through the server's firewall"
    # The running rules, then the file that is loaded at every restart.
    iptables -C "${pods[@]}" 2>/dev/null || iptables -I "${pods[@]}"
    while iptables -D "${reject[@]}" 2>/dev/null; do :; done
    [[ -f $rules.before-calculator ]] || cp "$rules" "$rules.before-calculator"
    sed -i -e '/^-A FORWARD -j REJECT/d' \
        -e '0,/^-A INPUT /s//-A INPUT -s 10.42.0.0\/16 -j ACCEPT\n-A INPUT /' "$rules"
}

# The same firewall also rejects visitors, so let in HTTP and HTTPS.
allow_web_traffic() {
    local rules=/etc/iptables/rules.v4 port
    [[ -f $rules ]] || return 0
    for port in 80 443; do
        iptables -C INPUT -p tcp --dport "$port" -j ACCEPT 2>/dev/null ||
            iptables -I INPUT -p tcp --dport "$port" -j ACCEPT
        grep -q "^-A INPUT -p tcp --dport $port -j ACCEPT" "$rules" ||
            sed -i "0,/^-A INPUT /s//-A INPUT -p tcp --dport $port -j ACCEPT\n-A INPUT /" "$rules"
    done
}

# Kubernetes barely fits in 1 GB, so small servers get 2 GB of disk as spare memory.
add_swap() {
    local memory_kb
    memory_kb=$(awk '/^MemTotal/ {print $2}' /proc/meminfo)
    if (( memory_kb > 1900000 )) || [[ -n $(swapon --show --noheadings) ]]; then
        return   # enough memory, or already done
    fi
    echo "==> Adding 2 GB of swap space"
    [[ -f /swapfile ]] || fallocate -l 2G /swapfile
    chmod 600 /swapfile
    mkswap /swapfile >/dev/null
    swapon /swapfile
    grep -q '^/swapfile ' /etc/fstab || echo '/swapfile none swap sw 0 0' >> /etc/fstab
}

# Caddy receives all visitors and passes them to the calculator in Kubernetes. It
# gets free certificates for the domain and the IP address, and renews them itself.
install_web_server() {
    local domain=$1 ip=$2 repo=https://dl.cloudsmith.io/public/caddy/stable
    local keyring=/usr/share/keyrings/caddy-stable-archive-keyring.gpg
    echo "==> Installing the web server (Caddy)"
    if ! command -v caddy >/dev/null; then
        curl -fsSL "$repo/gpg.key" | gpg --dearmor --yes -o "$keyring"
        echo "deb [signed-by=$keyring] $repo/deb/debian any-version main" \
            > /etc/apt/sources.list.d/caddy-stable.list
        apt-get update -q
        DEBIAN_FRONTEND=noninteractive apt-get install -yq caddy
    fi
    {
        # Browsers don't say which site they want when the address is an IP.
        [[ -z $ip ]] || printf '{\n\tdefault_sni %s\n}\n\n' "$ip"
        # Port 30080 is the calculator's port in k8s/app.yaml.
        [[ -z $domain ]] || printf '%s {\n\treverse_proxy 127.0.0.1:30080\n}\n\n' "$domain"
        # Let's Encrypt only gives IP addresses its "shortlived" (6-day) certificates.
        [[ -z $ip ]] || printf '%s {\n\ttls {\n\t\tissuer acme {\n\t\t\tprofile shortlived\n\t\t}\n\t}\n\treverse_proxy 127.0.0.1:30080\n}\n\n' "$ip"
        printf ':80 {\n\treverse_proxy 127.0.0.1:30080\n}\n'
    } > /etc/caddy/Caddyfile
    caddy validate --config /etc/caddy/Caddyfile --adapter caddyfile >/dev/null 2>&1
    systemctl enable caddy >/dev/null 2>&1
    systemctl restart caddy
}

# Tries a command for up to 10 minutes, because small servers start slowly.
wait_for() {
    local what=$1 deadline=$((SECONDS + 600))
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
