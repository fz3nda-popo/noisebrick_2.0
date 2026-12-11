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

// Подтверждённая карта кнопок RG35XX (GarlicOS)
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

// Встроенный пиксельный шрифт 5x7 (ASCII 32..95)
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

// --- Цветовые схемы интерфейса ---
struct UITheme {
    const char* name;
    Uint32 bg;
    Uint32 panelBg;
    Uint32 grid;
    Uint32 bgArc;
    Uint32 textMain;
    Uint32 textDim;
    Uint32 titleCol;
    Uint32 scopeCol;
    Uint32 ch[3];
    Uint32 revCol;
    Uint32 setupCol;
    Uint32 presetCol;
    Uint32 rndCol;
};

static const UITheme THEMES[4] = {
    {
        "GRAIN DEFAULT",
        0xFF111215, 0xFF161920, 0xFF242730, 0xFF2A2E39,
        0xFFB8BECA, 0xFF6B7280, 0xFFFFFFFF, 0xFFE5E7EB,
        { 0xFF00E5FF, 0xFFFFB300, 0xFFFF4081 },
        0xFFA855F7, 0xFFF59E0B, 0xFF10B981, 0xFF00E5FF
    },
    {
        "TEENAGE OP-1",
        0xFF1A1B1E, 0xFF222428, 0xFF34373E, 0xFF3A3E46,
        0xFFE4E6EB, 0xFF8E939E, 0xFFFFFFFF, 0xFFFF5500,
        { 0xFFFF5500, 0xFF38BDF8, 0xFF4ADE80 },
        0xFFC084FC, 0xFFFF5500, 0xFF4ADE80, 0xFF38BDF8
    },
    {
        "MONO AMBER",
        0xFF120D06, 0xFF1B1308, 0xFF33230E, 0xFF3D2910,
        0xFFFBBF24, 0xFF926015, 0xFFFEF3C7, 0xFFF59E0B,
        { 0xFFF59E0B, 0xFFD97706, 0xFFFBBF24 },
        0xFFF59E0B, 0xFFD97706, 0xFFFBBF24, 0xFFFEF3C7
    },
    {
        "MONO WHITE",
        0xFF0E0E10, 0xFF17171A, 0xFF2C2C32, 0xFF34343B,
        0xFFD4D4D8, 0xFF71717A, 0xFFFFFFFF, 0xFFFFFFFF,
        { 0xFFFFFFFF, 0xFFA1A1AA, 0xFFE4E4E7 },
        0xFFD4D4D8, 0xFFA1A1AA, 0xFFE4E4E7, 0xFFFFFFFF
    }
};

// --- 1D-шум Перлина (3 октавы фрактального шума) ---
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
    return (g0 + u * (g1 - g0)) * 2.0f;
}

float evalPerlinMod(double pos, float scale, float contrast) {
    float n = perlin1D((float)pos);
    if (scale > 0.05f) {
        float oct2Amt = std::min(1.0f, scale * 1.5f) * 0.45f;
        n += perlin1D((float)(pos * (2.0 + scale * 4.0))) * oct2Amt;
    }
    if (scale > 0.45f) {
        float oct3Amt = ((scale - 0.45f) / 0.55f) * 0.25f;
        n += perlin1D((float)(pos * (5.0 + scale * 9.0))) * oct3Amt;
    }
    n = std::clamp(n, -1.0f, 1.0f);
    float drive = 0.25f + contrast * 3.2f;
    float shaped = std::tanh(n * drive);
    float amp = 0.12f + contrast * 0.88f;
    return std::clamp(shaped * amp, -1.0f, 1.0f);
}

// --- Монитор загрузки CPU (обновление раз в секунду) ---
struct CpuMonitor {
    unsigned long long prevTotal = 0;
    unsigned long long prevIdle = 0;
    unsigned long long prevProc = 0;
    float sysCpuPct = 0.0f;
    float appCpuPct = 0.0f;
    Uint32 lastTick = 0;

    void update() {
        Uint32 now = SDL_GetTicks();
        if (now - lastTick < 1000 && lastTick != 0) return;
        lastTick = now;

        unsigned long long u = 0, n = 0, s = 0, id = 0, io = 0, irq = 0, sirq = 0;
        FILE* f = std::fopen("/proc/stat", "r");
        if (f) {
            if (std::fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu", &u, &n, &s, &id, &io, &irq, &sirq) >= 4) {
                unsigned long long idleAll = id + io;
                unsigned long long totalAll = u + n + s + idleAll + irq + sirq;
                if (prevTotal > 0 && totalAll > prevTotal) {
                    unsigned long long dTotal = totalAll - prevTotal;
                    unsigned long long dIdle = idleAll - prevIdle;
                    sysCpuPct = 100.0f * (float)(dTotal - dIdle) / (float)dTotal;
                    sysCpuPct = std::clamp(sysCpuPct, 0.0f, 100.0f);

                    FILE* fp = std::fopen("/proc/self/stat", "r");
                    if (fp) {
                        char buf[512];
                        if (std::fgets(buf, sizeof(buf), fp)) {
                            char* rparen = std::strrchr(buf, ')');
                            if (rparen) {
                                unsigned long long utime = 0, stime = 0;
                                // Поля после ')': state(1) ppid(2) pgrp(3) session(4) tty(5) tpgid(6) flags(7) minflt(8) cminflt(9) majflt(10) cmajflt(11) utime(12) stime(13)
                                if (std::sscanf(rparen + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu", &utime, &stime) == 2) {
                                    unsigned long long procNow = utime + stime;
                                    if (prevProc > 0 && procNow >= prevProc) {
                                        appCpuPct = 100.0f * (float)(procNow - prevProc) / (float)dTotal;
                                        appCpuPct = std::clamp(appCpuPct, 0.0f, 100.0f);
                                    }
                                    prevProc = procNow;
                                }
                            }
                        }
                        std::fclose(fp);
                    }
                }
                prevTotal = totalAll;
                prevIdle = idleAll;
            }
            std::fclose(f);
        }
    }
};

enum WaveType { WAVE_SIN = 0, WAVE_SAW, WAVE_SQR, WAVE_WHT, WAVE_PNK, WAVE_MTL, WAVE_COUNT };
const char* WAVE_NAMES[] = { "SIN", "SAW", "SQR", "WHT", "PNK", "MTL" };
enum DistType { DIST_DRV = 0, DIST_BIT, DIST_FLD, DIST_RNG, DIST_COUNT };
const char* DIST_NAMES[] = { "DRV", "BIT", "FLD", "RNG" };
// Режим модулятора: 0 = MANUAL, 1 = PERLIN, 2 = SEQUENCER
enum ModMode { MOD_MANUAL = 0, MOD_PERLIN = 1, MOD_SEQ = 2 };
// Модуль движения для одного параметра (FREQ или CUT)
struct ParamModulator {
int mode = MOD_MANUAL;
// Параметры Перлина
float perlinSpeed = 0.35f;
float perlinScale = 0.30f;
float perlinContrast = 0.55f;
double perlinPos = 0.0;
// Параметры Микро-секвенсора
int seqLen = 8;          // 8 или 16 шагов
bool seqSync = true;     // true = SYNC по мастер-BPM, false = FREE
int seqDivIdx = 2;       // 0: 1/4, 1: 1/8, 2: 1/16, 3: 1/32
float seqFreeRate = 0.4f;// Скорость в режиме FREE (1 .. 20 шагов/сек)
int seqRangeOct = 2;     // Диапазон: 1, 2 или 3 октавы
bool stepActive[16];     // Включен ли шаг (пауза, если false)
float stepVal[16];       // Значение шага (0.0 .. 1.0 внутри выбранного диапазона)
double seqPhase = 0.0;
int currentStep = 0;
float currentOutput = 0.0f; // Текущая модулированная позиция (0.0 .. 1.0)
float smoothedOutput = 0.0f;
bool stepGate = false;
bool stepJustTriggered = false;
void init(double seedOffset) {
mode = MOD_MANUAL;
perlinSpeed = 0.35f;
perlinScale = 0.30f;
perlinContrast = 0.55f;
perlinPos = seedOffset;
seqLen = 8;
seqSync = true;
seqDivIdx = 2;
seqFreeRate = 0.4f;
seqRangeOct = 2;
for (int i = 0; i < 16; i++) {
stepActive[i] = (i % 2 == 0);
stepVal[i] = (float)(i % 4) / 3.0f;
}
seqPhase = 0.0;
currentStep = 0;
currentOutput = 0.0f;
smoothedOutput = 0.0f;
stepGate = false;
stepJustTriggered = false;
}
void randomizeSeq() {
for (int i = 0; i < 16; i++) {
stepActive[i] = ((rand() % 100) < 68); // ~68% шагов с нотой, остальные — ритмические паузы
stepVal[i] = (float)rand() / (float)RAND_MAX;
}
// Гарантируем, что хотя бы первый шаг звучит
stepActive[0] = true;
}
float getPerlinRateHz() const {
return 0.08f * std::pow(180.0f, perlinSpeed);
}
float getFreeStepsPerSec() const {
return 1.0f + seqFreeRate * 19.0f; // 1 .. 20 шагов/сек
}
};
struct ModPresetData {
    int mode;
    float perlinSpeed;
    float perlinScale;
    float perlinContrast;
    int seqLen;
    bool seqSync;
    int seqDivIdx;
    float seqFreeRate;
    int seqRangeOct;
    bool stepActive[16];
    float stepVal[16];
};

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

