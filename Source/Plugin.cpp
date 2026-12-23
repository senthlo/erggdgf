#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
using namespace juce;

static String ru(const char* s) { return String::fromUTF8(s); }

struct Def { const char* id; const char* name; float lo, hi, step, def; };
static const Def defs[] = {
    {"mix", "Аниме-голос", 0, 100, 1, 100}, {"shift", "Высота", -12, 24, 1, 5},
    {"formant", "Формант", -4, 7, 0.1f, 4}, {"speed", "Скорость тюна", 0, 200, 1, 0},
    {"robot", "Вокалоид", 0, 100, 1, 35},   {"air", "Воздух", 0, 100, 1, 30},
    {"sparkle", "Блеск", 0, 100, 1, 30},    {"dbl", "Дабл", 0, 100, 1, 20},
    {"glitch", "Глитч", 0, 100, 1, 0},      {"gain", "Громкость", -18, 12, 0.1f, 0}};
constexpr int numDefs = 10;

// values in the same order as defs
struct Preset { const char* name; float v[numDefs]; };
static const Preset presets[] = {
    {"Цифровая певица", {100, 5, 4,   0,  50, 30, 35, 20, 0,  0}},
    {"Мягкое аниме",    {90,  4, 3,   60, 0,  55, 20, 30, 0,  0}},
    {"Сломанная кукла", {100, 7, 5,   0,  85, 25, 50, 15, 45, -1}},
    {"Из мужского",     {100, 12, 4.5f, 0, 35, 35, 35, 20, 0, 0}}};

class AnimeVox : public AudioProcessor {
public:
    AudioProcessorValueTreeState state;
    std::atomic<float> shownNote { -1 };

    AnimeVox()
        : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo())
                                          .withOutput("Out", AudioChannelSet::stereo())),
          state(*this, nullptr, "p", layout()) {}

    static AudioProcessorValueTreeState::ParameterLayout layout() {
        AudioProcessorValueTreeState::ParameterLayout l;
        for (auto& d : defs)
            l.add(std::make_unique<AudioParameterFloat>(ParameterID{d.id, 1}, ru(d.name),
                  NormalisableRange<float>(d.lo, d.hi, d.step), d.def));
        l.add(std::make_unique<AudioParameterChoice>(ParameterID{"key", 1}, "Key",
              StringArray{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}, 0));
        l.add(std::make_unique<AudioParameterChoice>(ParameterID{"scale", 1}, "Scale",
              StringArray{ru("Все ноты"), ru("Мажор"), ru("Минор")}, 0));
        return l;
    }
    float get(const char* id) { return state.getRawParameterValue(id)->load(); }

    void prepareToPlay(double sr, int) override { engine.prepare(sr); setLatencySamples(engine.getLatency()); }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        auto o = b.getMainOutputChannelSet();
        return o == b.getMainInputChannelSet() && (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo());
    }
    void processBlock(AudioBuffer<float>& buf, MidiBuffer&) override {
        ScopedNoDenormals nd;
        Params p;
        p.mix = get("mix") / 100; p.shift = get("shift"); p.formant = get("formant"); p.speed = get("speed");
        p.robot = get("robot") / 100; p.air = get("air") / 100; p.sparkle = get("sparkle") / 100;
        p.dbl = get("dbl") / 100; p.glitch = get("glitch") / 100; p.gain = get("gain");
        p.key = int(get("key")); p.scale = int(get("scale"));
        const int ch = buf.getNumChannels();
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            float x = 0;
            for (int c = 0; c < ch; ++c) x += buf.getSample(c, i);
            float y = engine.process(x / float(jmax(1, ch)), p);
            for (int c = 0; c < ch; ++c) buf.setSample(c, i, y);
        }
        shownNote = engine.note;
    }

    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "AnimeVox"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    void getStateInformation(MemoryBlock& m) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, m);
    }
    void setStateInformation(const void* data, int n) override {
        if (auto xml = getXmlFromBinary(data, n)) state.replaceState(ValueTree::fromXml(*xml));
    }
private:
    Engine engine;
};

const Colour night(0xff1d1640), panel(0xff2b2259), mint(0xff5ee6d8), pink(0xffff7eb6), ink(0xfff4f0ff);

