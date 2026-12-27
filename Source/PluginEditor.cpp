#include "PluginEditor.h"

static const juce::uint32 kThemes[3] = { 0xff60a5fa, 0xffef4444, 0xffc084fc };
static constexpr int kPanelH = 268;
static const char* kGroupNames[4] = { "NOD STYLE", "BACKDROP", "CAMERA CUT", "FLIP" };

NodEditor::NodEditor (NodProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      segStyle (p.apvts, "style", { "NOD", "HALF", "DOUBLE", "SWAY" }),
      segBack  (p.apvts, "back",  { "SPECTRUM", "RINGS", "OFF" }),
      segCut   (p.apvts, "cut",   { "OFF", "1 BEAT", "1 BAR", "2 BARS", "ON HIT" }),
      segFlip  (p.apvts, "flip",  { "OFF", "EACH BAR" })
{
    setLookAndFeel (&lnf);
    setResizable (true, true);
    setResizeLimits (560, 720, 1400, 1500);
    setSize (760, 900);

    photoBtn.onClick = [this] { chooseFile(); };
    clearBtn.onClick = [this]
    {
        proc.apvts.state.setProperty (juce::Identifier ("photo" + juce::String (selectedSlot())), "", nullptr);
        loadPhotos();
    };
    addAndMakeVisible (photoBtn);
    addAndMakeVisible (clearBtn);
    addAndMakeVisible (segStyle);
    addAndMakeVisible (segBack);
    addAndMakeVisible (segCut);
    addAndMakeVisible (segFlip);

    caption.setMultiLine (false);
    caption.setFont (juce::Font (juce::FontOptions (15.f)));
    caption.setTextToShowWhenEmpty ("caption on screen (artist name)", juce::Colour (0xff6d6a7c));
    caption.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0x22ffffff));
    caption.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    caption.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0x66ffffff));
    caption.setText (proc.apvts.state.getProperty ("caption").toString(), false);
    caption.onTextChange = [this] { proc.apvts.state.setProperty ("caption", caption.getText(), nullptr); };
    addAndMakeVisible (caption);

    const char* ids[6]   = { "bounce", "tilt", "size", "opac", "react", "shake" };
    const char* names[6] = { "BOUNCE", "TILT", "SIZE", "OPACITY", "AUDIO REACT", "SHAKE" };
    for (int i = 0; i < 6; ++i)
    {
        knob[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob[i].setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        knob[i].setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible (knob[i]);
        att[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, ids[i], knob[i]);
        lab[i].setText (names[i], juce::dontSendNotification);
        lab[i].setJustificationType (juce::Justification::centred);
        lab[i].setColour (juce::Label::textColourId, juce::Colour (0xff8a879a));
        lab[i].setFont (juce::Font (juce::FontOptions (11.f)));
        addAndMakeVisible (lab[i]);
    }

    loadPhotos();
    startTimerHz (60);
}

NodEditor::~NodEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Rectangle<int> NodEditor::slotRect (int i) const
{
    return { 16 + i * 74, getHeight() - kPanelH + 14, 64, 64 };
}

void NodEditor::setPhoto (const juce::File& f)
{
    if (f.existsAsFile())
    {
        proc.apvts.state.setProperty (juce::Identifier ("photo" + juce::String (selectedSlot())), f.getFullPathName(), nullptr);
        loadPhotos();
    }
}

void NodEditor::loadPhotos()
{
    for (int i = 0; i < 3; ++i)
    {
        photos[i] = juce::Image();
        const auto path = proc.apvts.state.getProperty (juce::Identifier ("photo" + juce::String (i))).toString();
        if (path.isNotEmpty())
        {
            const juce::File f (path);
            if (f.existsAsFile()) photos[i] = juce::ImageFileFormat::loadFrom (f);
        }
        if (photos[i].isValid() && photos[i].getHeight() > 1600)
            photos[i] = photos[i].rescaled (photos[i].getWidth() * 1600 / photos[i].getHeight(), 1600, juce::Graphics::highResamplingQuality);
    }
    repaint();
}

void NodEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a photo", juce::File(), "*.png;*.jpg;*.jpeg;*.gif");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) { setPhoto (fc.getResult()); });
}

bool NodEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("png;jpg;jpeg;gif");
}

void NodEditor::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.size() > 0) setPhoto (juce::File (files[0]));
}

void NodEditor::mouseDown (const juce::MouseEvent& e)
{
    auto set = [this] (const char* id, int v)
    {
        if (auto* prm = proc.apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v));
            prm->endChangeGesture();
        }
    };
    for (int i = 0; i < 3; ++i)
    {
        if (themeDot (i).expanded (4.f).contains (e.position)) set ("theme", i);
        if (slotRect (i).contains (e.getPosition())) set ("slot", i);
    }
}

// Which photo is on screen: the selected slot, or the camera cut (rotates over the loaded photos)
const juce::Image* NodEditor::currentPhoto() const
{
    int loaded[3], n = 0;
    for (int i = 0; i < 3; ++i) if (photos[i].isValid()) loaded[n++] = i;
    if (n == 0) return nullptr;
    const int cut = (int) pv ("cut");
    if (cut == 0)
        return photos[selectedSlot()].isValid() ? &photos[selectedSlot()] : &photos[loaded[0]];
    long idx;
    if (cut == 4) idx = hitCount;
    else idx = (long) std::floor (bobBeat / (cut == 1 ? 1.0 : cut == 2 ? 4.0 : 8.0));
    return &photos[loaded[(int) (((idx % n) + n) % n)]];
}

void NodEditor::timerCallback()
{
    accent = juce::Colour (kThemes[juce::jlimit (0, 2, (int) pv ("theme"))]);
    lnf.accent = accent;
    segStyle.accent = segBack.accent = segCut.accent = segFlip.accent = accent;

    const double bpm = juce::jmax (30.0, proc.hostBpm.load());
    // host playing: nod on the host's beat grid; stopped: keep nodding at the last known tempo
    bobBeat = proc.hostPlaying.load() ? proc.hostPpq.load()
                                      : juce::Time::getMillisecondCounterHiRes() * 0.001 * bpm / 60.0;
    const float h = proc.hit.load();
    hitS = juce::jmax (h, hitS * .9f);
    const auto now = juce::Time::getMillisecondCounter();
    if (h > .55f && prevHit <= .55f && now - lastCutMs > 250) { ++hitCount; lastCutMs = now; }
    prevHit = h;
    repaint();
}

void NodEditor::drawBackdrop (juce::Graphics& g, float W, float stageH, float s) const
{
    const int mode = (int) pv ("back");
    if (mode == 0)
    {
        const int nb = NodProcessor::numBands;
        const float bw = W / (float) nb;
        for (int i = 0; i < nb; ++i)
        {
            const float v = proc.bands[(size_t) i].load(), bh = v * stageH * .6f;
            g.setColour (accent.withAlpha (.12f + .4f * v));
            g.fillRoundedRectangle ((float) i * bw + 2.f, stageH - bh, bw - 4.f, bh, 3.f);
        }
    }
    else if (mode == 1)
    {
        const float ph = (float) (bobBeat - std::floor (bobBeat));
        const float maxR = juce::jmax (W, stageH) * .8f;
        for (int k = 0; k < 3; ++k)
        {
            const float t = (ph + (float) k) / 3.f;
            g.setColour (accent.withAlpha (juce::jlimit (0.f, 1.f, (1.f - t) * .55f)));
            const float r = t * maxR;
            g.drawEllipse (W * .5f - r, stageH * .55f - r, r * 2.f, r * 2.f, 2.f + 5.f * hitS);
        }
        juce::ignoreUnused (s);
    }
}

