#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>

struct Analysis
{
    double bpm = 0;
    juce::String key, camelot, relative;
};

namespace analysis
{
static const char* const notes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const double majorProf[] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
static const double minorProf[] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

template <typename Fn>
static void stft (const std::vector<float>& y, int order, int hop, Fn&& fn)
{
    const int n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> win (n), buf (2 * n);
    for (int i = 0; i < n; ++i)
        win[i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / (n - 1));
    for (size_t start = 0, t = 0; start + n <= y.size(); start += hop, ++t)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < n; ++i)
            buf[i] = y[start + i] * win[i];
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        fn (t, buf.data());
    }
}

static double tempo (const std::vector<float>& y, double sr)
{
    const int hop = 128, bins = 187;
    std::vector<float> prev (bins, 0.0f), onset;
    bool first = true;
    stft (y, 10, hop, [&] (size_t, const float* mag)
    {
        float flux = 0;
        for (int f = 0; f < bins; ++f)
        {
            const float s = std::log1p (100.0f * mag[f]);
            if (! first) flux += std::max (s - prev[f], 0.0f);
            prev[f] = s;
        }
        if (! first) onset.push_back (flux);
        first = false;
    });
    const int N = (int) onset.size();
    if (N < 64) return 0;

    std::vector<double> o (N);
    for (int i = 0; i < N; ++i)
    {
        double sum = 0;
        for (int j = std::max (0, i - 16); j <= std::min (N - 1, i + 15); ++j) sum += onset[j];
        o[i] = std::max (onset[i] - sum / 32.0, 0.0);
    }

    const double fps = sr / hop;
    const int lo = (int) (fps * 60 / 200), hi = (int) (fps * 60 / 60);
    const int maxLag = std::min (N - 1, hi + 1);
    std::vector<double> acf (maxLag + 1, 0.0);
    for (int l = lo - 1; l <= maxLag; ++l)
        for (int t = 0; t + l < N; ++t) acf[l] += o[t] * o[t + l];

    int best = lo;
    for (int l = lo; l <= std::min (hi, maxLag - 1); ++l)
        if (acf[l] > acf[best]) best = l;
    double lag = best;
    const double a = acf[best - 1], b = acf[best], c = acf[best + 1], d = a - 2 * b + c;
    if (d != 0) lag += 0.5 * (a - c) / d;
    double bpm = 60 * fps / lag;
    while (bpm < 80) bpm *= 2;
    while (bpm >= 160) bpm /= 2;
    return bpm;
}

static std::pair<int, bool> key (const std::vector<float>& y, double sr)
{
    const int order = 13, n = 1 << order;
    double chroma[12] = {};
    std::vector<int> pc (n / 2 + 1, -1);
    for (int k = 1; k <= n / 2; ++k)
    {
        const double f = k * sr / n;
        if (f > 60 && f < 1000)
            pc[k] = (((int) std::lround (12 * std::log2 (f / 440)) + 9) % 12 + 12) % 12;
    }
    stft (y, order, n / 2, [&] (size_t, const float* mag)
    {
        double fr[12] = {}, total = 0;
        for (int k = 0; k <= n / 2; ++k)
            if (pc[k] >= 0) { fr[pc[k]] += mag[k]; total += mag[k]; }
        for (int i = 0; i < 12; ++i) chroma[i] += fr[i] / (total + 1e-9);
    });

    auto corr = [] (const double* x, const double* prof, int shift)
    {
        double mx = 0, mp = 0;
        for (int i = 0; i < 12; ++i) { mx += x[i] / 12; mp += prof[i] / 12; }
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double dx = x[i] - mx, dp = prof[((i - shift) % 12 + 12) % 12] - mp;
            sxy += dx * dp; sxx += dx * dx; syy += dp * dp;
        }
        return sxy / std::sqrt (sxx * syy + 1e-12);
    };
    double best = -2; int tonic = 0; bool minor = false;
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < 2; ++m)
        {
            const double r = corr (chroma, m ? minorProf : majorProf, t);
            if (r > best) { best = r; tonic = t; }
        }

    minor = chroma[(tonic + 3) % 12] > chroma[(tonic + 4) % 12];
    return { tonic, minor };
}

