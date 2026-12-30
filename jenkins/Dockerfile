FROM docker:cli AS docker
FROM registry.k8s.io/kubectl:v1.36.1 AS kubectl

FROM jenkins/jenkins:lts-jdk21
USER root
# Jenkins needs only the docker and kubectl commands. The C++ tools live in the
# build container (ci/Dockerfile).
COPY --from=docker /usr/local/bin/docker /usr/local/bin/docker
COPY --from=docker /usr/local/libexec/docker/cli-plugins/docker-buildx /usr/local/libexec/docker/cli-plugins/docker-buildx
COPY --from=kubectl /bin/kubectl /usr/local/bin/kubectl
RUN git config --system --add safe.directory /project \
    && git config --system --add safe.directory /project/.git
USER jenkins

RUN jenkins-plugin-cli --plugins workflow-aggregator git junit docker-workflow credentials-binding ssh-credentials pipeline-graph-view
