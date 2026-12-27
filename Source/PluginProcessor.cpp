#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout NodProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto f = [&] (const char* id, const char* name, float def)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.f, 1.f), def));
    };
    auto c = [&] (const char* id, const char* name, StringArray items, int def)
    {
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def));
    };
    f ("bounce", "Bounce", .6f);  f ("tilt", "Tilt", .5f);  f ("size", "Size", .5f);
    f ("opac", "Opacity", .85f);  f ("react", "Audio reaction", .6f);  f ("shake", "Shake", .4f);
    c ("theme", "Theme", { "Blue", "Red", "Purple" }, 2);
    c ("style", "Nod style", { "NOD", "HALF", "DOUBLE", "SWAY" }, 0);
    c ("back", "Backdrop", { "SPECTRUM", "RINGS", "OFF" }, 0);
    c ("cut", "Camera cut", { "OFF", "1 BEAT", "1 BAR", "2 BARS", "ON HIT" }, 0);
    c ("flip", "Flip", { "OFF", "EACH BAR" }, 0);
    c ("slot", "Photo slot", { "A", "B", "C" }, 0);
    return l;
}

NodProcessor::NodProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "HEADNOD", createLayout())
{
    for (auto& b : bands) b.store (0.f);
}

void NodProcessor::prepareToPlay (double, int)
{
    fifoIdx = 0;
    slow = 0.f;
}

void NodProcessor::computeBands()
{
    std::copy (fifo.begin(), fifo.end(), fftData.begin());
    std::fill (fftData.begin() + fftSize, fftData.end(), 0.f);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    for (int b = 0; b < numBands; ++b)
    {
        const int lo = 1 + (int) std::pow (fftSize / 2 - 1.0, (double) b / numBands);
        const int hi = juce::jmin (fftSize / 2, juce::jmax (lo + 1, 1 + (int) std::pow (fftSize / 2 - 1.0, (double) (b + 1) / numBands)));
        float m = 0.f;
        for (int k = lo; k < hi; ++k) m = juce::jmax (m, fftData[(size_t) k]);
        const float db = juce::Decibels::gainToDecibels (m / (fftSize * .25f), -100.f);
        const float norm = juce::jlimit (0.f, 1.f, juce::jmap (db, -60.f, 0.f, 0.f, 1.f));
        bands[(size_t) b].store (juce::jmax (norm, bands[(size_t) b].load() * .82f));
    }
}

void NodProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) hostBpm.store (*b);
            if (auto q = pos->getPpqPosition()) hostPpq.store (*q);
            hostPlaying.store (pos->getIsPlaying());
        }

    const int n = buffer.getNumSamples();
    float rms = 0.f;
    for (int c = 0; c < buffer.getNumChannels(); ++c) rms = juce::jmax (rms, buffer.getRMSLevel (c, 0, n));
    slow += (rms - slow) * .08f;
    const float tr = juce::jlimit (0.f, 1.f, (rms - slow * 1.2f) * 5.f);
    hit.store (juce::jmax (tr, hit.load() * .88f));

    if (buffer.getNumChannels() > 0)
    {
        const float* l = buffer.getReadPointer (0);
        const float* r = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : l;
        for (int i = 0; i < n; ++i)
        {
            fifo[(size_t) fifoIdx++] = .5f * (l[i] + r[i]);
            if (fifoIdx == fftSize) { fifoIdx = 0; computeBands(); }
        }
    }
}

juce::AudioProcessorEditor* NodProcessor::createEditor() { return new NodEditor (*this); }

void NodProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void NodProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NodProcessor(); }
