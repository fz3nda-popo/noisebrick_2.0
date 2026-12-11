#include <SDL/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <algorithm>
#include <vector>
#include <thread>
#include <atomic>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const int SCREEN_W = 640;
const int SCREEN_H = 480;
const int SAMPLE_RATE = 44100;
const int BUFFER_SIZE = 2048;
const int MAX_DELAY_SAMPLES = SAMPLE_RATE;
const int NUM_PRESETS = 15;

// Карта кнопок RG35XX (GarlicOS)
enum RGJoyButton {
    JOY_A        = 0,
    JOY_B        = 1,
    JOY_X        = 2,
    JOY_Y        = 3,
    JOY_L1       = 5,
    JOY_R1       = 6,
    JOY_SELECT   = 7,
    JOY_START    = 8,
    JOY_MENU     = 9,
    JOY_VOL_UP   = 10,
    JOY_VOL_DOWN = 11
};

// Встроенный шрифт 5x7 (ASCII 32..95)
static const uint8_t FONT5X7[][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},
    {0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},{0x00,0x1C,0x22,0x41,0x00},
    {0x00,0x41,0x22,0x1C,0x00},{0x14,0x08,0x3E,0x08,0x14},{0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},
    {0x20,0x10,0x08,0x04,0x02},{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},
    {0x00,0x56,0x36,0x00,0x00},{0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3E},
    {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},
    {0x40,0x40,0x40,0x40,0x40}
};

// --- Компактный 1D-шум Перлина (3 октавы фрактального шума) ---
static const uint8_t PERLIN_PERM[512] = {
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,142,8,99,37,240,21,10,23,
    190,6,148,247,120,234,75,0,26,197,62,94,252,219,203,117,35,11,32,57,177,33,88,237,149,56,87,174,
    20,125,136,171,168,68,175,74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,60,211,133,
    230,220,105,92,41,55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,132,187,208,89,18,
    169,200,196,135,130,116,188,159,86,164,100,109,198,173,186,3,64,52,217,226,250,124,123,5,202,38,
    147,118,126,255,82,85,212,207,206,59,227,47,16,58,17,182,189,28,42,223,183,170,213,119,248,152,2,
    44,154,163,70,221,153,101,155,167,43,172,9,129,22,39,253,19,98,108,110,79,113,224,232,178,185,
    112,104,218,246,97,228,251,34,242,193,238,210,144,12,191,179,162,241,81,51,145,235,249,14,239,
    107,49,192,214,31,181,199,106,157,184,84,204,176,115,121,50,45,127,4,150,254,138,236,205,93,222,
    114,67,29,24,72,243,141,128,195,78,66,215,61,156,180,
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,142,8,99,37,240,21,10,23,
    190,6,148,247,120,234,75,0,26,197,62,94,252,219,203,117,35,11,32,57,177,33,88,237,149,56,87,174,
    20,125,136,171,168,68,175,74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,60,211,133,
    230,220,105,92,41,55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,132,187,208,89,18,
    169,200,196,135,130,116,188,159,86,164,100,109,198,173,186,3,64,52,217,226,250,124,123,5,202,38,
    147,118,126,255,82,85,212,207,206,59,227,47,16,58,17,182,189,28,42,223,183,170,213,119,248,152,2,
    44,154,163,70,221,153,101,155,167,43,172,9,129,22,39,253,19,98,108,110,79,113,224,232,178,185,
    112,104,218,246,97,228,251,34,242,193,238,210,144,12,191,179,162,241,81,51,145,235,249,14,239,
    107,49,192,214,31,181,199,106,157,184,84,204,176,115,121,50,45,127,4,150,254,138,236,205,93,222,
    114,67,29,24,72,243,141,128,195,78,66,215,61,156,180
};