struct Look : LookAndFeel_V4 {
    Look() {
        setColour(Slider::textBoxTextColourId, ink);
        setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour(ComboBox::backgroundColourId, panel);
        setColour(ComboBox::textColourId, ink);
        setColour(ComboBox::outlineColourId, mint.withAlpha(0.4f));
        setColour(PopupMenu::backgroundColourId, panel);
        setColour(PopupMenu::highlightedBackgroundColourId, pink);
    }
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos,
                          float a0, float a1, Slider& s) override {
        auto b = Rectangle<int>(x, y, w, h).toFloat().reduced(6);
        float r = jmin(b.getWidth(), b.getHeight()) / 2, a = a0 + pos * (a1 - a0);
        auto c = b.getCentre();
        auto col = s.getName() == "mix" ? pink : mint;
        Path back, val;
        back.addCentredArc(c.x, c.y, r, r, 0, a0, a1, true);
        val.addCentredArc(c.x, c.y, r, r, 0, a0, a, true);
        PathStrokeType st(r * 0.16f, PathStrokeType::curved, PathStrokeType::rounded);
        g.setColour(panel); g.strokePath(back, st);
        g.setColour(col);   g.strokePath(val, st);
        g.fillEllipse(Rectangle<float>(r * 0.24f, r * 0.24f).withCentre(c.getPointOnCircumference(r * 0.6f, a)));
    }
};

class Editor : public AudioProcessorEditor, private Timer {
public:
    Editor(AnimeVox& proc) : AudioProcessorEditor(proc), p(proc) {
        setLookAndFeel(&look);
        for (int i = 0; i < numDefs; ++i) {
            auto& s = knob[i];
            s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(Slider::TextBoxBelow, false, 70, 18);
            s.setName(defs[i].id);
            addAndMakeVisible(s);
            att[i] = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.state, defs[i].id, s);
            label[i].setText(ru(defs[i].name), dontSendNotification);
            label[i].setJustificationType(Justification::centred);
            label[i].setColour(Label::textColourId, ink);
            addAndMakeVisible(label[i]);
        }
        setup(key, "key", keyAtt); setup(scale, "scale", scaleAtt);
        for (int i = 0; i < 4; ++i) preset.addItem(ru(presets[i].name), i + 1);
        preset.setTextWhenNothingSelected(ru("Пресет"));
        preset.onChange = [this] {
            int n = preset.getSelectedId() - 1;
            if (n < 0) return;
            for (int i = 0; i < numDefs; ++i) knob[i].setValue(presets[n].v[i], sendNotificationSync);
        };
        addAndMakeVisible(preset);
        setSize(720, 440);
        startTimerHz(30);
    }
    ~Editor() override { setLookAndFeel(nullptr); }

    void paint(Graphics& g) override {
        g.fillAll(night);
        g.setColour(pink); g.setFont(Font(FontOptions(32.0f, Font::bold)));
        g.drawText("AnimeVox", 24, 16, 200, 40, Justification::centredLeft);
        // live note + equaliser-style "hair ribbons"
        float nt = p.shownNote.load();
        static const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        String text = "--";
        if (nt >= 0) { int m = roundToInt(nt); text = String(names[m % 12]) + String(m / 12 - 1); }
        g.setColour(ink); g.setFont(Font(FontOptions(40.0f, Font::bold)));
        g.drawText(text, 260, 72, 100, 50, Justification::centred);
        for (int i = 0; i < 24; ++i) {
            float h = nt >= 0 ? 8 + 34 * std::abs(std::sin(phase + i * 0.55f)) : 4.0f;
            g.setColour(mint.interpolatedWith(pink, i / 23.0f));
            g.fillRoundedRectangle(380 + i * 13.0f, 97 - h / 2, 7, h, 3.5f);
        }
    }
    void resized() override {
        preset.setBounds(230, 22, 190, 30); key.setBounds(440, 22, 90, 30); scale.setBounds(545, 22, 150, 30);
        place(0, {20, 70, 220, 190});
        for (int i = 1; i < numDefs; ++i) {
            int k = i - 1;
            if (k < 4) place(i, {260 + k * 110, 140, 110, 125});
            else       place(i, {85 + (k - 4) * 110, 290, 110, 125});
        }
    }
private:
    void place(int i, Rectangle<int> r) { label[i].setBounds(r.removeFromBottom(20)); knob[i].setBounds(r); }
    using CA = AudioProcessorValueTreeState::ComboBoxAttachment;
    void setup(ComboBox& b, const char* id, std::unique_ptr<CA>& a) {
        b.addItemList(static_cast<AudioParameterChoice*>(p.state.getParameter(id))->choices, 1);
        addAndMakeVisible(b);
        a = std::make_unique<CA>(p.state, id, b);
    }
    void timerCallback() override { phase += 0.2f; repaint(250, 65, 460, 65); }

    AnimeVox& p; Look look; float phase = 0;
    Slider knob[numDefs]; Label label[numDefs];
    ComboBox key, scale, preset;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att[numDefs];
    std::unique_ptr<CA> keyAtt, scaleAtt;
};

AudioProcessorEditor* AnimeVox::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AnimeVox(); }