static juce::String camelot (int tonic, bool minor)
{
    const int majorPc = minor ? (tonic + 3) % 12 : tonic;
    int num = (8 + 7 * majorPc) % 12;
    if (num == 0) num = 12;
    return juce::String (num) + (minor ? "A" : "B");
}

static bool loadMono (const juce::File& file, std::vector<float>& y, double& sr)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
    if (r == nullptr) return false;
    const int len = (int) r->lengthInSamples, ch = (int) r->numChannels;
    juce::AudioBuffer<float> buf (ch, len);
    r->read (&buf, 0, len, 0, true, true);
    const int step = r->sampleRate > 30000 ? 2 : 1;
    sr = r->sampleRate / step;
    y.assign (len / step, 0.0f);
    for (int c = 0; c < ch; ++c)
        for (int i = 0; i < (int) y.size(); ++i)
            for (int s = 0; s < step; ++s) y[i] += buf.getSample (c, i * step + s) / float (ch * step);
    return true;
}

static Analysis makeResult (double bpm, int t, bool minor)
{
    Analysis a;
    a.bpm = bpm;
    a.key = juce::String (notes[t]) + (minor ? " minor" : " major");
    a.camelot = camelot (t, minor);
    a.relative = minor ? juce::String (notes[(t + 3) % 12]) + " major" : juce::String (notes[(t + 9) % 12]) + " minor";
    return a;
}

static Analysis analyseBuffer (const std::vector<float>& y, double sr)
{
    auto [t, minor] = key (y, sr);
    return makeResult (tempo (y, sr), t, minor);
}

static juce::File engineScript()
{
    auto dll = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    auto inBundle = dll.getParentDirectory().getSiblingFile ("Resources/engine/analyze.js");
    if (inBundle.existsAsFile()) return inBundle;
    for (auto d = dll.getParentDirectory(); ! d.isRoot(); d = d.getParentDirectory())
        if (d.getChildFile ("engine/analyze.js").existsAsFile()) return d.getChildFile ("engine/analyze.js");
    return inBundle;
}

static juce::File findTool (const juce::String& exe)
{
    auto dll = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    auto bundled = dll.getParentDirectory().getSiblingFile ("Resources/bin").getChildFile (exe);
    if (bundled.existsAsFile()) return bundled;

    for (auto dir : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("PATH", {}), ";", "\""))
        if (juce::File::isAbsolutePath (dir.trim()) && juce::File (dir.trim()).getChildFile (exe).existsAsFile())
            return juce::File (dir.trim()).getChildFile (exe);
    const juce::File nodeDefault ("C:\\Program Files\\nodejs\\node.exe");
    return exe == "node.exe" && nodeDefault.existsAsFile() ? nodeDefault : juce::File();
}

static juce::String analyseWithEngine (const juce::File& wav, Analysis& out, juce::ChildProcess& proc)
{
    if (! engineScript().existsAsFile()) return "engine not installed";
    const auto node = findTool ("node.exe");
    if (! node.existsAsFile()) return "node.exe not found";
    if (! proc.start (juce::StringArray { node.getFullPathName(), engineScript().getFullPathName(), wav.getFullPathName() }))
        return "couldn't start node";
    auto text = juce::String::fromUTF8 (proc.readAllProcessOutput().toRawUTF8());
    auto json = juce::JSON::parse (text.fromFirstOccurrenceOf ("{", true, false));
    if (proc.getExitCode() != 0 || ! json.hasProperty ("bpm"))
        return "engine failed (exit " + juce::String (proc.getExitCode()) + "): " + text.trim().getLastCharacters (300);
    out = makeResult ((double) json["bpm"], (int) json["tonic"], (bool) json["minor"]);
    return {};
}

static bool analyseFile (const juce::File& f, Analysis& out)
{
    std::vector<float> y; double sr = 0;
    if (! loadMono (f, y, sr)) return false;
    out = analyseBuffer (y, sr);
    return true;
}

}
