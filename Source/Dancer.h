#pragma once
#include <juce_graphics/juce_graphics.h>
#include <cmath>

// Turns a flat photo into a "soft puppet": head, shoulders and hips move separately.
// The photo is redrawn row by row, so it bends and squashes instead of moving as one card.
struct Pose
{
    float headDip = 0.f;   // head goes down towards the shoulders (the actual nod)
    float headTilt = 0.f;  // head leans sideways, body stays
    float headShift = 0.f; // head slides left / right (fraction of width)
    float squash = 0.f;    // knees: body gets shorter and wider
    float sway = 0.f;      // hips: upper body swings, feet stay
    float wave = 0.f;      // snake wave through the whole figure
    float wavePhase = 0.f;
    float glitch = 0.f;    // torn horizontal slices
    float rgb = 0.f;       // colour split in pixels
    int seed = 0;
};

namespace dancer
{
    inline float smooth (float a, float b, float x)
    {
        const float t = juce::jlimit (0.f, 1.f, (x - a) / (b - a));
        return t * t * (3.f - 2.f * t);
    }

    // src must be ARGB. dst is resized to leave room for movement; the figure stands at bottom centre.
    inline void warp (const juce::Image& src, juce::Image& dst, const Pose& p, float neck)
    {
        const int sw = src.getWidth(), sh = src.getHeight();
        const int dw = sw + sw / 2, dh = sh + sh / 5;
        if (dst.getWidth() != dw || dst.getHeight() != dh)
            dst = juce::Image (juce::Image::ARGB, dw, dh, true, juce::SoftwareImageType());
        else
            dst.clear (dst.getBounds());

        const juce::Image::BitmapData in (src, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData out (dst, juce::Image::BitmapData::writeOnly);

        const float bodyScale = 1.f - p.squash, headScale = 1.f - p.headDip;
        const float neckY = (float) dh - (1.f - neck) * (float) sh * bodyScale;

        for (int y = 0; y < dh; ++y)
        {
            const float yc = (float) y + .5f;
            const float v = yc >= neckY ? neck + (yc - neckY) / ((float) sh * bodyScale)
                                        : neck - (neckY - yc) / ((float) sh * headScale);
            if (v < 0.f || v >= 1.f) continue;

            const float head = 1.f - smooth (neck - .05f, neck + .07f, v);   // 1 = head, 0 = body
            const float up = 1.f - v;                                        // 0 = feet, 1 = top
            const float widthScale = 1.f + p.squash * .7f * (1.f - head) + p.headDip * .45f * head;

            float shift = p.sway * (float) sw * up * up
                        + p.headShift * (float) sw * head
                        + p.headTilt * (neck - v) * (float) sh * head
                        + p.wave * (float) sw * std::sin (v * 9.f - p.wavePhase) * juce::jmin (1.f, up * 2.f);

            if (p.glitch > .05f)
            {
                const juce::uint32 hash = (juce::uint32) (y / juce::jmax (4, dh / 28) + p.seed * 57) * 2654435761u;
                if ((hash >> 29) == 0)
                    shift += ((float) ((hash >> 8) & 255) / 255.f - .5f) * p.glitch * (float) sw * .25f;
            }

            const float sy = juce::jlimit (0.f, (float) (sh - 1), v * (float) sh - .5f);
            const int y0 = (int) sy, y1 = juce::jmin (sh - 1, y0 + 1);
            const juce::uint32 fy = (juce::uint32) ((sy - (float) y0) * 256.f);
            const auto* r0 = reinterpret_cast<const juce::uint32*> (in.getLinePointer (y0));
            const auto* r1 = reinterpret_cast<const juce::uint32*> (in.getLinePointer (y1));
            auto* d = reinterpret_cast<juce::uint32*> (out.getLinePointer (y));

            auto mix = [] (juce::uint32 a, juce::uint32 b, juce::uint32 f) // blend two premultiplied pixels, f = 0..256
            {
                const juce::uint32 lo = (((a & 0x00ff00ffu) * (256u - f) + (b & 0x00ff00ffu) * f) >> 8) & 0x00ff00ffu;
                const juce::uint32 hi = (((a >> 8) & 0x00ff00ffu) * (256u - f) + ((b >> 8) & 0x00ff00ffu) * f) & 0xff00ff00u;
                return lo | hi;
            };
            auto sample = [&] (float sx) -> juce::uint32
            {
                if (sx <= -1.f || sx >= (float) sw) return 0;
                const int x0 = (int) std::floor (sx), x1 = x0 + 1;
                const juce::uint32 fx = (juce::uint32) ((sx - (float) x0) * 256.f);
                const juce::uint32 a = x0 >= 0 ? mix (r0[x0], r1[x0], fy) : 0u;
                const juce::uint32 b = x1 < sw ? mix (r0[x1], r1[x1], fy) : 0u;
                return mix (a, b, fx);
            };

            const float step = 1.f / widthScale;
            float sx = ((float) sw * .5f - .5f) + (.5f - (float) dw * .5f - shift) * step;
            for (int x = 0; x < dw; ++x, sx += step)
            {
                juce::uint32 c = sample (sx);
                if (p.rgb >= 1.f)
                {
                    const juce::uint32 red = sample (sx - p.rgb), blue = sample (sx + p.rgb);
                    const juce::uint32 a = juce::jmax (c >> 24, juce::jmax (red >> 24, blue >> 24));
                    c = (a << 24) | (red & 0x00ff0000u) | (c & 0x0000ff00u) | (blue & 0x000000ffu);
                }
                d[x] = c;   // juce::PixelARGB is 0xAARRGGBB on little-endian machines
            }
        }
    }
}
