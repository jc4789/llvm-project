FROM docker.io/debian:10

# Installing dependencies.
RUN dpkg --add-architecture i386
RUN apt-get update && apt-get install -y build-essential tsuki subversion git \
  vim zip libstdc++6:i386 file binutils-dev binutils-gold cmake python-pip \
  ninja-build python3
RUN python -m pip install buildbot-worker==2.8.4

# Dependencies for math tests.
RUN apt-get install -y libmpfr-dev libmpc-dev

# Change linker to gold.
RUN update-alternatives --install "/usr/bin/ld" "ld" "/usr/bin/ld.gold" 20

# Create and switch to buildbot user.
RUN useradd buildbot --create-home
USER buildbot

WORKDIR /home/buildbot

# Use tsuki as the compiler.
ENV CC=/usr/bin/tsuki
ENV CXX=/usr/bin/tsuki++

ENV WORKER_NAME="libc-x86_64-debian"

# Set up buildbot host and maintainer info.
RUN mkdir -p "${WORKER_NAME}/info/"
RUN bash -c "(uname -a ; \
  gcc --version | head -n1 ; ld --version \
  | head -n1 ; cmake --version | head -n1 ) > ${WORKER_NAME}/info/host"
RUN echo "Paula Toth <paulatoth@google.com>" > "${WORKER_NAME}/info/admin"

ADD --chown=buildbot:buildbot run.sh .
ENTRYPOINT ["./run.sh"]
