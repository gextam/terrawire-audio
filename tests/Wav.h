// Minimal WAV reading and writing for the tests: 16/24/32-bit integer and 32-bit float, any channel count.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

struct Wav
{
    int rate = 44100;
    std::vector<std::vector<float>> channels;

    int length() const { return channels.empty() ? 0 : (int) channels[0].size(); }

    static bool read (const std::string& path, Wav& w)
    {
        FILE* f = std::fopen (path.c_str(), "rb");
        if (f == nullptr) return false;
        std::vector<uint8_t> d;
        uint8_t buf[65536];
        for (size_t n; (n = std::fread (buf, 1, sizeof (buf), f)) > 0;) d.insert (d.end(), buf, buf + n);
        std::fclose (f);
        if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4) != 0 || std::memcmp (d.data() + 8, "WAVE", 4) != 0) return false;

        const auto u16 = [&] (size_t p) { return (int) (d[p] | d[p + 1] << 8); };
        const auto u32 = [&] (size_t p) { return (uint32_t) d[p] | (uint32_t) d[p + 1] << 8 | (uint32_t) d[p + 2] << 16 | (uint32_t) d[p + 3] << 24; };

        int format = 1, count = 1, bits = 16;
        for (size_t p = 12; p + 8 <= d.size();)
        {
            const size_t size = u32 (p + 4), body = p + 8;
            if (std::memcmp (&d[p], "fmt ", 4) == 0)
            {
                format = u16 (body);
                count = u16 (body + 2);
                w.rate = (int) u32 (body + 4);
                bits = u16 (body + 14);
                if (format == 0xfffe && size >= 26) format = u16 (body + 24);
            }
            else if (std::memcmp (&d[p], "data", 4) == 0)
            {
                const size_t bytes = std::min (size, d.size() - body), step = (size_t) (bits / 8), frames = bytes / (step * (size_t) count);
                w.channels.assign ((size_t) count, std::vector<float> (frames));
                for (size_t i = 0; i < frames; ++i)
                    for (int c = 0; c < count; ++c)
                    {
                        const uint8_t* s = &d[body + (i * (size_t) count + (size_t) c) * step];
                        float v = 0.0f;
                        if (format == 3)      std::memcpy (&v, s, 4);
                        else if (bits == 16)  v = (float) (int16_t) (s[0] | s[1] << 8) / 32768.0f;
                        else if (bits == 24)  v = (float) ((int32_t) ((uint32_t) s[0] << 8 | (uint32_t) s[1] << 16 | (uint32_t) s[2] << 24) >> 8) / 8388608.0f;
                        else if (bits == 32)  v = (float) ((double) (int32_t) ((uint32_t) s[0] | (uint32_t) s[1] << 8 | (uint32_t) s[2] << 16 | (uint32_t) s[3] << 24) / 2147483648.0);
                        w.channels[(size_t) c][i] = v;
                    }
                return true;
            }
            p = body + size + (size & 1);
        }
        return false;
    }

    /** Writes 32-bit float. */
    bool write (const std::string& path) const
    {
        FILE* f = std::fopen (path.c_str(), "wb");
        if (f == nullptr) return false;
        const uint32_t count = (uint32_t) channels.size(), bytes = (uint32_t) length() * count * 4;
        const auto put32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
        const auto put16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
        std::fwrite ("RIFF", 1, 4, f); put32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
        put32 (16); put16 (3); put16 ((uint16_t) count); put32 ((uint32_t) rate); put32 ((uint32_t) rate * count * 4);
        put16 ((uint16_t) (count * 4)); put16 (32); std::fwrite ("data", 1, 4, f); put32 (bytes);
        std::vector<float> row (count);
        for (int i = 0; i < length(); ++i)
        {
            for (uint32_t c = 0; c < count; ++c) row[c] = channels[c][(size_t) i];
            std::fwrite (row.data(), 4, count, f);
        }
        std::fclose (f);
        return true;
    }
};
