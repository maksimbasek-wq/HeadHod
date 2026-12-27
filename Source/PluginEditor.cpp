#include "PluginEditor.h"

static const juce::uint32 kThemes[3] = { 0xff60a5fa, 0xffef4444, 0xffc084fc };
static constexpr int kPanelH = 326;
static const char* kGroupNames[7] = { "DANCE", "TEMPO", "CREW", "BACKDROP", "CAMERA CUT", "FLIP", "EFFECTS" };
static juce::String photoPaths (juce::ValueTree& t)
{
    return t.getProperty ("photo0").toString() + "|" + t.getProperty ("photo1").toString() + "|" + t.getProperty ("photo2").toString();
}

NodEditor::NodEditor (NodProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      segDance (p.apvts, "dance", { "CLASSIC", "GROOVE", "BOUNCE", "SNAKE", "ROBOT", "AUTO" }),
      segStyle (p.apvts, "style", { "NOD", "HALF", "DOUBLE", "SWAY" }),
      segCrew  (p.apvts, "crew",  { "SOLO", "TRIO", "FIVE" }),
      segBack  (p.apvts, "back",  { "SPECTRUM", "RINGS", "OFF", "TUNNEL" }),
      segCut   (p.apvts, "cut",   { "OFF", "1 BEAT", "1 BAR", "2 BARS", "ON HIT" }),
      segFlip  (p.apvts, "flip",  { "OFF", "BAR" })
{
    setLookAndFeel (&lnf);
    setResizable (true, true);
    setResizeLimits (680, 760, 1400, 1500);
    setSize (760, 900);

    photoBtn.onClick = [this] { chooseFile(); };
    clearBtn.onClick = [this]
    {
        proc.apvts.state.setProperty (juce::Identifier ("photo" + juce::String (selectedSlot())), "", nullptr);
        loadPhotos();
    };
    addAndMakeVisible (photoBtn);
    addAndMakeVisible (clearBtn);
    addAndMakeVisible (segDance);
    addAndMakeVisible (segCrew);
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

    const char* ids[numKnobs]   = { "bounce", "tilt", "flex", "neck", "size", "opac", "react", "shake" };
    const char* names[numKnobs] = { "BOUNCE", "TILT", "FLEX", "NECK LINE", "SIZE", "OPACITY", "AUDIO REACT", "SHAKE" };
    for (int i = 0; i < numKnobs; ++i)
    {
        knob[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob[i].setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        knob[i].setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible (knob[i]);
        att[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, ids[i], knob[i]);
        lab[i].setText (names[i], juce::dontSendNotification);
        lab[i].setJustificationType (juce::Justification::centred);
        lab[i].setColour (juce::Label::textColourId, juce::Colour (0xff8a879a));
        lab[i].setFont (juce::Font (juce::FontOptions (10.5f)));
        addAndMakeVisible (lab[i]);
    }
    const char* tIds[numToggles]   = { "echo", "glitch", "sparks", "lights" };
    const char* tNames[numToggles] = { "ECHO", "GLITCH", "SPARKS", "LIGHTS" };
    for (int i = 0; i < numToggles; ++i)
    {
        toggle[i].setButtonText (tNames[i]);
        addAndMakeVisible (toggle[i]);
        toggleAtt[i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, tIds[i], toggle[i]);
    }

    seenKicks = proc.kickCount.load();
    seenSnares = proc.snareCount.load();
    loadPhotos();
    resized();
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
        scaled[i] = juce::Image();
        const auto path = proc.apvts.state.getProperty (juce::Identifier ("photo" + juce::String (i))).toString();
        if (path.isNotEmpty())
        {
            const juce::File f (path);
            if (f.existsAsFile()) photos[i] = juce::ImageFileFormat::loadFrom (f);
        }
        if (photos[i].isValid() && photos[i].getHeight() > 1600)
            photos[i] = photos[i].rescaled (photos[i].getWidth() * 1600 / photos[i].getHeight(), 1600, juce::Graphics::highResamplingQuality);
        if (photos[i].isValid())
            photos[i] = juce::SoftwareImageType().convert (photos[i].convertedToFormat (juce::Image::ARGB));
    }
    loadedPaths = photoPaths (proc.apvts.state);
    trail.clear();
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
    mouseDrag (e);
}

// Right-button drag on the stage sets the neck line directly on the photo
void NodEditor::mouseDrag (const juce::MouseEvent& e)
{
    const int slot = currentSlot();
    if (! e.mods.isRightButtonDown() || slot < 0 || ! scaled[slot].isValid()) return;
    const float stageH = (float) (getHeight() - kPanelH), h = (float) scaled[slot].getHeight();
    const float neck = juce::jlimit (0.f, 1.f, (e.position.y - (stageH - h)) / h);
    if (auto* prm = proc.apvts.getParameter ("neck"))   // knob 0..1 covers 20%..70% of the photo height
        prm->setValueNotifyingHost (juce::jlimit (0.f, 1.f, (neck - .2f) / .5f));
}

// Which photo is on screen: the selected slot, or the camera cut (rotates over the loaded photos)
int NodEditor::currentSlot() const
{
    int loaded[3], n = 0;
    for (int i = 0; i < 3; ++i) if (photos[i].isValid()) loaded[n++] = i;
    if (n == 0) return -1;
    const int cut = (int) pv ("cut");
    if (cut == 0)
        return photos[selectedSlot()].isValid() ? selectedSlot() : loaded[0];
    const long idx = cut == 4 ? (long) hitCount
                              : (long) std::floor (bobBeat / (cut == 1 ? 1.0 : cut == 2 ? 4.0 : 8.0));
    return loaded[(int) (((idx % n) + n) % n)];
}

// The choreography: what every part of the body does at a given beat
Pose NodEditor::makePose (double beat) const
{
    const float pi = juce::MathConstants<float>::pi;
    const int tempo = (int) pv ("style");
    int dance = (int) pv ("dance");
    if (dance == 5) dance = 1 + (int) (((long) std::floor (beat / 16.0) % 4 + 4) % 4);   // AUTO: new move every 4 bars

    const double speed = tempo == 1 ? .5 : tempo == 2 ? 2.0 : 1.0;
    const double t = beat * speed;
    const float amp = pv ("bounce"), flex = pv ("flex"), tilt = pv ("tilt"), react = pv ("react");
    const float k = kickEnv * react, sn = snareEnv * react;
    auto accentAt = [] (double x) { return (float) std::pow (.5 + .5 * std::cos (2.0 * juce::MathConstants<double>::pi * x), 2.5); };
    const float nod = accentAt (t), late = accentAt (t - .12);        // shoulders follow the head a bit later
    const float side = (float) std::sin (juce::MathConstants<double>::pi * t);

    Pose p;
    if (dance == 1)         // GROOVE: head nods, shoulders answer, hips swing
    {
        p.headDip = nod * .2f * amp;
        p.squash = late * .06f * amp;
        p.sway = side * .09f * flex;
        p.headTilt = -side * .12f * tilt;
    }
    else if (dance == 2)    // BOUNCE: deep knees, springy
    {
        p.squash = (nod * .2f - .04f) * amp;
        p.headDip = late * .1f * amp;
        p.headTilt = side * .1f * tilt;
        p.sway = side * .03f * flex;
    }
    else if (dance == 3)    // SNAKE: wave through the body
    {
        p.wave = .06f * flex;
        p.wavePhase = (float) std::fmod (t * pi, 2.0 * juce::MathConstants<double>::pi);
        p.headShift = side * .06f * flex;
        p.headDip = nod * .09f * amp;
        p.sway = -side * .05f * flex;
    }
    else if (dance == 4)    // ROBOT: sharp poses, snaps every half beat
    {
        const long step = (long) std::floor (t * 2.0);
        static const float poses[8] = { -1.f, -1.f, 0.f, 1.f, 1.f, 0.f, -1.f, 0.f };
        const float from = poses[(int) (((step - 1) % 8 + 8) % 8)], to = poses[(int) ((step % 8 + 8) % 8)];
        const float pos = from + (to - from) * dancer::smooth (0.f, .25f, (float) (t * 2.0 - (double) step));
        p.headShift = pos * .08f * flex;
        p.headTilt = -pos * .16f * tilt;
        p.sway = -pos * .05f * flex;
        p.headDip = ((step & 1) == 0 ? .16f : 0.f) * amp;
    }
    else                    // CLASSIC: the old nod
        p.headDip = nod * .06f * amp;

    if (tempo == 3) p.sway += side * .1f * flex;   // SWAY

    p.squash += k * .09f;                          // kick: whole body drops
    p.headDip += k * .06f;
    p.headTilt += sn * snareSide * .14f * tilt;    // snare / clap: head snaps to the side
    p.squash = juce::jlimit (-.08f, .25f, p.squash);
    p.headDip = juce::jlimit (0.f, .3f, p.headDip);
    return p;
}

void NodEditor::renderFigures()
{
    const int slot = currentSlot();
    if (slot < 0) { lead = backup = juce::Image(); trail.clear(); return; }

    const float W = (float) getWidth(), stageH = (float) (getHeight() - kPanelH);
    const auto& src = photos[slot];
    const float fit = juce::jmin (stageH / (float) src.getHeight(), W / (float) src.getWidth());
    const float k = (.5f + .7f * pv ("size")) * fit;
    const int w = juce::jmax (8, juce::roundToInt ((float) src.getWidth() * k)),
              h = juce::jmax (8, juce::roundToInt ((float) src.getHeight() * k));
    if (scaled[slot].getWidth() != w || scaled[slot].getHeight() != h)
    {
        scaled[slot] = src.rescaled (w, h, juce::Graphics::highResamplingQuality);
        trail.clear();
    }

    const float neck = .2f + .5f * pv ("neck");
    Pose p = makePose (bobBeat);
    if (pv ("glitch") > .5f)
    {
        p.glitch = juce::jmax (snareEnv, dropEnv) * pv ("react");
        p.rgb = p.glitch > .15f ? p.glitch * 9.f : 0.f;
        p.seed = frame / 4;
    }

    if (pv ("echo") > .5f && lead.isValid() && frame % 5 == 0)
    {
        trail.push_back (lead.createCopy());
        if (trail.size() > 3) trail.erase (trail.begin());
    }
    else if (pv ("echo") <= .5f) trail.clear();

    dancer::warp (scaled[slot], lead, p, neck);
    if ((int) pv ("crew") > 0)
        dancer::warp (scaled[slot], backup, makePose (bobBeat - .5), neck);   // backup dancers answer half a beat later
}

void NodEditor::tick (double nowMs)
{
    const double dt = lastMs > 0.0 ? juce::jlimit (0.0, 100.0, nowMs - lastMs) : 16.0;
    lastMs = nowMs;
    ++frame;
    if (photoPaths (proc.apvts.state) != loadedPaths)   // project / preset was loaded while the window is open
    {
        loadPhotos();
        caption.setText (proc.apvts.state.getProperty ("caption").toString(), false);
    }

    accent = juce::Colour (kThemes[juce::jlimit (0, 2, (int) pv ("theme"))]);
    lnf.accent = accent;
    segDance.accent = segStyle.accent = segCrew.accent = segBack.accent = segCut.accent = segFlip.accent = accent;

    const double bpm = juce::jmax (30.0, proc.hostBpm.load());
    if (proc.hostPlaying.load())   // on the host grid, smoothed between audio blocks
        bobBeat = proc.hostPpq.load() + juce::jlimit (0.0, 200.0, juce::Time::getMillisecondCounterHiRes() - proc.ppqStampMs.load()) * bpm / 60000.0;
    else
        bobBeat += dt * bpm / 60000.0;

    const float decay = (float) std::exp (-dt / 110.0);
    kickEnv *= decay; snareEnv *= decay; dropEnv *= (float) std::exp (-dt / 450.0);

    const auto kicks = proc.kickCount.load(), snares = proc.snareCount.load();
    const bool kicked = kicks != seenKicks, snared = snares != seenSnares;
    seenKicks = kicks; seenSnares = snares;
    if (kicked) kickEnv = 1.f;
    if (snared) { snareEnv = 1.f; snareSide = -snareSide; }
    if ((kicked || snared) && nowMs - lastCutMs > 250.0) { ++hitCount; lastCutMs = nowMs; }

    // DROP: the kick comes back after at least 1.5 s without bass
    bool dropped = false;
    if (kicked && quietMs > 1500.0) { dropped = true; dropEnv = 1.f; }
    if (kicked || proc.bass.load() > .3f) quietMs = 0.0; else quietMs += dt;

    const float W = (float) getWidth(), stageH = (float) (getHeight() - kPanelH);
    if (pv ("sparks") > .5f && (kicked || dropped))
    {
        const int count = dropped ? 90 : 14;
        for (int i = 0; i < count && sparks.size() < 260; ++i)
        {
            const float a = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            const float v = (dropped ? 9.f : 5.f) * (.3f + rng.nextFloat());
            sparks.push_back ({ W * .5f, stageH * .55f, std::cos (a) * v, std::sin (a) * v - 2.f, 1.f, 2.f + 4.f * rng.nextFloat() });
        }
    }
    const float f = (float) (dt / 16.67);
    for (auto& sp : sparks) { sp.x += sp.vx * f; sp.y += sp.vy * f; sp.vy += .14f * f; sp.life -= .018f * f; }
    sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& sp) { return sp.life <= 0.f; }), sparks.end());

    renderFigures();
    repaint();
}

