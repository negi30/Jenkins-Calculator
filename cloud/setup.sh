#!/usr/bin/env bash
# Prepares a new Ubuntu server for the calculator. Run it on your own computer.
# It is safe to run again, for example after an error.
#
# Usage: ./cloud/setup.sh SERVER_ADDRESS PATH_TO_KEY.pem [DOMAIN]
# The site gets HTTPS on the server's IP address, and on the domain if you give one.
set -euo pipefail

if (( $# < 2 || $# > 3 )); then
    echo "usage: ./cloud/setup.sh SERVER_ADDRESS PATH_TO_KEY.pem [DOMAIN]"
    exit 2
fi
host=$1
admin_key=$2
domain=${3:-}
if [[ -n $domain && ! $domain =~ ^[A-Za-z0-9.-]+$ ]]; then
    echo "not a domain name: $domain"
    exit 2
fi
# Only an IP address gets the IP certificate.
ip=""
[[ ! $host =~ ^([0-9]{1,3}\.){3}[0-9]{1,3}$ ]] || ip=$host
project=$(cd "$(dirname "$0")/.." && pwd)
[[ -f $admin_key ]] || { echo "key file not found: $admin_key"; exit 2; }
chmod 600 "$admin_key"   # ssh refuses keys that other users can read

# Jenkins gets its own key, which can only deploy the calculator.
mkdir -p "$project/.cloud"
chmod 700 "$project/.cloud"
jenkins_key="$project/.cloud/jenkins_key"
[[ -f $jenkins_key ]] || ssh-keygen -q -t ed25519 -N '' -C jenkins-deploy -f "$jenkins_key"

ssh -i "$admin_key" -o IdentitiesOnly=yes -o StrictHostKeyChecking=accept-new \
    -o ConnectTimeout=15 -o ServerAliveInterval=15 -o ServerAliveCountMax=20 \
    "ubuntu@$host" \
    "sudo bash -s -- '$(cat "$jenkins_key.pub")' '$domain' '$ip'" < "$project/cloud/server-setup.sh"

echo
echo "The server is ready. Next, follow \"Connect Jenkins\" in cloud/README.md."
echo "CLOUD_HOST is: ${domain:-$host}"