    // Страница 3: огибающая и динамика
    float atk;
    float dec;
    float envCut;
    float envPitch;
    float glide;
    float pan;

    bool active;
    ModPresetData freqMod;
    ModPresetData cutMod;
};

struct PresetSlot {
    bool used;
    int masterBpm;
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
    // Страница 1
    float wave;
    float freq;
    float distType;
    float distAmt;
    float cutoff;
    float vol;

    // Страница 2
    float res;
    float lfoRate;
    float lfoDepth;
    float delayTime;
    float delayFb;
    float delayMix;

    // Страница 3 (вертикальные слайдеры)
    float atk;      // Атака огибающей (2 мс .. 1500 мс)
    float dec;      // Затухание огибающей (15 мс .. 2500 мс)
    float envCut;   // Влияние огибающей на фильтр
    float envPitch; // Ударный скачок питча
    float glide;    // Плавность перехода (Portamento)
    float pan;      // Панорама (0.0 = L50, 0.5 = C, 1.0 = R50)

    bool active;
    float gateEnv;   // Анти-щелчок огибающая канала
    float trigEnv;   // Ударная / шаговая огибающая AD
    bool envAttackPhase;
    int page;        // 0, 1 или 2

    ParamModulator freqMod;
    ParamModulator cutMod;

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

        atk = 0.05f;
        dec = 0.35f;
        envCut = 0.25f;
        envPitch = 0.0f;
        glide = 0.0f;
        pan = (idx == 0) ? 0.42f : (idx == 1 ? 0.58f : 0.50f);

        active = (idx == 0);
        gateEnv = active ? 1.0f : 0.0f;
        trigEnv = 0.0f;
        envAttackPhase = false;
        page = 0;

        freqMod.init(idx * 37.3);
        cutMod.init(idx * 81.7 + 19.1);
        freqMod.currentOutput = freq;
        freqMod.smoothedOutput = freq;
        cutMod.currentOutput = cutoff;
        cutMod.smoothedOutput = cutoff;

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

    static ModPresetData packMod(const ParamModulator& m) {
        ModPresetData d;
        d.mode = m.mode;
        d.perlinSpeed = m.perlinSpeed;
        d.perlinScale = m.perlinScale;
        d.perlinContrast = m.perlinContrast;
        d.seqLen = m.seqLen;
        d.seqSync = m.seqSync;
        d.seqDivIdx = m.seqDivIdx;
        d.seqFreeRate = m.seqFreeRate;
        d.seqRangeOct = m.seqRangeOct;
        for (int i = 0; i < 16; i++) {
            d.stepActive[i] = m.stepActive[i];
            d.stepVal[i] = m.stepVal[i];
        }
        return d;
    }

    static void unpackMod(ParamModulator& m, const ModPresetData& d) {
        m.mode = d.mode;
        m.perlinSpeed = d.perlinSpeed;
        m.perlinScale = d.perlinScale;
        m.perlinContrast = d.perlinContrast;
        m.seqLen = (d.seqLen == 16) ? 16 : 8;
        m.seqSync = d.seqSync;
        m.seqDivIdx = std::clamp(d.seqDivIdx, 0, 3);
        m.seqFreeRate = d.seqFreeRate;
        m.seqRangeOct = std::clamp(d.seqRangeOct, 1, 3);
        for (int i = 0; i < 16; i++) {
            m.stepActive[i] = d.stepActive[i];
            m.stepVal[i] = d.stepVal[i];
        }
    }

    ChannelPresetData toPreset() const {
        return { wave, freq, distType, distAmt, cutoff, vol,
                 res, lfoRate, lfoDepth, delayTime, delayFb, delayMix,
                 atk, dec, envCut, envPitch, glide, pan,
                 active, packMod(freqMod), packMod(cutMod) };
    }

    void fromPreset(const ChannelPresetData& d) {
        wave = d.wave; freq = d.freq; distType = d.distType; distAmt = d.distAmt;
        cutoff = d.cutoff; vol = d.vol; res = d.res; lfoRate = d.lfoRate;
        lfoDepth = d.lfoDepth; delayTime = d.delayTime; delayFb = d.delayFb;
        delayMix = d.delayMix;
        atk = d.atk; dec = d.dec; envCut = d.envCut; envPitch = d.envPitch;
        glide = d.glide; pan = d.pan;
        active = d.active;
        unpackMod(freqMod, d.freqMod);
        unpackMod(cutMod, d.cutMod);
    }

    void triggerEnvelope() {
        envAttackPhase = true;
        if (atk <= 0.01f) {
            trigEnv = 1.0f;
            envAttackPhase = false;
        }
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
        return getFreqHzFromNorm(freqMod.mode == MOD_MANUAL ? freq : freqMod.smoothedOutput);
    }

    float getLfoHz() const {
        return 0.1f * std::pow(250.0f, lfoRate);
    }

    int getDelayMs() const {
        return 20 + (int)(delayTime * 880.0f);
    }

    int getAtkMs() const {
        return 2 + (int)(std::pow(atk, 2.0f) * 1498.0f);
    }

    int getDecMs() const {
        return 15 + (int)(std::pow(dec, 2.0f) * 2485.0f);
    }
};

SynthChannel channels[3];
StereoReverb masterReverb;
PresetSlot presets[NUM_PRESETS];
CpuMonitor cpuMon;
int currentPresetIdx = 0;

// Настройки приложения (сохраняются в config.dat)
struct AppConfig {
    float masterVol = 0.75f;
    bool proMode = true;
    int themeIdx = 0;
    int masterBpm = 120;
};
AppConfig appCfg;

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
    appCfg.masterVol = masterVolume.load();
    FILE* f = std::fopen("config.dat", "wb");
    if (f) {
        std::fwrite(&appCfg, sizeof(AppConfig), 1, f);
        std::fclose(f);
    }
}

