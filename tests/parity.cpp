// Renders a fixed scenario with the C++ engine. tests/parity.js renders the same with the JS engine.
#include "../Source/KalimbaEngine.h"
#include <cstdio>
#include <cstdlib>
int main (int argc, char** argv)
{
    const int scenario = argc > 1 ? std::atoi (argv[1]) : 0; const char* out = argc > 2 ? argv[2] : "cpp.raw";
    kal::Engine e; e.prepare (48000.0);
    using namespace kal;
    auto S = [&] (int id, double v) { e.setParam (id, v); };
    const int blocks = 48000 * 3 / 128; std::vector<float> L (128), R (128);
    FILE* f = std::fopen (out, "wb");
    if (scenario == 1) { S (pBuzz, 0.6); S (pFollow, 1); S (pBody, 1); S (pResonator, 1); S (pExciter, 2); S (pDrive, 0.5); S (pDriveType, 1); S (pRevTone, -0.5); S (pRevMod, 0.8); }
    if (scenario == 2) { S (pResonator, 8); S (pExciter, 4); S (pAir, 0.7); S (pRestless, 0.8); S (pBend, 0.5); S (pWarp, 0.7); S (pDrive, 0.6); S (pDriveType, 2); S (pDriveWhere, 1); S (pRevDecay, 9); S (pLetRing, 0); S (pDrift, 12); }
    if (scenario == 3) { for (int n = 0; n < 128; ++n) e.setTine (n, (float) ((n * 37 % 100) / 100.0), (uint32_t) (n * 2654435761u + 99u)); S (pFollow, 1); S (pBuzz, 0.3); }
    for (int b = 0; b < blocks; ++b)
    {
        if (b == 0) { e.noteOn (60, 0.8); e.noteOn (67, 0.5); }
        if (b == 60) e.noteOn (48, 1.0);
        if (b == 120) { e.noteOn (60, 0.9); e.noteOn (72, 0.7); e.noteOn (76, 0.6); e.noteOn (33, 0.9); }
        if (b == 200) { e.noteOff (60); e.noteOff (67); S (pSize, 1.3); S (pRevSize, 1.6); }
        if (b == 300) { S (pPitchBend, 1.5); for (int n = 80; n < 100; ++n) e.noteOn (n, 0.6); }
        if (b == 420) { S (pPitchBend, 0); S (pPullScale, 0.5); e.noteOn (55, 0.8); e.noteOn (62, 0.8); e.noteOff (48); }
        if (b == 600) { e.noteOn (57, 1.0); e.noteOn (64, 0.4); }
        e.process (L.data(), R.data(), 128);
        std::fwrite (L.data(), sizeof (float), 128, f); std::fwrite (R.data(), sizeof (float), 128, f);
    }
    std::fclose (f); return 0;
}