void NodEditor::paint (juce::Graphics& g)
{
    const float W = (float) getWidth(), H = (float) getHeight(), stageH = H - (float) kPanelH, y0 = stageH;
    const float react = pv ("react");
    const int style = (int) pv ("style");
    const double b = bobBeat;

    // nod curve: s = 1 when the head is down
    double ph = b;
    if (style == 1) ph = b * .5; else if (style == 2) ph = b * 2.0;
    const float s = .5f + .5f * (float) std::cos (juce::MathConstants<double>::twoPi * ph);

    g.setGradientFill (juce::ColourGradient (accent.withAlpha (.22f + .35f * hitS * react), W * .5f, stageH,
                                             juce::Colour (0xff07070b), W * .5f, 0.f, true));
    g.fillAll();
    drawBackdrop (g, W, stageH, s);

    if (auto* img = currentPhoto())
    {
        const float fit = juce::jmin (stageH / (float) img->getHeight(), W / (float) img->getWidth());
        const float k = (.6f + .8f * pv ("size")) * fit;
        const float w = img->getWidth() * k, h = img->getHeight() * k;
        const float tilt = 1.f + 5.f * pv ("tilt");
        float angle = juce::jmap (s, -.6f * tilt, tilt);
        if (style == 3) angle = (float) std::sin (juce::MathConstants<double>::pi * b) * tilt;     // sway left-right
        angle *= juce::MathConstants<float>::pi / 180.f;
        const float dy = s * (.015f + .07f * pv ("bounce")) * stageH + hitS * react * .03f * stageH;
        const float pulse = 1.f + react * hitS * .05f;
        const float shk = pv ("shake") * hitS * react * 22.f;
        const float sx = (rng.nextFloat() - .5f) * shk, sy = (rng.nextFloat() - .5f) * shk;

        auto t = juce::AffineTransform::rotation (angle, W * .5f, stageH).scaled (pulse, pulse, W * .5f, stageH).translated (sx, dy + sy);
        if (pv ("flip") > .5f && ((long) std::floor (b / 4.0) & 1L))
            t = juce::AffineTransform::scale (-1.f, 1.f, W * .5f, 0.f).followedBy (t);
        g.saveState();
        g.addTransform (t);
        g.setOpacity (.2f + .8f * pv ("opac"));
        g.drawImage (*img, juce::roundToInt (W * .5f - w * .5f), juce::roundToInt (stageH - h), juce::roundToInt (w), juce::roundToInt (h),
                     0, 0, img->getWidth(), img->getHeight());
        g.restoreState();
    }
    else
    {
        g.setColour (accent.withAlpha (.25f + .35f * s));
        const float rad = 60.f + 14.f * s;
        g.drawEllipse (W * .5f - rad, stageH * .5f - rad, rad * 2.f, rad * 2.f, 3.f);
        g.setColour (juce::Colours::white.withAlpha (.8f));
        g.setFont (juce::Font (juce::FontOptions (15.f)));
        g.drawFittedText ("Drop a photo here\nor press PHOTO", getLocalBounds().withHeight ((int) stageH), juce::Justification::centred, 2);
    }

    const auto cap = caption.getText().toUpperCase();
    if (cap.isNotEmpty())
    {
        g.setFont (juce::Font (juce::FontOptions (30.f + 8.f * hitS * react, juce::Font::bold)));
        const juce::Rectangle<int> cr (0, (int) stageH - 64, (int) W, 48);
        g.setColour (juce::Colours::black.withAlpha (.6f));
        g.drawText (cap, cr.translated (2, 2), juce::Justification::centred);
        g.setColour (accent);
        g.drawText (cap, cr, juce::Justification::centred);
    }

    // control panel (also hides the part of the photo that bobs below the stage)
    g.setColour (juce::Colour (0xf4090910));
    g.fillRect (0.f, y0, W, (float) kPanelH);
    g.setColour (accent);
    g.fillRect (0.f, y0, W, 2.f);

    // logo with RGB split that opens up on every hit
    const float off = 1.f + 5.f * hitS;
    g.setFont (juce::Font (juce::FontOptions (34.f, juce::Font::bold)));
    const juce::Rectangle<int> lr (20, 12, 260, 40);
    g.setColour (juce::Colour (0xff00e5ff).withAlpha (.75f));
    g.drawText ("HEADNOD", lr.translated ((int) -off, 0), juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xffff2d95).withAlpha (.75f));
    g.drawText ("HEADNOD", lr.translated ((int) off, 0), juce::Justification::centredLeft);
    g.setColour (juce::Colours::white);
    g.drawText ("HEADNOD", lr, juce::Justification::centredLeft);

    const int beat = (int) std::floor (std::fmod (juce::jmax (0.0, b), 4.0)), bar = (int) std::floor (juce::jmax (0.0, b) / 4.0) + 1;
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (i == beat ? accent : juce::Colour (0x40ffffff));
        g.fillEllipse (22.f + (float) i * 18.f, 60.f, i == beat ? 11.f : 7.f, i == beat ? 11.f : 7.f);
    }
    g.setColour (juce::Colour (0xff8a879a));
    g.setFont (juce::Font (juce::FontOptions (11.f)));
    g.drawText ("BAR " + juce::String (bar) + "  ·  " + juce::String (juce::roundToInt (proc.hostBpm.load())) + " BPM  ·  "
                    + (proc.hostPlaying.load() ? "synced" : "free run"),
                100, 55, 260, 16, juce::Justification::centredLeft);

    const int th = juce::jlimit (0, 2, (int) pv ("theme"));
    for (int i = 0; i < 3; ++i)
    {
        auto d = themeDot (i);
        g.setColour (juce::Colour (kThemes[i]));
        g.fillEllipse (d);
        if (i == th) { g.setColour (juce::Colours::white); g.drawEllipse (d.expanded (3.f), 2.f); }
    }

    // photo slots A / B / C
    const int sel = selectedSlot();
    for (int i = 0; i < 3; ++i)
    {
        const auto r = slotRect (i).toFloat();
        g.setColour (juce::Colour (0x22ffffff));
        g.fillRoundedRectangle (r, 10.f);
        if (photos[i].isValid())
        {
            g.saveState();
            juce::Path clip;
            clip.addRoundedRectangle (r.reduced (2.f), 8.f);
            g.reduceClipRegion (clip);
            g.drawImage (photos[i], r.reduced (2.f), juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
            g.restoreState();
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (.35f));
            g.setFont (juce::Font (juce::FontOptions (22.f)));
            g.drawText ("+", r.toNearestInt(), juce::Justification::centred);
        }
        g.setColour (i == sel ? accent : juce::Colour (0x33ffffff));
        g.drawRoundedRectangle (r.reduced (1.f), 10.f, i == sel ? 2.5f : 1.f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (11.f, juce::Font::bold)));
        g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + i)), (int) r.getX() + 6, (int) r.getY() + 4, 14, 14, juce::Justification::centredLeft);
    }

    g.setColour (juce::Colour (0xff8a879a));
    g.setFont (juce::Font (juce::FontOptions (10.f)));
    for (int i = 0; i < 4; ++i) g.drawText (kGroupNames[i], gRect[i], juce::Justification::centredLeft);
}

void NodEditor::resized()
{
    const int W = getWidth(), H = getHeight(), y0 = H - kPanelH;
    photoBtn.setBounds (250, y0 + 18, 84, 28);
    clearBtn.setBounds (340, y0 + 18, 84, 28);
    caption.setBounds (440, y0 + 18, W - 456, 28);

    const int avail = W - 32 - 3 * 12;
    const int wS = avail * 34 / 100, wB = avail * 24 / 100, wC = avail * 30 / 100, wF = avail - wS - wB - wC;
    int x = 16;
    Segment* segs[4] = { &segStyle, &segBack, &segCut, &segFlip };
    const int ws[4] = { wS, wB, wC, wF };
    for (int i = 0; i < 4; ++i)
    {
        gRect[i] = { x, y0 + 92, ws[i], 14 };
        segs[i]->setBounds (x, y0 + 110, ws[i], 28);
        x += ws[i] + 12;
    }

    const int cell = (W - 32) / 6, y = y0 + 152;
    for (int i = 0; i < 6; ++i)
    {
        knob[i].setBounds (16 + i * cell, y, cell, 88);
        lab[i].setBounds (16 + i * cell, y + 90, cell, 16);
    }
}