void NodEditor::drawBackdrop (juce::Graphics& g, float W, float stageH) const
{
    const int mode = (int) pv ("back");
    const float ph = (float) (bobBeat - std::floor (bobBeat));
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
        const float maxR = juce::jmax (W, stageH) * .8f;
        for (int k = 0; k < 3; ++k)
        {
            const float t = (ph + (float) k) / 3.f;
            g.setColour (accent.withAlpha (juce::jlimit (0.f, 1.f, (1.f - t) * .55f)));
            const float r = t * maxR;
            g.drawEllipse (W * .5f - r, stageH * .55f - r, r * 2.f, r * 2.f, 2.f + 5.f * kickEnv);
        }
    }
    else if (mode == 3)   // TUNNEL: rotating frames flying at the viewer
    {
        for (int k = 0; k < 10; ++k)
        {
            const float t = ((float) k + ph) / 10.f;
            const float r = 12.f + t * t * juce::jmax (W, stageH) * .85f;
            juce::Path sq;
            sq.addRoundedRectangle (W * .5f - r, stageH * .5f - r, r * 2.f, r * 2.f, r * .2f);
            g.setColour (accent.withAlpha (.08f + .42f * t));
            g.strokePath (sq, juce::PathStrokeType (1.f + 5.f * t + 4.f * kickEnv * t),
                          juce::AffineTransform::rotation ((float) std::fmod (bobBeat * .2, 6.2831853) + t * 2.f, W * .5f, stageH * .5f));
        }
    }
}

