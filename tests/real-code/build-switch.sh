#!/bin/bash
# Builds Switch programs from open source, as NRO and NSO. Runs inside the container; sources are in
# /c/src, and the programs go to /c/switch/WAY/NAME.nro and .nso.
#
#   homebrew     the programs themselves, with their own build files
#   libraries    devkitPro's prebuilt libraries, each group linked whole into one program, so that
#                everything in it is measured and not only what some program happens to call
#   clang-O2, clang-Os    libraries compiled with clang, whose code differs from GCC's
set -u
export DEVKITPRO=/opt/devkitpro PORTLIBS=/opt/devkitpro/portlibs/switch
src=/c/src
# Two at most: see in-container.sh.
jobs=$((${JOBS:-2} < 2 ? 1 : 2))
mkdir -p /c/logs

# keep WAY NAME ELF: puts both containers where the measurements look for them, with the ELF, whose
# symbols data-in-text.py needs.
keep() {
    mkdir -p "/c/switch/$1"
    elf2nro "$3" "/c/switch/$1/$2.nro" > /dev/null && elf2nso "$3" "/c/switch/$1/$2.nso" > /dev/null && cp "$3" "/c/switch/$1/$2.elf" && echo "$1 $2 built"
}

homebrew() {
    cd $src
    make -C switch-examples -j "$jobs" -k > /c/logs/switch-examples 2>&1
    make -C nx-hbmenu -j "$jobs" nx > /c/logs/nx-hbmenu 2>&1
    make -C Checkpoint -j "$jobs" switch > /c/logs/Checkpoint 2>&1
    make -C JKSV -j "$jobs" > /c/logs/JKSV 2>&1
    [[ " ${SKIP:-} " == *" scummvm "* ]] ||
        (cd scummvm && ./configure --host=switch --enable-release && make -j "$jobs" scummvm.elf) > /c/logs/scummvm 2>&1
    # The examples share most of their code, so the many small ones say little that is new.
    find . -name "*.elf" -not -path "*/scummvm/*" | while read -r f; do keep homebrew "$(basename "$f" .elf)" "$f"; done
    [[ " ${SKIP:-} " == *" scummvm "* ]] || keep homebrew scummvm scummvm/scummvm.elf
}

link="aarch64-none-elf-g++ -specs=$DEVKITPRO/libnx/switch.specs -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -L$PORTLIBS/lib -L$DEVKITPRO/libnx/lib"

# Some libraries also hold code that calls functions the console lacks. Nothing here runs, so those
# calls may stay unresolved.
# whole WAY NAME "LINKED WHOLE" "LINKED AS NEEDED"
whole() {
    [ -e "/c/switch/$1/$2.elf" ] && return
    echo 'int main(void) { return 0; }' > /tmp/main.c
    $link -x c /tmp/main.c -x none -Wl,--no-gc-sections,--allow-multiple-definition,--unresolved-symbols=ignore-all -Wl,--whole-archive $3 -Wl,--no-whole-archive $4 -lnx -o "/tmp/$2.elf" 2> "/c/logs/$1-$2" && keep "$1" "$2" "/tmp/$2.elf" || { echo "$1 $2 FAILED"; grep -m3 -E 'error|undefined|cannot' "/c/logs/$1-$2"; }
}

