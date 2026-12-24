# The compilers for the corpus: devkitPro's GCC and libraries for the console, clang, and GCC for Linux.
FROM devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
RUN apt-get update && apt-get install -y --no-install-recommends g++-aarch64-linux-gnu clang-19 lld-19 llvm-19 autoconf automake libtool gettext xxd zip unzip nasm bison flex tcl python3-mako
ENV PATH=/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:/opt/devkitpro/portlibs/switch/bin:/usr/lib/llvm-19/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
# A project's own build files can start any number of compilers: JKSV's ask for "make -j", which sets no
# limit and overrides ours. So GCC's compilers themselves wait until fewer than two are running.
RUN printf '%s\n' '#!/bin/bash' \
        'while :; do' \
        '    for slot in 1 2; do' \
        '        exec 9> /tmp/compiler-$slot' \
        '        flock -n 9 && exec "$0.real" "$@"' \
        '    done' \
        '    sleep 0.2' \
        'done' > /usr/local/bin/two-at-a-time && chmod +x /usr/local/bin/two-at-a-time && \
    find /opt/devkitpro/devkitA64/libexec /usr/lib/gcc* \( -name cc1 -o -name cc1plus -o -name lto1 \) -type f | \
    while read -r f; do mv "$f" "$f.real" && cp /usr/local/bin/two-at-a-time "$f"; done
