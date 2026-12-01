#include <juce_audio_utils/juce_audio_utils.h>
#include "analysis.h"
#include <regex>

static juce::File sampleDir()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Image-Line/FL Studio/Audio/Snag");
}

static juce::PropertiesFile& settings()
{
    static juce::PropertiesFile f ([] { juce::PropertiesFile::Options o; o.applicationName = "Snag"; o.folderName = "Snag";
                                        o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support"; return o; }());
    return f;
}

static juce::File ytdlp (juce::ChildProcess& proc)
{
    const auto bundled = analysis::findTool ("yt-dlp.exe");
    if (! bundled.getFullPathName().containsIgnoreCase ("Resources\\bin")) return bundled;
    const auto mine = settings().getFile().getSiblingFile ("yt-dlp.exe");
    if (! mine.existsAsFile() || bundled.getLastModificationTime() > mine.getLastModificationTime())
        bundled.copyFileTo (mine);
    const auto now = juce::Time::currentTimeMillis();
    if (now - settings().getValue ("ytdlpChecked", "0").getLargeIntValue() > 7LL * 24 * 3600 * 1000
        && proc.start (juce::StringArray { mine.getFullPathName(), "-U" }))
    {
        proc.waitForProcessToFinish (60000);
        settings().setValue ("ytdlpChecked", juce::String (now)); settings().saveIfNeeded();
    }
    return mine.existsAsFile() ? mine : bundled;
}

static std::vector<float> wavePeaks (const juce::File& f, int n, double& seconds, double& rate)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    std::vector<float> peaks;
    if (r == nullptr || r->lengthInSamples <= 0) return peaks;
    seconds = (double) r->lengthInSamples / r->sampleRate;
    rate = r->sampleRate;
    n = (int) juce::jmin<juce::int64> (n, r->lengthInSamples);
    const auto step = r->lengthInSamples / n;
    float top = 1e-6f;
    for (int i = 0; i < n; ++i)
    {
        juce::Range<float> lv[2];
        r->readMaxLevels (i * step, step, lv, (int) juce::jmin (2u, r->numChannels));
        peaks.push_back (juce::jmax (std::abs (lv[0].getStart()), lv[0].getEnd()));
        top = juce::jmax (top, peaks.back());
    }
    for (auto& p : peaks) p /= top;
    return peaks;
}

static juce::String cleanTitle (const juce::String& raw)
{
    std::string t = raw.toStdString();
    const char* swaps[][2] = { { "\xef\xbc\x82", "\"" }, { "\xef\xbd\x9c", "|" }, { "\xe2\xa7\xb8", "/" }, { "\xef\xbc\x9a", ":" },
                               { "\xef\xbc\x9f", "?" }, { "\xef\xbc\x8a", "*" }, { "\xef\xbc\x9c", "<" }, { "\xef\xbc\x9e", ">" } };
    for (auto& s : swaps)
        for (size_t p; (p = t.find (s[0])) != std::string::npos;) t.replace (p, std::strlen (s[0]), s[1]);
    static const std::regex tag (R"(^\s*[\[\(\*]?\s*free(\s+for\s+profit)?\b\s*[\]\)\*]?\s*[-|:]?\s*)", std::regex::icase);
    auto out = juce::String::fromUTF8 (std::regex_replace (t, tag, "").c_str()).trim();
    return out.isEmpty() ? raw : out;
}

static juce::String trackTitle (const juce::File& f)
{
    static const std::regex videoId (R"( \[[\w-]{11}\]$)");
    const auto name = f.getFileNameWithoutExtension();
    return cleanTitle (juce::String::fromUTF8 (std::regex_replace (name.toStdString(), videoId, "").c_str()));
}

class SnagProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Thread
{
public:
    SnagProcessor()
        : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                           .withOutput ("Out", juce::AudioChannelSet::stereo())),
          Thread ("Snag download") {}

    ~SnagProcessor() override
    {
        signalThreadShouldExit();
        for (int i = 0; i < 100 && isThreadRunning(); ++i) { proc.kill(); juce::Thread::sleep (50); }
        stopThread (1000);
    }

    struct State
    {
        juce::String status = "waiting for a link", title;
        juce::File file;
        Analysis result;
        bool busy = false;
        std::vector<float> peaks;
        double seconds = 0, rate = 0;
    };
    State getState() { const juce::ScopedLock sl (lock); return state; }

    bool isMp3() const { return mp3; }
    void setMp3 (bool on) { mp3 = on; settings().setValue ("mp3", on); settings().saveIfNeeded(); }

    void fetch (const juce::String& u)
    {
        if (isThreadRunning() || u.isEmpty()) return;
        url = u; local = {};
        format = mp3 ? "mp3" : "wav";
        set ([] (State& s) { s.busy = true; s.status = "downloading..."; });
        startThread();
    }

    void analyse (const juce::File& f)
    {
        if (isThreadRunning() || ! f.existsAsFile()) return;
        local = f;
        set ([] (State& s) { s.busy = true; s.status = "analysing..."; });
        startThread();
    }

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainInputChannelSet() == l.getMainOutputChannelSet(); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Snag"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

private:
    template <typename Fn> void set (Fn&& fn)
    {
        { const juce::ScopedLock sl (lock); fn (state); }
        sendChangeMessage();
    }

    void run() override
    {
        if (local.existsAsFile()) return finish (local);
        auto dir = sampleDir();
        dir.createDirectory();
        const auto exe = ytdlp (proc);
        if (threadShouldExit()) return;
        juce::StringArray args { exe.getFullPathName(), "--encoding", "utf-8", "--no-playlist", "--no-progress", "--no-warnings",
                                 "-f", "bestaudio/best", "-x", "--audio-format", format, "--audio-quality", "0",
                                 "-o", dir.getFullPathName() + "\\%(title)s [%(id)s].%(ext)s",
                                 "--print", "after_move:filepath", url };

        if (auto ff = analysis::findTool ("ffmpeg.exe"); ff.existsAsFile()) { args.insert (1, ff.getFullPathName()); args.insert (1, "--ffmpeg-location"); }
        if (auto node = analysis::findTool ("node.exe"); node.existsAsFile()) { args.insert (1, "node:" + node.getFullPathName()); args.insert (1, "--js-runtimes"); }
        if (! exe.existsAsFile())
            return set ([] (State& s) { s.busy = false; s.status = "error: yt-dlp is missing, reinstall Snag"; });

        auto fast = args;
        fast.insert (1, "youtube:player_client=default,-tv_samsung");
        fast.insert (1, "--extractor-args");
        juce::StringArray lines;
        juce::File file;
        for (auto* attempt : { &fast, &args })
        {
            if (! proc.start (*attempt))
                return set ([] (State& s) { s.busy = false; s.status = "error: yt-dlp is missing, reinstall Snag"; });
            auto out = juce::String::fromUTF8 (proc.readAllProcessOutput().toRawUTF8());
            if (threadShouldExit()) return;
            lines = juce::StringArray::fromLines (out.trim());
            file = juce::File (lines[lines.size() - 1].trim());
            if (proc.getExitCode() == 0 && file.existsAsFile()) break;
        }
        if (proc.getExitCode() != 0 || ! file.existsAsFile())
        {
            auto err = lines.size() ? lines[lines.size() - 1] : juce::String ("download failed");
            for (auto& l : lines) if (l.contains ("ERROR")) err = l;
            return set ([err] (State& s) { s.busy = false; s.status = "error: " + err.substring (0, 160); });
        }
        finish (file);
    }

    void finish (const juce::File& file)
    {
        set ([] (State& s) { s.status = "analysing..."; });
        Analysis a;
        const auto engineErr = analysis::analyseWithEngine (file, a, proc);
        const bool engine = engineErr.isEmpty();
        if (! engine)
            juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Snag-log.txt").appendText (juce::Time::getCurrentTime().toString (true, true) + "  " + engineErr + "\n");
        if (threadShouldExit()) return;
        const bool ok = engine || analysis::analyseFile (file, a);

        auto title = trackTitle (file);
        double seconds = 0, rate = 0;
        auto peaks = wavePeaks (file, 160, seconds, rate);
        set ([=] (State& s)
        {
            s.busy = false; s.file = file; s.title = title; s.result = a; s.peaks = peaks; s.seconds = seconds; s.rate = rate;
            s.status = ! ok ? "couldn't read the audio"
                     : engine ? "ready"
                              : "ready (basic analysis - " + engineErr + ")";
        });
    }

    juce::CriticalSection lock;
    State state;
    juce::String url, format = "wav";
    juce::File local;
    std::atomic<bool> mp3 { settings().getBoolValue ("mp3", false) };
    juce::ChildProcess proc;
};

