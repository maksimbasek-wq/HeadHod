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
    c ("back", "Backdrop", { "SPECTRUM", "RINGS", "OFF", "TUNNEL" }, 0);
    c ("cut", "Camera cut", { "OFF", "1 BEAT", "1 BAR", "2 BARS", "ON HIT" }, 0);
    c ("flip", "Flip", { "OFF", "EACH BAR" }, 0);
    c ("slot", "Photo slot", { "A", "B", "C" }, 0);

    // added in 1.2 (version hint 2 keeps the older parameters untouched)
    auto f2 = [&] (const char* id, const char* name, float def)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 2 }, name, NormalisableRange<float> (0.f, 1.f), def));
    };
    auto b2 = [&] (const char* id, const char* name, bool def)
    {
        l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 2 }, name, def));
    };
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "dance", 2 }, "Dance",
                                                   StringArray { "CLASSIC", "GROOVE", "BOUNCE", "SNAKE", "ROBOT", "AUTO" }, 5));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "crew", 2 }, "Crew", StringArray { "SOLO", "TRIO", "FIVE" }, 0));
    f2 ("neck", "Neck position", .4f);  f2 ("flex", "Flexibility", .55f);
    b2 ("echo", "Echo trail", true);  b2 ("glitch", "Glitch", true);
    b2 ("sparks", "Sparks", true);    b2 ("lights", "Light beams", true);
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
    kickAvg = snareAvg = -90.f;
    kickHold = snareHold = 0;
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
    detectHits();
}

// A hit is a sudden jump above the recent average: lows (about 40-170 Hz) = kick, highs (2-9 kHz) = snare / clap.
void NodProcessor::detectHits()
{
    const double binHz = juce::jmax (8000.0, getSampleRate()) / fftSize;
    auto level = [&] (double fromHz, double toHz)
    {
        const int lo = juce::jlimit (1, fftSize / 2 - 2, (int) (fromHz / binHz));
        const int hi = juce::jlimit (lo + 1, fftSize / 2, (int) (toHz / binHz) + 1);
        float sum = 0.f;
        for (int k = lo; k < hi; ++k) sum += fftData[(size_t) k] * fftData[(size_t) k];
        return juce::Decibels::gainToDecibels (std::sqrt (sum) / (fftSize * .25f), -90.f);
    };
    const int refractory = (int) (.12 * juce::jmax (8000.0, getSampleRate()) / fftSize) + 1;
    auto check = [&] (float now, float& avg, int& hold, std::atomic<juce::uint32>& count, float floorDb)
    {
        if (hold > 0) --hold;
        else if (now > floorDb && now - avg > 7.f) { ++count; hold = refractory; }
        avg += (now - avg) * (now > avg ? .25f : .12f);
    };
    const float low = level (40.0, 170.0), high = level (2000.0, 9000.0);
    check (low, kickAvg, kickHold, kickCount, -36.f);
    check (high, snareAvg, snareHold, snareCount, -42.f);
    bass.store (juce::jlimit (0.f, 1.f, juce::jmap (low, -48.f, -6.f, 0.f, 1.f)));
}

void NodProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) hostBpm.store (*b);
            if (auto q = pos->getPpqPosition())
            {
                hostPpq.store (*q);
                ppqStampMs.store (juce::Time::getMillisecondCounterHiRes());
            }
            hostPlaying.store (pos->getIsPlaying());
        }

    const int n = buffer.getNumSamples();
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
