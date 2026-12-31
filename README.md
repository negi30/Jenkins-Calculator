# Jenkins-Calculator : C++ calculator with a Jenkins, Docker and Kubernetes pipeline

A small calculator web API in C++20, and a complete CI/CD pipeline around it that
runs on your own computer. Each commit is built, tested, packaged and deployed to
a local Kubernetes cluster. A commit that fails any check is never deployed.

I built it to learn Jenkins and Kubernetes. The app is simple on purpose: the
pipeline is the point.

```mermaid
flowchart LR
    commit[git commit] --> jenkins[Jenkins]
    jenkins --> ci[Build and test<br>in a C++ container]
    ci --> image[Docker image]
    image --> registry[(Local registry)]
    registry --> k8s[Kubernetes<br>2 pods]
    k8s --> check{Right version,<br>right answer?}
    check -- yes --> live[Live]
    check -- no --> undo[Roll back]
```

## The pipeline

The [Jenkinsfile](Jenkinsfile) is declarative. The C++ tools aren't installed on
Jenkins: they live in a container ([ci/Dockerfile](ci/Dockerfile)) that Jenkins
starts for each build and deletes afterwards.

| Stage | What it does |
|---|---|
| Build | Compiles with CMake and Ninja, treating warnings as errors |
| Unit tests | Runs 44 GoogleTest tests and shows the results in Jenkins |
| Static analysis | Runs cppcheck |
| Memory and thread checks | Runs the tests under AddressSanitizer with UBSan, ThreadSanitizer, and Valgrind, in parallel |
| Memory limit | Sends 20,000 requests, then fails if the server uses over 64 MB or doesn't shut down cleanly |
| Docker image | Packages the program that was just tested and pushes it to the local registry |
| Deploy | Updates Kubernetes, checks the live version and an answer, and rolls back on failure |
| Cloud | Optional: compiles the same source for a public x86-64 server and deploys it there. Skipped until you [set one up](cloud/README.md) |

Jenkins checks for new commits about every 2 minutes. A full build takes about a
minute once the images are downloaded (measured on an Apple Silicon Mac).

## Run it

