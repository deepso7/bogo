# The compilers for the corpus: devkitPro's GCC and libraries for the console, clang, and GCC for Linux.
FROM devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
RUN apt-get update && apt-get install -y --no-install-recommends g++-aarch64-linux-gnu clang-19 lld-19 llvm-19 autoconf automake libtool gettext xxd zip unzip nasm bison flex tcl python3-mako
ENV PATH=/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:/opt/devkitpro/portlibs/switch/bin:/usr/lib/llvm-19/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
