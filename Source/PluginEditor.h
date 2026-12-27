#pragma once
#include "PluginProcessor.h"
#include "Dancer.h"
#include <algorithm>
#include <vector>

// Knobs with a glowing arc
struct NodLNF : public juce::LookAndFeel_V4
{
    juce::Colour accent { 0xffc084fc };

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (10.f);
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * .5f;
        const auto c = r.getCentre();
        const juce::PathStrokeType stroke (5.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        const float ang = a0 + pos * (a1 - a0);
        juce::Path track, val;
        track.addCentredArc (c.x, c.y, rad, rad, 0.f, a0, a1, true);
        val.addCentredArc (c.x, c.y, rad, rad, 0.f, a0, ang, true);
        g.setColour (juce::Colour (0xff22222c));
        g.strokePath (track, stroke);
        g.setColour (accent.withAlpha (.25f));
        g.strokePath (val, juce::PathStrokeType (11.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (val, stroke);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff34344a), c.x - rad * .3f, c.y - rad * .4f,
                                                 juce::Colour (0xff0f0f17), c.x + rad * .5f, c.y + rad * .6f, true));
        g.fillEllipse (c.x - rad * .72f, c.y - rad * .72f, rad * 1.44f, rad * 1.44f);
        juce::Path ptr;
        ptr.addRoundedRectangle (-1.5f, -rad * .7f, 3.f, rad * .3f, 1.5f);
        g.setColour (accent);
        g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hover, bool) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.f);
        const bool on = b.getToggleState();
        g.setColour (on ? accent : juce::Colour (hover ? 0x44ffffff : 0x22ffffff));
        g.fillRoundedRectangle (r, r.getHeight() * .5f);
        g.setColour (on ? juce::Colour (0xff07070b) : juce::Colours::white.withAlpha (.8f));
        g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (.5f);
        g.setColour (juce::Colour (hover ? 0x44ffffff : 0x26ffffff));
        g.fillRoundedRectangle (r, r.getHeight() * .5f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (13.f, juce::Font::bold)));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }
};

// Segmented selector bound to a choice parameter
class Segment : public juce::Component
{
public:
    Segment (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::StringArray n)
        : state (s), pid (id), names (std::move (n)) {}

    juce::Colour accent { 0xffc084fc };

    void paint (juce::Graphics& g) override
    {
        const int cur = (int) state.getRawParameterValue (pid)->load(), n = names.size();
        const float w = (float) getWidth() / (float) n;
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0x22ffffff));
        g.fillRoundedRectangle (r, r.getHeight() * .5f);
        for (int i = 0; i < n; ++i)
        {
            const auto c = juce::Rectangle<float> ((float) i * w, 0.f, w, r.getHeight()).reduced (2.f);
            if (i == cur) { g.setColour (accent); g.fillRoundedRectangle (c, c.getHeight() * .5f); }
            g.setColour (i == cur ? juce::Colour (0xff07070b) : juce::Colours::white.withAlpha (.8f));
            g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
            g.drawText (names[i], c.toNearestInt(), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = juce::jlimit (0, names.size() - 1, (int) (e.position.x / ((float) getWidth() / (float) names.size())));
        if (auto* p = state.getParameter (pid))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
            p->endChangeGesture();
        }
    }

private:
    juce::AudioProcessorValueTreeState& state;
    juce::String pid;
    juce::StringArray names;
};

class NodEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit NodEditor (NodProcessor&);
    ~NodEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
    void tick (double nowMs);   // one animation frame

private:
    static constexpr int numKnobs = 8, numSegs = 6, numToggles = 4;
    struct Spark { float x, y, vx, vy, life, size; };

    void timerCallback() override { tick (juce::Time::getMillisecondCounterHiRes()); }
    int selectedSlot() const { return juce::jlimit (0, 2, (int) pv ("slot")); }
    void setPhoto (const juce::File&);
    void loadPhotos();
    void chooseFile();
    int currentSlot() const;    // photo on screen, -1 = none
    Pose makePose (double beat) const;
    void renderFigures();
    float pv (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    juce::Rectangle<float> themeDot (int i) const { return { (float) getWidth() - 100.f + (float) i * 28.f, 22.f, 18.f, 18.f }; }
    juce::Rectangle<int> slotRect (int i) const;
    void drawBackdrop (juce::Graphics&, float W, float stageH) const;
    void drawStage (juce::Graphics&, float W, float stageH);
    void drawCaption (juce::Graphics&, float W, float stageH) const;

    NodProcessor& proc;
    NodLNF lnf;
    juce::TextButton photoBtn { "PHOTO" }, clearBtn { "CLEAR" };
    juce::ToggleButton toggle[numToggles];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAtt[numToggles];
    Segment segDance, segStyle, segCrew, segBack, segCut, segFlip;
    juce::Slider knob[numKnobs];
    juce::Label lab[numKnobs];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att[numKnobs];
    juce::TextEditor caption;
    juce::Image photos[3], scaled[3];
    juce::String loadedPaths;
    juce::Image lead, backup;                 // warped figures of the current frame
    std::vector<juce::Image> trail;           // previous frames for the echo effect
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> gRect[numSegs + 1];
    juce::Colour accent { 0xffc084fc };
    juce::Random rng;
    std::vector<Spark> sparks;

    double bobBeat = 0.0, lastMs = 0.0, lastCutMs = 0.0, quietMs = 0.0;
    float kickEnv = 0.f, snareEnv = 0.f, dropEnv = 0.f, snareSide = 1.f;
    juce::uint32 seenKicks = 0, seenSnares = 0;
    int hitCount = 0, frame = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NodEditor)
};