You need [Docker Desktop](https://www.docker.com/products/docker-desktop/),
`kubectl` (included with Docker Desktop), Git and
[kind](https://kind.sigs.k8s.io/) (`brew install kind`). It has been tested on
macOS with Apple Silicon. Ports 5001, 8088 and 8090 must be free.

1. Clone this repository and open its folder in a terminal. Run all the commands
   below from there.

   ```bash
   git clone https://github.com/negi30/Jenkins-Calculator.git && cd Jenkins-Calculator
   ```

2. Start the cluster, the registry and Jenkins. The first run downloads a few GB.

   ```bash
   ./scripts/up.sh
   ```

3. Get the first-time Jenkins password. Wait a minute if the file isn't there yet.

   ```bash
   docker compose exec jenkins cat /var/jenkins_home/secrets/initialAdminPassword
   ```

4. Open http://localhost:8090, paste the password, choose **Install suggested
   plugins** and create your user. The account exists only in this Jenkins.

5. Click **New Item**, name it `calculator`, choose **Pipeline** and click **OK**.
   In the **Pipeline** section, set:

   | Setting | Value |
   |---|---|
   | Definition | Pipeline script from SCM |
   | SCM | Git |
   | Repository URL | `file:///project` |
   | Branch Specifier | `*/main` |
   | Script Path | `Jenkinsfile` |

6. Click **Save**, then **Build Now**. When it passes, open http://localhost:8088.

`file:///project` is this folder, as Jenkins sees it. Jenkins builds your local
commits, so you don't need to push them anywhere. Uncommitted changes are ignored.

## API

| Request | Reply |
|---|---|
| `GET /` | A calculator page |
| `POST /calculate` with the expression as the body | `{"result":20}` |
| `GET /calculate?expr=2%2B3` | `{"result":5}` |
| `GET /version` | `{"version":"7-1a2b3c4"}`: Jenkins build number, then commit |
| `GET /stats` | Request, error and cache counters for the pod that answers |
| `GET /health` | `ok` |

```bash
curl -H 'Content-Type: text/plain' --data '(2+3)*4' http://localhost:8088/calculate
```

It supports `+ - * / % ^`, brackets, decimals and `1e3` notation. Mistakes get
status 400 and the position of the problem, counted from 0:

```json
{"error":"cannot divide by zero","position":1}
```

In a URL, write `+` as `%2B`, because a plain `+` means a space.

## How memory is managed

- **Ownership:** standard containers own all the data, so the code has no manual
  `new` or `delete`.
- **Result cache:** recent results are kept within a fixed budget (`CACHE_BYTES`,
  8 MB by default). When it's full, the least recently used result goes first. A
  lock protects it, and reads return copies.
- **Limits per request:** 256 characters, 64 levels of nesting and a 1 KB body.
- **Last safety net:** Kubernetes restarts a pod that uses more than 128 MB.

Each pod has its own cache. That's safe because an expression always has the same
answer.

## Settings

| Variable | Default | Meaning |
|---|---|---|
| `PORT` | `8080` | Port the server listens on |
| `CACHE_BYTES` | `8388608` | Result cache budget, up to 64 MB; `0` turns it off |
| `APP_VERSION` | `dev` | Shown at `/version`; set by the pipeline |

A bad value stops the server at startup with a message that says why.

## Project layout

| Path | Contents |
|---|---|
| `src/` | The server: expression parser, result cache, settings and HTTP routes |
| `tests/` | Unit tests and the load generator |
| `ci/Dockerfile` | The build container with the C++ tools |
| `Dockerfile` | The image that ships, with only the compiled program added |
| `Jenkinsfile` | The pipeline |
| `k8s/` | The cluster, namespace, deployment and service |
| `jenkins/`, `compose.yaml` | Local Jenkins and the image registry |
| `scripts/` | Start, stop, deploy and memory check scripts |
| `cloud/` | Optional deployment to a free Oracle Cloud server, with a [guide](cloud/README.md) |

## Exercises

For the `kubectl` commands, first run `export KUBECONFIG="$PWD/.kube/config"`.

1. **Break a calculation:** change `left + right` to `left - right` in
   `src/calculator.cpp` and commit. The build fails at **Unit tests** and the
   live version doesn't change. Undo it with `git revert --no-edit HEAD`.
2. **Add a memory leak:** put `new int[100];` at the top of `evaluate` and commit.
   **Static analysis** stops it. AddressSanitizer catches it too, if you run it.
3. **Break a deployment:** change `CACHE_BYTES` to `"bad"` in `k8s/app.yaml` and
   commit. The new pod crashes at startup, the old ones keep answering, and the
   pipeline rolls back after about 90 seconds.
4. **Replace a pod:** run `kubectl -n calculator get pods -w`, then delete a pod
   from another terminal.
5. **Scale:** run `kubectl -n calculator scale deployment/calculator --replicas=4`.

## Stop

`./scripts/down.sh` stops everything and deletes the cluster. It keeps your
Jenkins user, jobs and images: next time, run `./scripts/up.sh`, then click
**Build Now** to deploy again. `./scripts/down.sh --all` deletes all of it.

## If something goes wrong

| Problem | Fix |
|---|---|
| "No such file" or "no configuration file provided" | Run the command from the project folder |
| Jenkins shows an error under Repository URL | Commit the project first, on the `main` branch |
| http://localhost:8088 doesn't open | Nothing is deployed until a build passes |
| "Port is already allocated" | Stop whatever is using port 5001, 8088 or 8090 |

## Not for production as is

Jenkins has full control of Docker on your computer and admin rights on the
practice cluster. The registry has no password and the app has no HTTPS. The
published ports only accept connections from your own computer.

## License

[MIT](LICENSE). The HTTP library,
[cpp-httplib](https://github.com/yhirose/cpp-httplib), is also MIT licensed and
is downloaded during the build.
