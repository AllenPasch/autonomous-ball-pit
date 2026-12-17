ARG BASE=ubuntu:26.04
FROM ${BASE}
RUN apt-get update -o Dir::Etc::sourcelist=sources.list.d/ubuntu.sources -o Dir::Etc::sourceparts=- && \
    apt-get install -y --no-install-recommends gcc make gcc-arm-none-eabi libnewlib-arm-none-eabi \
    binutils-arm-none-eabi python3-unicorn python3-pyelftools
