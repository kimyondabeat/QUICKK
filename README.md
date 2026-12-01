# QUICKK – Vocal Studio (by kimyondabeat)

All-in-one vocal plugin: insert chain (Pitch Correction, Noise Gate, EQ, Compressor, Comp 2,
De-Esser, Saturation, Exciter, Limiter) + FX bus (Reverb, Delay, Doubler, OKTAV, Chorus, Flanger,
Phaser, Filter). Add as many modules as you want (two compressors, two EQs...), or start from the
Empty preset.

- **Windows test build:** GitHub Actions → "Build QUICKK for Windows" → release `test` → `QUICKK_VST3_Test_Windows.zip`

## Build on your computer
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
Offline tests (Linux/Mac): `cmake -B build -DQUICKK_TESTS=ON && cmake --build build --target QuickkTest && ./build/QuickkTest_artefacts/Release/QuickkTest`