void NodEditor::drawStage (juce::Graphics& g, float W, float stageH)
{
    const float react = pv ("react");
    juce::Graphics::ScopedSaveState clipState (g);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);   // moving figures: speed over sharpness
    g.reduceClipRegion (0, 0, (int) W, (int) stageH);

    g.setGradientFill (juce::ColourGradient (accent.withAlpha (.22f + .3f * kickEnv * react), W * .5f, stageH,
                                             juce::Colour (0xff07070b), W * .5f, 0.f, true));
    g.fillAll();

    // camera: punch-in on kicks, big one on a drop, plus shake
    const float zoom = 1.f + react * (.025f * kickEnv + .14f * dropEnv);
    const float shk = pv ("shake") * juce::jmax (kickEnv, dropEnv) * react * 22.f;
    g.addTransform (juce::AffineTransform::scale (zoom, zoom, W * .5f, stageH * .6f)
                        .translated ((rng.nextFloat() - .5f) * shk, (rng.nextFloat() - .5f) * shk));

    drawBackdrop (g, W, stageH);

    if (pv ("lights") > .5f)
    {
        for (int i = 0; i < 4; ++i)
        {
            const float x = W * (.08f + .28f * (float) i);
            const float a = .45f * (float) std::sin (bobBeat * juce::MathConstants<double>::pi * .25 + i * 1.7);
            const float len = stageH * 1.3f, spread = .09f;
            juce::Path beam;
            beam.addTriangle (x, -10.f, x + std::sin (a - spread) * len, std::cos (a - spread) * len,
                              x + std::sin (a + spread) * len, std::cos (a + spread) * len);
            const auto col = i % 2 == 0 ? accent : accent.withRotatedHue (.18f);
            g.setGradientFill (juce::ColourGradient (col.withAlpha (.2f + .15f * kickEnv * react), x, 0.f,
                                                     col.withAlpha (0.f), x, stageH, false));
            g.fillPath (beam);
        }
    }

    const float opac = .2f + .8f * pv ("opac");
    if (lead.isValid())
    {
        const float w = (float) lead.getWidth(), h = (float) lead.getHeight();
        const float photoH = h / 1.2f;
        const int dance = (int) pv ("dance");
        const double pi = juce::MathConstants<double>::pi;
        const float hop = dance == 2 || (dance == 5 && ((long) std::floor (bobBeat / 16.0) % 4) == 1)
                            ? (float) std::abs (std::sin (pi * bobBeat)) * .05f * pv ("bounce") * photoH : 0.f;
        const float lean = (float) std::sin (pi * bobBeat * .5) * pv ("tilt") * .06f;
        const bool mirror = pv ("flip") > .5f && ((long) std::floor (bobBeat / 4.0) & 1L);

        auto place = [&] (const juce::Image& img, float cx, float scale, bool flipped, float alpha, float angle)
        {
            auto t = juce::AffineTransform::translation (-w * .5f, -h)
                         .scaled (flipped ? -scale : scale, scale)
                         .rotated (angle)
                         .translated (cx, stageH - hop * scale + 4.f);
            g.setOpacity (alpha);
            g.drawImageTransformed (img, t);
        };

        const int crew = (int) pv ("crew");
        if (crew > 0 && backup.isValid())
        {
            if (crew == 2)
                for (int side : { -1, 1 })
                    place (backup, W * (.5f + .41f * (float) side), .46f, (side > 0) != mirror, opac * .4f, -lean);
            for (int side : { -1, 1 })
                place (backup, W * (.5f + .27f * (float) side), .64f, (side > 0) != mirror, opac * .65f, -lean);
        }

        for (size_t i = 0; i < trail.size(); ++i)   // echo: older copies fan out to the sides
        {
            const float age = (float) (trail.size() - i);
            const float spread = age * (10.f + 26.f * juce::jmax (kickEnv, dropEnv)) * (i % 2 == 0 ? 1.f : -1.f);
            place (trail[i], W * .5f + spread, 1.f + .02f * age, mirror, opac * .22f / age, lean);
        }
        place (lead, W * .5f, 1.f, mirror, opac, lean);
    }
    else
    {
        const float s = .5f + .5f * (float) std::cos (juce::MathConstants<double>::twoPi * bobBeat);
        g.setColour (accent.withAlpha (.25f + .35f * s));
        const float rad = 60.f + 14.f * s;
        g.drawEllipse (W * .5f - rad, stageH * .5f - rad, rad * 2.f, rad * 2.f, 3.f);
        g.setColour (juce::Colours::white.withAlpha (.8f));
        g.setFont (juce::Font (juce::FontOptions (15.f)));
        g.drawFittedText ("Drop a photo here\nor press PHOTO", getLocalBounds().withHeight ((int) stageH), juce::Justification::centred, 2);
    }

    for (const auto& sp : sparks)
    {
        g.setColour (accent.interpolatedWith (juce::Colours::white, sp.life * .6f).withAlpha (juce::jlimit (0.f, 1.f, sp.life)));
        g.drawLine (sp.x, sp.y, sp.x - sp.vx * 2.2f, sp.y - sp.vy * 2.2f, sp.size * sp.life);
    }
}

