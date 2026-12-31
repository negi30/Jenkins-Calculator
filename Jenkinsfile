pipeline {
    agent any

    options {
        timeout(time: 30, unit: 'MINUTES')
        buildDiscarder(logRotator(numToKeepStr: '10'))
        disableConcurrentBuilds()
    }

    triggers {
        // Look for new commits about every 2 minutes. GitHub can't reach a
        // Jenkins on your own computer, so a webhook wouldn't work here.
        pollSCM('H/2 * * * *')
    }

    environment {
        REPOSITORY = 'localhost:5001/calculator'
        APP_URL = 'http://calc-control-plane:30080'
    }

    // Jenkins checks out the code automatically before the first stage.
    stages {
        stage('CI') {
            // Build ci/Dockerfile and run the stages below inside it. The container
            // is deleted afterwards; the workspace and compiled program remain.
            agent {
                dockerfile {
                    dir 'ci'
                    reuseNode true
                }
            }
            stages {
                stage('Build') {
                    steps {
                        sh '''
                            rm -rf build* reports && mkdir reports
                            cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
                            cmake --build build
                        '''
                    }
                }

                stage('Unit tests') {
                    steps {
                        sh 'ctest --test-dir build --output-on-failure --output-junit "$WORKSPACE/reports/unit.xml"'
                    }
                    post {
                        always {
                            junit 'reports/unit.xml'
                        }
                    }
                }

                stage('Static analysis') {
                    steps {
                        sh '''
                            cppcheck --enable=warning,performance,portability \
                                --std=c++20 --error-exitcode=1 --inline-suppr \
                                --suppress=missingIncludeSystem -I src src
                        '''
                    }
                }

                stage('Memory and thread checks') {
                    parallel {
                        stage('Address + UB') {
                            steps {
                                sh '''
                                    cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSANITIZE=address,undefined
                                    cmake --build build-asan --parallel 2 --target calc_tests
                                    ASAN_OPTIONS=detect_leaks=1 ./build-asan/calc_tests
                                '''
                            }
                        }
                        stage('Threads') {
                            steps {
                                sh '''
                                    cmake -S . -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSANITIZE=thread
                                    cmake --build build-tsan --parallel 2 --target calc_tests
                                    ./build-tsan/calc_tests
                                '''
                            }
                        }
                        stage('Valgrind') {
                            steps {
                                sh '''
                                    valgrind --quiet --error-exitcode=1 --leak-check=full \
                                        --errors-for-leak-kinds=definite ./build/calc_tests
                                '''
                            }
                        }
                    }
                }

                stage('Memory limit') {
                    steps {
                        sh 'bash scripts/memory-check.sh build'
                    }
                }
            }
        }

        stage('Docker image') {
            steps {
                script {
                    env.VERSION = "${env.BUILD_NUMBER}-${env.GIT_COMMIT.take(7)}"
                    env.IMAGE = "${env.REPOSITORY}:${env.VERSION}"
                }
                sh '''
                    docker build --build-arg APP_VERSION="$VERSION" -t "$IMAGE" .
                    docker push "$IMAGE"
                '''
            }
        }

        stage('Deploy') {
            steps {
                // Waits for the new pods, checks them, and rolls back on failure.
                sh 'bash scripts/deploy.sh'
            }
        }

        stage('Cloud') {
            // Skipped until you set CLOUD_HOST in Jenkins: see cloud/README.md.
            when {
                beforeAgent true
                expression { return env.CLOUD_HOST ? true : false }
            }
            stages {
                stage('Build for the server') {
                    // The same source, compiled for the server's x86-64 processor.
                    agent {
                        dockerfile {
                            dir 'ci'
                            reuseNode true
                        }
                    }
                    steps {
                        sh '''
                            cmake -S . -B build-cloud -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
                                -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
                                -DCMAKE_CXX_COMPILER=x86_64-linux-gnu-g++ \
                                -DCMAKE_CXX_FLAGS="-isystem /usr/local/include"
                            cmake --build build-cloud --target calc-server
                        '''
                    }
                }

                stage('Deploy to cloud') {
                    steps {
                        withCredentials([sshUserPrivateKey(credentialsId: 'cloud-deploy-key', keyFileVariable: 'SSH_KEY')]) {
                            sh '''
                                export IMAGE="$IMAGE-amd64"
                                docker build --platform linux/amd64 --provenance=false \
                                    --build-arg BUILD_DIR=build-cloud \
                                    --build-arg APP_VERSION="$VERSION" -t "$IMAGE" .
                                bash cloud/deploy.sh
                            '''
                        }
                    }
                }
            }
        }
    }

    post {
        success { echo "Version ${env.VERSION} is live at http://localhost:8088" }
        failure { echo 'Failed: open the first red stage above to see why.' }
    }
}