namespace ui
{
static const juce::Colour bg (0xff16110e), ink (0xff23150f), cream (0xfffff6e4), creamHover (0xfffffbf3), bread (0xfff2cf92),
                          sausage (0xff8e4426), sauce (0xffe2231a), mustard (0xffffc93c),
                          text (0xfff5efe8), muted (0xffc9b8a6),
                          onSauce (0xffffd9d4), onMustard (0xff6b4a12), onCream (0xff8e4426), hint (0xffa58a70),
                          green (0xff4cd964), orange (0xffffa63c), idle (0xffbdb2a6);
static constexpr int pad = 24;

static juce::Font sans (float h, bool medium = false, bool bold = false)
{
    static const bool variable = juce::Font::findAllTypefaceNames().contains ("Segoe UI Variable Text");
    const juce::String family = ! variable ? "Segoe UI" : h >= 20 ? "Segoe UI Variable Display" : "Segoe UI Variable Text";
    auto o = juce::FontOptions().withName (family).withStyle (bold ? "Bold" : medium ? "Semibold" : "Regular");
    return juce::Font (h >= 20 ? o.withHeight (h) : o.withPointHeight (h));
}

static juce::Font heavy (float h)
{
    auto o = juce::FontOptions().withName ("Segoe UI").withStyle ("Black");
    return juce::Font (h >= 20 ? o.withHeight (h) : o.withPointHeight (h));
}
static juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }
static float width (const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }

static void sticker (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill, float edge = 2, float shadow = 3)
{
    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.fillRoundedRectangle (r.expanded (edge).translated (shadow, shadow), radius + edge);
    g.setColour (juce::Colours::white); g.fillRoundedRectangle (r.expanded (edge), radius + edge);
    g.setColour (fill); g.fillRoundedRectangle (r, radius);
    g.setColour (ink); g.drawRoundedRectangle (r.reduced (0.75f), radius, 1.5f);
}

static void badge (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, juce::Colour textCol, const juce::String& label, float fontH = 11.5f)
{
    g.setColour (fill); g.fillRoundedRectangle (r, r.getHeight() / 2);
    g.setColour (ink); g.drawRoundedRectangle (r.reduced (0.6f), r.getHeight() / 2, 1.2f);
    g.setColour (textCol); g.setFont (heavy (fontH));
    g.drawText (label, r, juce::Justification::centred);
}

static void folderIcon (juce::Graphics& g, juce::Rectangle<float> c)
{
    auto f = c.withSizeKeepingCentre (12, 9.5f);
    juce::Path p;
    p.startNewSubPath (f.getX(), f.getBottom());
    p.lineTo (f.getX(), f.getY());
    p.lineTo (f.getX() + 5, f.getY());
    p.lineTo (f.getX() + 6.5f, f.getY() + 2);
    p.lineTo (f.getRight(), f.getY() + 2);
    p.lineTo (f.getRight(), f.getBottom());
    p.closeSubPath();
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

struct LookAndFeel : juce::LookAndFeel_V4
{

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat();
        if (b.getComponentID() == "fmt")
        {
            if (b.getToggleState())
            {
                g.setColour (sauce); g.fillRoundedRectangle (r, 8);
                g.setColour (ink); g.drawRoundedRectangle (r.reduced (0.75f), 8, 1.5f);
            }
            else if (over || down) { g.setColour (cream.withAlpha (0.6f)); g.fillRoundedRectangle (r, 8); }
            return;
        }
        g.setColour (over || down ? cream : bread); g.fillRoundedRectangle (r, 8);
        g.setColour (ink); g.drawRoundedRectangle (r.reduced (0.75f), 8, 1.5f);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        if (b.getComponentID() == "fmt")
        {
            const auto c = b.getToggleState() ? juce::Colours::white : onCream;
            g.setColour (b.isEnabled() ? c : c.withAlpha (0.5f)); g.setFont (heavy (12));
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
            return;
        }
        g.setColour (ink);
        folderIcon (g, b.getLocalBounds().toFloat());
    }
};
}

class WaveStrip : public juce::Component
{
public:
    juce::File file;
    std::vector<float> peaks;
    double seconds = 0;
    bool busy = false;
    float phase = 0;