inline float fadeCurve(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
inline float grad1D(int hash, float x) { return ((hash & 1) == 0) ? x : -x; }

float perlin1D(float x) {
    int xi = (int)std::floor(x) & 255;
    float xf = x - std::floor(x);
    float u = fadeCurve(xf);
    float g0 = grad1D(PERLIN_PERM[xi], xf);
    float g1 = grad1D(PERLIN_PERM[xi + 1], xf - 1.0f);
    return (g0 + u * (g1 - g0)) * 2.0f; // Диапазон примерно -1.0 .. +1.0
}

// Фрактальный шум Перлина с настройкой Scale (детализация/октавы) и Contrast (амплитуда/кривая)
float evalPerlinMod(double pos, float scale, float contrast) {
    float n = perlin1D((float)pos);
    // При увеличении Scale добавляем 2-ю и 3-ю высокочастотные октавы (рябь)
    if (scale > 0.05f) {
        float oct2Amt = std::min(1.0f, scale * 1.5f) * 0.45f;
        n += perlin1D((float)(pos * (2.0 + scale * 4.0))) * oct2Amt;
    }
    if (scale > 0.45f) {
        float oct3Amt = ((scale - 0.45f) / 0.55f) * 0.25f;
        n += perlin1D((float)(pos * (5.0 + scale * 9.0))) * oct3Amt;
    }
    n = std::clamp(n, -1.0f, 1.0f);

    // Contrast: при низком контрасте — мягкое покачивание, при высоком — вытягивание пиков (S-кривая)
    float drive = 0.25f + contrast * 3.2f;
    float shaped = std::tanh(n * drive);
    float amp = 0.12f + contrast * 0.88f;
    return std::clamp(shaped * amp, -1.0f, 1.0f);
}

enum WaveType { WAVE_SIN = 0, WAVE_SAW, WAVE_SQR, WAVE_WHT, WAVE_PNK, WAVE_MTL, WAVE_COUNT };
const char* WAVE_NAMES[] = { "SIN", "SAW", "SQR", "WHT", "PNK", "MTL" };

enum DistType { DIST_DRV = 0, DIST_BIT, DIST_FLD, DIST_RNG, DIST_COUNT };
const char* DIST_NAMES[] = { "DRV", "BIT", "FLD", "RNG" };

struct ReverbParams {
    float size;
    float damp;
    float mod;
    float mix;
};

struct ChannelPresetData {
    float wave;
    float freq;
    float distType;
    float distAmt;
    float cutoff;
    float vol;
    float res;
    float lfoRate;
    float lfoDepth;
    float delayTime;
    float delayFb;
    float delayMix;
    bool active;

    // Параметры модулятора Перлина на частоту
    bool perlinEnabled;
    float perlinSpeed;
    float perlinScale;
    float perlinContrast;
};

struct PresetSlot {
    bool used;
    ChannelPresetData ch[3];
    ReverbParams rev;
};

struct StereoReverb {
    float size = 0.65f;
    float damp = 0.45f;
    float mod  = 0.25f;
    float mix  = 0.0f;

    static constexpr int NUM_COMBS = 4;
    static constexpr int NUM_ALLPASS = 2;

    std::vector<float> combBufL[NUM_COMBS];
    std::vector<float> combBufR[NUM_COMBS];
    int combIdxL[NUM_COMBS] = {0};
    int combIdxR[NUM_COMBS] = {0};
    float combFilterL[NUM_COMBS] = {0.0f};
    float combFilterR[NUM_COMBS] = {0.0f};

    std::vector<float> apBufL[NUM_ALLPASS];
    std::vector<float> apBufR[NUM_ALLPASS];
    int apIdxL[NUM_ALLPASS] = {0};
    int apIdxR[NUM_ALLPASS] = {0};

    double modPhase = 0.0;

    void init() {
        const int combLens[NUM_COMBS] = { 1557, 1617, 1491, 1422 };
        const int apLens[NUM_ALLPASS] = { 225, 556 };
        const int stereoSpread = 23;

        for (int i = 0; i < NUM_COMBS; i++) {
            combBufL[i].assign(combLens[i] + 32, 0.0f);
            combBufR[i].assign(combLens[i] + stereoSpread + 32, 0.0f);
        }
        for (int i = 0; i < NUM_ALLPASS; i++) {
            apBufL[i].assign(apLens[i], 0.0f);
            apBufR[i].assign(apLens[i] + stereoSpread, 0.0f);
        }
    }

    void process(float inL, float inR, float& outL, float& outR) {
        if (mix <= 0.001f) {
            outL = inL;
            outR = inR;
            return;
        }

        modPhase += 0.65 / SAMPLE_RATE;
        if (modPhase >= 1.0) modPhase -= 1.0;
        float modOffset = std::sin(modPhase * 2.0 * M_PI) * (mod * 14.0f);

        float inputMono = (inL + inR) * 0.25f;
        float feedback = 0.72f + size * 0.255f;
        float damp1 = damp * 0.65f;
        float damp2 = 1.0f - damp1;

        float accL = 0.0f;
        float accR = 0.0f;

        for (int i = 0; i < NUM_COMBS; i++) {
            int lenL = (int)combBufL[i].size() - 32;
            int lenR = (int)combBufR[i].size() - 32;

            int shift = (i % 2 == 0) ? (int)modOffset : -(int)modOffset;
            int rIdxL = (combIdxL[i] + shift + (int)combBufL[i].size()) % (int)combBufL[i].size();
            int rIdxR = (combIdxR[i] - shift + (int)combBufR[i].size()) % (int)combBufR[i].size();

            float yL = combBufL[i][rIdxL];
            float yR = combBufR[i][rIdxR];

            combFilterL[i] = yL * damp2 + combFilterL[i] * damp1;
            combFilterR[i] = yR * damp2 + combFilterR[i] * damp1;

            combBufL[i][combIdxL[i]] = std::tanh(inputMono + combFilterL[i] * feedback);
            combBufR[i][combIdxR[i]] = std::tanh(inputMono + combFilterR[i] * feedback);

            if (++combIdxL[i] >= lenL) combIdxL[i] = 0;
            if (++combIdxR[i] >= lenR) combIdxR[i] = 0;

            accL += yL;
            accR += yR;
        }

        for (int i = 0; i < NUM_ALLPASS; i++) {
            float bufOutL = apBufL[i][apIdxL[i]];
            float bufOutR = apBufR[i][apIdxR[i]];

            float newOutL = -accL + bufOutL;
            float newOutR = -accR + bufOutR;

            apBufL[i][apIdxL[i]] = accL + bufOutL * 0.5f;
            apBufR[i][apIdxR[i]] = accR + bufOutR * 0.5f;

            accL = newOutL;
            accR = newOutR;

            if (++apIdxL[i] >= (int)apBufL[i].size()) apIdxL[i] = 0;
            if (++apIdxR[i] >= (int)apBufR[i].size()) apIdxR[i] = 0;
        }

        float wet = mix * 0.65f;
        float dry = 1.0f - mix * 0.35f;
        outL = inL * dry + accL * wet;
        outR = inR * dry + accR * wet;
    }
};
struct SynthChannel {
    float wave;
    float freq;
    float distType;
    float distAmt;
    float cutoff;
    float vol;

    float res;
    float lfoRate;
    float lfoDepth;
    float delayTime;
    float delayFb;
    float delayMix;

    bool active;
    float gateEnv; // Плавная анти-щелчок огибающая при Mute/Unmute (15 мс)
    float trigEnv;
    int page;

    // Настройки модулятора Перлина на частоту
    bool perlinEnabled;
    float perlinSpeed;
    float perlinScale;
    float perlinContrast;
    double perlinPos;
    float currentEffFreq; // Текущая модулированная позиция частоты (0.0 .. 1.0) для UI

    double phase;
    double metalPhases[6];
    float pinkB0, pinkB1, pinkB2;
    float svfLow, svfBand;
    float holdSample;
    int holdCounter;
    double lfoPhase;
    float lastOut;

    std::vector<float> delayBuf;
    int delayWriteIdx;

    void init(int idx) {
        wave = (idx == 0) ? 0.6f : (idx == 1 ? 0.8f : 0.2f);
        freq = (idx == 0) ? 0.25f : (idx == 1 ? 0.45f : 0.15f);
        distType = (float)idx / (float)DIST_COUNT;
        distAmt = 0.35f;
        cutoff = 0.75f;
        vol = 0.65f;

        res = 0.25f;
        lfoRate = 0.30f;
        lfoDepth = 0.20f;
        delayTime = 0.35f;
        delayFb = 0.40f;
        delayMix = 0.0f;

        active = (idx == 0);
        gateEnv = active ? 1.0f : 0.0f;
        trigEnv = 0.0f;
        page = 0;

        perlinEnabled = false;
        perlinSpeed = 0.35f;
        perlinScale = 0.30f;
        perlinContrast = 0.55f;
        perlinPos = idx * 37.3; // Разные начальные фазы для 3 каналов
        currentEffFreq = freq;

        phase = 0.0;
        for (int i = 0; i < 6; i++) metalPhases[i] = 0.0;
        pinkB0 = pinkB1 = pinkB2 = 0.0f;
        svfLow = svfBand = 0.0f;
        holdSample = 0.0f;
        holdCounter = 0;
        lfoPhase = 0.0;
        lastOut = 0.0f;

        delayBuf.assign(MAX_DELAY_SAMPLES, 0.0f);
        delayWriteIdx = 0;
    }

    ChannelPresetData toPreset() const {
        return { wave, freq, distType, distAmt, cutoff, vol,
                 res, lfoRate, lfoDepth, delayTime, delayFb, delayMix, active,
                 perlinEnabled, perlinSpeed, perlinScale, perlinContrast };
    }

    void fromPreset(const ChannelPresetData& d) {
        wave = d.wave; freq = d.freq; distType = d.distType; distAmt = d.distAmt;
        cutoff = d.cutoff; vol = d.vol; res = d.res; lfoRate = d.lfoRate;
        lfoDepth = d.lfoDepth; delayTime = d.delayTime; delayFb = d.delayFb;
        delayMix = d.delayMix; active = d.active;
        perlinEnabled = d.perlinEnabled;
        perlinSpeed = d.perlinSpeed;
        perlinScale = d.perlinScale;
        perlinContrast = d.perlinContrast;
        currentEffFreq = freq;
    }

    int getWaveIndex() const {
        int w = (int)(wave * WAVE_COUNT);
        return std::min(w, WAVE_COUNT - 1);
    }

    int getDistIndex() const {
        int d = (int)(distType * DIST_COUNT);
        return std::min(d, DIST_COUNT - 1);
    }

    float getFreqHzFromNorm(float normVal) const {
        return 25.0f * std::pow(160.0f, std::clamp(normVal, 0.0f, 1.0f));
    }

    float getFreqHz() const {
        return getFreqHzFromNorm(perlinEnabled ? currentEffFreq : freq);
    }

    float getLfoHz() const {
        return 0.1f * std::pow(250.0f, lfoRate);
    }

    int getDelayMs() const {
        return 20 + (int)(delayTime * 880.0f);
    }

    float getPerlinRateHz() const {
        return 0.08f * std::pow(180.0f, perlinSpeed); // От медленного дрейфа 0.08 до ~14.4 единиц/сек
    }
};

SynthChannel channels[3];
StereoReverb masterReverb;
PresetSlot presets[NUM_PRESETS];
int currentPresetIdx = 0;

float scopeBuffer[SCREEN_W];
int scopeWriteIdx = 0;

std::atomic<float> masterVolume{0.75f};
float startupFadeGain = 0.0f;
const float MASTER_VOLUME_STEP = 0.05f;
std::atomic<bool> audioLockFlag{false};

inline void lockDSP() {
    while (audioLockFlag.exchange(true, std::memory_order_acquire)) {}
}
inline void unlockDSP() {
    audioLockFlag.store(false, std::memory_order_release);
}

void saveConfig() {
    FILE* f = std::fopen("config.dat", "wb");
    if (f) {
        float mv = masterVolume.load();
        std::fwrite(&mv, sizeof(float), 1, f);
        std::fclose(f);
    }
}

void loadConfig() {
    FILE* f = std::fopen("config.dat", "rb");
    if (f) {
        float mv = 0.75f;
        if (std::fread(&mv, sizeof(float), 1, f) == 1) {
            masterVolume.store(std::clamp(mv, 0.0f, 1.0f));
        }
        std::fclose(f);
    }
}

void savePresetsToFile() {
    FILE* f = std::fopen("presets.dat", "wb");
    if (f) {
        std::fwrite(presets, sizeof(PresetSlot), NUM_PRESETS, f);
        std::fclose(f);
    }
}

void loadPresetsFromFile() {
    std::memset(presets, 0, sizeof(presets));
    FILE* f = std::fopen("presets.dat", "rb");
    if (f) {
        std::fread(presets, sizeof(PresetSlot), NUM_PRESETS, f);
        std::fclose(f);
    }
}

float processChannel(SynthChannel& ch, float prevChOut) {
    // 1. Плавное нарастание/затухание за 18 мс (убирает щелчки при включении/выключении баса)
    const float gateStep = 1.0f / (SAMPLE_RATE * 0.018f);
    if (ch.active && ch.gateEnv < 1.0f) {
        ch.gateEnv = std::min(1.0f, ch.gateEnv + gateStep);
    } else if (!ch.active && ch.gateEnv > 0.0f) {
        ch.gateEnv = std::max(0.0f, ch.gateEnv - gateStep);
    }

    float env = std::max(ch.gateEnv, ch.trigEnv);
    if (ch.trigEnv > 0.0001f) {
        ch.trigEnv *= 0.9994f;
    } else {
        ch.trigEnv = 0.0f;
    }

    // 2. Движение по 1D-ландшафту Перлина (работает всегда, чтобы график в окне был живым)
    double pStep = (double)ch.getPerlinRateHz() / (double)SAMPLE_RATE;
    ch.perlinPos += pStep;
    float pMod = evalPerlinMod(ch.perlinPos, ch.perlinScale, ch.perlinContrast);
    float effFreqNorm = ch.perlinEnabled ? std::clamp(ch.freq + pMod * 0.5f, 0.0f, 1.0f) : ch.freq;
    ch.currentEffFreq = effFreqNorm;

    // 3. Обычный LFO генератор
    float lfoHz = ch.getLfoHz();
    ch.lfoPhase += lfoHz / SAMPLE_RATE;
    if (ch.lfoPhase >= 1.0) ch.lfoPhase -= 1.0;
    float lfoVal = std::sin(ch.lfoPhase * 2.0 * M_PI);

    float drySig = 0.0f;
    if (env > 0.0001f && ch.vol > 0.001f) {
        float pitchMod = 1.0f + lfoVal * ch.lfoDepth * 0.25f;
        float hz = ch.getFreqHzFromNorm(effFreqNorm) * pitchMod;
        double inc = hz / SAMPLE_RATE;
        ch.phase += inc;
        if (ch.phase >= 1.0) ch.phase -= 1.0;

        float osc = 0.0f;
        int wIdx = ch.getWaveIndex();
        float white = ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f;

        switch (wIdx) {
            case WAVE_SIN:
                osc = std::sin(ch.phase * 2.0 * M_PI);
                break;
            case WAVE_SAW:
                osc = (float)(ch.phase * 2.0 - 1.0);
                break;
            case WAVE_SQR:
                osc = (ch.phase < 0.5) ? 1.0f : -1.0f;
                break;
            case WAVE_WHT:
                osc = white;
                break;
            case WAVE_PNK:
                ch.pinkB0 = 0.99765f * ch.pinkB0 + white * 0.0990460f;
                ch.pinkB1 = 0.96300f * ch.pinkB1 + white * 0.2965164f;
                ch.pinkB2 = 0.57000f * ch.pinkB2 + white * 1.0526913f;
                osc = (ch.pinkB0 + ch.pinkB1 + ch.pinkB2 + white * 0.1848f) * 0.25f;
                break;
            case WAVE_MTL: {
                const double ratios[6] = {1.0, 1.483, 1.932, 2.546, 2.630, 3.897};
                float sum = 0.0f;
                for (int i = 0; i < 6; i++) {
                    ch.metalPhases[i] += inc * ratios[i];
                    if (ch.metalPhases[i] >= 1.0) ch.metalPhases[i] -= 1.0;
                    sum += (ch.metalPhases[i] < 0.5) ? 1.0f : -1.0f;
                }
                osc = sum / 6.0f;
                break;
            }
        }

        int dIdx = ch.getDistIndex();
        float amt = ch.distAmt;
        float sig = osc;

        switch (dIdx) {
            case DIST_DRV: {
                float drive = 1.0f + amt * 18.0f;
                sig = std::tanh(sig * drive);
                break;
            }
            case DIST_BIT: {
                int downsample = 1 + (int)(amt * 38.0f);
                if (++ch.holdCounter >= downsample) {
                    ch.holdCounter = 0;
                    float levels = std::pow(2.0f, 1.5f + (1.0f - amt) * 6.5f);
                    ch.holdSample = std::round(sig * levels) / levels;
                }
                sig = ch.holdSample;
                break;
            }
            case DIST_FLD: {
                float gain = 1.0f + amt * 6.0f;
                sig = std::sin(sig * gain * M_PI * 0.5f);
                break;
            }
            case DIST_RNG: {
                float mod = sig * prevChOut * 2.5f;
                sig = sig * (1.0f - amt) + mod * amt;
                break;
            }
        }

        float cutNorm = std::clamp(ch.cutoff + lfoVal * ch.lfoDepth * 0.45f + ch.trigEnv * 0.25f, 0.03f, 0.96f);
        float f = 2.0f * std::sin(M_PI * cutNorm * 0.24f);
        float q = 1.0f - ch.res * 0.92f;

        ch.svfLow += f * ch.svfBand;
        float high = sig - ch.svfLow - q * ch.svfBand;
        ch.svfBand += f * high;
        ch.svfLow = std::tanh(ch.svfLow);
        ch.svfBand = std::tanh(ch.svfBand);

        drySig = ch.svfLow * ch.vol * env;
    }

    int delaySamples = (ch.getDelayMs() * SAMPLE_RATE) / 1000;
    delaySamples = std::clamp(delaySamples, 1, MAX_DELAY_SAMPLES - 1);
    int readIdx = (ch.delayWriteIdx - delaySamples + MAX_DELAY_SAMPLES) % MAX_DELAY_SAMPLES;
    float delayed = ch.delayBuf[readIdx];

    float fb = ch.delayFb * 0.88f;
    ch.delayBuf[ch.delayWriteIdx] = std::tanh(drySig + delayed * fb);
    ch.delayWriteIdx = (ch.delayWriteIdx + 1) % MAX_DELAY_SAMPLES;

    float outSig = drySig + delayed * ch.delayMix;
    ch.lastOut = outSig;
    return outSig;
}

void renderAudioBuffer(Sint16* out, int frames) {
    float mv = masterVolume.load(std::memory_order_relaxed);
    lockDSP();
    for (int i = 0; i < frames; i++) {
        if (startupFadeGain < 1.0f) {
            startupFadeGain += 1.0f / (SAMPLE_RATE * 1.5f);
            if (startupFadeGain > 1.0f) startupFadeGain = 1.0f;
        }

        float c0 = processChannel(channels[0], channels[2].lastOut);
        float c1 = processChannel(channels[1], c0);
        float c2 = processChannel(channels[2], c1);

        float mixL = (c0 * 0.85f + c1 * 0.65f + c2 * 0.85f) * 0.75f;
        float mixR = (c0 * 0.85f + c1 * 0.85f + c2 * 0.65f) * 0.75f;

        float revL, revR;
        masterReverb.process(mixL, mixR, revL, revR);

        float finalL = std::tanh(revL);
        float finalR = std::tanh(revR);

        out[i * 2]     = (Sint16)(finalL * mv * startupFadeGain * 30000.0f);
        out[i * 2 + 1] = (Sint16)(finalR * mv * startupFadeGain * 30000.0f);

        if (i % 4 == 0) {
            scopeBuffer[scopeWriteIdx] = ((finalL + finalR) * 0.5f) * startupFadeGain;
            scopeWriteIdx = (scopeWriteIdx + 1) % SCREEN_W;
        }
    }
    unlockDSP();
}

// --- Графические примитивы ---

inline void putPixel(SDL_Surface* s, int x, int y, Uint32 col) {
    if (x < 0 || x >= s->w || y < 0 || y >= s->h) return;
    Uint32* pixels = (Uint32*)s->pixels;
    pixels[y * (s->pitch / 4) + x] = col;
}

void drawLine(SDL_Surface* s, int x0, int y0, int x1, int y1, Uint32 col) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;
    while (true) {
        putPixel(s, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void drawRectOutline(SDL_Surface* s, int x, int y, int w, int h, Uint32 col) {
    drawLine(s, x, y, x + w - 1, y, col);
    drawLine(s, x, y + h - 1, x + w - 1, y + h - 1, col);
    drawLine(s, x, y, x, y + h - 1, col);
    drawLine(s, x + w - 1, y, x + w - 1, y + h - 1, col);
}

void drawFillRect(SDL_Surface* s, int x, int y, int w, int h, Uint32 col) {
    SDL_Rect r = {(Sint16)x, (Sint16)y, (Uint16)w, (Uint16)h};
    SDL_FillRect(s, &r, col);
}

void drawCircle(SDL_Surface* s, int cx, int cy, int r, Uint32 col) {
    int x = r, y = 0, err = 0;
    while (x >= y) {
        putPixel(s, cx + x, cy + y, col); putPixel(s, cx + y, cy + x, col);
        putPixel(s, cx - y, cy + x, col); putPixel(s, cx - x, cy + y, col);
        putPixel(s, cx - x, cy - y, col); putPixel(s, cx - y, cy - x, col);
        putPixel(s, cx + y, cy - x, col); putPixel(s, cx + x, cy - y, col);
        y++;
        if (err <= 0) { err += 2 * y + 1; }
        if (err > 0) { x--; err -= 2 * x + 1; }
    }
}

void drawArc(SDL_Surface* s, int cx, int cy, int r, float startDeg, float endDeg, Uint32 col, int thickness = 2) {
    float step = 1.5f;
    for (int t = 0; t < thickness; t++) {
        int rad = r - t;
        int prevX = -1, prevY = -1;
        for (float a = startDeg; a <= endDeg; a += step) {
            float radA = (a - 90.0f) * M_PI / 180.0f;
            int px = cx + (int)(std::cos(radA) * rad);
            int py = cy + (int)(std::sin(radA) * rad);
            if (prevX != -1) drawLine(s, prevX, prevY, px, py, col);
            prevX = px; prevY = py;
        }
    }
}

void drawChar(SDL_Surface* s, int x, int y, char c, Uint32 col, int scale = 1) {
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c < 32 || c > 95) c = '?';
    const uint8_t* glyph = FONT5X7[c - 32];
    for (int colIdx = 0; colIdx < 5; colIdx++) {
        uint8_t line = glyph[colIdx];
        for (int rowIdx = 0; rowIdx < 7; rowIdx++) {
            if (line & (1 << rowIdx)) {
                drawFillRect(s, x + colIdx * scale, y + rowIdx * scale, scale, scale, col);
            }
        }
    }
}

void drawTextLeft(SDL_Surface* s, int x, int y, const char* str, Uint32 col, int scale = 1) {
    int len = std::strlen(str);
    for (int i = 0; i < len; i++) {
        drawChar(s, x + i * 6 * scale, y, str[i], col, scale);
    }
}

void drawTextCentered(SDL_Surface* s, int cx, int y, const char* str, Uint32 col, int scale = 1) {
    int len = std::strlen(str);
    int totalW = len * (6 * scale) - scale;
    int startX = cx - totalW / 2;
    for (int i = 0; i < len; i++) {
        drawChar(s, startX + i * 6 * scale, y, str[i], col, scale);
    }
}

void drawKnob(SDL_Surface* s, int cx, int cy, float val, const char* label, const char* valText,
              Uint32 accentCol, Uint32 bgArcCol, Uint32 textCol, bool selected, bool channelActive) {
    Uint32 activeCol = channelActive ? accentCol : 0xFF555966;
    Uint32 lblCol = selected ? 0xFFFFFFFF : (channelActive ? 0xFF9EA4B3 : 0xFF555966);

    if (selected) {
        drawRectOutline(s, cx - 44, cy - 36, 88, 78, activeCol);
        drawFillRect(s, cx - 44, cy - 36, 88, 12, activeCol);
        lblCol = 0xFF111215;
    }

    drawTextCentered(s, cx, cy - 33, label, lblCol, 1);
    drawArc(s, cx, cy, 21, -135.0f, 135.0f, bgArcCol, 2);

    float endAngle = -135.0f + val * 270.0f;
    if (val > 0.01f) {
        drawArc(s, cx, cy, 21, -135.0f, endAngle, activeCol, 3);
    }

    drawCircle(s, cx, cy, 15, selected ? 0xFF282C37 : 0xFF1A1C23);
    drawCircle(s, cx, cy, 14, 0xFF2E323E);

    float radA = (endAngle - 90.0f) * M_PI / 180.0f;
    int x0 = cx + (int)(std::cos(radA) * 5);
    int y0 = cy + (int)(std::sin(radA) * 5);
    int x1 = cx + (int)(std::cos(radA) * 14);
    int y1 = cy + (int)(std::sin(radA) * 14);
    drawLine(s, x0, y0, x1, y1, selected ? 0xFFFFFFFF : activeCol);

    drawTextCentered(s, cx, cy + 26, valText, selected ? 0xFFFFFFFF : textCol, 1);
}

void drawTopButton(SDL_Surface* s, int x, int y, int w, int h, const char* title, Uint32 ledColor, bool focused, int flashFrames, bool activeState = false) {
    Uint32 fillCol = 0xFF1A1D24;
    Uint32 borderCol = focused ? 0xFFFFFFFF : (activeState ? ledColor : 0xFF3A3F4D);
    Uint32 txtCol = focused ? 0xFFFFFFFF : 0xFFB8BECA;

    if (flashFrames > 0) {
        fillCol = ledColor;
        borderCol = 0xFFFFFFFF;
        txtCol = 0xFF111215;
    } else if (focused) {
        fillCol = 0xFF282D38;
    }

    drawFillRect(s, x, y + 2, w, h, 0xFF0A0B0D);
    int offsetY = (flashFrames > 0) ? 2 : 0;

    drawFillRect(s, x, y + offsetY, w, h, fillCol);
    drawRectOutline(s, x, y + offsetY, w, h, borderCol);

    Uint32 dotCol = (flashFrames > 0) ? 0xFF111215 : ((focused || activeState) ? ledColor : 0xFF4B5262);
    drawFillRect(s, x + 6, y + offsetY + (h / 2) - 2, 4, 4, dotCol);

    drawTextCentered(s, x + w / 2 + 4, y + offsetY + (h / 2) - 3, title, txtCol, 1);
}
int main(int argc, char* argv[]) {
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    std::srand((unsigned int)std::time(nullptr));

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) {
        return 1;
    }
    SDL_ShowCursor(SDL_DISABLE);
    SDL_JoystickEventState(SDL_ENABLE);

    SDL_Joystick* joy = nullptr;
    if (SDL_NumJoysticks() > 0) {
        joy = SDL_JoystickOpen(0);
    }

    SDL_Surface* screen = SDL_SetVideoMode(SCREEN_W, SCREEN_H, 32, SDL_SWSURFACE);
    if (!screen) {
        SDL_Quit();
        return 1;
    }

    for (int i = 0; i < 3; i++) channels[i].init(i);
    masterReverb.init();
    loadConfig();
    loadPresetsFromFile();

    if (presets[0].used) {
        for (int i = 0; i < 3; i++) channels[i].fromPreset(presets[0].ch[i]);
        masterReverb.size = presets[0].rev.size;
        masterReverb.damp = presets[0].rev.damp;
        masterReverb.mod  = presets[0].rev.mod;
        masterReverb.mix  = presets[0].rev.mix;
    }

    const Uint32 chColors[3] = { 0xFF00E5FF, 0xFFFFB300, 0xFFFF4081 };
    const Uint32 revAccent = 0xFFA855F7;
    const Uint32 bgCol = 0xFF111215;
    const Uint32 gridCol = 0xFF242730;
    const Uint32 bgArcCol = 0xFF2A2E39;
    const Uint32 textCol = 0xFFB8BECA;

    int curCol = 0;
    int curRow = 0;
    int topBtnIdx = 3;

    int rndFlashFrames = 0;
    int dbgFlashFrames = 0;
    int pstFlashFrames = 0;
    int revFlashFrames = 0;

    bool debugMode = false;
    bool reverbMode = false;
    int revKnobIdx = 0;

    // Состояние окна модулятора Перлина (-1 = закрыто, 0..2 = активный канал)
    int perlinChIdx = -1;
    int perlinKnobIdx = 0; // 0: SPEED, 1: SCALE, 2: CONTRAST

    int lastBtnCode = -1;
    std::string lastEventStr = "NONE";
    std::vector<std::string> debugHistory;
    char audioStatusStr[48] = "WAITING...";

    auto pushDebugLog = [&](const std::string& line) {
        debugHistory.push_back(line);
        if (debugHistory.size() > 9) debugHistory.erase(debugHistory.begin());
        printf("%s\n", line.c_str());
    };

    std::atomic<bool> running{true};
    bool audioStarted = false;
    int frameCounter = 0;
    SDL_Event ev;

    auto adjustParam = [&](float delta) {
        if (perlinChIdx >= 0) {
            SynthChannel& ch = channels[perlinChIdx];
            float* target = nullptr;
            switch (perlinKnobIdx) {
                case 0: target = &ch.perlinSpeed; break;
                case 1: target = &ch.perlinScale; break;
                case 2: target = &ch.perlinContrast; break;
            }
            if (target) {
                lockDSP();
                *target = std::clamp(*target + delta, 0.0f, 1.0f);
                unlockDSP();
            }
            return;
        }

        if (reverbMode) {
            float* target = nullptr;
            switch (revKnobIdx) {
                case 0: target = &masterReverb.size; break;
                case 1: target = &masterReverb.damp; break;
                case 2: target = &masterReverb.mod;  break;
                case 3: target = &masterReverb.mix;  break;
            }
            if (target) {
                lockDSP();
                *target = std::clamp(*target + delta, 0.0f, 1.0f);
                unlockDSP();
            }
            return;
        }

        if (curRow < 0 || curRow > 2) return;
        int chIdx = curCol / 2;
        int subCol = curCol % 2;
        int paramIdx = curRow * 2 + subCol;
        SynthChannel& ch = channels[chIdx];

        float* target = nullptr;
        if (ch.page == 0) {
            switch (paramIdx) {
                case 0: target = &ch.wave; break;
                case 1: target = &ch.freq; break;
                case 2: target = &ch.distType; break;
                case 3: target = &ch.distAmt; break;
                case 4: target = &ch.cutoff; break;
                case 5: target = &ch.vol; break;
            }
        } else {
            switch (paramIdx) {
                case 0: target = &ch.res; break;
                case 1: target = &ch.lfoRate; break;
                case 2: target = &ch.lfoDepth; break;
                case 3: target = &ch.delayTime; break;
                case 4: target = &ch.delayFb; break;
                case 5: target = &ch.delayMix; break;
            }
        }

        if (target) {
            lockDSP();
            *target = std::clamp(*target + delta, 0.0f, 1.0f);
            unlockDSP();
        }
    };

    auto randomizeChannel = [&](int idx) {
        lockDSP();
        channels[idx].wave      = (float)rand() / (float)RAND_MAX;
        channels[idx].freq      = (float)rand() / (float)RAND_MAX;
        channels[idx].distType  = (float)rand() / (float)RAND_MAX;
        channels[idx].distAmt   = 0.15f + 0.85f * ((float)rand() / (float)RAND_MAX);
        channels[idx].cutoff    = 0.20f + 0.80f * ((float)rand() / (float)RAND_MAX);
        channels[idx].res       = 0.10f + 0.75f * ((float)rand() / (float)RAND_MAX);
        channels[idx].lfoRate   = (float)rand() / (float)RAND_MAX;
        channels[idx].lfoDepth  = ((float)rand() / (float)RAND_MAX) * 0.8f;
        channels[idx].delayTime = 0.10f + 0.70f * ((float)rand() / (float)RAND_MAX);
        channels[idx].delayFb   = 0.15f + 0.55f * ((float)rand() / (float)RAND_MAX);
        unlockDSP();
    };

    auto triggerRandomAll = [&]() {
        for (int i = 0; i < 3; i++) randomizeChannel(i);
        rndFlashFrames = 10;
    };

    auto loadPresetSlot = [&](int slot) {
        currentPresetIdx = (slot + NUM_PRESETS) % NUM_PRESETS;
        if (presets[currentPresetIdx].used) {
            lockDSP();
            for (int i = 0; i < 3; i++) {
                channels[i].fromPreset(presets[currentPresetIdx].ch[i]);
            }
            masterReverb.size = presets[currentPresetIdx].rev.size;
            masterReverb.damp = presets[currentPresetIdx].rev.damp;
            masterReverb.mod  = presets[currentPresetIdx].rev.mod;
            masterReverb.mix  = presets[currentPresetIdx].rev.mix;
            unlockDSP();
            pushDebugLog("[PRESET] LOADED P" + std::to_string(currentPresetIdx + 1));
        }
    };

    auto savePresetSlot = [&](int slot) {
        lockDSP();
        presets[slot].used = true;
        for (int i = 0; i < 3; i++) {
            presets[slot].ch[i] = channels[i].toPreset();
        }
        presets[slot].rev = { masterReverb.size, masterReverb.damp, masterReverb.mod, masterReverb.mix };
        unlockDSP();
        savePresetsToFile();
        pstFlashFrames = 12;
        pushDebugLog("[PRESET] SAVED TO P" + std::to_string(slot + 1));
    };

    auto moveLeft = [&]() {
        if (perlinChIdx >= 0) {
            perlinKnobIdx = (perlinKnobIdx + 2) % 3;
        } else if (reverbMode) {
            revKnobIdx = (revKnobIdx + 3) % 4;
        } else if (curRow == -1) {
            topBtnIdx = (topBtnIdx + 3) % 4;
        } else {
            curCol = (curCol + 5) % 6;
        }
    };

    auto moveRight = [&]() {
        if (perlinChIdx >= 0) {
            perlinKnobIdx = (perlinKnobIdx + 1) % 3;
        } else if (reverbMode) {
            revKnobIdx = (revKnobIdx + 1) % 4;
        } else if (curRow == -1) {
            topBtnIdx = (topBtnIdx + 1) % 4;
        } else {
            curCol = (curCol + 1) % 6;
        }
    };

    auto moveUp = [&]() {
        if (reverbMode || perlinChIdx >= 0) return;
        if (curRow == 0) {
            curRow = -1;
            topBtnIdx = (curCol <= 1) ? 0 : (curCol == 2 ? 1 : (curCol <= 4 ? 2 : 3));
        } else if (curRow > 0) {
            curRow--;
        } else {
            curRow = 3;
        }
    };

    auto moveDown = [&]() {
        if (reverbMode || perlinChIdx >= 0) return;
        if (curRow < 3) {
            curRow++;
        } else {
            curRow = -1;
            topBtnIdx = (curCol <= 1) ? 0 : (curCol == 2 ? 1 : (curCol <= 4 ? 2 : 3));
        }
    };

    while (running.load()) {
        if (!audioStarted && frameCounter == 3) {
            const char* cmds[] = {
                "aplay -q -t raw -f S16_LE -r 44100 -c 2 -D default",
                "aplay -q -t raw -f S16_LE -r 44100 -c 2 -D plughw:0,0",
                "aplay -q -t raw -f S16_LE -r 44100 -c 2 -D hw:0,0"
            };
            const char* names[] = { "APLAY DEFAULT", "APLAY PLUGHW:0,0", "APLAY HW:0,0" };

            FILE* pipe = nullptr;
            int chosen = -1;
            for (int c = 0; c < 3; c++) {
                pipe = popen(cmds[c], "w");
                if (pipe) {
                    Sint16 testBuf[256] = {0};
                    if (fwrite(testBuf, sizeof(Sint16), 256, pipe) == 256 && fflush(pipe) == 0) {
                        chosen = c;
                        break;
                    }
                    pclose(pipe);
                    pipe = nullptr;
                }
            }

            if (pipe && chosen >= 0) {
                std::snprintf(audioStatusStr, sizeof(audioStatusStr), "OK (%s)", names[chosen]);
                pushDebugLog(std::string("[AUDIO] ") + audioStatusStr);
                std::thread([pipe, &running]() {
                    Sint16 buf[BUFFER_SIZE * 2];
                    while (running.load()) {
                        renderAudioBuffer(buf, BUFFER_SIZE);
                        size_t total = BUFFER_SIZE * 2;
                        if (fwrite(buf, sizeof(Sint16), total, pipe) != total) {
                            break;
                        }
                        fflush(pipe);
                    }
                    pclose(pipe);
                }).detach();
            } else {
                std::snprintf(audioStatusStr, sizeof(audioStatusStr), "FAILED (NO APLAY)");
                pushDebugLog("[AUDIO] FAILED TO OPEN APLAY PIPE");
            }
            audioStarted = true;
        }
        frameCounter++;

        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running.store(false);

            if (ev.type == SDL_JOYHATMOTION) {
                bool selectHeld = (joy && SDL_JoystickGetButton(joy, JOY_SELECT));
                if (!debugMode) {
                    if (selectHeld && !reverbMode && perlinChIdx < 0) {
                        if (ev.jhat.value & SDL_HAT_LEFT)  loadPresetSlot(currentPresetIdx - 1);
                        if (ev.jhat.value & SDL_HAT_RIGHT) loadPresetSlot(currentPresetIdx + 1);
                        if ((ev.jhat.value & SDL_HAT_UP) || (ev.jhat.value & SDL_HAT_DOWN)) {
                            int chIdx = curCol / 2;
                            channels[chIdx].page = 1 - channels[chIdx].page;
                        }
                    } else {
                        if (ev.jhat.value & SDL_HAT_LEFT)  moveLeft();
                        if (ev.jhat.value & SDL_HAT_RIGHT) moveRight();
                        if (ev.jhat.value & SDL_HAT_UP)    moveUp();
                        if (ev.jhat.value & SDL_HAT_DOWN)  moveDown();
                    }
                }
            }

            if (ev.type == SDL_JOYBUTTONDOWN) {
                int code = (int)ev.jbutton.button;
                lastBtnCode = code;
                char buf[64];
                std::snprintf(buf, sizeof(buf), "[BTN DOWN] CODE = %d", code);
                lastEventStr = buf;
                pushDebugLog(buf);

                bool selectHeld = (joy && SDL_JoystickGetButton(joy, JOY_SELECT));

                if (selectHeld && code == JOY_VOL_UP) {
                    reverbMode = false;
                    perlinChIdx = -1;
                    debugMode = !debugMode;
                    dbgFlashFrames = 8;
                    pushDebugLog(debugMode ? "[DEBUG] OPENED VIA SEL+VOL+" : "[DEBUG] CLOSED VIA SEL+VOL+");
                    continue;
                }

                if (debugMode) {
                    if (code == JOY_A) {
                        debugMode = false;
                        pushDebugLog("[DEBUG] CLOSED");
                    } else if (code == JOY_B) {
                        lockDSP();
                        channels[0].active = true;
                        channels[0].wave = 0.05f;
                        channels[0].freq = 0.56f;
                        channels[0].vol = 0.85f;
                        channels[0].cutoff = 0.95f;
                        unlockDSP();
                        pushDebugLog("[DEBUG] TEST TONE 440HZ TRIGGERED");
                    } else if (selectHeld && code == JOY_START) {
                        running.store(false);
                    }
                } else if (perlinChIdx >= 0) {
                    // Управление внутри окна модулятора Перлина
                    float step = selectHeld ? 0.12f : 0.02f;
                    SynthChannel& pch = channels[perlinChIdx];
                    switch (code) {
                        case JOY_L1: adjustParam(-step); break;
                        case JOY_R1: adjustParam(+step); break;
                        case JOY_A:
                        case JOY_X:
                            // Переключение режима STATIC <-> LIVE PERLIN
                            lockDSP();
                            pch.perlinEnabled = !pch.perlinEnabled;
                            unlockDSP();
                            break;
                        case JOY_B:
                            if (selectHeld) {
                                perlinChIdx = -1; // Закрыть окно по Select + B
                            } else {
                                lockDSP();
                                pch.trigEnv = 1.0f; // Тестовый импульс звука прямо из окна
                                unlockDSP();
                            }
                            break;
                        case JOY_Y:
                            if (selectHeld) {
                                savePresetSlot(currentPresetIdx);
                            } else {
                                // Закрыть окно и вернуться к ручкам
                                perlinChIdx = -1;
                            }
                            break;
                        case JOY_VOL_UP: {
                            float mv = std::clamp(masterVolume.load() + MASTER_VOLUME_STEP, 0.0f, 1.0f);
                            masterVolume.store(mv);
                            saveConfig();
                            break;
                        }
                        case JOY_VOL_DOWN: {
                            float mv = std::clamp(masterVolume.load() - MASTER_VOLUME_STEP, 0.0f, 1.0f);
                            masterVolume.store(mv);
                            saveConfig();
                            break;
                        }
                        case JOY_MENU:
                            running.store(false);
                            break;
                        default: break;
                    }
                } else if (reverbMode) {
                    float step = selectHeld ? 0.12f : 0.02f;
                    switch (code) {
                        case JOY_L1: adjustParam(-step); break;
                        case JOY_R1: adjustParam(+step); break;
                        case JOY_A:
                            reverbMode = false;
                            break;
                        case JOY_B: {
                            int chIdx = curCol / 2;
                            lockDSP();
                            channels[chIdx].trigEnv = 1.0f;
                            unlockDSP();
                            break;
                        }
                        case JOY_X: {
                            lockDSP();
                            masterReverb.mix = (masterReverb.mix > 0.01f) ? 0.0f : 0.45f;
                            unlockDSP();
                            break;
                        }
                        case JOY_Y:
                            if (selectHeld) savePresetSlot(currentPresetIdx);
                            else triggerRandomAll();
                            break;
                        case JOY_VOL_UP: {
                            float mv = std::clamp(masterVolume.load() + MASTER_VOLUME_STEP, 0.0f, 1.0f);
                            masterVolume.store(mv);
                            saveConfig();
                            break;
                        }
                        case JOY_VOL_DOWN: {
                            float mv = std::clamp(masterVolume.load() - MASTER_VOLUME_STEP, 0.0f, 1.0f);
                            masterVolume.store(mv);
                            saveConfig();
                            break;
                        }
                        case JOY_MENU:
                            running.store(false);
                            break;
                        default: break;
                    }
                } else {
                    int chIdx = curCol / 2;
                    float step = selectHeld ? 0.12f : 0.02f;

                    // Открытие окна Перлина по Select + B при наведении на крутилку FREQ (ряд 0, правая ручка, стр. 1)
                    if (selectHeld && code == JOY_B) {
                        if (curRow == 0 && (curCol % 2) == 1 && channels[chIdx].page == 0) {
                            perlinChIdx = chIdx;
                            perlinKnobIdx = 0;
                            continue;
                        }
                    }

                    if (selectHeld && code == JOY_Y) {
                        savePresetSlot(currentPresetIdx);
                        continue;
                    }

                    if (selectHeld && code == JOY_A) {
                        channels[chIdx].page = 1 - channels[chIdx].page;
                        continue;
                    }

                    switch (code) {
                        case JOY_L1:
                            if (curRow == -1 && topBtnIdx == 1) {
                                loadPresetSlot(currentPresetIdx - 1);
                            } else {
                                adjustParam(-step);
                            }
                            break;
                        case JOY_R1:
                            if (curRow == -1 && topBtnIdx == 1) {
                                loadPresetSlot(currentPresetIdx + 1);
                            } else {
                                adjustParam(+step);
                            }
                            break;

                        case JOY_A:
                            if (curRow == -1) {
                                if (topBtnIdx == 0) {
                                    debugMode = true;
                                    dbgFlashFrames = 8;
                                } else if (topBtnIdx == 1) {
                                    loadPresetSlot(currentPresetIdx + 1);
                                } else if (topBtnIdx == 2) {
                                    reverbMode = true;
                                    revFlashFrames = 8;
                                } else {
                                    triggerRandomAll();
                                }
                            } else if (curRow == 3) {
                                channels[chIdx].page = 1 - channels[chIdx].page;
                            } else {
                                lockDSP();
                                channels[chIdx].active = !channels[chIdx].active;
                                unlockDSP();
                            }
                            break;
                        case JOY_B:
                            lockDSP();
                            channels[chIdx].trigEnv = 1.0f;
                            unlockDSP();
                            break;
                        case JOY_X:
                            randomizeChannel(chIdx);
                            rndFlashFrames = 6;
                            break;
                        case JOY_Y:
                            triggerRandomAll();
                            break;
                        case JOY_VOL_UP: {
                            float mv = std::clamp(masterVolume.load() + MASTER_VOLUME_STEP, 0.0f, 1.0f);
                            masterVolume.store(mv);
                            saveConfig();
                            break;
                        }
                        case JOY_VOL_DOWN: {
                            float mv = std::clamp(masterVolume.load() - MASTER_VOLUME_STEP, 0.0f, 1.0f);
                            masterVolume.store(mv);
                            saveConfig();
                            break;
                        }
                        case JOY_MENU:
                            running.store(false);
                            break;
                        case JOY_START:
                            if (selectHeld) running.store(false);
                            break;
                        default: break;
                    }
                }
            }
        }

        if (rndFlashFrames > 0) rndFlashFrames--;
        if (dbgFlashFrames > 0) dbgFlashFrames--;
        if (pstFlashFrames > 0) pstFlashFrames--;
        if (revFlashFrames > 0) revFlashFrames--;

        // --- Рендеринг ---
        SDL_LockSurface(screen);
        drawFillRect(screen, 0, 0, SCREEN_W, SCREEN_H, bgCol);

        int scopeH = 112;
        drawRectOutline(screen, 10, 8, SCREEN_W - 20, scopeH, gridCol);
        drawLine(screen, 11, 8 + scopeH / 2, SCREEN_W - 11, 8 + scopeH / 2, 0xFF1A1D24);

        drawTextCentered(screen, 72, 15, "NOISEBRICK // V2", 0xFFFFFFFF, 1);

        {
            float mv = masterVolume.load();
            char volStr[24];
            std::snprintf(volStr, sizeof(volStr), "VOL %d%%", (int)(mv * 100.0f + 0.5f));
            drawTextCentered(screen, 72, 26, volStr, 0xFF9EA4B3, 1);
        }

        int prevX = 12;
        int prevY = 8 + scopeH / 2;
        for (int x = 12; x < SCREEN_W - 12; x++) {
            int idx = (scopeWriteIdx + x) % SCREEN_W;
            float valS = scopeBuffer[idx];
            int y = (8 + scopeH / 2) - (int)(valS * (scopeH * 0.42f));
            y = std::clamp(y, 10, 8 + scopeH - 2);
            drawLine(screen, prevX, prevY, x, y, 0xFFE5E7EB);
            prevX = x; prevY = y;
        }

        bool modalOpen = (debugMode || reverbMode || perlinChIdx >= 0);

        drawTopButton(screen, SCREEN_W - 332, 13, 64, 22, "DEBUG", 0xFFFFB300,
                      (!modalOpen && curRow == -1 && topBtnIdx == 0), dbgFlashFrames, debugMode);

        char presetLabel[24];
        std::snprintf(presetLabel, sizeof(presetLabel), "< P%02d%s >",
                      currentPresetIdx + 1, presets[currentPresetIdx].used ? "*" : "");
        drawTopButton(screen, SCREEN_W - 262, 13, 82, 22, presetLabel, 0xFF10B981,
                      (!modalOpen && curRow == -1 && topBtnIdx == 1), pstFlashFrames);

        drawTopButton(screen, SCREEN_W - 174, 13, 56, 22, "RVRB", revAccent,
                      (!modalOpen && curRow == -1 && topBtnIdx == 2), revFlashFrames,
                      (reverbMode || masterReverb.mix > 0.01f));

        drawTopButton(screen, SCREEN_W - 112, 13, 96, 22, "RANDOM [Y]", 0xFF00E5FF,
                      (!modalOpen && curRow == -1 && topBtnIdx == 3), rndFlashFrames);

        if (debugMode) {
            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, 0xFF161920);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, 0xFFFFB300);
            drawFillRect(screen, boxX, boxY, boxW, 18, 0xFFFFB300);
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, "HARDWARE & AUDIO DEBUG MONITOR", 0xFF111215, 1);

            char infoLine1[96];
            std::snprintf(infoLine1, sizeof(infoLine1), "JOYSTICK: %s | BTNS: %d | HATS: %d",
                          joy ? SDL_JoystickName(0) : "NONE",
                          joy ? SDL_JoystickNumButtons(joy) : 0,
                          joy ? SDL_JoystickNumHats(joy) : 0);
            drawTextLeft(screen, boxX + 12, boxY + 26, infoLine1, 0xFFE5E7EB, 1);

            char infoLine2[96];
            std::snprintf(infoLine2, sizeof(infoLine2), "AUDIO STATUS: %s", audioStatusStr);
            drawTextLeft(screen, boxX + 12, boxY + 38, infoLine2, 0xFF00E5FF, 1);

            char infoLine3[96];
            std::snprintf(infoLine3, sizeof(infoLine3), "LAST BUTTON CODE: %d   (%s)", lastBtnCode, lastEventStr.c_str());
            drawTextLeft(screen, boxX + 12, boxY + 54, infoLine3, 0xFFFF4081, 1);

            drawTextLeft(screen, boxX + 12, boxY + 72, "SHORTCUTS: SEL+B (ON FREQ):PERLIN | SEL+Y:SAVE PST | SEL+VOL+:DEBUG", 0xFF9EA4B3, 1);
            drawLine(screen, boxX + 10, boxY + 84, boxX + boxW - 10, boxY + 84, 0xFF2A2E39);

            int logY = boxY + 92;
            for (size_t i = 0; i < debugHistory.size(); i++) {
                drawTextLeft(screen, boxX + 14, logY + (int)i * 13, debugHistory[i].c_str(), 0xFFB8BECA, 1);
            }

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 16,
                             "[B]: TEST 440HZ TONE   |   [A / SEL+VOL+]: CLOSE DEBUG   |   [MENU]: EXIT",
                             0xFFFFB300, 1);
        } else if (perlinChIdx >= 0) {
            // Окно модулятора Перлина на частоту выбранного канала
            SynthChannel& pch = channels[perlinChIdx];
            Uint32 pAccent = chColors[perlinChIdx];

            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, 0xFF161920);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, pAccent);
            drawFillRect(screen, boxX, boxY, boxW, 18, pAccent);

            char titleStr[64];
            std::snprintf(titleStr, sizeof(titleStr), "CH %d // 1D PERLIN NOISE FREQUENCY MODULATOR", perlinChIdx + 1);
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, titleStr, 0xFF111215, 1);

            // Переключатель режима STATIC / LIVE PERLIN
            int swX = boxX + 16, swY = boxY + 26, swW = 190, swH = 22;
            Uint32 swCol = pch.perlinEnabled ? pAccent : 0xFF3A3F4D;
            drawFillRect(screen, swX, swY, swW, swH, pch.perlinEnabled ? pAccent : 0xFF1E222B);
            drawRectOutline(screen, swX, swY, swW, swH, swCol);
            drawTextCentered(screen, swX + swW / 2, swY + 7,
                             pch.perlinEnabled ? "MODE: LIVE PERLIN [ON]" : "MODE: STATIC KNOB [OFF]",
                             pch.perlinEnabled ? 0xFF111215 : 0xFF9EA4B3, 1);

            char freqLiveStr[48];
            std::snprintf(freqLiveStr, sizeof(freqLiveStr), "BASE: %d HZ  ->  OUT: %d HZ",
                          (int)pch.getFreqHzFromNorm(pch.freq), (int)pch.getFreqHz());
            drawTextLeft(screen, boxX + 225, swY + 7, freqLiveStr, 0xFFE5E7EB, 1);

            // Живой график кривой Перлина
            int grX = boxX + 16, grY = boxY + 54, grW = boxW - 32, grH = 82;
            drawFillRect(screen, grX, grY, grW, grH, 0xFF101216);
            drawRectOutline(screen, grX, grY, grW, grH, 0xFF2A2E39);
            int midY = grY + grH / 2;
            drawLine(screen, grX + 1, midY, grX + grW - 2, midY, 0xFF232732);

            double curPos = pch.perlinPos;
            float span = 3.5f; // Окно обзора кривой
            Uint32 curveCol = pch.perlinEnabled ? pAccent : 0xFF6B7280;

            int pPrevX = grX + 2;
            int pPrevY = midY;
            for (int gx = 0; gx < grW - 4; gx++) {
                float normX = (float)gx / (float)(grW - 4);
                double samplePos = curPos - span + normX * span;
                float val = evalPerlinMod(samplePos, pch.perlinScale, pch.perlinContrast);
                int gy = midY - (int)(val * (grH * 0.42f));
                gy = std::clamp(gy, grY + 2, grY + grH - 3);
                if (gx > 0) drawLine(screen, pPrevX, pPrevY, grX + 2 + gx, gy, curveCol);
                pPrevX = grX + 2 + gx;
                pPrevY = gy;
            }
            // Точка текущего значения на правом краю графика
            drawFillRect(screen, pPrevX - 2, pPrevY - 2, 5, 5, 0xFFFFFFFF);

            // 3 крутилки: SPEED, SCALE, CONTRAST
            const char* pLabels[3] = { "SPEED", "SCALE", "CONTRAST" };
            float pVals[3] = { pch.perlinSpeed, pch.perlinScale, pch.perlinContrast };
            char pValStr[3][16];
            std::snprintf(pValStr[0], 16, "%.2f HZ", pch.getPerlinRateHz());
            std::snprintf(pValStr[1], 16, "%d%%", (int)(pch.perlinScale * 100));
            std::snprintf(pValStr[2], 16, "%d%%", (int)(pch.perlinContrast * 100));

            int spacing = boxW / 3;
            int knobY = boxY + 188;
            for (int k = 0; k < 3; k++) {
                int kx = boxX + spacing / 2 + k * spacing;
                drawKnob(screen, kx, knobY, pVals[k], pLabels[k], pValStr[k],
                         pAccent, bgArcCol, textCol, (perlinKnobIdx == k), pch.perlinEnabled);
            }

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 16,
                             "[A]: ON/OFF LIVE   |   [L1/R1]: ADJUST   |   [B]: TRIG   |   [Y / SEL+B]: CLOSE",
                             pAccent, 1);
        } else if (reverbMode) {
            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, 0xFF161920);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, revAccent);
            drawFillRect(screen, boxX, boxY, boxW, 18, revAccent);
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, "MASTER STEREO REVERB // SCHROEDER-MOD", 0xFF111215, 1);

            drawTextCentered(screen, SCREEN_W / 2, boxY + 34,
                             "ALGORITHMIC STEREO SPACE PROCESSOR (POST-MIX)", 0xFF9EA4B3, 1);

            const char* rLabels[4] = { "SIZE", "DAMP", "MOD", "MIX" };
            float rVals[4] = { masterReverb.size, masterReverb.damp, masterReverb.mod, masterReverb.mix };
            char rValStr[4][16];
            std::snprintf(rValStr[0], 16, "%d%%", (int)(masterReverb.size * 100));
            std::snprintf(rValStr[1], 16, "%d%%", (int)(masterReverb.damp * 100));
            std::snprintf(rValStr[2], 16, "%d%%", (int)(masterReverb.mod  * 100));
            std::snprintf(rValStr[3], 16, "%d%%", (int)(masterReverb.mix  * 100));

            int spacing = boxW / 4;
            int knobY = boxY + 135;
            for (int k = 0; k < 4; k++) {
                int kx = boxX + spacing / 2 + k * spacing;
                drawKnob(screen, kx, knobY, rVals[k], rLabels[k], rValStr[k],
                         revAccent, bgArcCol, textCol, (revKnobIdx == k), (masterReverb.mix > 0.01f));
            }

            const char* descriptions[4] = {
                "SIZE: ROOM DIMENSIONS & TAIL DECAY LENGTH",
                "DAMP: HIGH-FREQUENCY ABSORPTION IN REVERB TAIL",
                "MOD:  CHORUS / TAPE PITCH DRIFT ON REVERB LINES",
                "MIX:  DRY / WET MASTER REVERB BLEND LEVEL"
            };
            drawTextCentered(screen, SCREEN_W / 2, boxY + 215, descriptions[revKnobIdx], 0xFFE5E7EB, 1);

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 18,
                             "DPAD L/R:SELECT   |   L1/R1:ADJUST   |   X:BYPASS/45%   |   A:CLOSE REVERB",
                             revAccent, 1);
        } else {
            int colW = (SCREEN_W - 20) / 3;
            int topY = 126;
            int bottomY = SCREEN_H - 22;

            for (int c = 0; c < 3; c++) {
                int x0 = 10 + c * colW;
                SynthChannel& ch = channels[c];
                Uint32 accent = chColors[c];

                drawRectOutline(screen, x0 + 2, topY, colW - 4, bottomY - topY, gridCol);

                char header[32];
                std::snprintf(header, sizeof(header), "CH %d [%s] P%d", c + 1, ch.active ? "ON" : "MUTE", ch.page + 1);
                if (ch.active) {
                    drawFillRect(screen, x0 + 2, topY, colW - 4, 16, accent);
                    drawTextCentered(screen, x0 + colW / 2, topY + 5, header, 0xFF111215, 1);
                } else {
                    drawTextCentered(screen, x0 + colW / 2, topY + 5, header, 0xFF6B7280, 1);
                }

                char valStr[6][16];
                const char* labels[6];
                float vals[6];

                if (ch.page == 0) {
                    labels[0] = "WAVE";
                    labels[1] = ch.perlinEnabled ? "FREQ*" : "FREQ";
                    labels[2] = "TYPE"; labels[3] = "DIST";
                    labels[4] = "CUT";  labels[5] = "VOL";

                    vals[0] = ch.wave;
                    vals[1] = ch.perlinEnabled ? ch.currentEffFreq : ch.freq;
                    vals[2] = ch.distType; vals[3] = ch.distAmt;
                    vals[4] = ch.cutoff; vals[5] = ch.vol;

                    std::snprintf(valStr[0], 16, "%s", WAVE_NAMES[ch.getWaveIndex()]);
                    std::snprintf(valStr[1], 16, "%d HZ", (int)ch.getFreqHz());
                    std::snprintf(valStr[2], 16, "%s", DIST_NAMES[ch.getDistIndex()]);
                    std::snprintf(valStr[3], 16, "%d%%", (int)(ch.distAmt * 100));
                    std::snprintf(valStr[4], 16, "%d%%", (int)(ch.cutoff * 100));
                    std::snprintf(valStr[5], 16, "%d%%", (int)(ch.vol * 100));
                } else {
                    labels[0] = "RES";   labels[1] = "LFO-R";
                    labels[2] = "LFO-D"; labels[3] = "DLY-T";
                    labels[4] = "DLY-F"; labels[5] = "DLY-M";

                    vals[0] = ch.res; vals[1] = ch.lfoRate;
                    vals[2] = ch.lfoDepth; vals[3] = ch.delayTime;
                    vals[4] = ch.delayFb; vals[5] = ch.delayMix;

                    std::snprintf(valStr[0], 16, "%d%%", (int)(ch.res * 100));
                    std::snprintf(valStr[1], 16, "%.1f HZ", ch.getLfoHz());
                    std::snprintf(valStr[2], 16, "%d%%", (int)(ch.lfoDepth * 100));
                    std::snprintf(valStr[3], 16, "%d MS", ch.getDelayMs());
                    std::snprintf(valStr[4], 16, "%d%%", (int)(ch.delayFb * 100));
                    std::snprintf(valStr[5], 16, "%d%%", (int)(ch.delayMix * 100));
                }

                for (int r = 0; r < 3; r++) {
                    for (int sc = 0; sc < 2; sc++) {
                        int pIdx = r * 2 + sc;
                        int kx = x0 + (sc == 0 ? colW / 4 + 2 : (colW * 3) / 4 - 2);
                        int ky = topY + 58 + r * 92;
                        bool isSel = (curRow >= 0 && curRow <= 2) && (curCol == c * 2 + sc) && (curRow == r);

                        drawKnob(screen, kx, ky, vals[pIdx], labels[pIdx], valStr[pIdx],
                                 accent, bgArcCol, textCol, isSel, ch.active);
                    }
                }

                int pagY = bottomY - 13;
                int centerX = x0 + colW / 2;
                bool pagFocused = (curRow == 3) && ((curCol / 2) == c);

                if (pagFocused) {
                    drawRectOutline(screen, centerX - 18, pagY - 3, 36, 12, 0xFFFFFFFF);
                }

                if (ch.page == 0) {
                    drawFillRect(screen, centerX - 12, pagY, 8, 6, accent);
                } else {
                    drawRectOutline(screen, centerX - 12, pagY, 8, 6, 0xFF6B7280);
                }

                if (ch.page == 1) {
                    drawFillRect(screen, centerX + 4, pagY, 8, 6, accent);
                } else {
                    drawRectOutline(screen, centerX + 4, pagY, 8, 6, 0xFF6B7280);
                }
            }
        }

        // Контекстная нижняя строка подсказок
        if (perlinChIdx >= 0) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "DPAD:KNOB  L1/R1:FINE  SEL+L1/R1:FAST  A:STATIC/LIVE  B:TRIG  Y:BACK",
                             chColors[perlinChIdx], 1);
        } else if (reverbMode) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "DPAD:KNOB  L1/R1:FINE  SEL+L1/R1:FAST  X:TOGGLE 45%  B:TRIG  A:BACK TO SYNTH",
                             revAccent, 1);
        } else if (!debugMode && curRow == -1 && topBtnIdx == 1) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "L1/R1:CHANGE PRESET  |  SEL+Y:SAVE PRESET  |  A:LOAD NEXT  |  DPAD:NAV",
                             0xFF10B981, 1);
        } else if (!debugMode && curRow == 0 && (curCol % 2) == 1 && channels[curCol / 2].page == 0) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "SEL+B:PERLIN MODULATOR  |  L1/R1:FREQ  |  A:MUTE  |  X:RND-CH  |  Y:RND-ALL",
                             chColors[curCol / 2], 1);
        } else {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "SEL+A:PAGE  SEL+Y:SAVE-PST  SEL+DPAD:PST  A:MUTE  B:TRIG  X:RND-CH  Y:RND-ALL",
                             0xFF6B7280, 1);
        }

        SDL_UnlockSurface(screen);
        SDL_Flip(screen);
        SDL_Delay(16);
    }

    saveConfig();
    SDL_Delay(60);
    if (joy) SDL_JoystickClose(joy);
    SDL_Quit();
    return 0;
}
