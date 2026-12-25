#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "Presets.h"
#include "dsp/ShimmerEngine.h"
#include "dsp/FreezeEngine.h"
#include <array>
#include "NineHandsPresets.h"
#include "NineHandsSize.h"

class FreezeShimmerProcessor : public juce::AudioProcessor,
                               private juce::Timer
{
public:
    FreezeShimmerProcessor();
    ~FreezeShimmerProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Freeze Shimmer"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; }

    int getNumPrograms() override { return fsp::kNumPresets; }
    int getCurrentProgram() override { return presetIndex.load(); }
    void setCurrentProgram (int i) override;
    const juce::String getProgramName (int i) override { return i >= 0 && i < fsp::kNumPresets ? juce::String (fsp::kPresets[i].name) : juce::String(); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- commandes envoyées par l'interface (thread UI -> thread audio) ----
    // cmdHoldOn / cmdHoldOff : footswitch enfoncé / relâché ; cmdRelease : arrêt du freeze (double-clic)
    enum Command { cmdNone = 0, cmdCapture, cmdRelease, cmdHoldOn, cmdHoldOff, cmdToggleAuto, cmdToggleEngage };
    void postCommand (Command c)
    {
        const auto scope = fifo.write (1);
        if (scope.blockSize1 > 0) fifoData[(size_t) scope.startIndex1] = (int) c;
        else if (scope.blockSize2 > 0) fifoData[(size_t) scope.startIndex2] = (int) c;
    }

    // ---- états lisibles par l'interface ----
    std::atomic<bool> frozenState { false };
    std::atomic<bool> autoArmedState { true };
    std::atomic<int>  lastMidiCc { -1 }, lastMidiValue { 0 };
    std::atomic<int>  lastMidiStamp { 0 };
    std::atomic<float> outputLevel { 0.0f };

    // page (A = primaire / B = secondaire "bleue") : purement visuel, conservé avec l'état
    std::atomic<int> uiPage { 0 };
    NineHandsSize::OwnSize ownSize;          // taille choisie pour cette fenêtre, enregistrée avec le projet
    std::atomic<bool> midiFsMomentary { false };   // ENGAGE par CC : false = latching (127 on / 0 off), true = bascule a chaque appui
    int prevEngageCC = 0;
    std::atomic<int> presetIndex { 0 };           // dernier preset d'usine (programme vu par l'hôte)
    std::atomic<int> currentPreset { 0 };         // 0.. usine, puis userIndex / editedIndex de NineHandsPresets.h
    std::atomic<int> presetCounter { 0 };         // +1 à chaque preset chargé : la fenêtre affiche son nom tout de suite
    void writePreset (juce::XmlElement&) const;   // presets du dossier choisi (NineHandsPresets.h)
    void readPreset (const juce::XmlElement&);
    NineHandsPresets::Library presets { JucePlugin_Name, [this] (juce::XmlElement& x) { writePreset (x); }, [this] (const juce::XmlElement& x) { readPreset (x); },
                                        [this] { currentPreset = NineHandsPresets::userIndex; ++presetCounter; }, [] (NineHandsPresets::Library& l) { l.importSlots (l.appData().getChildFile ("Freeze Shimmer").getChildFile ("UserPresets.xml")); } };
    void applyPreset (int index);

    // ---- MIDI Learn (v1.2) : toutes les commandes ; v1.3.1 : aucun CC assigné par défaut ----
    // 0..12 = potards (fsp::kKnobs), puis scène, mode freeze, footswitch, engage, relâche du freeze
    enum LearnType { learnContinuous, learnToggle, learnSelector, learnFootswitch, learnTrigger };
    struct LearnDef { const char* id; const char* name; int legacyCC; int type; };   // legacyCC : ancien CC d'usine
    static constexpr int kLearnScene = fsp::kNumKnobs, kLearnFMode = fsp::kNumKnobs + 1, kLearnFreeze = fsp::kNumKnobs + 2,
                         kLearnEngage = fsp::kNumKnobs + 3, kLearnRelease = fsp::kNumKnobs + 4;
    static constexpr int kNumLearn = fsp::kNumKnobs + 5;
    static LearnDef learnDef (int i);
    std::atomic<int> ccMap[kNumLearn];          // numéro de CC de chaque commande, -1 = non assigné
    std::atomic<int> learnTarget { -1 };        // commande en attente d'un CC (-1 = pas de learn)
    std::atomic<int> lastLearned { -1 };        // dernière commande apprise (lue et remise à -1 par la fenêtre)
    void resetMidiMap();                        // efface toutes les assignations

    juce::AudioProcessorValueTreeState apvts;

private:
    void handleMidi (juce::MidiBuffer& midi);
    void setNormalised (const char* id, float v01);
    void applyCommand (int cmd);

    // Anti-gel v2 (NINE HANDS | DSP) : valeurs demandées par le thread audio (MIDI, commandes du footswitch),
    // transmises à l'hôte par le timer du processeur (60 Hz, thread message)
    void timerCallback() override;
    static constexpr int kQScene = fsp::kNumKnobs, kQFMode = fsp::kNumKnobs + 1, kQEngage = fsp::kNumKnobs + 2;
    static constexpr int kNumQueued = fsp::kNumKnobs + 3;
    static const char* queuedId (int i);
    void queueNormalised (int index, float v01);
    float engageNow() const;           // valeur en file si elle existe, sinon la valeur courante
    std::atomic<float> pendingValue[kNumQueued];
    std::atomic<bool>  pendingSet[kNumQueued];
    std::atomic<int>   pendingPreset { -1 };

    fs::ShimmerEngine shimmer;
    fs::FreezeEngine  freeze;

    std::atomic<bool> releaseRequested { false };
    juce::AbstractFifo fifo { 32 };
    std::array<int, 32> fifoData {};
    std::atomic<float>* pDry, *pEffect, *pBlend, *pRvb, *pTime, *pDelay, *pSpeed, *pLayer, *pVoice, *pDepth, *pTone, *pRate, *pGliss;
    std::atomic<float>* pScene, *pFMode, *pFreeze, *pEngage, *pMidiChan;

    std::vector<float> wetL, wetR, shL, shR, frL, frR;
    float bypassMix = 1.0f;
    float sDry = 0.8f, sFx = 0.7f, sdB = 1.0f, swB = 0.0f;   // niveaux lissés (DRY, EFFECT, BLEND)
    bool levelsInit = false;
    bool lastFreezeParam = false;
    bool sustainDown = false;
    double sampleRateHz = 48000.0;
    int blockSize = 512;
};