libraries() {
    whole libraries ffmpeg "-lavcodec -lavformat -lavfilter -lavutil -lswscale -lswresample -lpostproc" "$(aarch64-none-elf-pkg-config --static --libs libavfilter libavformat libavcodec) -lass -lharfbuzz -lfreetype -lfribidi"
    whole libraries mesa "-lEGL -lglapi -ldrm_nouveau" ""
    whole libraries mupdf "-lmupdf -lmupdf-third" "-lfreetype -lharfbuzz -lpng -ljpeg -lz -lbz2 -lm"
    whole libraries media "-ldav1d -lvpx -lopus -lvorbis -lvorbisenc -lvorbisfile -logg -lFLAC -lmpg123 -lmodplug -ltheora -lwebp -lsamplerate" "-lm"
    whole libraries text "-lharfbuzz -lfreetype -lfribidi -lxml2 -lpcre2-8 -lpcre2-16 -lonig -lexpat -ltinyxml2 -ljansson -ljson-c -lconfig" "-lpng -lbz2 -lz -llzma"
    whole libraries net "-lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lssh2 -lsodium -lwslay -lminiupnpc" "-lz"
    whole libraries games "-lSDL2 -lbox2d -lBulletSoftBody -lBulletInverseDynamics -lBulletDynamics -lBulletCollision -lBullet3Common -lLinearMath -lode -lopenal -lphysfs -llua5.1" "-lEGL -lglapi -ldrm_nouveau -lm"
    whole libraries archives "-larchive -lzstd -llz4 -llzma -lbz2 -lz -llzo2 -llwext4 -lntfs-3g -lpng -lturbojpeg -lgif" "-lmbedcrypto"
    whole libraries runtime "-lnx -lc -lm -lstdc++" ""
}

# compiled NAME c|c++ "FLAGS" FILES...
compiled() {
    name=$1 language=$2 flags=$3
    shift 3
    [ -e "/c/switch/$way/$name.nso" ] && return
    objects=/tmp/$way/$name
    rm -rf "$objects"; mkdir -p "$objects"
    local include=$DEVKITPRO/devkitA64/aarch64-none-elf/include n=0
    local compiler="clang --target=aarch64-none-elf -isystem $include"
    if [ "$language" = c++ ]; then
        local cxx; cxx=$(echo "$include"/c++/*)
        compiler="clang++ --target=aarch64-none-elf -isystem $cxx -isystem $cxx/aarch64-none-elf -isystem $include"
    fi
    for f in "$@"; do n=$((n + 1)); printf '%s\0%s\0' "$f" "$objects/$n.o"; done |
        xargs -0 -n 2 -P "$jobs" sh -c "$compiler $level -w -fPIE -mcpu=cortex-a57 -femulated-tls -D__SWITCH__ -D_GNU_SOURCE -I $DEVKITPRO/libnx/include -I $PORTLIBS/include $flags -c \"\$0\" -o \"\$1\"" 2> "/c/logs/$way-$name.compile" || { echo "$way $name FAILED"; grep -m3 error "/c/logs/$way-$name.compile"; return; }
    whole "$way" "$name" "$objects/*.o" "-lz -lm"
    rm -rf "$objects"
}

with_clang() {
    level=-${way#*-}
    cd $src
    compiled sqlite c "-DSQLITE_OS_OTHER=1 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_RTREE -DSQLITE_ENABLE_SESSION -DSQLITE_ENABLE_PREUPDATE_HOOK -I sqlite-amalgamation" sqlite-amalgamation/sqlite3.c glue/sqlite-os.c
    compiled compression c "-DZSTD_DISABLE_ASM -DHAVE_UNISTD_H -I zlib -I zstd/lib -I zstd/lib/common -I brotli/c/include" zlib/*.c zstd/lib/{common,compress,decompress,dictBuilder}/*.c brotli/c/{common,dec,enc}/*.c
    compiled lua c "-I lua -Dmain=lua_main -include glue/lua.h" lua/onelua.c
    compiled bullet c++ "-I bullet3/src" bullet3/src/bt{LinearMath,BulletCollision,BulletDynamics}All.cpp bullet3/src/Bullet3Common/*.cpp $(find bullet3/src/BulletSoftBody bullet3/src/BulletInverseDynamics -name '*.cpp')
}

for way in ${WAYS:-homebrew libraries clang-O2 clang-Os}; do
    case $way in
        homebrew) homebrew ;;
        libraries) libraries ;;
        *) with_clang ;;
    esac
done
