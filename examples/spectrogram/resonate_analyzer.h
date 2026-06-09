#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

class ResonateAnalyzer {
public:
    void configure(float sampleRate, float minFreq, float maxFreq, int binsPerOctave,
                   float timeScale, float smoothScale, size_t maxBins);
    void configureCqt(float sampleRate, float minFreq, int numBins, int binsPerOctave,
                      float timeScale, float smoothScale, size_t maxBins, float maxFreqLimit);
    void reset();

    void processSample(float sample);
    void processSamples(const float* samples, size_t count, size_t stride = 1);

    void writeMagnitudes(std::vector<float>& out, float dbFloor, float dbCeiling,
                         float gainDb) const;

    size_t size() const { return binCount_; }
    float frequency(size_t index) const { return frequencies_[index]; }
    float minFrequency() const { return frequencies_.empty() ? 0.0f : frequencies_.front(); }
    float maxFrequency() const { return frequencies_.empty() ? 0.0f : frequencies_.back(); }

    static bool usesAccelerate();

private:
    static float alphaFromTau(float tau, float sampleRate);

    void resizeState(size_t binCount);
    void configureBin(size_t index, float frequency, float timeScale, float smoothScale);
    void updateScalar(float sample);
    void updateAccelerate(float sample);
    void stabilize();

    float sampleRate_ = 44100.0f;
    size_t binCount_ = 0;
    size_t splitCount_ = 0;
    uint64_t sampleCount_ = 0;

    std::vector<float> frequencies_;
    std::vector<float> alphas_;
    std::vector<float> oneMinusAlphas_;
    std::vector<float> betas_;
    std::vector<float> oneMinusBetas_;

    // Split-complex storage: real parts first, imaginary parts second.
    std::vector<float> r_;
    std::vector<float> rr_;
    std::vector<float> z_;
    std::vector<float> w_;

    std::vector<float> alphaSample_;
    mutable std::vector<float> powerScratch_;
    mutable std::vector<float> invMagnitudeScratch_;
};
