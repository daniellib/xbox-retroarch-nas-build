# copies of both cores that report every read or write outside their memory
curl -sSL -o lm.tar.xz https://github.com/mstorsjo/llvm-mingw/releases/download/20250114/llvm-mingw-20250114-ucrt-ubuntu-20.04-x86_64.tar.xz
echo "a16f52dee819797248e6c7d63b8b1e50a92119f45767ecd8e9633d1733b896e2  lm.tar.xz" | sha256sum -c
mkdir lm
tar -xJf lm.tar.xz -C lm --strip-components=1
export PATH=$PWD/lm/bin:$PATH
A="-fsanitize=address -fsanitize-recover=address -gline-tables-only -fno-omit-frame-pointer"
echo "#include <sys/param.h>" > mm.h
echo "#ifndef MIN" >> mm.h
echo "#define MIN(a,b) ((a)<(b)?(a):(b))" >> mm.h
echo "#define MAX(a,b) ((a)>(b)?(a):(b))" >> mm.h
echo "#endif" >> mm.h
M=$PWD/mm.h
cmake -S clown -B clown/ba -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-clang -DCMAKE_BUILD_TYPE=Release -DUNITY_BUILD=ON -DCMAKE_C_FLAGS="$A"
cmake --build clown/ba -j4
cp clown/ba/clownmdemu_libretro.dll out/clown_asan.dll
cd yabause/yabause/src/libretro
find .. -name "*.o" -delete
make -j4 platform=win SHARED=-shared LDFLAGS="-lwinmm -shared -g" CC="x86_64-w64-mingw32-clang $A -include $M" CXX="x86_64-w64-mingw32-clang++ -fsanitize=address" > /dev/null
cp yabause_libretro.dll ../../../../out/yab_asan.dll
cd ../../../..
x86_64-w64-mingw32-clang -O2 $A -I clown/libretro-common/include -o out/coretest_asan.exe test/coretest.c
cp lm/x86_64-w64-mingw32/bin/libclang_rt.asan_dynamic-x86_64.dll out/
cp lm/x86_64-w64-mingw32/bin/*.dll out/
for n in yab_asan clown_asan; do x86_64-w64-mingw32-nm -n out/$n.dll > out/$n.map; done
