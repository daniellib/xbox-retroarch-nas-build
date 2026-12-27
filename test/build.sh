mkdir -p out
git clone -q https://github.com/Clownacy/clownmdemu-libretro clown
cd clown
git checkout -q a4e557c73258e890fd94542d88c6249d8d98ed75
git submodule update --init --recursive --depth 1
for f in ../test/p*.txt; do python3 ../test/app.py . "$f"; done
for t in trace real; do
  F=""; if [ $t = trace ]; then F="-DMCD_TRACE"; fi
  cmake -S . -B b$t -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_BUILD_TYPE=Release -DUNITY_BUILD=ON -DCMAKE_C_FLAGS="$F" -DCMAKE_SHARED_LINKER_FLAGS="-static -static-libgcc -s"
  cmake --build b$t -j4
  cp b$t/clownmdemu_libretro.dll ../out/clown_$t.dll
done
x86_64-w64-mingw32-gcc -O2 -static -s -I libretro-common/include -o ../out/coretest.exe ../test/coretest.c
sha256sum ../out/* ../test/*
