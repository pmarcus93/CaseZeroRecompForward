// Does the ffmpeg the cross build made decode the game's own sound?
//
// WHY THIS EXISTS. ffmpeg is the one dependency the cross build compiles itself, and its
// other checks read only strings and exports: a decoder that loads and then refuses or
// garbles every packet would pass them, pass --smoke, and reach the player as silence.
//
// It feeds raw 2 KB XMA2 packets to the runtime's own decoder (runtime/audio/xma_decoder.cpp,
// compiled in, not copied) and writes the samples to a file. steps.sh builds it twice, for
// Windows with the DLLs the zip ships and for Linux with the same ffmpeg source, and
// compare.py compares the two outputs. A wrong sample rate or channel count gives noise, not
// silence, so "something came out" would not be enough.
//
// Usage: xma_probe <packets.xma> <samples.f32> [max packets]     stereo, 48 kHz
// Exit code 0 = every packet was accepted and samples were written.
#include "xma_decoder.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char** argv)
{
    if (argc < 3) { std::fprintf(stderr, "usage: xma_probe <packets.xma> <samples.f32> [max packets]\n"); return 2; }
    const long maxPackets = argc > 3 ? std::atol(argv[3]) : 256;
    std::FILE* in = std::fopen(argv[1], "rb");
    if (!in) { std::printf("FAIL: cannot open %s\n", argv[1]); return 1; }

    XmaDecoder* d = Xma_Create(2, 48000);
    if (!d) { std::printf("FAIL: no decoder\n"); std::fclose(in); return 1; }
    std::vector<float> out;
    unsigned char packet[2048 + 64] = {}; // 64: libavcodec may read past a packet's end
    long packets = 0, refused = 0;
    while (packets < maxPackets && std::fread(packet, 1, 2048, in) == 2048)
    {
        if (Xma_DecodePacket(d, packet, 2048, out) < 0) ++refused;
        ++packets;
    }
    Xma_Destroy(d);
    std::fclose(in);

    std::FILE* f = std::fopen(argv[2], "wb");
    const bool written = f && std::fwrite(out.data(), sizeof(float), out.size(), f) == out.size();
    if (f && std::fclose(f) != 0) { std::printf("FAIL: cannot write %s\n", argv[2]); return 1; }
    std::printf("%ld packets, %ld refused, %zu samples\n", packets, refused, out.size());
    return written && packets > 0 && refused == 0 && !out.empty() ? 0 : 1;
}
