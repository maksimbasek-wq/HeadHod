#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

// Audio passes through untouched. The plugin only listens: host tempo/position, kicks, snares and a 32-band spectrum.
class NodProcessor : public juce::AudioProcessor
{
public:
    NodProcessor();
    ~NodProcessor() override = default;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            && l.getMainInputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "HEADNOD"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static constexpr int fftOrder = 10, fftSize = 1 << fftOrder, numBands = 32;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<double> hostPpq { 0.0 }, hostBpm { 100.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<juce::uint32> kickCount { 0 }, snareCount { 0 };
    std::atomic<float> bass { 0.f };
    std::atomic<double> ppqStampMs { 0.0 };   // when hostPpq was last updated
    std::array<std::atomic<float>, numBands> bands;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void computeBands();

    void detectHits();

    float kickAvg = -90.f, snareAvg = -90.f;
    int kickHold = 0, snareHold = 0;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> fifo {};
    std::array<float, fftSize * 2> fftData {};
    int fifoIdx = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NodProcessor)
};
