cd /tmp/wt/build/w
F="-std=c11 -O2 -g -ffp-contract=off -Wall -Wextra -Wno-psabi"
for f in synth synth_params synth_fx synth_wave; do clang $F -c -o $f.o ../../apple/Core/synth/$f.c || exit 1; done
for t in ${1:-wavetest}; do clang $F -o $t ../../apple/Core/synth/test/$t.c synth.o synth_params.o synth_fx.o synth_wave.o -lm -lpthread || exit 1; done
