# Deploy to a free Oracle Cloud server

This puts the calculator on a public address. Jenkins on your computer still runs
every check. Only a version that passes all of them, and works in the local
cluster, is sent to the server.

```
Jenkins on your computer --(SSH: image)--> Oracle server
                                           ├── Caddy (web server, HTTPS)
                                           └── Kubernetes (k3s): calculator, 2 pods
Visitors --(HTTPS)-------------------------> Caddy --> calculator
```

The app stays online when your computer is off. You only need Jenkins to deploy.

The server has an x86-64 processor. Jenkins runs the tests on your computer's own
processor, then compiles the same source again for the server. After deploying, it
checks the live version and one answer, but it doesn't run the unit tests there.

## 1. Create the server

Create an SSH key for it, from the project folder. Git ignores the `.cloud` folder.

```bash
mkdir -p .cloud && chmod 700 .cloud && ssh-keygen -t ed25519 -N '' -f .cloud/server.pem
```

In the Oracle Cloud Console, open **Compute → Instances → Create instance**, and
set:

| Setting | Value |
|---|---|
| Name | `calculator` |
| Image | Canonical Ubuntu 24.04 |
| Shape | `VM.Standard.E2.1.Micro`, under **Specialty and previous generation**. Check that it's marked **Always Free-eligible** |
| Networking | A public subnet, with a public IPv4 address |
| SSH keys | Paste the contents of `.cloud/server.pem.pub` |

Then open the web ports for this server only:

1. On the instance's **Networking** tab, open its network, then **Security →
   Create Network Security Group**. Add two rules, for destination ports 80 and
   443: ingress, source CIDR `0.0.0.0/0`, protocol TCP.
2. Back on the instance's **Networking** tab, click **Edit** next to **Network
   security groups** and add the group.

Copy the **Public IPv4 address** from the same tab.

Always Free allows two servers of this size, in your home region. Oracle may take
back free servers that are almost idle for a week, and a small calculator is.

## 2. Get a free domain name

The site also works on the server's IP address, but a name is easier to remember and
can move to a new server. At [DuckDNS](https://www.duckdns.org), sign in, add a
name, and set its **current ip** to the server's address. To skip this and use
only the IP address, leave the name out of the command below.

## 3. Set up the server

Run this from the project folder, with your own address and name:

```bash
./cloud/setup.sh 203.0.113.10 .cloud/server.pem your-name.duckdns.org
```

It installs Kubernetes and Caddy, and creates a separate key for Jenkins. That
takes a few minutes. Caddy gets free Let's Encrypt certificates for the name and the
IP address, and renews them by itself. The one for the IP address lasts only about 6
days, so it's renewed often. If it stops with an error, run it again. At the end it prints two values that you need next: `CLOUD_HOST_KEY`
(the line that starts with `ssh-ed25519`) and `CLOUD_HOST`.

## 4. Connect Jenkins

**Add the deploy key.** Copy it to your clipboard:

```bash
pbcopy < .cloud/jenkins_key
```

In Jenkins, open **Manage Jenkins → Credentials → System → Global credentials →
Add Credentials**, and set:

| Setting | Value |
|---|---|
| Kind | SSH Username with private key |
| ID | `cloud-deploy-key` |
| Username | `deploy` |
| Private Key | **Enter directly → Add**, then paste |

**Add the server's details.** Open **Manage Jenkins → System**. Under **Global
properties**, tick **Environment variables** and add both:

| Name | Value |
|---|---|
| `CLOUD_HOST` | Your domain name, or the server's address if you have none. Leave out `https://` |
| `CLOUD_HOST_KEY` | The whole `ssh-ed25519 ...` line |

Save, then click **Build Now** on the `calculator` job. The **Cloud**
stage was skipped until now. When it passes, open `https://` followed by your
domain name or IP address.

To stop deploying to the server, delete `CLOUD_HOST` from that page.

## How it is protected

- **The Jenkins key can only deploy the calculator.** It can't open a shell, make
  tunnels or read the cluster's secrets. Jenkins never has your Oracle login or
  the server's admin key.
- **Jenkins checks the server's identity** before it sends anything.
- **Kubernetes isn't open to the internet.** Only ports 80 and 443 and SSH
  are, and SSH accepts keys, not passwords.
- **Failed deployments roll back** to the previous version by themselves.

The site has no login, so anyone with the address can use it. Requests
for any other name that points to the server are answered over plain HTTP.

## Fitting in 1 GB of memory

`server-setup.sh` adds 2 GB of swap and installs k3s without the parts that the
calculator doesn't use: Traefik, ServiceLB, CoreDNS, metrics-server, local storage and the
Helm controller. With all of them, this server was too overloaded to finish the
setup. Pods can't look up names without CoreDNS, which the calculator never does.

## If something goes wrong

| Problem | Fix |
|---|---|
| Setup or Jenkins can't connect: "timed out" | Check that the instance is running and that the address is right |
| The setup works but the site doesn't open | Check that the security group is attached and allows ports 80 and 443 |
| `https://` doesn't open | Check that the domain name points to the server. Then see why on the server: `sudo journalctl -u caddy` |
| The server has a new address | Update it at DuckDNS, then run `setup.sh` again and update `CLOUD_HOST_KEY` |
| "Host key verification failed" | `CLOUD_HOST` or `CLOUD_HOST_KEY` doesn't match this server. Run `setup.sh` again and copy both values |
| `exec format error` in the pod logs | The server isn't x86-64. Arm servers need a different build |

After a restart, the site takes about 2 minutes to come back.

To look around on the server:

```bash
ssh -i .cloud/server.pem ubuntu@203.0.113.10 sudo k3s kubectl -n calculator get pods
```

## Delete it

1. In Oracle, open the instance and choose **Actions → Terminate**. Tick the
   option that also deletes the boot volume.
2. In Jenkins, delete `CLOUD_HOST` and the `cloud-deploy-key` credential.
3. Delete the `.cloud` folder from your computer.