    void paint (juce::Graphics& g) override
    {
        using namespace ui;
        auto r = getLocalBounds().toFloat();
        const bool ready = file.existsAsFile() && ! peaks.empty(), over = ready && isMouseOver();
        g.setColour (over ? creamHover : cream); g.fillRoundedRectangle (r, 14);
        g.setColour (ink); g.drawRoundedRectangle (r.reduced (0.75f), 14, 1.5f);

        auto in = r.reduced (16, 14);
        auto foot = in.removeFromBottom (26);
        in.removeFromBottom (8);
        if (! ready && ! busy)
        {
            g.setColour (hint); g.setFont (sans (13, true));
            g.drawText ("Your sample shows up here", r, juce::Justification::centred);
            return;
        }
        const int bars = 80;
        const float bw = in.getWidth() / bars;
        for (int i = 0; i < bars; ++i)
        {
            const float s = std::sin (i * 0.3f - phase);
            const float v = juce::jmax (0.08f, ready ? peaks[(size_t) (i * (int) peaks.size() / bars)] : 0.3f + 0.15f * s);
            const float h = v * in.getHeight();
            g.setColour (ready ? (over ? sauce : sausage) : sausage.withAlpha (0.4f + 0.25f * s));
            g.fillRoundedRectangle (in.getX() + i * bw + bw * 0.15f, in.getCentreY() - h / 2, bw * 0.7f, h, 1.5f);
        }

        g.setColour (onCream); g.setFont (sans (12, true));
        if (ready)
        {
            g.drawText ("0:00", foot, juce::Justification::centredLeft);
            g.drawText (juce::String ((int) seconds / 60) + ":" + juce::String ((int) seconds % 60).paddedLeft ('0', 2), foot, juce::Justification::centredRight);
        }

        const juce::String label = ready ? "DRAG INTO FL STUDIO" : "WORKING...";
        const float pw = width (heavy (12), label) + 30;
        auto p = foot.withSizeKeepingCentre (pw, 24).translated (-1, -1);
        if (ready)
        {
            g.setColour (ink); g.fillRoundedRectangle (p.translated (2, 2), 12);
            g.setColour (over ? sauce.brighter (0.12f) : sauce); g.fillRoundedRectangle (p, 12);
        }
        else { g.setColour (bread); g.fillRoundedRectangle (p, 12); }
        g.setColour (ink); g.drawRoundedRectangle (p.reduced (0.75f), 12, 1.5f);
        g.setColour (ready ? juce::Colours::white : ink); g.setFont (heavy (12));
        auto t = p.reduced (14, 0);
        g.drawText (label, t, juce::Justification::centred);
    }
    void mouseEnter (const juce::MouseEvent&) override { setMouseCursor (file.existsAsFile() ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDrag (const juce::MouseEvent&) override
    {
        if (file.existsAsFile() && ! dragging)
        {
            dragging = true;
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                       [this] { dragging = false; });
        }
    }
private:
    bool dragging = false;
};

class SnagEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::ChangeListener, private juce::Timer
{
public:
    explicit SnagEditor (SnagProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        using namespace ui;
        setLookAndFeel (&lnf);
        url.setTextToShowWhenEmpty ("Paste a YouTube link or drop a file", hint);
        url.setFont (sans (14, true));
        url.setIndents (0, 0);
        url.setJustification (juce::Justification::centredLeft);
        for (auto id : { juce::TextEditor::backgroundColourId, juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId })
            url.setColour (id, juce::Colours::transparentBlack);
        url.setColour (juce::TextEditor::textColourId, ink);
        url.setColour (juce::TextEditor::highlightColourId, sauce.withAlpha (0.3f));
        url.setColour (juce::TextEditor::highlightedTextColourId, ink);
        url.setColour (juce::CaretComponent::caretColourId, sauce);
        url.onReturnKey = [this] { proc.fetch (url.getText().trim()); };
        url.onFocusLost = [this] { repaint(); };
        url.onTextChange = [this]
        {

            static const std::regex link (R"((youtube\.com/(watch\?.*v=|shorts/|live/)|youtu\.be/)[\w-]{11})", std::regex::icase);
            const auto t = url.getText().trim();
            if (t != lastAuto && std::regex_search (t.toStdString(), link)) { lastAuto = t; proc.fetch (t); url.setCaretPosition (0); }
            repaint();
        };

        for (auto* b : { &wavBtn, &mp3Btn })
        {
            b->setComponentID ("fmt");
            b->setClickingTogglesState (true);
            b->setRadioGroupId (2);
            b->onClick = [this] { proc.setMp3 (mp3Btn.getToggleState()); };
        }
        (proc.isMp3() ? mp3Btn : wavBtn).setToggleState (true, juce::dontSendNotification);

        folder.onClick = [] { sampleDir().createDirectory(); sampleDir().startAsProcess(); };
        folder.setTitle ("Open sample folder");

        for (auto* c : std::initializer_list<juce::Component*> { &url, &wavBtn, &mp3Btn, &folder, &wave })
            addAndMakeVisible (c);
        proc.addChangeListener (this);
        setSize (480, 436);
        refresh();
    }
    ~SnagEditor() override { proc.removeChangeListener (this); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        using namespace ui;
        auto st = proc.getState();
        const auto& a = st.result;
        const bool has = a.bpm > 0, err = st.status.startsWith ("error");
        const float W = (float) getWidth();
        const auto dot = utf8 (" \xc2\xb7 ");
        g.fillAll (bg);

        juce::Rectangle<float> logo ((float) pad - 3, 14, 40, 38);
        {
            const auto c = logo.getCentre();
            juce::Graphics::ScopedSaveState keep (g);
            g.addTransform (juce::AffineTransform::scale (1.25f, 1.25f, c.x, c.y).rotated (-0.2f, c.x, c.y));
            const juce::Rectangle<float> snag (c.x - 13, c.y - 6.5f, 26, 8.5f);
            juce::Path bun;
            bun.startNewSubPath (c.x - 9.5f, c.y - 1.5f);
            bun.cubicTo (c.x - 10, c.y + 10.5f, c.x + 10, c.y + 10.5f, c.x + 9.5f, c.y - 1.5f);
            bun.closeSubPath();
            juce::Path edge; edge.addRoundedRectangle (snag, 4.25f); edge.addPath (bun);
            g.setColour (juce::Colours::white);
            g.strokePath (edge, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.fillPath (edge);
            const juce::PathStrokeType outline (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour (sausage); g.fillRoundedRectangle (snag, 4.25f);
            g.setColour (ink); g.drawRoundedRectangle (snag, 4.25f, 1.5f);
            g.setColour (bread); g.fillPath (bun);
            g.setColour (ink); g.strokePath (bun, outline);
            juce::Path sauceLine;
            sauceLine.startNewSubPath (c.x + 0.5f, c.y - 4);
            for (int i = 1; i <= 5; ++i) sauceLine.lineTo (c.x + 0.5f + i * 2.0f, c.y - (i % 2 ? 5.4f : 3.8f));
            sauceLine.startNewSubPath (c.x + 6.5f, c.y - 2.5f); sauceLine.lineTo (c.x + 6.5f, c.y + 2.5f);
            g.setColour (sauce);
            g.strokePath (sauceLine, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.fillEllipse (c.x + 5.3f, c.y + 2, 2.4f, 2.6f);
            for (float ex : { -7.5f, -3.5f })
            {
                g.setColour (juce::Colours::white); g.fillEllipse (c.x + ex - 1.9f, c.y - 6, 3.8f, 3.8f);
                g.setColour (ink); g.drawEllipse (c.x + ex - 1.9f, c.y - 6, 3.8f, 3.8f, 0.8f);
                g.fillEllipse (c.x + ex - 0.1f, c.y - 4.6f, 1.6f, 1.6f);
            }
        }

        {
            const juce::Rectangle<float> name (logo.getRight() + 10, 13, 200, 36);
            juce::Graphics::ScopedSaveState keep (g);
            g.addTransform (juce::AffineTransform::rotation (-0.05f, name.getX(), name.getCentreY()));
            g.setFont (juce::Font (juce::FontOptions().withName ("Segoe UI").withStyle ("Black").withPointHeight (25)));
            g.setColour (sauce); g.drawText ("SNAG", name.translated (3, 3), juce::Justification::centredLeft);
            g.setColour (juce::Colours::white); g.drawText ("SNAG", name, juce::Justification::centredLeft);
        }

        const juce::String word = err ? "Error" : st.busy ? (st.status.startsWith ("analys") ? "Analysing" : "Downloading") : has ? "Ready" : "Idle";
        const auto fill = err ? sauce : st.busy ? orange : has ? green : idle;
        const float pw = width (heavy (11.5f), word.toUpperCase()) + 22;
        juce::Rectangle<float> status ((float) folder.getX() - 14 - pw, 23, pw, 22);
        sticker (g, status, 11, fill, 1.5f, 2);
        g.setColour (err ? juce::Colours::white : ink); g.setFont (heavy (11.5f));
        g.drawText (word.toUpperCase(), status, juce::Justification::centred);
        sticker (g, folder.getBounds().toFloat(), 7, bread, 1.5f, 2);

        auto in = inputBox.toFloat();
        sticker (g, in, 12, cream);
        if (url.hasKeyboardFocus (true)) { g.setColour (sauce); g.drawRoundedRectangle (in.reduced (1), 12, 2); }
        sticker (g, fmtBox.toFloat(), 12, bread);
        const juce::Point<float> ic (in.getX() + 24, in.getCentreY());
        if (st.busy)
        {
            juce::Path arc; arc.addCentredArc (ic.x, ic.y, 7, 7, wave.phase, 0, juce::MathConstants<float>::pi * 1.4f, true);
            g.setColour (sauce);
            g.strokePath (arc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {

            static const juce::Path body = juce::Drawable::parseSVGPath (
                "M27.9727 3.12324C27.6435 1.89323 26.6768 0.926623 25.4468 0.597366C23.2197 0 14.285 0 14.285 0C14.285 0 5.35042 0 "
                "3.12323 0.597366C1.89323 0.926623 0.926623 1.89323 0.597366 3.12324C0 5.35042 0 10 0 10C0 10 0 14.6496 0.597366 "
                "16.8768C0.926623 18.1068 1.89323 19.0734 3.12323 19.4026C5.35042 20 14.285 20 14.285 20C14.285 20 23.2197 20 25.4468 "
                "19.4026C26.6768 19.0734 27.6435 18.1068 27.9727 16.8768C28.5701 14.6496 28.5701 10 28.5701 10C28.5701 10 28.5677 "
                "5.35042 27.9727 3.12324Z");
            static const juce::Path play = juce::Drawable::parseSVGPath ("M11.4253 14.2854L18.8477 10.0004L11.4253 5.71533V14.2854Z");
            const auto box = juce::Rectangle<float> (24, 17).withCentre ({ std::round (ic.x), std::round (ic.y) });
            const auto fit = juce::AffineTransform::scale (box.getWidth() / 28.57f, box.getHeight() / 20.0f).translated (box.getX(), box.getY());
            g.setColour (juce::Colour (0xffff0000)); g.fillPath (body, fit);
            g.setColour (juce::Colours::white);      g.fillPath (play, fit);
        }
        if (has && ! st.busy && ! err && url.getText().isNotEmpty())
        {
            const juce::Point<float> ck (in.getRight() - 24, in.getCentreY());
            g.setColour (sauce); g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre (ck));
            g.setColour (ink); g.drawEllipse (juce::Rectangle<float> (18, 18).withCentre (ck).reduced (0.6f), 1.3f);
            juce::Path tick; tick.startNewSubPath (ck.x - 3.8f, ck.y + 0.2f); tick.lineTo (ck.x - 1.2f, ck.y + 2.8f); tick.lineTo (ck.x + 3.8f, ck.y - 2.6f);
            g.setColour (juce::Colours::white);
            g.strokePath (tick, juce::PathStrokeType (2, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        juce::Rectangle<float> t ((float) pad, 132, 40, 40);
        sticker (g, t, 10, mustard, 1.5f, 2);
        {
            const auto c = t.getCentre();
            g.setColour (ink);
            g.fillEllipse (c.x - 6, c.y + 2, 6.5f, 5);
            g.fillRect (c.x - 0.2f, c.y - 7, 1.8f, 11.5f);
            juce::Path flag; flag.startNewSubPath (c.x + 1, c.y - 7); flag.quadraticTo (c.x + 6, c.y - 5, c.x + 5, c.y - 1);
            g.strokePath (flag, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const int tx = (int) t.getRight() + 14, tw = (int) W - pad - tx;
        g.setColour (st.title.isEmpty() ? muted : text); g.setFont (sans (14, false, true));
        g.drawText (st.title.isEmpty() ? juce::String ("No track yet") : st.title, tx, 132, tw, 20, juce::Justification::centredLeft, true);
        juce::String meta;
        if (err)          meta = st.status.fromFirstOccurrenceOf ("error: ", false, false);
        else if (st.busy) meta = st.status.startsWith ("analys") ? "Detecting tempo and key..." : "Grabbing the audio as " + juce::String (proc.isMp3() ? "mp3" : "wav") + "...";
        else if (st.seconds > 0)
            meta = juce::String ((int) st.seconds / 60) + ":" + juce::String ((int) st.seconds % 60).paddedLeft ('0', 2) + dot + st.file.getFileExtension().substring (1).toLowerCase()
                 + (st.rate > 0 ? dot + juce::String (st.rate / 1000.0, 1) + " kHz" : "")
                 + (st.status.contains ("basic") ? dot + "basic: " + st.status.fromFirstOccurrenceOf (" - ", false, false).dropLastCharacters (1) : "");
        else              meta = "Tempo and key show up after the download";
        g.setColour (err ? juce::Colour (0xffff7a6e) : muted); g.setFont (sans (12.5f, true));
        g.drawText (meta, tx, 153, tw, 17, juce::Justification::centredLeft, true);

        juce::Rectangle<float> cards ((float) pad, 196, W - 2 * pad - 3, 104);
        auto left = cards.removeFromLeft ((cards.getWidth() - 16) / 2);
        cards.removeFromLeft (16);
        auto card = [&] (juce::Rectangle<float> r, juce::Colour fill, juce::Colour big, juce::Colour soft, const char* label,
                         const juce::String& value, const juce::String& unit, const juce::String& note)
        {
            sticker (g, r, 14, fill);
            r.reduce (16, 13);
            g.setColour (soft); g.setFont (heavy (10.5f).withExtraKerningFactor (0.1f));
            g.drawText (label, r.removeFromTop (14), juce::Justification::centredLeft);
            const bool bpm = unit == "bpm";
            const auto bf = heavy (44).withExtraKerningFactor (-0.02f), uf = heavy (bpm ? 13.0f : 23.0f);
            const float base = r.getY() + 3 + bf.getAscent();
            g.setColour (has ? big : soft); g.setFont (bf);
            g.drawSingleLineText (value, (int) r.getX(), (int) base);
            if (has)
            {
                g.setColour (bpm ? soft : big); g.setFont (uf);
                g.drawSingleLineText (bpm ? juce::String ("BPM") : unit, (int) (r.getX() + width (bf, value) + (bpm ? 6 : 0)), (int) base);
            }
            g.setColour (soft); g.setFont (sans (12, true));
            g.drawText (note, r.withTop (r.getBottom() - 16), juce::Justification::centredLeft, true);
        };

        const auto none = juce::String::charToString (0x2014);
        card (left, sauce, juce::Colours::white, onSauce, "TEMPO", has ? juce::String (juce::roundToInt (a.bpm)) : none, "bpm",
              has ? juce::String (a.bpm, 2) + " exact" : "");

        juce::String aka;
        if (has && a.key[1] == '#')
        {
            const juce::String sharp[] = { "C#", "D#", "F#", "G#", "A#" }, flat[] = { "Db", "Eb", "Gb", "Ab", "Bb" };
            for (int i = 0; i < 5; ++i)
                if (a.key.startsWith (sharp[i])) aka = dot + "aka " + flat[i] + a.key.substring (2);
        }
        const auto tonic = a.key.upToFirstOccurrenceOf (" ", false, false);
        card (cards, mustard, ink, onMustard, "KEY", has ? tonic : none, has ? a.key.substring (tonic.length()) : "",
              has ? "rel " + a.relative + aka : "");
        if (has)
        {
            const float cw = width (heavy (11.5f), a.camelot) + 18;
            badge (g, { cards.getRight() - 14 - cw, cards.getY() + 11, cw, 20 }, juce::Colours::white, ink, a.camelot);
        }

        sticker (g, wave.getBounds().toFloat(), 14, cream);
    }

    void resized() override
    {
        const int W = getWidth();
        folder.setBounds (W - ui::pad - 27, 22, 24, 24);
        fmtBox = { W - ui::pad - 3 - 104, 66, 104, 44 };
        inputBox = { ui::pad, 66, fmtBox.getX() - 16 - ui::pad, 44 };
        auto seg = fmtBox.reduced (5);
        wavBtn.setBounds (seg.removeFromLeft (seg.getWidth() / 2).withTrimmedRight (2));
        mp3Btn.setBounds (seg.withTrimmedLeft (2));
        url.setBounds (inputBox.reduced (0, 6).withTrimmedLeft (44).withTrimmedRight (40));
        wave.setBounds (ui::pad, 318, W - 2 * ui::pad - 3, 96);
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        const juce::File f (files[0]);
        const auto st = proc.getState();
        return files.size() == 1 && ! st.busy && f.hasFileExtension ("wav;mp3;flac;ogg;aif;aiff") && f != st.file;
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { setDropping (true); }
    void fileDragExit (const juce::StringArray&) override { setDropping (false); }
    void filesDropped (const juce::StringArray& files, int, int) override { setDropping (false); url.clear(); proc.analyse (juce::File (files[0])); }
    void setDropping (bool on) { dropping = on; repaint(); }

    void paintOverChildren (juce::Graphics& g) override
    {
        using namespace ui;
        if (! dropping) return;
        g.fillAll (bg.withAlpha (0.95f));
        auto r = getLocalBounds().toFloat().reduced (18);
        g.setColour (sauce.withAlpha (0.12f)); g.fillRoundedRectangle (r, 18);
        juce::Path edge, dashed; edge.addRoundedRectangle (r, 18);
        const float dash[] = { 12, 8 };
        juce::PathStrokeType (3).createDashedStroke (dashed, edge, dash, 2);
        g.setColour (sauce); g.fillPath (dashed);

        const auto c = r.getCentre().translated (0, -44);
        auto tile = juce::Rectangle<float> (78, 78).withCentre (c);
        sticker (g, tile, 18, sauce);
        juce::Path arrow;
        arrow.startNewSubPath (c.x, c.y - 20); arrow.lineTo (c.x, c.y + 6);
        arrow.startNewSubPath (c.x - 11, c.y - 5); arrow.lineTo (c.x, c.y + 7); arrow.lineTo (c.x + 11, c.y - 5);
        arrow.startNewSubPath (c.x - 20, c.y + 8); arrow.lineTo (c.x - 20, c.y + 18); arrow.lineTo (c.x + 20, c.y + 18); arrow.lineTo (c.x + 20, c.y + 8);
        g.setColour (juce::Colours::white);
        g.strokePath (arrow, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        auto words = juce::Rectangle<float> (r.getX(), tile.getBottom() + 18, r.getWidth(), 40);
        g.setFont (heavy (34));
        g.setColour (sauce); g.drawText ("DROP IT IN", words.translated (3, 3), juce::Justification::centred);
        g.setColour (juce::Colours::white); g.drawText ("DROP IT IN", words, juce::Justification::centred);
        g.setColour (cream.withAlpha (0.75f)); g.setFont (heavy (13));
        g.drawText ("GET THE BPM + KEY", words.translated (0, 40).withHeight (20), juce::Justification::centred);
    }

    void timerCallback() override
    {
        wave.phase += 0.18f;
        wave.repaint();
        repaint (inputBox.withWidth (48));
    }
    void refresh()
    {
        auto st = proc.getState();
        wave.file = st.file;
        wave.peaks = st.peaks;
        wave.seconds = st.seconds;
        wave.busy = st.busy;
        wave.repaint();
        url.setEnabled (! st.busy);
        wavBtn.setEnabled (! st.busy); mp3Btn.setEnabled (! st.busy);
        if (st.busy) startTimerHz (30); else stopTimer();
        if (wasBusy && ! st.busy && st.file.existsAsFile()) { url.setText ({}, false); lastAuto = {}; }
        wasBusy = st.busy;
        repaint();
    }

    ui::LookAndFeel lnf;
    SnagProcessor& proc;
    juce::Rectangle<int> inputBox, fmtBox;
    juce::TextEditor url;
    bool wasBusy = false, dropping = false;
    juce::String lastAuto;
    juce::TextButton folder, wavBtn { "WAV" }, mp3Btn { "MP3" };
    WaveStrip wave;
};

juce::AudioProcessorEditor* SnagProcessor::createEditor() { return new SnagEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SnagProcessor(); }
