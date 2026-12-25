// Freeze Shimmer - pitch shifter à vocodeur de phase (flux continu, 1 échantillon à la fois)
// Sert à l'octave supérieure du shimmer : amplitude stable quelle que soit la note
// (le shifter granulaire à deux têtes creusait le niveau jusqu'à -10 dB sur les notes tenues).
// Latence : kSize échantillons (43 ms à 48 kHz), sans importance dans la boucle de réverbération.
#pragma once
#include <complex>
#include <vector>
#include "Util.h"
#include "FFT.h"

namespace fs
{
class PVShifter
{
public:
    static constexpr int kOrder = 11, kSize = 1 << kOrder, kHop = kSize / 4, kBins = kSize / 2 + 1;

    PVShifter() : fft (kOrder)
    {
        win.resize (kSize);
        for (int i = 0; i < kSize; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) kSize);
        work.assign (kSize, std::complex<float> (0, 0));
        reset();
    }

    void prepare (double) { reset(); }
    void setRatio (float r) { ratio = r; }
    void setPhaseOffset (float) {}   // compatibilité avec PitchShifter

    void reset()
    {
        inRing.assign (kSize, 0.0f);
        outAcc.assign (kSize, 0.0f);
        lastPhase.assign (kBins, 0.0f);
        sumPhase.assign (kBins, 0.0f);
        anaMag.assign (kBins, 0.0f); anaFreq.assign (kBins, 0.0f);
        synMag.assign (kBins, 0.0f); synFreq.assign (kBins, 0.0f);
        wPos = 0; count = 0; oPos = 0;
    }

    inline float process (float x)
    {
        inRing[(size_t) wPos] = x;
        wPos = (wPos + 1) & (kSize - 1);
        const float y = outAcc[(size_t) oPos];
        outAcc[(size_t) oPos] = 0.0f;
        oPos = (oPos + 1) & (kSize - 1);
        if (++count >= kHop) { count = 0; frame(); }
        return y;
    }

private:
    void frame()
    {
        // les kSize derniers échantillons, fenêtrés
        for (int i = 0; i < kSize; ++i)
            work[(size_t) i] = std::complex<float> (inRing[(size_t) ((wPos + i) & (kSize - 1))] * win[(size_t) i], 0.0f);
        fft.forward (work.data());

        const float expct = kTwoPi * (float) kHop / (float) kSize;
        for (int k = 0; k < kBins; ++k)
        {
            const float re = work[(size_t) k].real(), im = work[(size_t) k].imag();
            const float mag = std::sqrt (re * re + im * im);
            const float ph = std::atan2 (im, re);
            float d = ph - lastPhase[(size_t) k];
            lastPhase[(size_t) k] = ph;
            d -= (float) k * expct;
            d -= kTwoPi * std::floor (d / kTwoPi + 0.5f);              // ramène dans [-pi, pi]
            anaMag[(size_t) k] = mag;
            anaFreq[(size_t) k] = (float) k + d * (float) (kSize / kHop) / kTwoPi;   // fréquence vraie en bins
        }
        std::fill (synMag.begin(), synMag.end(), 0.0f);
        std::fill (synFreq.begin(), synFreq.end(), 0.0f);
        for (int k = 0; k < kBins; ++k)
        {
            const int idx = (int) std::floor ((float) k * ratio + 0.5f);
            if (idx >= kBins) break;
            // plusieurs bins source peuvent tomber sur la même cible : on garde la plus forte (phase cohérente)
            if (anaMag[(size_t) k] > synMag[(size_t) idx])
            { synMag[(size_t) idx] = anaMag[(size_t) k]; synFreq[(size_t) idx] = anaFreq[(size_t) k] * ratio; }
        }
        for (int k = 0; k < kBins; ++k)
        {
            float d = synFreq[(size_t) k] - (float) k;
            d *= kTwoPi * (float) kHop / (float) kSize;
            sumPhase[(size_t) k] += d + (float) k * expct;
            sumPhase[(size_t) k] -= kTwoPi * std::floor (sumPhase[(size_t) k] / kTwoPi + 0.5f);
            const float m = synMag[(size_t) k];
            work[(size_t) k] = std::complex<float> (m * std::cos (sumPhase[(size_t) k]), m * std::sin (sumPhase[(size_t) k]));
        }
        work[0] = std::complex<float> (work[0].real(), 0.0f);
        work[kSize / 2] = std::complex<float> (work[kSize / 2].real(), 0.0f);
        for (int k = 1; k < kSize / 2; ++k) work[(size_t) (kSize - k)] = std::conj (work[(size_t) k]);
        fft.inverse (work.data());
        // recouvrement-addition ; gain : Hann x Hann à 75 % de recouvrement somme à 1,5
        const float g = std::sqrt (std::max (1.0f, ratio)) / 1.5f;   // compense l'énergie étalée sur un bin sur deux
        for (int i = 0; i < kSize; ++i)
            outAcc[(size_t) ((oPos + i) & (kSize - 1))] += work[(size_t) i].real() * win[(size_t) i] * g;
    }

    FFT fft;
    std::vector<float> win, inRing, outAcc, lastPhase, sumPhase, anaMag, anaFreq, synMag, synFreq;
    std::vector<std::complex<float>> work;
    int wPos = 0, count = 0, oPos = 0;
    float ratio = 2.0f;
};
} // namespace fs
