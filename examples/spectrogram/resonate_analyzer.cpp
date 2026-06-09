#include "resonate_analyzer.h"

#include <algorithm>
#include <cmath>

#if defined(__APPLE__)
#include <Accelerate/Accelerate.h>
#endif

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr uint64_t kStabilizeEvery = 256;
}

void ResonateAnalyzer::configure(float sampleRate, float minFreq, float maxFreq,
                                 int binsPerOctave, float timeScale, float smoothScale,
                                 size_t maxBins) {
    sampleRate_ = sampleRate;
    minFreq = std::max(minFreq, 1.0f);
    maxFreq = std::max(maxFreq, minFreq + 1.0f);
    binsPerOctave = std::max(binsPerOctave, 1);
    maxBins = std::max(maxBins, size_t{1});

    float octaves = std::log2(maxFreq / minFreq);
    size_t targetBins =
        static_cast<size_t>(std::floor(octaves * static_cast<float>(binsPerOctave))) + 1u;
    resizeState(std::clamp(targetBins, size_t{1}, maxBins));

    float ratio = (binCount_ > 1u) ? maxFreq / minFreq : 1.0f;
    for (size_t i = 0; i < binCount_; ++i) {
        float t = (binCount_ > 1u)
            ? static_cast<float>(i) / static_cast<float>(binCount_ - 1u)
            : 0.0f;
        configureBin(i, minFreq * std::pow(ratio, t), timeScale, smoothScale);
    }

    reset();
}

void ResonateAnalyzer::configureCqt(float sampleRate, float minFreq, int numBins,
                                    int binsPerOctave, float timeScale, float smoothScale,
                                    size_t maxBins, float maxFreqLimit) {
    sampleRate_ = sampleRate;
    minFreq = std::max(minFreq, 1.0f);
    numBins = std::max(numBins, 1);
    binsPerOctave = std::max(binsPerOctave, 1);
    maxBins = std::max(maxBins, size_t{1});
    maxFreqLimit = std::max(maxFreqLimit, minFreq);

    size_t targetBins = std::min(static_cast<size_t>(numBins), maxBins);
    while (targetBins > 1u) {
        float topFrequency =
            minFreq * std::pow(2.0f,
                               static_cast<float>(targetBins - 1u) /
                                   static_cast<float>(binsPerOctave));
        if (topFrequency <= maxFreqLimit) break;
        --targetBins;
    }

    resizeState(std::max(targetBins, size_t{1}));

    for (size_t i = 0; i < binCount_; ++i) {
        float freq =
            minFreq * std::pow(2.0f, static_cast<float>(i) / static_cast<float>(binsPerOctave));
        configureBin(i, freq, timeScale, smoothScale);
    }

    reset();
}

void ResonateAnalyzer::reset() {
    std::fill(r_.begin(), r_.end(), 0.0f);
    std::fill(rr_.begin(), rr_.end(), 0.0f);
    std::fill(z_.begin(), z_.begin() + static_cast<std::ptrdiff_t>(binCount_), 1.0f);
    std::fill(z_.begin() + static_cast<std::ptrdiff_t>(binCount_), z_.end(), 0.0f);
    sampleCount_ = 0;
}

void ResonateAnalyzer::processSample(float sample) {
#if defined(__APPLE__)
    updateAccelerate(sample);
#else
    updateScalar(sample);
#endif

    ++sampleCount_;
    if ((sampleCount_ % kStabilizeEvery) == 0u) {
        stabilize();
    }
}

void ResonateAnalyzer::processSamples(const float* samples, size_t count, size_t stride) {
    if (!samples || stride == 0u) return;

    for (size_t i = 0; i < count; ++i) {
        processSample(samples[i * stride]);
    }
}

void ResonateAnalyzer::writeMagnitudes(std::vector<float>& out, float dbFloor,
                                       float dbCeiling, float gainDb) const {
    out.resize(binCount_);
    if (binCount_ == 0u) return;

    float range = std::max(dbCeiling - dbFloor, 0.001f);

#if defined(__APPLE__)
    DSPSplitComplex rr = {
        const_cast<float*>(rr_.data()),
        const_cast<float*>(rr_.data() + binCount_)
    };
    vDSP_zvmags(&rr, 1, powerScratch_.data(), 1, static_cast<vDSP_Length>(binCount_));

    int count = static_cast<int>(binCount_);
    vvsqrtf(out.data(), powerScratch_.data(), &count);
#else
    const float* rrRe = rr_.data();
    const float* rrIm = rr_.data() + binCount_;
    for (size_t i = 0; i < binCount_; ++i) {
        float power = rrRe[i] * rrRe[i] + rrIm[i] * rrIm[i];
        out[i] = std::sqrt(std::max(power, 0.0f));
    }
#endif

    for (size_t i = 0; i < binCount_; ++i) {
        // A full-scale matched cosine converges around magnitude 0.5.
        float db = 20.0f * std::log10(std::max(2.0f * out[i], 1e-10f)) + gainDb;
        out[i] = std::clamp((db - dbFloor) / range, 0.0f, 1.0f);
    }
}

bool ResonateAnalyzer::usesAccelerate() {
#if defined(__APPLE__)
    return true;
#else
    return false;
#endif
}