void loadConfig() {
    FILE* f = std::fopen("config.dat", "rb");
    if (f) {
        AppConfig tmp;
        if (std::fread(&tmp, sizeof(AppConfig), 1, f) == 1) {
            appCfg = tmp;
            appCfg.themeIdx = std::clamp(appCfg.themeIdx, 0, 3);
            appCfg.masterBpm = std::clamp(appCfg.masterBpm, 60, 240);
            masterVolume.store(std::clamp(appCfg.masterVol, 0.0f, 1.0f));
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

// Обновление модулятора (MANUAL / PERLIN / SEQ) на один аудиосемпл
void stepModulator(ParamModulator& m, float baseVal, float glideAmt, bool allowSeq, int bpm, double masterBeatPhase) {
    // 1. Всегда двигаем Перлин (чтобы график в окне оставался живым)
    double pStep = (double)m.getPerlinRateHz() / (double)SAMPLE_RATE;
    m.perlinPos += pStep;

    // 2. Двигаем фазу секвенсора
    const double divMults[4] = { 1.0, 2.0, 4.0, 8.0 }; // 1/4, 1/8, 1/16, 1/32 на один удар (beat)
    int prevStep = m.currentStep;
    if (m.seqSync) {
        double scaledPhase = masterBeatPhase * divMults[m.seqDivIdx];
        m.currentStep = ((int)std::floor(scaledPhase)) % m.seqLen;
    } else {
        m.seqPhase += (double)m.getFreeStepsPerSec() / (double)SAMPLE_RATE;
        if (m.seqPhase >= (double)m.seqLen) m.seqPhase -= (double)m.seqLen;
        m.currentStep = ((int)std::floor(m.seqPhase)) % m.seqLen;
    }

    m.stepJustTriggered = false;
    if (m.currentStep != prevStep && m.stepActive[m.currentStep]) {
        m.stepJustTriggered = true;
    }

    if (!allowSeq || m.mode == MOD_MANUAL) {
        m.currentOutput = baseVal;
        m.smoothedOutput = baseVal;
        m.stepGate = true;
        return;
    }

    if (m.mode == MOD_PERLIN) {
        float pMod = evalPerlinMod(m.perlinPos, m.perlinScale, m.perlinContrast);
        m.currentOutput = std::clamp(baseVal + pMod * 0.5f, 0.0f, 1.0f);
        m.smoothedOutput = m.currentOutput;
        m.stepGate = true;
    } else if (m.mode == MOD_SEQ) {
        int st = m.currentStep;
        m.stepGate = m.stepActive[st];
        if (m.stepGate) {
            // Диапазон 1, 2 или 3 октавы от базового значения (1 октава ≈ 0.136 на логарифмической шкале 160x)
            float span = 0.136f * (float)m.seqRangeOct;
            float target = std::clamp(baseVal + m.stepVal[st] * span, 0.0f, 1.0f);
            m.currentOutput = target;
        }
        // Плавность перехода (Glide / Portamento)
        if (glideAmt <= 0.01f) {
            m.smoothedOutput = m.currentOutput;
        } else {
            float glideCoeff = 1.0f / (1.0f + glideAmt * SAMPLE_RATE * 0.08f);
            m.smoothedOutput += (m.currentOutput - m.smoothedOutput) * glideCoeff;
        }
    }
}
struct ModPresetData {
    int mode;
    float perlinSpeed;
    float perlinScale;
    float perlinContrast;
    int seqLen;
    bool seqSync;
    int seqDivIdx;
    float seqFreeRate;
    int seqRangeOct;
    bool stepActive[16];
    float stepVal[16];
};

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

    // Страница 3: огибающая и динамика
    float atk;
    float dec;
    float envCut;
    float envPitch;
    float glide;
    float pan;

    bool active;
    ModPresetData freqMod;
    ModPresetData cutMod;
};

struct PresetSlot {
    bool used;
    int masterBpm;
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
    // Страница 1
    float wave;
    float freq;
    float distType;
    float distAmt;
    float cutoff;
    float vol;

    // Страница 2
    float res;
    float lfoRate;
    float lfoDepth;
    float delayTime;
    float delayFb;
    float delayMix;

    // Страница 3 (вертикальные слайдеры)
    float atk;      // Атака огибающей (2 мс .. 1500 мс)
    float dec;      // Затухание огибающей (15 мс .. 2500 мс)
    float envCut;   // Влияние огибающей на фильтр
    float envPitch; // Ударный скачок питча
    float glide;    // Плавность перехода (Portamento)
    float pan;      // Панорама (0.0 = L50, 0.5 = C, 1.0 = R50)

    bool active;
    float gateEnv;   // Анти-щелчок огибающая канала
    float trigEnv;   // Ударная / шаговая огибающая AD
    bool envAttackPhase;
    int page;        // 0, 1 или 2

    ParamModulator freqMod;
    ParamModulator cutMod;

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

        atk = 0.05f;
        dec = 0.35f;
        envCut = 0.25f;
        envPitch = 0.0f;
        glide = 0.0f;
        pan = (idx == 0) ? 0.42f : (idx == 1 ? 0.58f : 0.50f);

        active = (idx == 0);
        gateEnv = active ? 1.0f : 0.0f;
        trigEnv = 0.0f;
        envAttackPhase = false;
        page = 0;

        freqMod.init(idx * 37.3);
        cutMod.init(idx * 81.7 + 19.1);
        freqMod.currentOutput = freq;
        freqMod.smoothedOutput = freq;
        cutMod.currentOutput = cutoff;
        cutMod.smoothedOutput = cutoff;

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

    static ModPresetData packMod(const ParamModulator& m) {
        ModPresetData d;
        d.mode = m.mode;
        d.perlinSpeed = m.perlinSpeed;
        d.perlinScale = m.perlinScale;
        d.perlinContrast = m.perlinContrast;
        d.seqLen = m.seqLen;
        d.seqSync = m.seqSync;
        d.seqDivIdx = m.seqDivIdx;
        d.seqFreeRate = m.seqFreeRate;
        d.seqRangeOct = m.seqRangeOct;
        for (int i = 0; i < 16; i++) {
            d.stepActive[i] = m.stepActive[i];
            d.stepVal[i] = m.stepVal[i];
        }
        return d;
    }

    static void unpackMod(ParamModulator& m, const ModPresetData& d) {
        m.mode = d.mode;
        m.perlinSpeed = d.perlinSpeed;
        m.perlinScale = d.perlinScale;
        m.perlinContrast = d.perlinContrast;
        m.seqLen = (d.seqLen == 16) ? 16 : 8;
        m.seqSync = d.seqSync;
        m.seqDivIdx = std::clamp(d.seqDivIdx, 0, 3);
        m.seqFreeRate = d.seqFreeRate;
        m.seqRangeOct = std::clamp(d.seqRangeOct, 1, 3);
        for (int i = 0; i < 16; i++) {
            m.stepActive[i] = d.stepActive[i];
            m.stepVal[i] = d.stepVal[i];
        }
    }

    ChannelPresetData toPreset() const {
        return { wave, freq, distType, distAmt, cutoff, vol,
                 res, lfoRate, lfoDepth, delayTime, delayFb, delayMix,
                 atk, dec, envCut, envPitch, glide, pan,
                 active, packMod(freqMod), packMod(cutMod) };
    }

    void fromPreset(const ChannelPresetData& d) {
        wave = d.wave; freq = d.freq; distType = d.distType; distAmt = d.distAmt;
        cutoff = d.cutoff; vol = d.vol; res = d.res; lfoRate = d.lfoRate;
        lfoDepth = d.lfoDepth; delayTime = d.delayTime; delayFb = d.delayFb;
        delayMix = d.delayMix;
        atk = d.atk; dec = d.dec; envCut = d.envCut; envPitch = d.envPitch;
        glide = d.glide; pan = d.pan;
        active = d.active;
        unpackMod(freqMod, d.freqMod);
        unpackMod(cutMod, d.cutMod);
    }

    void triggerEnvelope() {
        envAttackPhase = true;
        if (atk <= 0.01f) {
            trigEnv = 1.0f;
            envAttackPhase = false;
        }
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
        return getFreqHzFromNorm(freqMod.mode == MOD_MANUAL ? freq : freqMod.smoothedOutput);
    }

    float getLfoHz() const {
        return 0.1f * std::pow(250.0f, lfoRate);
    }

    int getDelayMs() const {
        return 20 + (int)(delayTime * 880.0f);
    }

    int getAtkMs() const {
        return 2 + (int)(std::pow(atk, 2.0f) * 1498.0f);
    }

    int getDecMs() const {
        return 15 + (int)(std::pow(dec, 2.0f) * 2485.0f);
    }
};

SynthChannel channels[3];
StereoReverb masterReverb;
PresetSlot presets[NUM_PRESETS];
CpuMonitor cpuMon;
int currentPresetIdx = 0;

// Настройки приложения (сохраняются в config.dat)
struct AppConfig {
    float masterVol = 0.75f;
    bool proMode = true;
    int themeIdx = 0;
    int masterBpm = 120;
};
AppConfig appCfg;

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
    appCfg.masterVol = masterVolume.load();
    FILE* f = std::fopen("config.dat", "wb");
    if (f) {
        std::fwrite(&appCfg, sizeof(AppConfig), 1, f);
        std::fclose(f);
    }
}

void loadConfig() {
    FILE* f = std::fopen("config.dat", "rb");
    if (f) {
        AppConfig tmp;
        if (std::fread(&tmp, sizeof(AppConfig), 1, f) == 1) {
            appCfg = tmp;
            appCfg.themeIdx = std::clamp(appCfg.themeIdx, 0, 3);
            appCfg.masterBpm = std::clamp(appCfg.masterBpm, 60, 240);
            masterVolume.store(std::clamp(appCfg.masterVol, 0.0f, 1.0f));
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

// Обновление модулятора (MANUAL / PERLIN / SEQ) на один аудиосемпл
void stepModulator(ParamModulator& m, float baseVal, float glideAmt, bool allowSeq, int bpm, double masterBeatPhase) {
    // 1. Всегда двигаем Перлин (чтобы график в окне оставался живым)
    double pStep = (double)m.getPerlinRateHz() / (double)SAMPLE_RATE;
    m.perlinPos += pStep;

    // 2. Двигаем фазу секвенсора
    const double divMults[4] = { 1.0, 2.0, 4.0, 8.0 }; // 1/4, 1/8, 1/16, 1/32 на один удар (beat)
    int prevStep = m.currentStep;
    if (m.seqSync) {
        double scaledPhase = masterBeatPhase * divMults[m.seqDivIdx];
        m.currentStep = ((int)std::floor(scaledPhase)) % m.seqLen;
    } else {
        m.seqPhase += (double)m.getFreeStepsPerSec() / (double)SAMPLE_RATE;
        if (m.seqPhase >= (double)m.seqLen) m.seqPhase -= (double)m.seqLen;
        m.currentStep = ((int)std::floor(m.seqPhase)) % m.seqLen;
    }

    m.stepJustTriggered = false;
    if (m.currentStep != prevStep && m.stepActive[m.currentStep]) {
        m.stepJustTriggered = true;
    }

    if (!allowSeq || m.mode == MOD_MANUAL) {
        m.currentOutput = baseVal;
        m.smoothedOutput = baseVal;
        m.stepGate = true;
        return;
    }

    if (m.mode == MOD_PERLIN) {
        float pMod = evalPerlinMod(m.perlinPos, m.perlinScale, m.perlinContrast);
        m.currentOutput = std::clamp(baseVal + pMod * 0.5f, 0.0f, 1.0f);
        m.smoothedOutput = m.currentOutput;
        m.stepGate = true;
    } else if (m.mode == MOD_SEQ) {
        int st = m.currentStep;
        m.stepGate = m.stepActive[st];
        if (m.stepGate) {
            // Диапазон 1, 2 или 3 октавы от базового значения (1 октава ≈ 0.136 на логарифмической шкале 160x)
            float span = 0.136f * (float)m.seqRangeOct;
            float target = std::clamp(baseVal + m.stepVal[st] * span, 0.0f, 1.0f);
            m.currentOutput = target;
        }
        // Плавность перехода (Glide / Portamento)
        if (glideAmt <= 0.01f) {
            m.smoothedOutput = m.currentOutput;
        } else {
            float glideCoeff = 1.0f / (1.0f + glideAmt * SAMPLE_RATE * 0.08f);
            m.smoothedOutput += (m.currentOutput - m.smoothedOutput) * glideCoeff;
        }
    }
}
double masterBeatPhase = 0.0;

float processChannel(SynthChannel& ch, float prevChOut, bool proMode, int bpm) {
    // 1. Анти-щелчок огибающая канала (18 мс)
    const float gateStep = 1.0f / (SAMPLE_RATE * 0.018f);
    if (ch.active && ch.gateEnv < 1.0f) {
        ch.gateEnv = std::min(1.0f, ch.gateEnv + gateStep);
    } else if (!ch.active && ch.gateEnv > 0.0f) {
        ch.gateEnv = std::max(0.0f, ch.gateEnv - gateStep);
    }

    // 2. Обновляем модуляторы (FREQ и CUT)
    stepModulator(ch.freqMod, ch.freq, ch.glide, proMode, bpm, masterBeatPhase);
    stepModulator(ch.cutMod, ch.cutoff, ch.glide, proMode, bpm, masterBeatPhase);

    // Если секвенсор на частоте или фильтре запустил активный шаг — дёргаем AD-огибающую
    if (proMode && ((ch.freqMod.mode == MOD_SEQ && ch.freqMod.stepJustTriggered) ||
                    (ch.cutMod.mode == MOD_SEQ && ch.cutMod.stepJustTriggered))) {
        ch.triggerEnvelope();
    }

    // 3. Расчёт AD-огибающей (Attack / Decay)
    if (ch.envAttackPhase) {
        float atkSamples = (ch.getAtkMs() * SAMPLE_RATE) / 1000.0f;
        ch.trigEnv += 1.0f / std::max(1.0f, atkSamples);
        if (ch.trigEnv >= 1.0f) {
            ch.trigEnv = 1.0f;
            ch.envAttackPhase = false;
        }
    } else if (ch.trigEnv > 0.0f) {
        float decSamples = (ch.getDecMs() * SAMPLE_RATE) / 1000.0f;
        ch.trigEnv -= 1.0f / std::max(1.0f, decSamples);
        if (ch.trigEnv < 0.0f) ch.trigEnv = 0.0f;
    }

    // Определяем итоговую громкость канала:
    // Если включён секвенсор (и не включён постоянный Drone), канал звучит по шагам и AD-огибающей
    bool seqDriving = proMode && (ch.freqMod.mode == MOD_SEQ || ch.cutMod.mode == MOD_SEQ);
    float env = 0.0f;
    if (seqDriving && !ch.active) {
        bool stepOn = (ch.freqMod.mode == MOD_SEQ ? ch.freqMod.stepGate : true) &&
                      (ch.cutMod.mode == MOD_SEQ ? ch.cutMod.stepGate : true);
        env = stepOn ? ch.trigEnv : 0.0f;
    } else if (seqDriving && ch.active) {
        bool stepOn = (ch.freqMod.mode == MOD_SEQ ? ch.freqMod.stepGate : true) &&
                      (ch.cutMod.mode == MOD_SEQ ? ch.cutMod.stepGate : true);
        env = ch.gateEnv * (stepOn ? (0.35f + 0.65f * ch.trigEnv) : 0.0f);
    } else {
        env = std::max(ch.gateEnv, ch.trigEnv);
    }

    // 4. LFO генератор
    float lfoHz = ch.getLfoHz();
    ch.lfoPhase += lfoHz / SAMPLE_RATE;
    if (ch.lfoPhase >= 1.0) ch.lfoPhase -= 1.0;
    float lfoVal = std::sin(ch.lfoPhase * 2.0 * M_PI);

    float drySig = 0.0f;
    if (env > 0.0001f && ch.vol > 0.001f) {
        float effFreq = (proMode && ch.freqMod.mode != MOD_MANUAL) ? ch.freqMod.smoothedOutput : ch.freq;
        float pitchEnvBoost = proMode ? (ch.trigEnv * ch.envPitch * 0.45f) : 0.0f;
        float pitchMod = 1.0f + lfoVal * ch.lfoDepth * 0.25f;
        float hz = ch.getFreqHzFromNorm(effFreq + pitchEnvBoost) * pitchMod;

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

        float baseCut = (proMode && ch.cutMod.mode != MOD_MANUAL) ? ch.cutMod.smoothedOutput : ch.cutoff;
        float cutEnvAmt = proMode ? (ch.trigEnv * ch.envCut * 0.55f) : (ch.trigEnv * 0.25f);
        float cutNorm = std::clamp(baseCut + lfoVal * ch.lfoDepth * 0.45f + cutEnvAmt, 0.03f, 0.96f);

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
    bool pro = appCfg.proMode;
    int bpm = appCfg.masterBpm;
    double beatInc = ((double)bpm / 60.0) / (double)SAMPLE_RATE;

    for (int i = 0; i < frames; i++) {
        if (startupFadeGain < 1.0f) {
            startupFadeGain += 1.0f / (SAMPLE_RATE * 1.5f);
            if (startupFadeGain > 1.0f) startupFadeGain = 1.0f;
        }

        masterBeatPhase += beatInc;

        float c0 = processChannel(channels[0], channels[2].lastOut, pro, bpm);
        float c1 = processChannel(channels[1], c0, pro, bpm);
        float c2 = processChannel(channels[2], c1, pro, bpm);

        // Стерео-панорамирование каналов (PAN с 3-й страницы)
        float mixL = 0.0f, mixR = 0.0f;
        float sigs[3] = { c0, c1, c2 };
        for (int k = 0; k < 3; k++) {
            float p = pro ? channels[k].pan : 0.5f;
            float gainL = std::cos(p * M_PI * 0.5f);
            float gainR = std::sin(p * M_PI * 0.5f);
            mixL += sigs[k] * gainL;
            mixR += sigs[k] * gainR;
        }

        float revL, revR;
        masterReverb.process(mixL * 0.85f, mixR * 0.85f, revL, revR);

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

// Векторный энкодер (Страницы 1 и 2)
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

// Вертикальный фейдер в стиле OP-1 / GrainBrick (Страница 3)
void drawVSlider(SDL_Surface* s, int cx, int cy, float val, const char* label, const char* valText,
                 Uint32 accentCol, Uint32 trackCol, Uint32 textCol, bool selected, bool channelActive) {
    Uint32 activeCol = channelActive ? accentCol : 0xFF555966;
    Uint32 lblCol = selected ? 0xFFFFFFFF : (channelActive ? 0xFF9EA4B3 : 0xFF555966);

    if (selected) {
        drawRectOutline(s, cx - 28, cy - 52, 56, 114, activeCol);
        drawFillRect(s, cx - 28, cy - 52, 56, 12, activeCol);
        lblCol = 0xFF111215;
    }

    drawTextCentered(s, cx, cy - 49, label, lblCol, 1);

    int trackTop = cy - 32;
    int trackH = 74;
    int trackW = 6;

    // Шахта слайдера
    drawFillRect(s, cx - trackW / 2, trackTop, trackW, trackH, 0xFF0D0F13);
    drawRectOutline(s, cx - trackW / 2, trackTop, trackW, trackH, trackCol);

    // Боковые риски шкалы
    for (int t = 0; t <= 4; t++) {
        int ty = trackTop + (t * trackH) / 4;
        drawLine(s, cx - 9, ty, cx - 5, ty, 0xFF3E4452);
        drawLine(s, cx + 5, ty, cx + 9, ty, 0xFF3E4452);
    }

    // Заполненная часть снизу вверх
    int fillH = (int)(val * (trackH - 2));
    if (fillH > 0) {
        drawFillRect(s, cx - trackW / 2 + 1, trackTop + trackH - 1 - fillH, trackW - 2, fillH, activeCol);
    }

    // Каретка фейдера
    int handleY = trackTop + trackH - 4 - (int)(val * (trackH - 8));
    drawFillRect(s, cx - 10, handleY - 3, 20, 7, selected ? 0xFFFFFFFF : 0xFF282C37);
    drawRectOutline(s, cx - 10, handleY - 3, 20, 7, selected ? activeCol : 0xFF6B7280);
    drawLine(s, cx - 7, handleY, cx + 7, handleY, selected ? 0xFF111215 : activeCol);

    drawTextCentered(s, cx, cy + 48, valText, selected ? 0xFFFFFFFF : textCol, 1);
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

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) return 1;
    SDL_ShowCursor(SDL_DISABLE);
    SDL_JoystickEventState(SDL_ENABLE);

    SDL_Joystick* joy = nullptr;
    if (SDL_NumJoysticks() > 0) joy = SDL_JoystickOpen(0);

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
        appCfg.masterBpm = std::clamp(presets[0].masterBpm, 60, 240);
        for (int i = 0; i < 3; i++) channels[i].fromPreset(presets[0].ch[i]);
        masterReverb.size = presets[0].rev.size;
        masterReverb.damp = presets[0].rev.damp;
        masterReverb.mod  = presets[0].rev.mod;
        masterReverb.mix  = presets[0].rev.mix;
    }

    // Навигация главного экрана:
    // curRow == -1: верхняя панель (topBtnIdx: 0=SETUP, 1=PRESET, 2=RVRB, 3=RANDOM)
    // curRow == 0..2: ручки/слайдеры (на 3-й странице 3 колонки x 2 ряда)
    // curRow == 3: нижние квадратики страниц
    int curCol = 0;
    int curRow = 0;
    int topBtnIdx = 3;

    int rndFlashFrames = 0;
    int setFlashFrames = 0;
    int pstFlashFrames = 0;
    int revFlashFrames = 0;

    // Состояние модальных окон
    bool setupMode = false;
    int setupItemIdx = 0; // 0: PRO/SIMPLE, 1: THEME, 2: MASTER BPM, 3: OPEN DEBUG

    bool debugMode = false;
    bool reverbMode = false;
    int revKnobIdx = 0;

    // Окно модулятора (Select + B на FREQ или CUT)
    int modChIdx = -1;     // -1 = закрыто, 0..2 = канал
    int modTargetType = 0; // 0 = FREQ, 1 = CUT
    int modRow = 0;        // 0 = верхний ряд настроек, 1 = шаги секвенсора
    int modCol = 0;        // индекс элемента в текущем ряду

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

    auto getActiveMod = [&]() -> ParamModulator* {
        if (modChIdx < 0) return nullptr;
        return (modTargetType == 0) ? &channels[modChIdx].freqMod : &channels[modChIdx].cutMod;
    };

    auto adjustParam = [&](float delta) {
        if (setupMode) {
            if (setupItemIdx == 0) {
                lockDSP();
                appCfg.proMode = !appCfg.proMode;
                if (!appCfg.proMode) {
                    for (int i = 0; i < 3; i++) {
                        if (channels[i].page > 1) channels[i].page = 0;
                    }
                }
                unlockDSP();
                saveConfig();
            } else if (setupItemIdx == 1) {
                int dir = (delta > 0) ? 1 : 3;
                appCfg.themeIdx = (appCfg.themeIdx + dir) % 4;
                saveConfig();
            } else if (setupItemIdx == 2) {
                int bpmStep = (std::abs(delta) > 0.05f) ? 10 : 1;
                lockDSP();
                appCfg.masterBpm = std::clamp(appCfg.masterBpm + (delta > 0 ? bpmStep : -bpmStep), 60, 240);
                unlockDSP();
                saveConfig();
            }
            return;
        }

        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (!m) return;
            lockDSP();
            if (modRow == 0) {
                if (modCol == 0) {
                    // Переключение режима: MANUAL -> PERLIN -> SEQ
                    int dir = (delta > 0) ? 1 : 2;
                    m->mode = (m->mode + dir) % 3;
                } else if (m->mode == MOD_PERLIN) {
                    if (modCol == 1) m->perlinSpeed    = std::clamp(m->perlinSpeed + delta, 0.0f, 1.0f);
                    if (modCol == 2) m->perlinScale    = std::clamp(m->perlinScale + delta, 0.0f, 1.0f);
                    if (modCol == 3) m->perlinContrast = std::clamp(m->perlinContrast + delta, 0.0f, 1.0f);
                } else if (m->mode == MOD_SEQ) {
                    if (modCol == 1) m->seqLen = (m->seqLen == 8) ? 16 : 8;
                    if (modCol == 2) m->seqSync = !m->seqSync;
                    if (modCol == 3) {
                        if (m->seqSync) {
                            int dir = (delta > 0) ? 1 : 3;
                            m->seqDivIdx = (m->seqDivIdx + dir) % 4;
                        } else {
                            m->seqFreeRate = std::clamp(m->seqFreeRate + delta, 0.0f, 1.0f);
                        }
                    }
                    if (modCol == 4) {
                        int dir = (delta > 0) ? 1 : 2;
                        m->seqRangeOct = 1 + ((m->seqRangeOct - 1 + dir) % 3);
                    }
                }
            } else if (modRow == 1 && m->mode == MOD_SEQ) {
                int st = std::clamp(modCol, 0, m->seqLen - 1);
                m->stepVal[st] = std::clamp(m->stepVal[st] + delta, 0.0f, 1.0f);
            }
            unlockDSP();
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
        } else if (ch.page == 1) {
            switch (paramIdx) {
                case 0: target = &ch.res; break;
                case 1: target = &ch.lfoRate; break;
                case 2: target = &ch.lfoDepth; break;
                case 3: target = &ch.delayTime; break;
                case 4: target = &ch.delayFb; break;
                case 5: target = &ch.delayMix; break;
            }
        } else {
            switch (paramIdx) {
                case 0: target = &ch.atk; break;
                case 1: target = &ch.dec; break;
                case 2: target = &ch.envCut; break;
                case 3: target = &ch.envPitch; break;
                case 4: target = &ch.glide; break;
                case 5: target = &ch.pan; break;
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
            if (presets[currentPresetIdx].masterBpm >= 60 && presets[currentPresetIdx].masterBpm <= 240) {
                appCfg.masterBpm = presets[currentPresetIdx].masterBpm;
            }
            for (int i = 0; i < 3; i++) {
                channels[i].fromPreset(presets[currentPresetIdx].ch[i]);
                if (!appCfg.proMode && channels[i].page > 1) channels[i].page = 0;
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
        presets[slot].masterBpm = appCfg.masterBpm;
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
        if (setupMode) return;
        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (modRow == 0) {
                int maxCols = (m->mode == MOD_MANUAL) ? 1 : (m->mode == MOD_PERLIN ? 4 : 6);
                modCol = (modCol + maxCols - 1) % maxCols;
            } else {
                modCol = (modCol + m->seqLen - 1) % m->seqLen;
            }
        } else if (reverbMode) {
            revKnobIdx = (revKnobIdx + 3) % 4;
        } else if (curRow == -1) {
            topBtnIdx = (topBtnIdx + 3) % 4;
        } else {
            curCol = (curCol + 5) % 6;
        }
    };

    auto moveRight = [&]() {
        if (setupMode) return;
        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (modRow == 0) {
                int maxCols = (m->mode == MOD_MANUAL) ? 1 : (m->mode == MOD_PERLIN ? 4 : 6);
                modCol = (modCol + 1) % maxCols;
            } else {
                modCol = (modCol + 1) % m->seqLen;
            }
        } else if (reverbMode) {
            revKnobIdx = (revKnobIdx + 1) % 4;
        } else if (curRow == -1) {
            topBtnIdx = (topBtnIdx + 1) % 4;
        } else {
            curCol = (curCol + 1) % 6;
        }
    };

    auto moveUp = [&]() {
        if (setupMode) {
            setupItemIdx = (setupItemIdx + 3) % 4;
            return;
        }
        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (m->mode == MOD_SEQ) {
                modRow = 1 - modRow;
                if (modRow == 0 && modCol >= 6) modCol = 5;
            }
            return;
        }
        if (reverbMode) return;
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
        if (setupMode) {
            setupItemIdx = (setupItemIdx + 1) % 4;
            return;
        }
        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (m->mode == MOD_SEQ) {
                modRow = 1 - modRow;
                if (modRow == 0 && modCol >= 6) modCol = 5;
            }
            return;
        }
        if (reverbMode) return;
        if (curRow < 3) {
            curRow++;
        } else {
            curRow = -1;
            topBtnIdx = (curCol <= 1) ? 0 : (curCol == 2 ? 1 : (curCol <= 4 ? 2 : 3));
        }
    };
    while (running.load()) {
        cpuMon.update();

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
                bool anyModal = (debugMode || setupMode || reverbMode || modChIdx >= 0);

                if (!debugMode) {
                    if (selectHeld && !anyModal) {
                        if (ev.jhat.value & SDL_HAT_LEFT)  loadPresetSlot(currentPresetIdx - 1);
                        if (ev.jhat.value & SDL_HAT_RIGHT) loadPresetSlot(currentPresetIdx + 1);
                        if ((ev.jhat.value & SDL_HAT_UP) || (ev.jhat.value & SDL_HAT_DOWN)) {
                            int chIdx = curCol / 2;
                            int maxPages = appCfg.proMode ? 3 : 2;
                            channels[chIdx].page = (channels[chIdx].page + 1) % maxPages;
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

                // Быстрый вход/выход в DEBUG по Select + Vol+
                if (selectHeld && code == JOY_VOL_UP) {
                    setupMode = false;
                    reverbMode = false;
                    modChIdx = -1;
                    debugMode = !debugMode;
                    pushDebugLog(debugMode ? "[DEBUG] OPENED" : "[DEBUG] CLOSED");
                    continue;
                }

                if (debugMode) {
                    if (code == JOY_A) {
                        debugMode = false;
                    } else if (code == JOY_B) {
                        lockDSP();
                        channels[0].active = true;
                        channels[0].wave = 0.05f;
                        channels[0].freq = 0.56f;
                        channels[0].vol = 0.85f;
                        channels[0].cutoff = 0.95f;
                        unlockDSP();
                        pushDebugLog("[DEBUG] TEST TONE 440HZ");
                    } else if (selectHeld && code == JOY_START) {
                        running.store(false);
                    }
                } else if (setupMode) {
                    float step = selectHeld ? 0.12f : 0.02f;
                    switch (code) {
                        case JOY_L1: adjustParam(-step); break;
                        case JOY_R1: adjustParam(+step); break;
                        case JOY_A:
                            if (setupItemIdx == 3) {
                                setupMode = false;
                                debugMode = true;
                            } else {
                                adjustParam(+0.02f);
                            }
                            break;
                        case JOY_B:
                        case JOY_Y:
                            setupMode = false;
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
                } else if (modChIdx >= 0) {
                    // Внутри окна модулятора (Перлин / Секвенсор) глобальный Random отключён (защита от дурака)
                    float step = selectHeld ? 0.12f : 0.02f;
                    ParamModulator* m = getActiveMod();
                    SynthChannel& mch = channels[modChIdx];

                    switch (code) {
                        case JOY_L1: adjustParam(-step); break;
                        case JOY_R1: adjustParam(+step); break;
                        case JOY_A:
                            if (modRow == 0) {
                                if (m->mode == MOD_SEQ && modCol == 5) {
                                    // Великий Рандом только для секвенсора!
                                    lockDSP();
                                    m->randomizeSeq();
                                    unlockDSP();
                                } else {
                                    adjustParam(+0.02f);
                                }
                            } else if (modRow == 1 && m->mode == MOD_SEQ) {
                                // Пауза / включение шага как на драм-машине
                                int st = std::clamp(modCol, 0, m->seqLen - 1);
                                lockDSP();
                                m->stepActive[st] = !m->stepActive[st];
                                unlockDSP();
                            }
                            break;
                        case JOY_B:
                            if (selectHeld) {
                                modChIdx = -1;
                            } else {
                                lockDSP();
                                mch.triggerEnvelope();
                                unlockDSP();
                            }
                            break;
                        case JOY_Y:
                            if (selectHeld) savePresetSlot(currentPresetIdx);
                            else modChIdx = -1;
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
                        case JOY_Y:
                            if (selectHeld && code == JOY_Y) savePresetSlot(currentPresetIdx);
                            else reverbMode = false;
                            break;
                        case JOY_B: {
                            int chIdx = curCol / 2;
                            lockDSP();
                            channels[chIdx].triggerEnvelope();
                            unlockDSP();
                            break;
                        }
                        case JOY_X: {
                            lockDSP();
                            masterReverb.mix = (masterReverb.mix > 0.01f) ? 0.0f : 0.45f;
                            unlockDSP();
                            break;
                        }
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
                    int subCol = curCol % 2;
                    float step = selectHeld ? 0.12f : 0.02f;

                    // Открытие окна модулятора по Select + B на FREQ (row 0, right) или CUT (row 2, left) в PRO-режиме
                    if (selectHeld && code == JOY_B && appCfg.proMode && channels[chIdx].page == 0) {
                        if (curRow == 0 && subCol == 1) {
                            modChIdx = chIdx;
                            modTargetType = 0; // FREQ
                            modRow = 0;
                            modCol = 0;
                            continue;
                        } else if (curRow == 2 && subCol == 0) {
                            modChIdx = chIdx;
                            modTargetType = 1; // CUT
                            modRow = 0;
                            modCol = 0;
                            continue;
                        }
                    }

                    if (selectHeld && code == JOY_Y) {
                        savePresetSlot(currentPresetIdx);
                        continue;
                    }

                    if (selectHeld && code == JOY_A) {
                        int maxPages = appCfg.proMode ? 3 : 2;
                        channels[chIdx].page = (channels[chIdx].page + 1) % maxPages;
                        continue;
                    }

                    switch (code) {
                        case JOY_L1:
                            if (curRow == -1 && topBtnIdx == 1) loadPresetSlot(currentPresetIdx - 1);
                            else adjustParam(-step);
                            break;
                        case JOY_R1:
                            if (curRow == -1 && topBtnIdx == 1) loadPresetSlot(currentPresetIdx + 1);
                            else adjustParam(+step);
                            break;

                        case JOY_A:
                            if (curRow == -1) {
                                if (topBtnIdx == 0) {
                                    setupMode = true;
                                    setupItemIdx = 0;
                                    setFlashFrames = 8;
                                } else if (topBtnIdx == 1) {
                                    loadPresetSlot(currentPresetIdx + 1);
                                } else if (topBtnIdx == 2) {
                                    reverbMode = true;
                                    revFlashFrames = 8;
                                } else {
                                    triggerRandomAll();
                                }
                            } else if (curRow == 3) {
                                int maxPages = appCfg.proMode ? 3 : 2;
                                channels[chIdx].page = (channels[chIdx].page + 1) % maxPages;
                            } else {
                                lockDSP();
                                channels[chIdx].active = !channels[chIdx].active;
                                unlockDSP();
                            }
                            break;
                        case JOY_B:
                            lockDSP();
                            channels[chIdx].triggerEnvelope();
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
        if (setFlashFrames > 0) setFlashFrames--;
        if (pstFlashFrames > 0) pstFlashFrames--;
        if (revFlashFrames > 0) revFlashFrames--;

        // --- Рендеринг ---
        const UITheme& th = THEMES[appCfg.themeIdx];
        SDL_LockSurface(screen);
        drawFillRect(screen, 0, 0, SCREEN_W, SCREEN_H, th.bg);

        int scopeH = 112;
        drawRectOutline(screen, 10, 8, SCREEN_W - 20, scopeH, th.grid);
        drawLine(screen, 11, 8 + scopeH / 2, SCREEN_W - 11, 8 + scopeH / 2, th.panelBg);

        drawTextCentered(screen, 72, 15, "NOISEBRICK // V2", th.titleCol, 1);

        {
            float mv = masterVolume.load();
            char volStr[32];
            std::snprintf(volStr, sizeof(volStr), "VOL %d%%  %dBPM", (int)(mv * 100.0f + 0.5f), appCfg.masterBpm);
            drawTextCentered(screen, 72, 26, volStr, th.textMain, 1);
        }

        int prevX = 12;
        int prevY = 8 + scopeH / 2;
        for (int x = 12; x < SCREEN_W - 12; x++) {
            int idx = (scopeWriteIdx + x) % SCREEN_W;
            float valS = scopeBuffer[idx];
            int y = (8 + scopeH / 2) - (int)(valS * (scopeH * 0.42f));
            y = std::clamp(y, 10, 8 + scopeH - 2);
            drawLine(screen, prevX, prevY, x, y, th.scopeCol);
            prevX = x; prevY = y;
        }

        bool modalOpen = (debugMode || setupMode || reverbMode || modChIdx >= 0);

        drawTopButton(screen, SCREEN_W - 332, 13, 64, 22, "SETUP", th.setupCol,
                      (!modalOpen && curRow == -1 && topBtnIdx == 0), setFlashFrames, setupMode);

        char presetLabel[24];
        std::snprintf(presetLabel, sizeof(presetLabel), "< P%02d%s >",
                      currentPresetIdx + 1, presets[currentPresetIdx].used ? "*" : "");
        drawTopButton(screen, SCREEN_W - 262, 13, 82, 22, presetLabel, th.presetCol,
                      (!modalOpen && curRow == -1 && topBtnIdx == 1), pstFlashFrames);

        drawTopButton(screen, SCREEN_W - 174, 13, 56, 22, "RVRB", th.revCol,
                      (!modalOpen && curRow == -1 && topBtnIdx == 2), revFlashFrames,
                      (reverbMode || masterReverb.mix > 0.01f));

        drawTopButton(screen, SCREEN_W - 112, 13, 96, 22, "RANDOM [Y]", th.rndCol,
                      (!modalOpen && curRow == -1 && topBtnIdx == 3), rndFlashFrames);

        if (setupMode) {
            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, th.setupCol);
            drawFillRect(screen, boxX, boxY, boxW, 18, th.setupCol);
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, "SYSTEM SETUP & PREFERENCES", 0xFF111215, 1);

            const char* items[4] = {
                "INTERFACE MODE",
                "COLOR THEME",
                "MASTER TEMPO (SYNC BPM)",
                "HARDWARE & CPU DEBUG MONITOR"
            };
            char vals[4][48];
            std::snprintf(vals[0], 48, "%s", appCfg.proMode ? "PRO (PERLIN + SEQ + ENV)" : "SIMPLE (CLASSIC 2-PAGE)");
            std::snprintf(vals[1], 48, "%s", th.name);
            std::snprintf(vals[2], 48, "%d BPM", appCfg.masterBpm);
            std::snprintf(vals[3], 48, "PRESS [A] TO OPEN");

            for (int i = 0; i < 4; i++) {
                int iy = boxY + 38 + i * 44;
                bool sel = (setupItemIdx == i);
                if (sel) {
                    drawFillRect(screen, boxX + 24, iy - 6, boxW - 48, 30, 0xFF262A34);
                    drawRectOutline(screen, boxX + 24, iy - 6, boxW - 48, 30, th.setupCol);
                }
                drawTextLeft(screen, boxX + 38, iy + 5, items[i], sel ? 0xFFFFFFFF : th.textMain, 1);
                drawTextLeft(screen, boxX + 320, iy + 5, vals[i], sel ? th.setupCol : th.textDim, 1);
            }

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 16,
                             "DPAD U/D:SELECT   L1/R1:CHANGE   A:ACTIVATE   B/Y:CLOSE SETUP",
                             th.setupCol, 1);

        } else if (debugMode) {
            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, 0xFFFFB300);
            drawFillRect(screen, boxX, boxY, boxW, 18, 0xFFFFB300);
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, "HARDWARE, AUDIO & CPU DEBUG MONITOR", 0xFF111215, 1);

            char infoLine1[96];
            std::snprintf(infoLine1, sizeof(infoLine1), "CPU LOAD: SYS %.1f%%  (NOISEBRICK PROCESS: %.1f%%)",
                          cpuMon.sysCpuPct, cpuMon.appCpuPct);
            drawTextLeft(screen, boxX + 12, boxY + 26, infoLine1, 0xFF10B981, 1);

            char infoLine2[96];
            std::snprintf(infoLine2, sizeof(infoLine2), "AUDIO: %s  |  JOY: %s",
                          audioStatusStr, joy ? SDL_JoystickName(0) : "NONE");
            drawTextLeft(screen, boxX + 12, boxY + 40, infoLine2, 0xFF00E5FF, 1);

            char infoLine3[96];
            std::snprintf(infoLine3, sizeof(infoLine3), "LAST BUTTON: %d (%s)", lastBtnCode, lastEventStr.c_str());
            drawTextLeft(screen, boxX + 12, boxY + 54, infoLine3, 0xFFFF4081, 1);

            drawLine(screen, boxX + 10, boxY + 68, boxX + boxW - 10, boxY + 68, th.grid);

            int logY = boxY + 76;
            for (size_t i = 0; i < debugHistory.size(); i++) {
                drawTextLeft(screen, boxX + 14, logY + (int)i * 14, debugHistory[i].c_str(), th.textMain, 1);
            }

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 16,
                             "B:TEST 440HZ TONE   A / SEL+VOL+:CLOSE DEBUG   MENU:EXIT",
                             0xFFFFB300, 1);

        } else if (modChIdx >= 0) {
            SynthChannel& mch = channels[modChIdx];
            ParamModulator* m = getActiveMod();
            Uint32 mAccent = th.ch[modChIdx];

            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, mAccent);
            drawFillRect(screen, boxX, boxY, boxW, 18, mAccent);

            char titleStr[64];
            std::snprintf(titleStr, sizeof(titleStr), "CH %d // %s MOTION ENGINE",
                          modChIdx + 1, (modTargetType == 0) ? "FREQUENCY" : "FILTER CUTOFF");
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, titleStr, 0xFF111215, 1);

            // Верхний ряд параметров окна модулятора
            const char* modeNames[3] = { "MANUAL", "PERLIN", "SEQ" };
            int topY = boxY + 26;

            // Кнопка 0: MODE
            bool sel0 = (modRow == 0 && modCol == 0);
            drawFillRect(screen, boxX + 12, topY, 96, 22, sel0 ? mAccent : 0xFF1E222B);
            drawRectOutline(screen, boxX + 12, topY, 96, 22, sel0 ? 0xFFFFFFFF : mAccent);
            char modeLbl[24];
            std::snprintf(modeLbl, sizeof(modeLbl), "MODE:%s", modeNames[m->mode]);
            drawTextCentered(screen, boxX + 60, topY + 7, modeLbl, sel0 ? 0xFF111215 : 0xFFFFFFFF, 1);

            if (m->mode == MOD_MANUAL) {
                drawTextCentered(screen, SCREEN_W / 2, boxY + 135,
                                 "STATIC MANUAL KNOB MODE (USE L1/R1 TO SWITCH TO PERLIN OR SEQ)",
                                 th.textDim, 1);
            } else if (m->mode == MOD_PERLIN) {
                // График Перлина
                int grX = boxX + 16, grY = boxY + 56, grW = boxW - 32, grH = 80;
                drawFillRect(screen, grX, grY, grW, grH, 0xFF101216);
                drawRectOutline(screen, grX, grY, grW, grH, th.grid);
                int midY = grY + grH / 2;
                drawLine(screen, grX + 1, midY, grX + grW - 2, midY, 0xFF232732);

                double curPos = m->perlinPos;
                float span = 3.5f;
                int pPrevX = grX + 2, pPrevY = midY;
                for (int gx = 0; gx < grW - 4; gx++) {
                    float normX = (float)gx / (float)(grW - 4);
                    double samplePos = curPos - span + normX * span;
                    float val = evalPerlinMod(samplePos, m->perlinScale, m->perlinContrast);
                    int gy = midY - (int)(val * (grH * 0.42f));
                    gy = std::clamp(gy, grY + 2, grY + grH - 3);
                    if (gx > 0) drawLine(screen, pPrevX, pPrevY, grX + 2 + gx, gy, mAccent);
                    pPrevX = grX + 2 + gx;
                    pPrevY = gy;
                }
                drawFillRect(screen, pPrevX - 2, pPrevY - 2, 5, 5, 0xFFFFFFFF);

                const char* pLabels[3] = { "SPEED", "SCALE", "CONTRAST" };
                float pVals[3] = { m->perlinSpeed, m->perlinScale, m->perlinContrast };
                char pValStr[3][16];
                std::snprintf(pValStr[0], 16, "%.2f HZ", m->getPerlinRateHz());
                std::snprintf(pValStr[1], 16, "%d%%", (int)(m->perlinScale * 100));
                std::snprintf(pValStr[2], 16, "%d%%", (int)(m->perlinContrast * 100));

                int spacing = boxW / 3;
                int knobY = boxY + 188;
                for (int k = 0; k < 3; k++) {
                    int kx = boxX + spacing / 2 + k * spacing;
                    drawKnob(screen, kx, knobY, pVals[k], pLabels[k], pValStr[k],
                             mAccent, th.bgArc, th.textMain, (modRow == 0 && modCol == k + 1), true);
                }
            } else if (m->mode == MOD_SEQ) {
                // Верхний ряд настроек секвенсора (колонки 1..5)
                const char* divNames[4] = { "1/4", "1/8", "1/16", "1/32" };
                char seqBtns[5][20];
                std::snprintf(seqBtns[0], 20, "STEPS:%d", m->seqLen);
                std::snprintf(seqBtns[1], 20, "%s", m->seqSync ? "SYNC:BPM" : "FREE:HZ");
                if (m->seqSync) std::snprintf(seqBtns[2], 20, "DIV:%s", divNames[m->seqDivIdx]);
                else std::snprintf(seqBtns[2], 20, "%.1f ST/S", m->getFreeStepsPerSec());
                std::snprintf(seqBtns[3], 20, "RNG:%d OCT", m->seqRangeOct);
                std::snprintf(seqBtns[4], 20, "RAND SEQ");

                int btnWidths[5] = { 76, 80, 84, 84, 84 };
                int curX = boxX + 116;
                for (int b = 0; b < 5; b++) {
                    bool bSel = (modRow == 0 && modCol == b + 1);
                    Uint32 bCol = (b == 4) ? 0xFF10B981 : mAccent;
                    drawFillRect(screen, curX, topY, btnWidths[b], 22, bSel ? bCol : 0xFF1E222B);
                    drawRectOutline(screen, curX, topY, btnWidths[b], 22, bSel ? 0xFFFFFFFF : 0xFF3A3F4D);
                    drawTextCentered(screen, curX + btnWidths[b] / 2, topY + 7, seqBtns[b],
                                     bSel ? 0xFF111215 : th.textMain, 1);
                    curX += btnWidths[b] + 6;
                }

                // Сетка шагов секвенсора (8 или 16 столбиков)
                int gridX = boxX + 16;
                int gridY = boxY + 60;
                int gridW = boxW - 32;
                int gridH = 168;
                drawFillRect(screen, gridX, gridY, gridW, gridH, 0xFF101216);
                drawRectOutline(screen, gridX, gridY, gridW, gridH, th.grid);

                int cellW = gridW / m->seqLen;
                for (int s = 0; s < m->seqLen; s++) {
                    int cx = gridX + s * cellW + 3;
                    int cw = cellW - 6;
                    int ch = gridH - 26;
                    int cy = gridY + 8;

                    bool isStepSel = (modRow == 1 && modCol == s);
                    bool isPlaying = (m->currentStep == s);
                    bool activeStep = m->stepActive[s];

                    // Рамка ячейки
                    Uint32 cellBorder = isStepSel ? 0xFFFFFFFF : (isPlaying ? mAccent : 0xFF262A34);
                    drawRectOutline(screen, cx, cy, cw, ch, cellBorder);
                    if (isStepSel) {
                        drawRectOutline(screen, cx - 1, cy - 1, cw + 2, ch + 2, 0xFFFFFFFF);
                    }

                    // Столбик высоты тона
                    int barH = (int)(m->stepVal[s] * (ch - 6));
                    if (barH < 4) barH = 4;
                    Uint32 barCol = activeStep ? (isPlaying ? 0xFFFFFFFF : mAccent) : 0xFF2D323E;
                    drawFillRect(screen, cx + 2, cy + ch - 2 - barH, cw - 4, barH, barCol);

                    // Индикатор паузы/активности внизу
                    char stNum[8];
                    std::snprintf(stNum, sizeof(stNum), "%d", s + 1);
                    drawTextCentered(screen, cx + cw / 2, cy + ch + 5, stNum,
                                     activeStep ? (isStepSel ? 0xFFFFFFFF : th.textMain) : th.textDim, 1);
                }
            }

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 16,
                             "DPAD:NAV   L1/R1:ADJUST   A:TOGGLE/RUN   B:TRIG   Y / SEL+B:BACK",
                             mAccent, 1);

        } else if (reverbMode) {
            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, th.revCol);
            drawFillRect(screen, boxX, boxY, boxW, 18, th.revCol);
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, "MASTER STEREO REVERB // SCHROEDER-MOD", 0xFF111215, 1);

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
                         th.revCol, th.bgArc, th.textMain, (revKnobIdx == k), (masterReverb.mix > 0.01f));
            }

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 18,
                             "DPAD L/R:SELECT   L1/R1:ADJUST   X:BYPASS/45%   A/Y:CLOSE REVERB",
                             th.revCol, 1);

        } else {
            int colW = (SCREEN_W - 20) / 3;
            int topY = 126;
            int bottomY = SCREEN_H - 22;

            for (int c = 0; c < 3; c++) {
                int x0 = 10 + c * colW;
                SynthChannel& ch = channels[c];
                Uint32 accent = th.ch[c];

                drawRectOutline(screen, x0 + 2, topY, colW - 4, bottomY - topY, th.grid);

                char header[32];
                std::snprintf(header, sizeof(header), "CH %d [%s] P%d", c + 1, ch.active ? "ON" : "MUTE", ch.page + 1);
                if (ch.active) {
                    drawFillRect(screen, x0 + 2, topY, colW - 4, 16, accent);
                    drawTextCentered(screen, x0 + colW / 2, topY + 5, header, 0xFF111215, 1);
                } else {
                    drawTextCentered(screen, x0 + colW / 2, topY + 5, header, th.textDim, 1);
                }

                char valStr[6][16];
                const char* labels[6];
                float vals[6];

                if (ch.page == 0) {
                    labels[0] = "WAVE";
                    labels[1] = (appCfg.proMode && ch.freqMod.mode != MOD_MANUAL) ? "FREQ*" : "FREQ";
                    labels[2] = "TYPE"; labels[3] = "DIST";
                    labels[4] = (appCfg.proMode && ch.cutMod.mode != MOD_MANUAL) ? "CUT*" : "CUT";
                    labels[5] = "VOL";

                    vals[0] = ch.wave;
                    vals[1] = (appCfg.proMode && ch.freqMod.mode != MOD_MANUAL) ? ch.freqMod.smoothedOutput : ch.freq;
                    vals[2] = ch.distType; vals[3] = ch.distAmt;
                    vals[4] = (appCfg.proMode && ch.cutMod.mode != MOD_MANUAL) ? ch.cutMod.smoothedOutput : ch.cutoff;
                    vals[5] = ch.vol;

                    std::snprintf(valStr[0], 16, "%s", WAVE_NAMES[ch.getWaveIndex()]);
                    std::snprintf(valStr[1], 16, "%d HZ", (int)ch.getFreqHz());
                    std::snprintf(valStr[2], 16, "%s", DIST_NAMES[ch.getDistIndex()]);
                    std::snprintf(valStr[3], 16, "%d%%", (int)(ch.distAmt * 100));
                    std::snprintf(valStr[4], 16, "%d%%", (int)(vals[4] * 100));
                    std::snprintf(valStr[5], 16, "%d%%", (int)(ch.vol * 100));
                } else if (ch.page == 1) {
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
                } else {
                    // Страница 3: Вертикальные слайдеры (ATK, DEC, ENV-C, ENV-P, GLIDE, PAN)
                    labels[0] = "ATK";   labels[1] = "DEC";   labels[2] = "ENV-C";
                    labels[3] = "ENV-P"; labels[4] = "GLIDE"; labels[5] = "PAN";

                    vals[0] = ch.atk; vals[1] = ch.dec; vals[2] = ch.envCut;
                    vals[3] = ch.envPitch; vals[4] = ch.glide; vals[5] = ch.pan;

                    std::snprintf(valStr[0], 16, "%dMS", ch.getAtkMs());
                    std::snprintf(valStr[1], 16, "%dMS", ch.getDecMs());
                    std::snprintf(valStr[2], 16, "%d%%", (int)(ch.envCut * 100));
                    std::snprintf(valStr[3], 16, "%d%%", (int)(ch.envPitch * 100));
                    std::snprintf(valStr[4], 16, "%d%%", (int)(ch.glide * 100));
                    int panPct = (int)((ch.pan - 0.5f) * 100.0f);
                    if (panPct == 0) std::snprintf(valStr[5], 16, "C");
                    else if (panPct < 0) std::snprintf(valStr[5], 16, "L%d", -panPct);
                    else std::snprintf(valStr[5], 16, "R%d", panPct);
                }

                if (ch.page < 2) {
                    for (int r = 0; r < 3; r++) {
                        for (int sc = 0; sc < 2; sc++) {
                            int pIdx = r * 2 + sc;
                            int kx = x0 + (sc == 0 ? colW / 4 + 2 : (colW * 3) / 4 - 2);
                            int ky = topY + 58 + r * 92;
                            bool isSel = (curRow >= 0 && curRow <= 2) && (curCol == c * 2 + sc) && (curRow == r);

                            drawKnob(screen, kx, ky, vals[pIdx], labels[pIdx], valStr[pIdx],
                                     accent, th.bgArc, th.textMain, isSel, ch.active);
                        }
                    }
                } else {
                    // Отрисовка 6 вертикальных слайдеров (3 сверху, 3 снизу)
                    int selParam = (curRow >= 0 && curRow <= 2) ? (curRow * 2 + (curCol % 2)) : -1;
                    bool chFocused = ((curCol / 2) == c);

                    for (int sIdx = 0; sIdx < 6; sIdx++) {
                        int sr = sIdx / 3;
                        int sc = sIdx % 3;
                        int sx = x0 + (colW / 6) + sc * (colW / 3);
                        int sy = topY + 78 + sr * 136;
                        bool isSel = chFocused && (selParam == sIdx);

                        drawVSlider(screen, sx, sy, vals[sIdx], labels[sIdx], valStr[sIdx],
                                    accent, th.grid, th.textMain, isSel, ch.active);
                    }
                }

                // Нижние квадратики страниц (2 в SIMPLE, 3 в PRO)
                int pagY = bottomY - 13;
                int centerX = x0 + colW / 2;
                bool pagFocused = (curRow == 3) && ((curCol / 2) == c);
                int numPages = appCfg.proMode ? 3 : 2;
                int totalW = numPages * 14 - 6;
                int startPx = centerX - totalW / 2;

                if (pagFocused) {
                    drawRectOutline(screen, startPx - 5, pagY - 3, totalW + 10, 12, 0xFFFFFFFF);
                }

                for (int p = 0; p < numPages; p++) {
                    int px = startPx + p * 14;
                    if (ch.page == p) drawFillRect(screen, px, pagY, 8, 6, accent);
                    else drawRectOutline(screen, px, pagY, 8, 6, th.textDim);
                }
            }
        }

        // Контекстная нижняя строка подсказок (чистый текст без запрещённых символов)
        if (modChIdx >= 0) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "DPAD:NAV  L1/R1:ADJUST  A:TOGGLE/RAND  B:TRIG  Y / SEL+B:BACK",
                             th.ch[modChIdx], 1);
        } else if (reverbMode) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "DPAD:KNOB  L1/R1:FINE  SEL+L1/R1:FAST  X:TOGGLE 45%  B:TRIG  A:BACK",
                             th.revCol, 1);
        } else if (!debugMode && !setupMode && curRow == -1 && topBtnIdx == 1) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "L1/R1:CHANGE PRESET   SEL+Y:SAVE PRESET   A:LOAD NEXT   DPAD:NAV",
                             th.presetCol, 1);
        } else if (!debugMode && !setupMode && appCfg.proMode && channels[curCol / 2].page == 0 &&
                   ((curRow == 0 && (curCol % 2) == 1) || (curRow == 2 && (curCol % 2) == 0))) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "SEL+B:PERLIN/SEQ MODULATOR   L1/R1:ADJUST   A:MUTE   X:RND-CH   Y:RND-ALL",
                             th.ch[curCol / 2], 1);
        } else {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "SEL+A:PAGE  SEL+Y:SAVE-PST  SEL+DPAD:PST  A:MUTE  B:TRIG  X:RND-CH  Y:RND-ALL",
                             th.textDim, 1);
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

