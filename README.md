# C++ calculator with Jenkins, Docker and Kubernetes

A calculator web API. Each commit is built, tested, packaged and deployed by a
declarative Jenkins pipeline. There is no Maven: the C++ tools live in a
container (`ci/Dockerfile`) that Jenkins starts for each build.

```
commit → Build → Unit tests → Static analysis → Memory and thread checks
       → Memory limit → Docker image → Deploy (rolls back if it fails)
```

## Run it

You need Docker Desktop and `kind` (`brew install kind`).

1. Commit the project. Jenkins only builds committed code.

   ```bash
   git init -b main && git add . && git commit -m "Initial commit"
   ```

2. Start the cluster, registry and Jenkins. The first run downloads a few GB.

   ```bash
   ./scripts/up.sh
   ```

3. Get the first-time password. Wait a minute if the file isn't there yet.

   ```bash
   docker compose exec jenkins cat /var/jenkins_home/secrets/initialAdminPassword
   ```

4. Open http://localhost:8090, paste it, choose **Install suggested plugins**
   and create your user.
5. **New Item** → name it `calculator` → **Pipeline** → **OK**. Under
   **Pipeline**, choose **Pipeline script from SCM** → **Git**, then set:
   - Repository URL: `file:///project`
   - Branch Specifier: `*/main`
   - Script Path: `Jenkinsfile`
6. **Save** → **Build Now**. When it passes, open http://localhost:8088.

After that first build, Jenkins picks up new commits by itself.

## API

| Request | Reply |
|---|---|
| `POST /calculate` with body `(2+3)*4` | `{"result":20}` |
| `GET /calculate?expr=2%2B3` | `{"result":5}` |
| `GET /version`, `/stats`, `/health` | Build number, counters, `ok` |

It supports `+ - * / % ^`, brackets, decimals and `1e3`. Bad input gets status
400, a message and the position of the mistake. In a URL, write `+` as `%2B`.

## How memory is managed

- **Ownership:** standard containers own all the data, so the code has no
  manual `new` or `delete`.
- **Result cache:** recent results are kept within a fixed budget
  (`CACHE_BYTES`, 8 MB by default). When it's full, the least recently used
  goes first. A lock protects it, and reads return copies.
- **Per-request limits:** 256 characters, 64 levels of nesting, 1 KB body.
- **Checks:** AddressSanitizer, UBSan, ThreadSanitizer, Valgrind, and a load
  test that fails if the server uses over 64 MB.
- **Last safety net:** Kubernetes restarts a pod that goes over 128 MB.

Each pod has its own cache. That's safe because the same expression always has
the same answer.

## Exercises

For the `kubectl` commands, first run `export KUBECONFIG="$PWD/.kube/config"`.

1. **Break a test:** change `left + right` to `left - right` in
   `src/calculator.cpp` and commit. The deployment is blocked.
2. **Add a leak:** put `new int[100];` at the top of `evaluate` and commit. See
   which stage catches it.
3. **Replace a pod:** run `kubectl -n calculator get pods -w`, then delete one
   from another terminal.
4. **Roll back:** `kubectl -n calculator rollout undo deployment/calculator`,
   then check `/version`.
5. **Scale:** `kubectl -n calculator scale deployment/calculator --replicas=4`.

## Stop

`./scripts/down.sh` stops everything and keeps your Jenkins jobs.
`./scripts/down.sh --all` deletes those too.

## Not for production as is

Jenkins has full control of Docker on this computer and admin rights on the
practice cluster. The registry has no password, and the app has no HTTPS. These
are only reachable from your own computer.

## License

[MIT](LICENSE). The HTTP library,
[cpp-httplib](https://github.com/yhirose/cpp-httplib), is also MIT licensed and
is downloaded during the build.