float ResonateAnalyzer::alphaFromTau(float tau, float sampleRate) {
    if (tau <= 0.0f || sampleRate <= 0.0f) {
        return 1.0f;
    }

    float dt = 1.0f / sampleRate;
    return std::clamp(1.0f - std::exp(-dt / tau), 1e-7f, 1.0f);
}

void ResonateAnalyzer::resizeState(size_t binCount) {
    binCount_ = std::max(binCount, size_t{1});
    splitCount_ = binCount_ * 2u;

    frequencies_.resize(binCount_);
    alphas_.resize(splitCount_);
    oneMinusAlphas_.resize(splitCount_);
    betas_.resize(splitCount_);
    oneMinusBetas_.resize(splitCount_);
    r_.resize(splitCount_);
    rr_.resize(splitCount_);
    z_.resize(splitCount_);
    w_.resize(splitCount_);
    alphaSample_.resize(splitCount_);
    powerScratch_.resize(binCount_);
    invMagnitudeScratch_.resize(binCount_);
}

void ResonateAnalyzer::configureBin(size_t index, float frequency, float timeScale,
                                    float smoothScale) {
    float safeTimeScale = std::max(timeScale, 0.001f);
    float safeSmoothScale = std::max(smoothScale, 0.001f);
    float tau = std::log10(1.0f + frequency) / frequency;
    float alpha = alphaFromTau(tau * safeTimeScale, sampleRate_);
    float beta = alphaFromTau(tau * safeTimeScale * safeSmoothScale, sampleRate_);
    float angle = -2.0f * kPi * frequency / sampleRate_;

    frequencies_[index] = frequency;
    alphas_[index] = alpha;
    alphas_[index + binCount_] = alpha;
    oneMinusAlphas_[index] = 1.0f - alpha;
    oneMinusAlphas_[index + binCount_] = 1.0f - alpha;
    betas_[index] = beta;
    betas_[index + binCount_] = beta;
    oneMinusBetas_[index] = 1.0f - beta;
    oneMinusBetas_[index + binCount_] = 1.0f - beta;
    w_[index] = std::cos(angle);
    w_[index + binCount_] = std::sin(angle);
}

void ResonateAnalyzer::updateScalar(float sample) {
    float* rRe = r_.data();
    float* rIm = r_.data() + binCount_;
    float* rrRe = rr_.data();
    float* rrIm = rr_.data() + binCount_;
    float* zRe = z_.data();
    float* zIm = z_.data() + binCount_;
    const float* wRe = w_.data();
    const float* wIm = w_.data() + binCount_;
    const float* alphas = alphas_.data();
    const float* betas = betas_.data();

    for (size_t i = 0; i < binCount_; ++i) {
        float alpha = alphas[i];
        float beta = betas[i];
        float alphaSample = alpha * sample;

        rRe[i] = (1.0f - alpha) * rRe[i] + alphaSample * zRe[i];
        rIm[i] = (1.0f - alpha) * rIm[i] + alphaSample * zIm[i];
        rrRe[i] = (1.0f - beta) * rrRe[i] + beta * rRe[i];
        rrIm[i] = (1.0f - beta) * rrIm[i] + beta * rIm[i];

        float zr = zRe[i];
        float zi = zIm[i];
        zRe[i] = zr * wRe[i] - zi * wIm[i];
        zIm[i] = zr * wIm[i] + zi * wRe[i];
    }
}

void ResonateAnalyzer::updateAccelerate(float sample) {
#if defined(__APPLE__)
    vDSP_vsmul(alphas_.data(), 1, &sample, alphaSample_.data(), 1,
               static_cast<vDSP_Length>(splitCount_));

    vDSP_vmma(r_.data(), 1,
              oneMinusAlphas_.data(), 1,
              z_.data(), 1,
              alphaSample_.data(), 1,
              r_.data(), 1,
              static_cast<vDSP_Length>(splitCount_));

    vDSP_vmma(rr_.data(), 1,
              oneMinusBetas_.data(), 1,
              r_.data(), 1,
              betas_.data(), 1,
              rr_.data(), 1,
              static_cast<vDSP_Length>(splitCount_));

    DSPSplitComplex z = {z_.data(), z_.data() + binCount_};
    DSPSplitComplex w = {w_.data(), w_.data() + binCount_};
    vDSP_zvmul(&z, 1, &w, 1, &z, 1, static_cast<vDSP_Length>(binCount_), 1);
#else
    updateScalar(sample);
#endif
}

void ResonateAnalyzer::stabilize() {
    if (binCount_ == 0u) return;

#if defined(__APPLE__)
    DSPSplitComplex z = {z_.data(), z_.data() + binCount_};
    vDSP_zvmags(&z, 1, powerScratch_.data(), 1, static_cast<vDSP_Length>(binCount_));

    int count = static_cast<int>(binCount_);
    vvrsqrtf(invMagnitudeScratch_.data(), powerScratch_.data(), &count);
    vDSP_zrvmul(&z, 1, invMagnitudeScratch_.data(), 1, &z, 1,
                static_cast<vDSP_Length>(binCount_));
#else
    float* zRe = z_.data();
    float* zIm = z_.data() + binCount_;
    for (size_t i = 0; i < binCount_; ++i) {
        float magSq = zRe[i] * zRe[i] + zIm[i] * zIm[i];
        if (magSq > 0.0f) {
            float invMag = 1.0f / std::sqrt(magSq);
            zRe[i] *= invMag;
            zIm[i] *= invMag;
        }
    }
#endif
}
