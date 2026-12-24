#!/bin/bash
# Builds open source programs for arm64 Linux as static PIEs, four ways. Runs inside the
# container; sources are in /c/src, and the programs go to /c/linux/WAY/NAME.
set -u
src=/c/src
# Two at most: see in-container.sh.
jobs=$((${JOBS:-2} < 2 ? 1 : 2))

# program NAME LANGUAGE "FLAGS" FILES...
program() {
    [[ " ${ONLY:-$1} " == *" $1 "* && " ${SKIP:-} " != *" $1 "* ]] || return
    name=$1 language=$2 flags=$3
    shift 3
    [ -e "$out/$name" ] && return
    objects=$work/$name
    rm -rf "$objects"; mkdir -p "$objects"
    driver=$cc
    [ "$language" = c++ ] && driver=$cxx
    local n=0
    for f in "$@"; do n=$((n + 1)); printf '%s\0%s\0' "$f" "$objects/$n.o"; done |
        xargs -0 -n 2 -P "$jobs" sh -c "$compile $driver $level -w -fPIE $flags -c \"\$0\" -o \"\$1\"" 2> "$objects/log" &&
        $driver $level -static-pie "$objects"/*.o -o "$out/$name" -lm 2>> "$objects/log" &&
        echo "$way $name built" || { echo "$way $name FAILED"; grep -m3 -E 'error|undefined' "$objects/log"; }
    rm -f "$objects"/*.o
}

# clang-O2-jumps sends every computed jump through x18, so that the analysis meets real switches.
for way in ${WAYS:-gcc-O2 clang-O2 clang-Os clang-O2-jumps}; do
    level=-$(echo "$way" | cut -d - -f 2) compile=
    [ $way = clang-O2-jumps ] && compile="bash /c/src/glue/jumps-through-x18.sh"
    case $way in
        gcc*) cc=aarch64-linux-gnu-gcc cxx=aarch64-linux-gnu-g++ ;;
        *) cc="clang --target=aarch64-linux-gnu -fuse-ld=lld" cxx="clang++ --target=aarch64-linux-gnu -fuse-ld=lld" ;;
    esac
    out=/c/linux/$way work=/tmp/$way
    mkdir -p "$out" "$work"
    cd $src
    sql="-DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_RTREE -DSQLITE_ENABLE_MATH_FUNCTIONS -I sqlite-amalgamation"
    program sqlite3 c "$sql" sqlite-amalgamation/{sqlite3,shell}.c
    program speedtest1 c "$sql" sqlite-amalgamation/sqlite3.c sqlite/test/speedtest1.c
    program lua c "-DLUA_USE_POSIX -include glue/lua.h -I lua" lua/onelua.c
    program minigzip c "-DHAVE_UNISTD_H -I zlib" zlib/*.c zlib/test/minigzip.c
    program zlib-example c "-DHAVE_UNISTD_H -I zlib" zlib/*.c zlib/test/example.c
    program zstd c "-DZSTD_MULTITHREAD -DZSTD_DISABLE_ASM -DZSTD_LEGACY_SUPPORT=5 -DXXH_NAMESPACE=ZSTD_ -I zstd/lib -I zstd/lib/common" zstd/lib/{common,compress,decompress,dictBuilder,legacy}/*.c zstd/programs/*.c
    program zstd-fuzzer c "-DZSTD_MULTITHREAD -DZSTD_DISABLE_ASM -DXXH_NAMESPACE=ZSTD_ -I zstd/lib -I zstd/lib/common -I zstd/programs" zstd/lib/{common,compress,decompress,dictBuilder}/*.c zstd/programs/{datagen,lorem,util,timefn}.c zstd/tests/fuzzer.c
    program brotli c "-I brotli/c/include" brotli/c/{common,dec,enc,tools}/*.c
    program quickjs c "-D_GNU_SOURCE -include glue/quickjs.h -I quickjs" quickjs/{quickjs,libregexp,libunicode,cutils,dtoa,quickjs-libc,qjs}.c glue/quickjs-repl.c
    program box2d c "-std=gnu17 -I box2d/include -I box2d/src -I box2d/shared -I box2d/extern/enkiTS -I box2d/test -DBOX2D_DISABLE_SIMD" box2d/src/*.c box2d/shared/*.c box2d/test/*.c
    jolt="-std=c++17 -I JoltPhysics -DJPH_CROSS_PLATFORM_DETERMINISTIC -DJPH_OBJECT_STREAM -ffp-contract=off -DNDEBUG"
    # The two that take longest to compile are not built every way.
    [ $way = clang-O2 ] && program jolt-tests c++ "$jolt -I JoltPhysics/UnitTests" $(find JoltPhysics/Jolt JoltPhysics/UnitTests -name '*.cpp')
    [ $way != clang-Os ] && [ $way != clang-O2-jumps ] && program json-tests c++ "-std=c++17 -I json/include -I json/tests/thirdparty/doctest -I json/tests/thirdparty/fifo_map -I glue -DJSON_TEST_KEEP_MACROS" json/tests/src/unit.cpp json/tests/src/unit-{class_parser,class_lexer,deserialization,algorithms,json_patch,json_pointer,modifiers,element_access1,element_access2,iterators1,iterators2,serialization,to_chars,udt,unicode1,conversions,constructor1,allocator}.cpp
    program bullet c++ "-I bullet3/src" bullet3/src/bt{LinearMath,BulletCollision,BulletDynamics}All.cpp bullet3/src/Bullet3Common/*.cpp $(find bullet3/src/BulletSoftBody bullet3/src/BulletInverseDynamics -name '*.cpp') glue/bullet-scene.cpp
done
