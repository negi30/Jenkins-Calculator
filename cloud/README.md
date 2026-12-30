# Deploy to AWS EC2

This puts the calculator on a public address. Jenkins on your computer still runs
every check. Only a version that passes all of them, and works in the local
cluster, is sent to the server.

```
Jenkins on your computer --(SSH: tested image)--> EC2 server
                                                  └── Kubernetes (k3s)
Visitors --(HTTP, port 80)----------------------------> calculator, 2 pods
```

The app stays online when your computer is off. You only need Jenkins to deploy.

## 1. Create the server

In the AWS Console, pick the region closest to you (top right). Open **EC2**,
click **Launch instance**, and set:

| Setting | Value |
|---|---|
| Name | `calculator` |
| System | Ubuntu Server LTS |
| Architecture | **64-bit (Arm)** on an Apple Silicon Mac, **64-bit (x86)** on Intel |
| Instance type | `t4g.small` for Arm, `t3.small` for x86. Check that it's marked **Free tier eligible** |
| Key pair | **Create new**, type ED25519, format `.pem`. Keep the downloaded file private |
| SSH traffic | Allow, from **My IP**, not Anywhere |
| HTTP traffic | Allow, from the internet |
| HTTPS traffic | Leave off, because the app has no HTTPS yet |
| Storage | 16 GiB, gp3 |
| Advanced details → Credit specification | **Standard**, so heavy use slows the server instead of costing extra |

Launch it, then copy its **Public IPv4 address** from the instance page.

The server uses your AWS credits for as long as it exists.

## 2. Set up the server

Run this from the project folder, with your own address and key file:

```bash
./cloud/setup.sh 203.0.113.10 ~/Downloads/calculator.pem
```

It installs Kubernetes and creates a separate key for Jenkins. That takes a few
minutes. At the end it prints two values that you need next: `CLOUD_HOST_KEY`
(the line that starts with `ssh-ed25519`) and `CLOUD_HOST`.

## 3. Connect Jenkins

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
| `CLOUD_HOST` | The server's address, without `http://` |
| `CLOUD_HOST_KEY` | The whole `ssh-ed25519 ...` line |

Save, then click **Build Now** on the `calculator` job. The **Deploy to cloud**
stage was skipped until now. When it passes, open `http://` followed by your
server's address.

To stop deploying to the server, delete `CLOUD_HOST` from that page.

## How it is protected

- **The Jenkins key can only deploy the calculator.** It can't open a shell, make
  tunnels or read the cluster's secrets. Jenkins never has your AWS login or your
  `.pem` key.
- **Jenkins checks the server's identity** before it sends anything.
- **Kubernetes isn't open to the internet.** Only port 80 is, plus SSH from your
  own address.
- **Failed deployments roll back** to the previous version by themselves.

The site uses plain HTTP and has no login. That's fine for a calculator, but not
for passwords or personal data. HTTPS needs a domain name.

## If something goes wrong

| Problem | Fix |
|---|---|
| Setup or Jenkins can't connect: "timed out" | Your home address may have changed. In EC2, edit the security group's SSH rule and choose **My IP** again |
| It worked before, and the address has now changed | Stopping and starting a server gives it a new address. Run `setup.sh` again and update `CLOUD_HOST` |
| "Host key verification failed" | `CLOUD_HOST` or `CLOUD_HOST_KEY` doesn't match this server. Run `setup.sh` again and copy both values |
| `exec format error` in the pod logs | The server's architecture doesn't match your computer's. See the table in step 1 |

To look around on the server:

```bash
ssh -i ~/Downloads/calculator.pem ubuntu@203.0.113.10 sudo k3s kubectl -n calculator get pods
```

## Delete it

1. In EC2, select the instance and choose **Instance state → Terminate**. Just
   stopping it still uses credits for storage.
2. In Jenkins, delete `CLOUD_HOST` and the `cloud-deploy-key` credential.
3. Delete the `.cloud` folder and the `.pem` file from your computer.
