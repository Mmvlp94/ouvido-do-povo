#pragma once
#include <JuceHeader.h>

// =============================================================================
//  Modelos dos aparelhos.
//  As curvas sao modeladas a partir do comportamento tipico de cada categoria
//  de aparelho (nao sao medicoes de um modelo especifico). Ajustar de ouvido.
// =============================================================================

enum class FilterType { highPass, lowPass, peak, lowShelf, highShelf };

struct EqBand
{
    FilterType type;
    float freq, q, gainDb;
};

struct DeviceModel
{
    const char* name;          // nome curto (botao) - UTF-8
    const char* description;   // linha descritiva - UTF-8
    float width;               // 0 = mono, 1 = estereo original
    std::vector<EqBand> eq;
    bool lowComp;              // compressao de graves (DSP de caixinha/paredao)
    float lowXover, lowThreshDb, lowRatio, lowAttackMs, lowReleaseMs;
    float drive;               // saturacao do alto-falante (0 = nenhuma)
    bool limiter;              // limitador final do aparelho
};

inline const std::vector<DeviceModel>& getDevices()
{
    using F = FilterType;
    static const std::vector<DeviceModel> devices =
    {
        { "ORIGINAL", "Sinal original, sem simula\xc3\xa7\xc3\xa3o. Use para comparar.",
          1.0f, {}, false, 0, 0, 1, 1, 1, 0.0f, false },

        { "CELULAR", "Alto-falante de celular Android: mono, sem graves, m\xc3\xa9" "dios duros.",
          0.0f,
          { { F::highPass, 380.0f, 0.541f, 0 }, { F::highPass, 380.0f, 1.307f, 0 },
            { F::peak, 950.0f, 1.0f, 2.0f }, { F::peak, 2800.0f, 1.4f, 6.0f },
            { F::peak, 5500.0f, 2.0f, -3.0f },
            { F::lowPass, 9000.0f, 0.541f, 0 }, { F::lowPass, 9000.0f, 1.307f, 0 } },
          false, 0, 0, 1, 1, 1, 0.6f, true },

        { "CAIXINHA", "Caixinha Bluetooth de churrasco: grave inflado que o DSP segura no volume alto.",
          0.35f,
          { { F::highPass, 60.0f, 0.541f, 0 }, { F::highPass, 60.0f, 1.307f, 0 },
            { F::peak, 95.0f, 1.2f, 6.0f }, { F::peak, 400.0f, 1.0f, -3.0f },
            { F::peak, 2500.0f, 1.0f, 2.0f }, { F::peak, 8000.0f, 1.0f, -2.0f },
            { F::lowPass, 15000.0f, 0.707f, 0 } },
          true, 150.0f, -26.0f, 5.0f, 10.0f, 150.0f, 0.3f, true },

        { "PARED\xc3\x83O", "Pared\xc3\xa3o automotivo: sub enorme, corneta na cara, mono e limitado.",
          0.0f,
          { { F::highPass, 28.0f, 0.707f, 0 },
            { F::peak, 50.0f, 1.0f, 9.0f }, { F::peak, 120.0f, 1.0f, 3.0f },
            { F::peak, 450.0f, 0.8f, -5.0f }, { F::peak, 3000.0f, 1.0f, 6.0f },
            { F::peak, 10000.0f, 0.8f, 4.0f },
            { F::lowPass, 16000.0f, 0.707f, 0 } },
          true, 120.0f, -22.0f, 3.0f, 20.0f, 200.0f, 0.45f, true },

        { "FONE", "Fone que vem com o celular: pouco grave, agudo \xc3\xa1spero, est\xc3\xa9reo.",
          1.0f,
          { { F::highPass, 90.0f, 0.707f, 0 },
            { F::peak, 250.0f, 0.8f, 2.0f }, { F::peak, 4000.0f, 2.0f, 5.0f },
            { F::peak, 7500.0f, 3.0f, -4.0f },
            { F::lowPass, 12000.0f, 0.707f, 0 } },
          false, 0, 0, 1, 1, 1, 0.1f, false },
    };
    return devices;
}

inline juce::dsp::IIR::Coefficients<float>::Ptr makeCoefficients (const EqBand& b, double sr)
{
    using C = juce::dsp::IIR::Coefficients<float>;
    const float f = (float) juce::jlimit (10.0, sr * 0.45, (double) b.freq);
    switch (b.type)
    {
        case FilterType::highPass:  return C::makeHighPass (sr, f, b.q);
        case FilterType::lowPass:   return C::makeLowPass (sr, f, b.q);
        case FilterType::peak:      return C::makePeakFilter (sr, f, b.q, juce::Decibels::decibelsToGain (b.gainDb));
        case FilterType::lowShelf:  return C::makeLowShelf (sr, f, b.q, juce::Decibels::decibelsToGain (b.gainDb));
        case FilterType::highShelf: return C::makeHighShelf (sr, f, b.q, juce::Decibels::decibelsToGain (b.gainDb));
    }
    return C::makeAllPass (sr, f);
}