// Caption letters jump one after another, like a little wave
void NodEditor::drawCaption (juce::Graphics& g, float W, float stageH) const
{
    const auto cap = caption.getText().toUpperCase();
    if (cap.isEmpty()) return;
    const juce::Font font (juce::FontOptions (34.f, juce::Font::bold));
    juce::GlyphArrangement glyphs;
    glyphs.addFittedText (font, cap, 16.f, stageH - 66.f, W - 32.f, 48.f, juce::Justification::centred, 1);
    for (int i = 0; i < glyphs.getNumGlyphs(); ++i)
    {
        const float jump = (float) std::pow (juce::jmax (0.0, std::sin (juce::MathConstants<double>::twoPi * bobBeat - i * .55)), 3.0)
                             * 7.f + 8.f * kickEnv * pv ("react");
        const auto up = juce::AffineTransform::translation (0.f, -jump);
        g.setColour (juce::Colours::black.withAlpha (.65f));
        glyphs.getGlyph (i).draw (g, up.translated (3.f, 3.f));
        g.setColour (i % 2 == 0 ? accent : juce::Colours::white);
        glyphs.getGlyph (i).draw (g, up);
    }
}

void NodEditor::paint (juce::Graphics& g)
{
    const float W = (float) getWidth(), H = (float) getHeight(), stageH = H - (float) kPanelH, y0 = stageH;
    const double b = bobBeat;

    g.fillAll (juce::Colour (0xff07070b));
    drawStage (g, W, stageH);
    drawCaption (g, W, stageH);

    g.setColour (juce::Colour (0xf4090910));
    g.fillRect (0.f, y0, W, (float) kPanelH);
    g.setColour (accent);
    g.fillRect (0.f, y0, W, 2.f);

    // logo with RGB split that opens up on every hit
    const float off = 1.f + 5.f * kickEnv;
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
    if (currentSlot() >= 0)
        g.drawText ("right-drag on the photo = set neck line", 20, 74, 320, 16, juce::Justification::centredLeft);

    const int th = juce::jlimit (0, 2, (int) pv ("theme"));
    for (int i = 0; i < 3; ++i)
    {
        auto d = themeDot (i);
        g.setColour (juce::Colour (kThemes[i]));
        g.fillEllipse (d);
        if (i == th) { g.setColour (juce::Colours::white); g.drawEllipse (d.expanded (3.f), 2.f); }
    }

    // show where the neck line is while the knob is being turned
    const int slot = currentSlot();
    if (slot >= 0 && scaled[slot].isValid() && (knob[3].isMouseButtonDown() || isMouseButtonDown()))
    {
        const float h = (float) scaled[slot].getHeight();
        const float ny = stageH - h + h * (.2f + .5f * pv ("neck"));
        const float dashes[2] = { 8.f, 6.f };
        g.setColour (juce::Colours::white.withAlpha (.8f));
        g.drawDashedLine ({ W * .2f, ny, W * .8f, ny }, dashes, 2, 2.f);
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
    for (int i = 0; i < numSegs + 1; ++i) g.drawText (kGroupNames[i], gRect[i], juce::Justification::centredLeft);
}

void NodEditor::resized()
{
    const int W = getWidth(), H = getHeight(), y0 = H - kPanelH;
    photoBtn.setBounds (250, y0 + 32, 84, 28);
    clearBtn.setBounds (340, y0 + 32, 84, 28);
    caption.setBounds (440, y0 + 32, W - 456, 28);

    auto row = [this] (int y, int first, std::initializer_list<juce::Component*> comps, std::initializer_list<int> weights, int width)
    {
        int total = 0, x = 16, i = 0;
        for (int w : weights) total += w;
        const int avail = width - ((int) comps.size() - 1) * 12;
        auto wt = weights.begin();
        for (auto* c : comps)
        {
            const int w = avail * *wt++ / total;
            gRect[first + i++] = { x, y, w, 14 };
            c->setBounds (x, y + 15, w, 28);
            x += w + 12;
        }
    };
    row (y0 + 86,  0, { &segDance, &segStyle }, { 62, 38 }, W - 32);
    row (y0 + 134, 2, { &segCrew, &segBack, &segCut }, { 22, 40, 38 }, W - 32);
    row (y0 + 182, 5, { &segFlip }, { 1 }, 110);

    const int tx = 138, tw = (W - 16 - tx) / numToggles;
    gRect[6] = { tx, y0 + 182, 100, 14 };
    for (int i = 0; i < numToggles; ++i) toggle[i].setBounds (tx + i * tw, y0 + 197, tw - 6, 28);

    const int cell = (W - 32) / numKnobs, y = y0 + 232;
    for (int i = 0; i < numKnobs; ++i)
    {
        knob[i].setBounds (16 + i * cell, y, cell, 72);
        lab[i].setBounds (16 + i * cell, y + 72, cell, 16);
    }
}
