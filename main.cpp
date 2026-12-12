#include <SDL/SDL.h>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <vector>
#include <string>
#include <algorithm>
#include <atomic>
#include <thread>
#include <fcntl.h>
#include <unistd.h>
#include <linux/input.h>
#include <dirent.h>

// Управление аппаратной подсветкой экрана RG35XX для режима плеера
struct BacklightManager {
    char brightnessPath[256] = {0};
    int savedBrightness = 128;
    bool found = false;

    void init() {
        DIR* dir = opendir("/sys/class/backlight");
        if (!dir) return;
        struct dirent* ent;
        while ((ent = readdir(dir)) != nullptr) {
            if (ent->d_name[0] == '.') continue;
            std::snprintf(brightnessPath, sizeof(brightnessPath), "/sys/class/backlight/%s/brightness", ent->d_name);
            FILE* f = std::fopen(brightnessPath, "r");
            if (f) {
                if (std::fscanf(f, "%d", &savedBrightness) == 1 && savedBrightness > 0) {
                    found = true;
                }
                std::fclose(f);
                if (found) break;
            }
        }
        closedir(dir);
    }

    void setOff() {
        if (!found) return;
        FILE* f = std::fopen(brightnessPath, "r");
        if (f) {
            int cur = 0;
            if (std::fscanf(f, "%d", &cur) == 1 && cur > 0) savedBrightness = cur;
            std::fclose(f);
        }
        f = std::fopen(brightnessPath, "w");
        if (f) {
            std::fprintf(f, "0\n");
            std::fclose(f);
        }
    }

    void restore() {
        if (!found) return;
        FILE* f = std::fopen(brightnessPath, "w");
        if (f) {
            std::fprintf(f, "%d\n", std::max(20, savedBrightness));
            std::fclose(f);
        }
    }
};

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Разрешение экрана Anbernic RG35XX
const int SCREEN_W = 640;
const int SCREEN_H = 480;

// Аудио параметры
const int SAMPLE_RATE = 44100;
const int BUFFER_SIZE = 512;
const int MAX_DELAY_SAMPLES = SAMPLE_RATE * 2;
const int NUM_PRESETS = 100;
const int OLD_NUM_PRESETS = 15;

// Проверенные коды кнопок SDL для Anbernic RG35XX
enum RgButtons {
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

// Цветовые темы (ORION N5 + MONO CHARCOAL)
struct UITheme {
    const char* name;
    Uint32 bg;
    Uint32 panelBg;
    Uint32 grid;
    Uint32 textMain;
    Uint32 textDim;
    Uint32 titleCol;
    Uint32 ch[3];
    Uint32 bgArc;
    Uint32 scopeCol;
    Uint32 focusCol;
    Uint32 setupCol;
    Uint32 presetCol;
    Uint32 revCol;
    Uint32 rndCol;
};

const UITheme THEMES[2] = {
    {
        "ORION N5",
        0xFF151618, // bg: глубокий матовый тёмно-серый
        0xFF1E2024, // panelBg: тёмно-серая подложка окон
        0xFF363940, // grid: неяркий спокойный серый для рамок
        0xFFC4C8CE, // textMain: нейтральный светло-серый текст
        0xFF686D76, // textDim: приглушённый серый
        0xFF9EA3AC, // titleCol: спокойный серый заголовок
        { 0xFFF26430, 0xFFE0823D, 0xFFBA5832 }, // CH1..CH3: 3 оттенка оранжевого
        0xFF282B30, // bgArc: тёмно-серая подложка дуг
        0xFF7EA88E, // scopeCol: шалфейно-мятный осциллограф
        0xFF7EA88E, // focusCol: шалфейно-мятная рамка выделения
        0xFFF26430, // setupCol: оранжевая активация SETUP
        0xFF7EA88E, // presetCol: шалфейно-мятная вспышка при сохранении пресета
        0xFFF26430, // revCol: оранжевая активация RVRB
        0xFFF26430  // rndCol: оранжевая активация RANDOM
    },
    {
        "MONO CHARCOAL",
        0xFF101113, 0xFF181A1E, 0xFF2A2D34, 0xFFD4D7DD, 0xFF5C616B, 0xFF9BA1AC,
        { 0xFFC8CCD4, 0xFF9EA4B0, 0xFF787E8A },
        0xFF22252B, 0xFFB0B6C0, 0xFFE6E8EE,
        0xFFB8BEC8, 0xFF9AA0AA, 0xFFA8AEB8, 0xFFD0D4DC
    }
};

// Цвета осциллографа
const char* SCOPE_COLOR_NAMES[6] = { "THEME", "CYAN", "GREEN", "AMBER", "PINK", "WHITE" };
const Uint32 SCOPE_CUSTOM_COLS[6] = { 0, 0xFF00E5FF, 0xFF10B981, 0xFFFFB000, 0xFFFF2A85, 0xFFFFFFFF };

// Режимы выходной громкости для наушников / динамика
const char* GAIN_MODE_NAMES[3] = { "LOW (16 OHM)", "MED (STUDIO)", "HIGH (SPEAKER)" };
const float GAIN_MODE_MULTS[3] = { 0.25f, 0.55f, 1.00f };

// Архетипы умного рандома (5 режимов без PERC)
enum RandomArchetype {
    RND_FREE = 0,
    RND_DRONE,
    RND_BASS,
    RND_PAD,
    RND_NOISE,
    RND_COUNT
};
const char* RND_ARCH_NAMES[RND_COUNT] = {
    "FREE (WILD)", "DRONE (DARK)", "BASS (ACID)", "PAD (AMBIENT)", "NOISE (IND)"
};

// Типы мультирежимного фильтра
enum FilterMode {
    FLT_LP = 0,
    FLT_BP = 1,
    FLT_HP = 2,
    FLT_COUNT = 3
};
const char* FLT_NAMES[FLT_COUNT] = { "LP", "BP", "HP" };

const char* WAVE_NAMES[] = { "SIN", "TRI", "SAW", "SQR", "PLS", "NOI", "PNK", "MTL" };
const int WAVE_COUNT = 8;

const char* DIST_NAMES[] = { "SOFT", "HARD", "FOLD", "BITS", "SRAT", "RING" };
const int DIST_COUNT = 6;

// Музыкальные лады (Audiomodern Riffer style)
enum ScaleType {
    SCALE_FREE = 0,
    SCALE_CHROM,
    SCALE_MAJOR,
    SCALE_MINOR,
    SCALE_PENTA,
    SCALE_DORIAN,
    SCALE_PHRYG,
    SCALE_COUNT
};

const char* SCALE_NAMES[SCALE_COUNT] = {
    "FREE", "CHROM", "MAJOR", "MINOR", "PENTA", "DORIAN", "PHRYG"
};

const char* NOTE_NAMES[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

const int SCALE_INTERVALS[SCALE_COUNT][12] = {
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11},
    {0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0},
    {0, 2, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0},
    {0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0},
    {0, 2, 3, 5, 7, 9, 10, 0, 0, 0, 0, 0},
    {0, 1, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0}
};
const int SCALE_SIZES[SCALE_COUNT] = { 12, 12, 7, 7, 5, 7, 7 };

// === [PART 1B START] ===
inline float quantizeStepToFreqNorm(float stepVal, float baseFreqNorm, int rangeOct, int scaleType, int rootNote, int* outMidiNote = nullptr) {
    float baseHz = 30.0f * std::pow(66.666f, baseFreqNorm);
    float baseMidi = 69.0f + 12.0f * std::log2(std::max(16.0f, baseHz) / 440.0f);

    if (scaleType == SCALE_FREE) {
        float targetHz = baseHz * std::pow(2.0f, (stepVal - 0.5f) * 2.0f * (float)rangeOct);
        targetHz = std::clamp(targetHz, 20.0f, 8000.0f);
        if (outMidiNote) {
            *outMidiNote = (int)std::round(69.0f + 12.0f * std::log2(targetHz / 440.0f));
        }
        return std::clamp(std::log(targetHz / 30.0f) / std::log(66.666f), 0.0f, 1.0f);
    }

    int baseOct = (int)std::floor((baseMidi - (float)rootNote) / 12.0f);
    int rootMidi = baseOct * 12 + rootNote;

    int degPerOct = SCALE_SIZES[scaleType];
    int totalSteps = degPerOct * rangeOct;
    int idx = (int)std::round(stepVal * (float)totalSteps);
    idx = std::clamp(idx, 0, totalSteps);

    int octOffset = idx / degPerOct;
    int degInOct  = idx % degPerOct;
    int midiNote  = rootMidi + octOffset * 12 + SCALE_INTERVALS[scaleType][degInOct];
    midiNote = std::clamp(midiNote, 12, 115);

    if (outMidiNote) *outMidiNote = midiNote;

    float targetHz = 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
    return std::clamp(std::log(targetHz / 30.0f) / std::log(66.666f), 0.0f, 1.0f);
}

inline void formatMidiNote(int midi, char* outBuf, size_t bufSz) {
    int m = std::clamp(midi, 0, 127);
    int noteIdx = m % 12;
    int octave  = (m / 12) - 1;
    std::snprintf(outBuf, bufSz, "%s%d", NOTE_NAMES[noteIdx], octave);
}

// Встроенный пиксельный шрифт 5x7
struct Glyph { char c; uint8_t cols[5]; };
static const Glyph FONT_5X7[] = {
    {' ', {0x00,0x00,0x00,0x00,0x00}}, {'-', {0x08,0x08,0x08,0x08,0x08}},
    {'.', {0x00,0x60,0x60,0x00,0x00}}, {':', {0x00,0x36,0x36,0x00,0x00}},
    {'/', {0x20,0x10,0x08,0x04,0x02}}, {'%', {0x62,0x64,0x08,0x13,0x23}},
    {'+', {0x08,0x08,0x3E,0x08,0x08}}, {'=', {0x14,0x14,0x14,0x14,0x14}},
    {'!', {0x00,0x00,0x5F,0x00,0x00}}, {'*', {0x14,0x08,0x3E,0x08,0x14}},
    {'#', {0x14,0x7F,0x14,0x7F,0x14}}, {'(', {0x00,0x1C,0x22,0x41,0x00}},
    {')', {0x00,0x41,0x22,0x1C,0x00}}, {'[', {0x00,0x7F,0x41,0x41,0x00}},
    {']', {0x00,0x41,0x41,0x7F,0x00}}, {'<', {0x08,0x14,0x22,0x41,0x00}},
    {'>', {0x00,0x41,0x22,0x14,0x08}},
    {'0', {0x3E,0x51,0x49,0x45,0x3E}}, {'1', {0x00,0x42,0x7F,0x40,0x00}},
    {'2', {0x42,0x61,0x51,0x49,0x46}}, {'3', {0x21,0x41,0x45,0x4B,0x31}},
    {'4', {0x18,0x14,0x12,0x7F,0x10}}, {'5', {0x27,0x45,0x45,0x45,0x39}},
    {'6', {0x3C,0x4A,0x49,0x49,0x30}}, {'7', {0x01,0x71,0x09,0x05,0x03}},
    {'8', {0x36,0x49,0x49,0x49,0x36}}, {'9', {0x06,0x49,0x49,0x29,0x1E}},
    {'A', {0x7E,0x11,0x11,0x11,0x7E}}, {'B', {0x7F,0x49,0x49,0x49,0x36}},
    {'C', {0x3E,0x41,0x41,0x41,0x22}}, {'D', {0x7F,0x41,0x41,0x22,0x1C}},
    {'E', {0x7F,0x49,0x49,0x49,0x41}}, {'F', {0x7F,0x09,0x09,0x09,0x01}},
    {'G', {0x3E,0x41,0x49,0x49,0x7A}}, {'H', {0x7F,0x08,0x08,0x08,0x7F}},
    {'I', {0x00,0x41,0x7F,0x41,0x00}}, {'J', {0x20,0x40,0x41,0x3F,0x01}},
    {'K', {0x7F,0x08,0x14,0x22,0x41}}, {'L', {0x7F,0x40,0x40,0x40,0x40}},
    {'M', {0x7F,0x02,0x0C,0x02,0x7F}}, {'N', {0x7F,0x04,0x08,0x10,0x7F}},
    {'O', {0x3E,0x41,0x41,0x41,0x3E}}, {'P', {0x7F,0x09,0x09,0x09,0x06}},
    {'Q', {0x3E,0x41,0x51,0x21,0x5E}}, {'R', {0x7F,0x09,0x19,0x29,0x46}},
    {'S', {0x46,0x49,0x49,0x49,0x31}}, {'T', {0x01,0x01,0x7F,0x01,0x01}},
    {'U', {0x3F,0x40,0x40,0x40,0x3F}}, {'V', {0x1F,0x20,0x40,0x20,0x1F}},
    {'W', {0x3F,0x40,0x38,0x40,0x3F}}, {'X', {0x63,0x14,0x08,0x14,0x63}},
    {'Y', {0x07,0x08,0x70,0x08,0x07}}, {'Z', {0x61,0x51,0x49,0x45,0x43}}
};

inline float hash1D(int x) {
    uint32_t n = (uint32_t)x * 1597334677U;
    n = (n ^ (n >> 16)) * 2246822519U;
    n = (n ^ (n >> 13)) * 3266489917U;
    n ^= (n >> 16);
    return (float)(n & 0xFFFF) / 32768.0f - 1.0f;
}

inline float perlin1D(double x) {
    int xi = (int)std::floor(x);
    float xf = (float)(x - (double)xi);
    float u = xf * xf * xf * (xf * (xf * 6.0f - 15.0f) + 10.0f);
    float g0 = hash1D(xi) * xf;
    float g1 = hash1D(xi + 1) * (xf - 1.0f);
    return (g0 + u * (g1 - g0)) * 1.45f;
}

inline float evalPerlinMod(double pos, float scale, float contrast) {
    float n1 = perlin1D(pos);
    float n2 = perlin1D(pos * 2.13 + 17.3) * 0.45f;
    float raw = n1 * (1.0f - scale * 0.45f) + n2 * scale;
    float gain = 0.65f + contrast * 2.2f;
    return std::tanh(raw * gain);
}

struct CpuMonitor {
    unsigned long long prevTotal = 0;
    unsigned long long prevIdle = 0;
    unsigned long long prevProc = 0;
    float sysCpuPct = 0.0f;
    float appCpuPct = 0.0f;
    Uint32 lastCheckMs = 0;

    void update() {
        Uint32 now = SDL_GetTicks();
        if (now - lastCheckMs < 1000 && lastCheckMs != 0) return;
        lastCheckMs = now;

        unsigned long long user = 0, nice = 0, sys = 0, idle = 0, iowait = 0, irq = 0, softirq = 0;
        FILE* fStat = std::fopen("/proc/stat", "r");
        if (fStat) {
            if (std::fscanf(fStat, "cpu %llu %llu %llu %llu %llu %llu %llu",
                            &user, &nice, &sys, &idle, &iowait, &irq, &softirq) >= 4) {
                unsigned long long total = user + nice + sys + idle + iowait + irq + softirq;
                unsigned long long idleAll = idle + iowait;
                if (prevTotal > 0 && total > prevTotal) {
                    unsigned long long dTotal = total - prevTotal;
                    unsigned long long dIdle = idleAll - prevIdle;
                    sysCpuPct = std::clamp(100.0f * (float)(dTotal - dIdle) / (float)dTotal, 0.0f, 100.0f);
                }

                unsigned long long utime = 0, stime = 0;
                FILE* fSelf = std::fopen("/proc/self/stat", "r");
                if (fSelf) {
                    char buf[512];
                    if (std::fgets(buf, sizeof(buf), fSelf)) {
                        char* rparen = std::strrchr(buf, ')');
                        if (rparen) {
                            std::sscanf(rparen + 2,
                                        "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu",
                                        &utime, &stime);
                            unsigned long long procTotal = utime + stime;
                            if (prevProc > 0 && total > prevTotal && procTotal >= prevProc) {
                                appCpuPct = std::clamp(100.0f * (float)(procTotal - prevProc) / (float)(total - prevTotal), 0.0f, 100.0f);
                            }
                            prevProc = procTotal;
                        }
                    }
                    std::fclose(fSelf);
                }

                prevTotal = total;
                prevIdle = idleAll;
            }
            std::fclose(fStat);
        }
    }
};
// === [PART 2A START] ===
enum ModMode {
    MOD_MANUAL = 0,
    MOD_PERLIN = 1,
    MOD_SEQ    = 2
};

// Состояния шага секвенсора: 0=MUTE, 1=100%, 2=75%, 3=50%
enum StepProbMode {
    STEP_MUTE = 0,
    STEP_100  = 1,
    STEP_75   = 2,
    STEP_50   = 3
};

struct ParamModulator {
    int mode = MOD_MANUAL;

    // Параметры Перлина
    float perlinSpeed    = 0.25f;
    float perlinScale    = 0.35f;
    float perlinContrast = 0.50f;
    float perlinDepth    = 0.45f; // глубина воздействия (по умолчанию 45%, в автомиксе <= 10%)
    double perlinPos     = 0.0;

    // Параметры секвенсора (Audiomodern Riffer style)
    int seqLen        = 8;     // 8 или 16 шагов
    bool seqSync      = true;  // true = SYNC (BPM), false = FREE (Hz)
    int seqDivIdx     = 2;     // 0: 1/4, 1: 1/8, 2: 1/16, 3: 1/32
    float seqFreeRate = 0.35f; // 0.5 .. 20 шагов/сек
    int seqRangeOct   = 2;     // 1, 2 или 3 октавы
    int seqScale      = SCALE_PENTA;
    int seqRoot       = 0;

    int stepProb[16]; // 0=MUTE, 1=100%, 2=75%, 3=50%
    float stepVal[16];

    // Рантайм-состояние
    int currentStep         = 0;
    double freeStepPhase    = 0.0;
    int lastSyncStep        = -1;
    float currentOutput     = 0.5f;
    float smoothedOutput    = 0.5f;
    bool stepJustTriggered  = false;
    bool currentStepPlaying = false;

    void init(double seedOffset) {
        mode = MOD_MANUAL;
        perlinSpeed = 0.25f;
        perlinScale = 0.35f;
        perlinContrast = 0.50f;
        perlinDepth = 0.45f;
        perlinPos = seedOffset;

        seqLen = 8;
        seqSync = true;
        seqDivIdx = 2;
        seqFreeRate = 0.35f;
        seqRangeOct = 2;
        seqScale = SCALE_PENTA;
        seqRoot = 0;

        for (int i = 0; i < 16; i++) {
            stepProb[i] = STEP_100;
            stepVal[i] = 0.5f;
        }
        currentStep = 0;
        freeStepPhase = 0.0;
        lastSyncStep = -1;
        currentOutput = 0.5f;
        smoothedOutput = 0.5f;
        stepJustTriggered = false;
        currentStepPlaying = false;
    }

    float getPerlinRateHz() const {
        return 0.04f + std::pow(perlinSpeed, 2.0f) * 8.0f;
    }

    float getFreeStepsPerSec() const {
        return 0.5f + std::pow(seqFreeRate, 1.8f) * 19.5f;
    }

    int getTotalScaleSteps() const {
        if (seqScale == SCALE_FREE) return 24;
        return SCALE_SIZES[seqScale] * seqRangeOct;
    }

    void nudgeStepDegree(int stepIdx, int dir) {
        int total = std::max(1, getTotalScaleSteps());
        int curIdx = (int)std::round(stepVal[stepIdx] * (float)total);
        curIdx = std::clamp(curIdx + dir, 0, total);
        stepVal[stepIdx] = (float)curIdx / (float)total;
    }

    void randomizeSeq() {
        int total = std::max(1, getTotalScaleSteps());
        for (int i = 0; i < 16; i++) {
            int r = rand() % 100;
            if (r < 22) stepProb[i] = STEP_MUTE;
            else if (r < 40) stepProb[i] = STEP_50;
            else if (r < 58) stepProb[i] = STEP_75;
            else stepProb[i] = STEP_100;

            int degIdx = rand() % (total + 1);
            stepVal[i] = (float)degIdx / (float)total;
        }
        stepProb[0] = STEP_100;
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
    int seqScale;
    int seqRoot;
    int stepProb[16];
    float stepVal[16];
};

struct ReverbParams {
    float size;
    float damp;
    float mod;
    float mix;
    float chorus;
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

    float atk;
    float dec;
    float envCut;
    float envPitch;
    float glide;
    float pan;

    int filterMode;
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

// Постоянный стереоревербератор Шрёдера + аналоговый BBD-хорус
struct StereoReverb {
    float size   = 0.65f;
    float damp   = 0.45f;
    float mod    = 0.25f;
    float mix    = 0.0f;
    float chorus = 0.0f;

    static constexpr int NUM_COMBS = 4;
    static constexpr int NUM_ALLPASS = 2;
    static constexpr int CHORUS_BUF_LEN = 2048;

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

    std::vector<float> chorusBufL;
    std::vector<float> chorusBufR;
    int chorusWriteIdx = 0;
    double chorusPhase = 0.0;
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
        chorusBufL.assign(CHORUS_BUF_LEN, 0.0f);
        chorusBufR.assign(CHORUS_BUF_LEN, 0.0f);
        chorusWriteIdx = 0;
        chorusPhase = 0.0;
    }

    void process(float inL, float inR, float& outL, float& outR) {
        // 1. Аналоговый BBD-хорус (Juno-style)
        float chL = inL;
        float chR = inR;
        if (chorus > 0.005f) {
            chorusPhase += 0.42 / SAMPLE_RATE;
            if (chorusPhase >= 1.0) chorusPhase -= 1.0;

            float lfo1 = std::sin(chorusPhase * 2.0 * M_PI);
            float lfo2 = std::cos(chorusPhase * 2.0 * M_PI);

            float delaySamplesL = 320.0f + lfo1 * (95.0f * chorus);
            float delaySamplesR = 360.0f - lfo2 * (95.0f * chorus);

            chorusBufL[chorusWriteIdx] = inL;
            chorusBufR[chorusWriteIdx] = inR;

            auto readInterp = [&](const std::vector<float>& buf, float dSamp) -> float {
                float rPos = (float)chorusWriteIdx - dSamp;
                while (rPos < 0.0f) rPos += (float)CHORUS_BUF_LEN;
                int i0 = (int)rPos % CHORUS_BUF_LEN;
                int i1 = (i0 + 1) % CHORUS_BUF_LEN;
                float frac = rPos - std::floor(rPos);
                return buf[i0] * (1.0f - frac) + buf[i1] * frac;
            };

            float wetChL = readInterp(chorusBufL, delaySamplesL);
            float wetChR = readInterp(chorusBufR, delaySamplesR);

            float chMix = chorus * 0.55f;
            chL = inL * (1.0f - chMix * 0.3f) + wetChR * chMix;
            chR = inR * (1.0f - chMix * 0.3f) + wetChL * chMix;

            if (++chorusWriteIdx >= CHORUS_BUF_LEN) chorusWriteIdx = 0;
        }

        // 2. Стереоревербератор Шрёдера
        if (mix <= 0.001f) {
            outL = chL;
            outR = chR;
            return;
        }

        modPhase += 0.65 / SAMPLE_RATE;
        if (modPhase >= 1.0) modPhase -= 1.0;
        float modOffset = std::sin(modPhase * 2.0 * M_PI) * (mod * 14.0f);

        float inputMono = (chL + chR) * 0.25f;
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
        outL = chL * dry + accL * wet;
        outR = chR * dry + accR * wet;
    }
};
// === [PART 2B START] ===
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
    float atk;
    float dec;
    float envCut;
    float envPitch;
    float glide;
    float pan;

    int filterMode;     // 0=LP, 1=BP, 2=HP
    bool active;
    bool prevActive;
    float gateEnv;      // Плавная S-огибающая включения канала (без щелчков)
    float smoothedVol;  // Плавный интерполятор громкости канала
    float trigEnv;
    bool envAttackPhase;
    int page;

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

        filterMode = FLT_LP;
        active = (idx == 0);
        prevActive = active;
        gateEnv = active ? 1.0f : 0.0f;
        smoothedVol = vol;
        trigEnv = 0.0f;
        envAttackPhase = false;
        page = 0;

        freqMod.init(idx * 37.3);
        cutMod.init(idx * 81.7 + 19.1);
        cutMod.seqScale = SCALE_FREE;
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
        d.seqScale = m.seqScale;
        d.seqRoot = m.seqRoot;
        for (int i = 0; i < 16; i++) {
            d.stepProb[i] = m.stepProb[i];
            d.stepVal[i] = m.stepVal[i];
        }
        return d;
    }

    static void unpackMod(ParamModulator& m, const ModPresetData& d) {
        m.mode = d.mode;
        m.perlinSpeed = d.perlinSpeed;
        m.perlinScale = d.perlinScale;
        m.perlinContrast = d.perlinContrast;
        m.perlinDepth = 0.45f;
        m.seqLen = (d.seqLen == 16) ? 16 : 8;
        m.seqSync = d.seqSync;
        m.seqDivIdx = std::clamp(d.seqDivIdx, 0, 3);
        m.seqFreeRate = d.seqFreeRate;
        m.seqRangeOct = std::clamp(d.seqRangeOct, 1, 3);
        m.seqScale = std::clamp(d.seqScale, 0, SCALE_COUNT - 1);
        m.seqRoot = std::clamp(d.seqRoot, 0, 11);
        for (int i = 0; i < 16; i++) {
            m.stepProb[i] = std::clamp(d.stepProb[i], 0, 3);
            m.stepVal[i] = d.stepVal[i];
        }
    }

    ChannelPresetData toPreset() const {
        return {
            wave, freq, distType, distAmt, cutoff, vol,
            res, lfoRate, lfoDepth, delayTime, delayFb, delayMix,
            atk, dec, envCut, envPitch, glide, pan, filterMode, active,
            packMod(freqMod), packMod(cutMod)
        };
    }

    void fromPreset(const ChannelPresetData& d) {
        wave = d.wave; freq = d.freq; distType = d.distType;
        distAmt = d.distAmt; cutoff = d.cutoff; vol = d.vol;
        res = d.res; lfoRate = d.lfoRate; lfoDepth = d.lfoDepth;
        delayTime = d.delayTime; delayFb = d.delayFb; delayMix = d.delayMix;
        atk = d.atk; dec = d.dec; envCut = d.envCut;
        envPitch = d.envPitch; glide = d.glide; pan = d.pan;
        filterMode = std::clamp(d.filterMode, 0, FLT_COUNT - 1);
        active = d.active;
        unpackMod(freqMod, d.freqMod);
        unpackMod(cutMod, d.cutMod);
    }

    void triggerEnvelope() {
        envAttackPhase = true;
    }

    int getWaveIndex() const {
        int idx = (int)(wave * WAVE_COUNT);
        return (idx >= WAVE_COUNT) ? WAVE_COUNT - 1 : (idx < 0 ? 0 : idx);
    }

    int getDistIndex() const {
        int idx = (int)(distType * DIST_COUNT);
        return (idx >= DIST_COUNT) ? DIST_COUNT - 1 : (idx < 0 ? 0 : idx);
    }

    float getFreqHz() const {
        return 30.0f * std::pow(66.666f, freq);
    }

    float getLfoHz() const {
        return 0.1f * std::pow(250.0f, lfoRate);
    }

    int getDelayMs() const {
        return 20 + (int)(delayTime * 980.0f);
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

struct AppConfig {
    bool proMode       = true;
    int themeIdx       = 0;
    int masterBpm      = 120;
    int scopeStyle     = 0; // 0 = LINES, 1 = DOTS
    int scopeColorIdx  = 0; // 0 = THEME, 1..5 = custom
    int outputGainMode = 0; // 0 = LOW (16 OHM), 1 = MED, 2 = HIGH
    int rndArchetype   = RND_FREE;
};
AppConfig appCfg;

// Настройки бесконечного микса (сохраняются в отдельный текстовый automix.cfg)
struct AutoMixConfig {
    int presetHoldSec   = 60;  // 30 .. 180 сек (0.5 .. 3.0 мин)
    bool bpmDrift       = false;
    int crossfadeSec    = 6;   // 3 .. 14 сек на ввод/вывод канала
    int settleSec       = 12;  // 10 .. 15 сек паузы после ввода каналов
    int cutSweepMinSec  = 6;   // 6 .. 12 сек
    int cutSweepMaxSec  = 20;  // 12 .. 20 сек
    int cutRangePct     = 18;  // 5 .. 35% диапазон отклонения фильтра от исходного значения
    int freqModMinSec   = 8;   // 8 .. 14 сек
    int freqModMaxSec   = 20;  // 14 .. 20 сек
    int freqDepthPct    = 8;   // 2 .. 10% макс. амплитуда Перлина на частоте
};
AutoMixConfig mixCfg;

void saveAutoMixConfig() {
    FILE* f = std::fopen("automix.cfg", "w");
    if (!f) return;
    std::fprintf(f, "# NoiseBrick 2.0 Endless Mix Configuration\n");
    std::fprintf(f, "preset_hold_sec = %d\n", mixCfg.presetHoldSec);
    std::fprintf(f, "bpm_drift = %d\n", mixCfg.bpmDrift ? 1 : 0);
    std::fprintf(f, "crossfade_sec = %d\n", mixCfg.crossfadeSec);
    std::fprintf(f, "settle_sec = %d\n", mixCfg.settleSec);
    std::fprintf(f, "cut_sweep_min = %d\n", mixCfg.cutSweepMinSec);
    std::fprintf(f, "cut_sweep_max = %d\n", mixCfg.cutSweepMaxSec);
    std::fprintf(f, "cut_range_pct = %d\n", mixCfg.cutRangePct);
    std::fprintf(f, "freq_mod_min = %d\n", mixCfg.freqModMinSec);
    std::fprintf(f, "freq_mod_max = %d\n", mixCfg.freqModMaxSec);
    std::fprintf(f, "freq_depth_pct = %d\n", mixCfg.freqDepthPct);
    std::fclose(f);
}

void loadAutoMixConfig() {
    FILE* f = std::fopen("automix.cfg", "r");
    if (!f) {
        saveAutoMixConfig();
        return;
    }
    char line[128];
    while (std::fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char key[64];
        int val = 0;
        if (std::sscanf(line, " %63[^= ] = %d", key, &val) == 2) {
            if (std::strcmp(key, "preset_hold_sec") == 0) mixCfg.presetHoldSec = std::clamp(val, 30, 180);
            else if (std::strcmp(key, "bpm_drift") == 0) mixCfg.bpmDrift = (val != 0);
            else if (std::strcmp(key, "crossfade_sec") == 0) mixCfg.crossfadeSec = std::clamp(val, 3, 15);
            else if (std::strcmp(key, "settle_sec") == 0) mixCfg.settleSec = std::clamp(val, 10, 15);
            else if (std::strcmp(key, "cut_sweep_min") == 0) mixCfg.cutSweepMinSec = std::clamp(val, 4, 15);
            else if (std::strcmp(key, "cut_sweep_max") == 0) mixCfg.cutSweepMaxSec = std::clamp(val, 8, 25);
            else if (std::strcmp(key, "cut_range_pct") == 0) mixCfg.cutRangePct = std::clamp(val, 5, 40);
            else if (std::strcmp(key, "freq_mod_min") == 0) mixCfg.freqModMinSec = std::clamp(val, 6, 15);
            else if (std::strcmp(key, "freq_mod_max") == 0) mixCfg.freqModMaxSec = std::clamp(val, 10, 25);
            else if (std::strcmp(key, "freq_depth_pct") == 0) mixCfg.freqDepthPct = std::clamp(val, 1, 10);
        }
    }
    std::fclose(f);
}

float scopeBuffer[SCREEN_W];
int scopeWriteIdx = 0;

std::atomic<float> masterVolume{0.25f};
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
    FILE* f = std::fopen("noisebrick.cfg", "wb");
    if (f) {
        float mv = masterVolume.load();
        std::fwrite(&mv, sizeof(float), 1, f);
        std::fwrite(&appCfg, sizeof(AppConfig), 1, f);
        ReverbParams rp = { masterReverb.size, masterReverb.damp, masterReverb.mod, masterReverb.mix, masterReverb.chorus };
        std::fwrite(&rp, sizeof(ReverbParams), 1, f);
        std::fclose(f);
    }
}

void loadConfig() {
FILE* f = std::fopen("noisebrick.cfg", "rb");
if (f) {
float mv = 0.25f;
if (std::fread(&mv, sizeof(float), 1, f) == 1) {
masterVolume.store(std::clamp(mv, 0.0f, 1.0f));
}
AppConfig loadedCfg;
if (std::fread(&loadedCfg, sizeof(AppConfig), 1, f) == 1) {
loadedCfg.themeIdx       = std::clamp(loadedCfg.themeIdx, 0, 1);
loadedCfg.masterBpm      = std::clamp(loadedCfg.masterBpm, 60, 240);
loadedCfg.scopeStyle     = std::clamp(loadedCfg.scopeStyle, 0, 1);
loadedCfg.scopeColorIdx  = std::clamp(loadedCfg.scopeColorIdx, 0, 5);
loadedCfg.outputGainMode = std::clamp(loadedCfg.outputGainMode, 0, 2);
loadedCfg.rndArchetype   = std::clamp(loadedCfg.rndArchetype, 0, RND_COUNT - 1);
appCfg = loadedCfg;
}
ReverbParams rp;
if (std::fread(&rp, sizeof(ReverbParams), 1, f) == 1) {
masterReverb.size   = std::clamp(rp.size, 0.0f, 1.0f);
masterReverb.damp   = std::clamp(rp.damp, 0.0f, 1.0f);
masterReverb.mod    = std::clamp(rp.mod, 0.0f, 1.0f);
masterReverb.mix    = std::clamp(rp.mix, 0.0f, 1.0f);
masterReverb.chorus = std::clamp(rp.chorus, 0.0f, 1.0f);
}
std::fclose(f);
}
}
void savePresetsToFile() {
FILE* f = std::fopen("noisebrick_presets.dat", "wb");
if (f) {
std::fwrite(presets, sizeof(PresetSlot), NUM_PRESETS, f);
std::fclose(f);
}
}
void loadPresetsFromFile() {
std::memset(presets, 0, sizeof(presets));
FILE* f = std::fopen("noisebrick_presets.dat", "rb");
if (f) {
std::fseek(f, 0, SEEK_END);
long sz = std::ftell(f);
std::fseek(f, 0, SEEK_SET);
int countToRead = (sz < (long)(sizeof(PresetSlot) * NUM_PRESETS)) ? OLD_NUM_PRESETS : NUM_PRESETS;
if (std::fread(presets, sizeof(PresetSlot), countToRead, f) > 0) {
// Загружены слоты (включая автоматическую миграцию старых 15 пресетов)
}
std::fclose(f);
}
}

// Генерация тембра для одного канала по выбранному архетипу (без изменения masterReverb)
void applySmartRandomChannel(int idx, int archetype) {
    SynthChannel& ch = channels[idx];
    // Мягкий сброс внутренних состояний при ручном рандоме
    ch.svfLow = 0.0f;
    ch.svfBand = 0.0f;

    auto rndF = []() -> float { return (float)rand() / (float)RAND_MAX; };

    if (archetype == RND_DRONE) {
        // Тёмные гудящие дроны: пилы, импульсы, розовый шум, низкий регистр, медленный Перлин
        const int waves[4] = { 1, 2, 4, 6 }; // TRI, SAW, PLS, PNK
        int w = waves[rand() % 4];
        ch.wave     = ((float)w + 0.5f) / (float)WAVE_COUNT;
        ch.freq     = 0.06f + rndF() * 0.24f; // 35..140 Гц
        ch.distType = (rndF() < 0.6f) ? 0.05f : 0.38f; // SOFT или FOLD
        ch.distAmt  = 0.15f + rndF() * 0.45f;
        ch.cutoff   = 0.28f + rndF() * 0.35f;
        ch.res      = 0.15f + rndF() * 0.40f;
        ch.filterMode = FLT_LP;
        ch.lfoRate  = 0.05f + rndF() * 0.25f;
        ch.lfoDepth = 0.15f + rndF() * 0.45f;
        ch.delayTime = 0.40f + rndF() * 0.50f;
        ch.delayFb   = 0.35f + rndF() * 0.35f;
        ch.delayMix  = 0.20f + rndF() * 0.35f;
        ch.atk      = 0.55f + rndF() * 0.40f;
        ch.dec      = 0.65f + rndF() * 0.35f;
        ch.envCut   = 0.10f + rndF() * 0.25f;
        ch.envPitch = 0.0f;
        ch.glide    = 0.25f + rndF() * 0.45f;
        ch.pan      = (idx == 0) ? 0.30f : (idx == 1 ? 0.70f : 0.50f);

        ch.freqMod.mode = MOD_MANUAL;
        ch.cutMod.mode = MOD_PERLIN;
        ch.cutMod.perlinSpeed = 0.08f + rndF() * 0.14f;
        ch.cutMod.perlinScale = 0.40f + rndF() * 0.40f;
        ch.cutMod.perlinContrast = 0.25f + rndF() * 0.30f;
        ch.cutMod.perlinDepth = 0.25f;
    } else if (archetype == RND_BASS) {
        // Кислотные и аналоговые басы с Riffer-секвенсором
        int w = (idx == 0) ? ((rndF() < 0.6f) ? 2 : 3) : 1; // SAW / SQR / TRI
        ch.wave     = ((float)w + 0.5f) / (float)WAVE_COUNT;
        ch.freq     = (idx == 0) ? (0.08f + rndF() * 0.16f) : (0.20f + rndF() * 0.18f);
        ch.distType = (rndF() < 0.7f) ? 0.05f : 0.22f; // SOFT / HARD
        ch.distAmt  = 0.25f + rndF() * 0.50f;
        ch.cutoff   = 0.25f + rndF() * 0.35f;
        ch.res      = 0.45f + rndF() * 0.40f;
        ch.filterMode = (idx == 1 && rndF() < 0.4f) ? FLT_BP : FLT_LP;
        ch.lfoRate  = 0.15f + rndF() * 0.35f;
        ch.lfoDepth = 0.05f + rndF() * 0.20f;
        ch.delayTime = 0.22f + rndF() * 0.30f;
        ch.delayFb   = 0.20f + rndF() * 0.30f;
        ch.delayMix  = (idx == 0) ? 0.0f : (0.15f + rndF() * 0.25f);
        ch.atk      = 0.01f + rndF() * 0.05f;
        ch.dec      = 0.22f + rndF() * 0.28f;
        ch.envCut   = 0.45f + rndF() * 0.45f;
        ch.envPitch = (idx == 0 && rndF() < 0.35f) ? (0.15f + rndF() * 0.20f) : 0.0f;
        ch.glide    = 0.15f + rndF() * 0.30f;
        ch.pan      = (idx == 0) ? 0.50f : (idx == 1 ? 0.38f : 0.62f);

        ch.cutMod.mode = MOD_MANUAL;
        if (idx == 0 || (idx == 1 && rndF() < 0.65f)) {
            ch.freqMod.mode = MOD_SEQ;
            ch.freqMod.seqLen = (rndF() < 0.5f) ? 8 : 16;
            ch.freqMod.seqSync = true;
            ch.freqMod.seqDivIdx = 2; // 1/16
            ch.freqMod.seqRangeOct = 1;
            ch.freqMod.seqScale = (rndF() < 0.5f) ? SCALE_MINOR : SCALE_PHRYG;
            ch.freqMod.randomizeSeq();
        } else {
            ch.freqMod.mode = MOD_MANUAL;
        }
    } else if (archetype == RND_PAD) {
        // Атмосферные кинематографичные пэды
        const int waves[3] = { 1, 2, 4 }; // TRI, SAW, PLS
        int w = waves[idx % 3];
        ch.wave     = ((float)w + 0.5f) / (float)WAVE_COUNT;
        const float chordOffsets[3] = { 0.0f, 0.11f, 0.19f }; // интервалы аккорда
        ch.freq     = 0.24f + chordOffsets[idx] + (rndF() - 0.5f) * 0.03f;
        ch.distType = 0.05f; // SOFT
        ch.distAmt  = 0.08f + rndF() * 0.22f;
        ch.cutoff   = 0.35f + rndF() * 0.35f;
        ch.res      = 0.12f + rndF() * 0.30f;
        ch.filterMode = FLT_LP;
        ch.lfoRate  = 0.10f + rndF() * 0.25f;
        ch.lfoDepth = 0.30f + rndF() * 0.45f;
        ch.delayTime = 0.45f + rndF() * 0.45f;
        ch.delayFb   = 0.40f + rndF() * 0.30f;
        ch.delayMix  = 0.30f + rndF() * 0.30f;
        ch.atk      = 0.65f + rndF() * 0.35f;
        ch.dec      = 0.75f + rndF() * 0.25f;
        ch.envCut   = 0.20f + rndF() * 0.30f;
        ch.envPitch = 0.0f;
        ch.glide    = 0.30f + rndF() * 0.35f;
        ch.pan      = (idx == 0) ? 0.22f : (idx == 1 ? 0.78f : 0.50f);

        ch.freqMod.mode = MOD_MANUAL;
        ch.cutMod.mode = MOD_PERLIN;
        ch.cutMod.perlinSpeed = 0.06f + rndF() * 0.12f;
        ch.cutMod.perlinScale = 0.30f + rndF() * 0.40f;
        ch.cutMod.perlinContrast = 0.20f + rndF() * 0.25f;
        ch.cutMod.perlinDepth = 0.25f;
    } else if (archetype == RND_NOISE) {
        // Индустриальный нойз и FM-текстуры
        const int waves[4] = { 5, 6, 7, 4 }; // NOI, PNK, MTL, PLS
        int w = waves[rand() % 4];
        ch.wave     = ((float)w + 0.5f) / (float)WAVE_COUNT;
        ch.freq     = 0.15f + rndF() * 0.75f;
        ch.distType = (float)(2 + rand() % 4) / (float)DIST_COUNT; // FOLD, BITS, SRAT, RING
        ch.distAmt  = 0.40f + rndF() * 0.55f;
        ch.cutoff   = 0.25f + rndF() * 0.65f;
        ch.res      = 0.35f + rndF() * 0.50f;
        ch.filterMode = rand() % FLT_COUNT;
        ch.lfoRate  = 0.40f + rndF() * 0.55f;
        ch.lfoDepth = 0.30f + rndF() * 0.60f;
        ch.delayTime = 0.08f + rndF() * 0.45f;
        ch.delayFb   = 0.35f + rndF() * 0.45f;
        ch.delayMix  = 0.20f + rndF() * 0.40f;

        ch.freqMod.mode = MOD_PERLIN;
        ch.freqMod.perlinSpeed = 0.45f + rndF() * 0.45f;
        ch.freqMod.perlinScale = 0.60f + rndF() * 0.35f;
        ch.freqMod.perlinContrast = 0.55f + rndF() * 0.40f;
        ch.freqMod.perlinDepth = 0.45f;

        ch.cutMod.mode = MOD_PERLIN;
        ch.cutMod.perlinSpeed = 0.35f + rndF() * 0.50f;
        ch.cutMod.perlinScale = 0.50f + rndF() * 0.45f;
        ch.cutMod.perlinContrast = 0.50f + rndF() * 0.40f;
        ch.cutMod.perlinDepth = 0.45f;
    } else {
        // RND_FREE (классический сочный свободный рандом)
        ch.wave      = rndF();
        ch.freq      = rndF();
        ch.distType  = rndF();
        ch.distAmt   = 0.15f + 0.85f * rndF();
        ch.cutoff    = 0.22f + 0.78f * rndF();
        ch.res       = 0.10f + 0.75f * rndF();
        ch.lfoRate   = rndF();
        ch.lfoDepth  = rndF() * 0.8f;
        ch.delayTime = 0.10f + 0.70f * rndF();
        ch.delayFb   = 0.15f + 0.55f * rndF();
    }
}

// Движок бесконечного микса (Endless Mix Engine)
struct EndlessMixEngine {
    enum State {
        MIX_OFF = 0,
        MIX_FADE_IN,      // 3.5 сек плавный запуск
        MIX_CROSSFADE,    // Поочерёдный ввод/вывод каналов через VOL
        MIX_HOLD_PLAY,    // Удержание цельного пресета (0.5 .. 3.0 мин) + поочерёдная игра на фильтрах
        MIX_FADE_OUT      // 3.5 сек плавное затухание + перевод в MANUAL через 5 сек
    };

    int state = MIX_OFF;
    float mixMasterGain = 0.0f; // 0.0 .. 1.0 (3.5 сек фейд)
    double stateTimer = 0.0;
    double stopManualTimer = -1.0; // таймер 5 сек для сброса ручек в MANUAL после остановки

    // Параметры поочерёдного кроссфейда каналов (CH 0 -> CH 1 -> CH 2)
    int xfChannel = 0;
    int xfSubPhase = 0; // 0 = уводим старый VOL в 0, 1 = поднимаем новый VOL к цели
    double xfTimer = 0.0;
    float xfStartVol = 0.0f;
    float xfTargetVol[3] = { 0.65f, 0.60f, 0.55f };
    bool xfTargetActive[3] = { true, true, true };
    bool isInitialIntro = true;

    // Параметры фазы удержания (MIX_HOLD_PLAY)
    double holdElapsed = 0.0;
    double settleCountdown = 12.0; // 10..15 сек тишины для ручек после ввода всех каналов
    int activePlayCh = 0;          // канал, который сейчас играет фильтром/частотой (по очереди)

    // Игра на фильтре среза (CUT) вокруг базового значения
    bool cutSweepActive = false;
    double cutSweepTimer = 0.0;
    double cutSweepDuration = 10.0;
    float cutBaseVal = 0.65f;
    float cutDelta = 0.0f;

    // Кратковременное дыхание частоты (FREQ Perlin 8..20 сек с затуханием в MANUAL)
    bool freqBreathActive = false;
    double freqBreathTimer = 0.0;
    double freqBreathDuration = 12.0;

    // Дрейф BPM
    double bpmDriftTimer = 0.0;
    int targetBpm = 120;

    bool isRunningOrFading() const {
        return state != MIX_OFF;
    }

    // Генерация нового целевого RANDOM FREE голоса на канале, когда его VOL == 0
    void loadFreshFreeVoiceOnZeroVol(int c) {
        SynthChannel& ch = channels[c];
        ch.svfLow = 0.0f;
        ch.svfBand = 0.0f;
        std::fill(ch.delayBuf.begin(), ch.delayBuf.end(), 0.0f);

        auto rndF = []() -> float { return (float)rand() / (float)RAND_MAX; };
        ch.wave      = rndF();
        ch.freq      = 0.10f + 0.80f * rndF();
        ch.distType  = rndF();
        ch.distAmt   = 0.15f + 0.75f * rndF();
        // Базовый срез фильтра не ниже 0.25, чтобы звук был читаемым и не проваливался в ноль
        ch.cutoff    = 0.28f + 0.68f * rndF();
        ch.res       = 0.10f + 0.68f * rndF();
        ch.filterMode = (rndF() < 0.72f) ? FLT_LP : ((rndF() < 0.5f) ? FLT_BP : FLT_HP);
        ch.lfoRate   = rndF();
        ch.lfoDepth  = rndF() * 0.65f;
        ch.delayTime = 0.15f + 0.65f * rndF();
        ch.delayFb   = 0.15f + 0.50f * rndF();
        ch.delayMix  = (rndF() < 0.6f) ? (0.10f + 0.35f * rndF()) : 0.0f;

        ch.atk      = 0.05f + 0.45f * rndF();
        ch.dec      = 0.25f + 0.65f * rndF();
        ch.envCut   = 0.15f + 0.45f * rndF();
        ch.envPitch = (rndF() < 0.25f) ? (0.10f + 0.25f * rndF()) : 0.0f;
        ch.glide    = 0.05f + 0.35f * rndF();
        ch.pan      = (c == 0) ? (0.28f + rndF() * 0.18f) : (c == 1 ? (0.54f + rndF() * 0.18f) : (0.42f + rndF() * 0.16f));

// Изначально оба модулятора в чистом ручном режиме (MANUAL)
ch.freqMod.mode = MOD_MANUAL;
ch.cutMod.mode  = MOD_MANUAL;
xfTargetVol[c] = 0.55f + 0.25f * rndF();
// Всегда активны минимум 2-3 канала для богатого трио-звучания
xfTargetActive[c] = (c == 0 || c == 1) ? true : (rndF() < 0.85f);
ch.active = xfTargetActive[c];
}
void startMix() {
state = MIX_FADE_IN;
mixMasterGain = 0.0f;
stateTimer = 0.0;
stopManualTimer = -1.0;
// Готовим первый цельный пресет: мягко вводим каналы с нулевой громкости
isInitialIntro = true;
xfChannel = 0;
xfSubPhase = 1; // сразу плавный подъём с 0
xfTimer = 0.0;
xfStartVol = 0.0f;
for (int c = 0; c < 3; c++) {
channels[c].vol = 0.0f;
channels[c].smoothedVol = 0.0f;
loadFreshFreeVoiceOnZeroVol(c);
// Для самого первого старта все 3 канала вводятся по очереди
xfTargetActive[c] = true;
channels[c].active = true;
}
targetBpm = appCfg.masterBpm;
}
void stopMix() {
if (state == MIX_OFF || state == MIX_FADE_OUT) return;
state = MIX_FADE_OUT;
stateTimer = 0.0;
stopManualTimer = 5.0; // ровно через 5 секунд все ручки встают в MANUAL
cutSweepActive = false;
freqBreathActive = false;
}
void finishCutSweepIfActive() {
if (cutSweepActive) {
channels[activePlayCh].cutoff = cutBaseVal;
cutSweepActive = false;
}
}
void finishFreqBreathIfActive() {
if (freqBreathActive) {
channels[activePlayCh].freqMod.mode = MOD_MANUAL;
channels[activePlayCh].freqMod.perlinDepth = 0.45f;
freqBreathActive = false;
}
}
void beginNextPresetCrossfade() {
finishCutSweepIfActive();
finishFreqBreathIfActive();
state = MIX_CROSSFADE;
isInitialIntro = false;
xfChannel = 0;
xfSubPhase = 0; // сначала плавно уводим VOL текущего канала в 0
xfTimer = 0.0;
xfStartVol = channels[0].vol;
}
void triggerNextGestureOnChannel(int c) {
SynthChannel& ch = channels[c];
// Убеждаемся, что канал слышен
if (!ch.active || ch.vol < 0.25f) {
ch.active = true;
ch.vol = 0.60f;
}
// 75% времени — игра на фильтре среза (6..20 сек с возвратом в исходную точку)
// 25% времени — кратковременное дыхание частоты Перлином (8..20 сек, <=10%, затем MANUAL)
bool doFreqBreath = ((rand() % 100) < 25);
if (!doFreqBreath) {
cutSweepActive = true;
cutSweepTimer = 0.0;
int minS = std::min(mixCfg.cutSweepMinSec, mixCfg.cutSweepMaxSec);
int maxS = std::max(mixCfg.cutSweepMinSec, mixCfg.cutSweepMaxSec);
cutSweepDuration = (double)(minS + (rand() % (maxS - minS + 1)));
cutBaseVal = ch.cutoff;
float maxSwing = (float)mixCfg.cutRangePct / 100.0f;
float dir = ((rand() % 2) == 0) ? 1.0f : -1.0f;
// Защита от увода фильтра в ноль: если базовый срез низкий, двигаем преимущественно вверх
if (cutBaseVal < 0.35f) dir = 1.0f;
if (cutBaseVal > 0.82f) dir = -1.0f;
cutDelta = dir * maxSwing * (0.65f + 0.35f * ((float)rand() / (float)RAND_MAX));
} else {
freqBreathActive = true;
freqBreathTimer = 0.0;
int minF = std::min(mixCfg.freqModMinSec, mixCfg.freqModMaxSec);
int maxF = std::max(mixCfg.freqModMinSec, mixCfg.freqModMaxSec);
freqBreathDuration = (double)(minF + (rand() % (maxF - minF + 1)));
ch.freqMod.mode = MOD_PERLIN;
ch.freqMod.perlinSpeed = 0.12f + 0.18f * ((float)rand() / (float)RAND_MAX);
ch.freqMod.perlinScale = 0.30f + 0.35f * ((float)rand() / (float)RAND_MAX);
ch.freqMod.perlinContrast = 0.10f; // низкий контраст <= 10%
ch.freqMod.perlinDepth = (float)mixCfg.freqDepthPct / 100.0f;
}
}
// Вызывается один раз на аудио-буфер (512 сэмплов ~ 11.6 мс)
void stepBlock(double dtSec) {
// Обработка отложенного сброса в MANUAL через 5 секунд после нажатия STOP
if (stopManualTimer > 0.0) {
stopManualTimer -= dtSec;
if (stopManualTimer <= 0.0) {
stopManualTimer = -1.0;
for (int c = 0; c < 3; c++) {
channels[c].freqMod.mode = MOD_MANUAL;
channels[c].freqMod.perlinDepth = 0.45f;
channels[c].cutMod.mode  = MOD_MANUAL;
channels[c].cutMod.perlinDepth = 0.45f;
}
}
}
if (state == MIX_OFF) return;
// 1. Плавное нарастание громкости (3.5 сек)
if (state == MIX_FADE_IN) {
stateTimer += dtSec;
mixMasterGain = std::clamp((float)(stateTimer / 3.5), 0.0f, 1.0f);
if (stateTimer >= 3.5) {
mixMasterGain = 1.0f;
state = MIX_CROSSFADE;
}
}
// 2. Плавное затухание при остановке (3.5 сек)
if (state == MIX_FADE_OUT) {
stateTimer += dtSec;
mixMasterGain = std::clamp(1.0f - (float)(stateTimer / 3.5), 0.0f, 1.0f);
if (stateTimer >= 3.5) {
mixMasterGain = 0.0f;
state = MIX_OFF;
}
return;
}
// Опциональный плавный дрейф BPM
if (mixCfg.bpmDrift) {
bpmDriftTimer += dtSec;
if (bpmDriftTimer >= 4.0) {
bpmDriftTimer = 0.0;
if (appCfg.masterBpm == targetBpm) {
targetBpm = 72 + (rand() % 68); // 72 .. 140 BPM
} else if (appCfg.masterBpm < targetBpm) {
appCfg.masterBpm++;
} else {
appCfg.masterBpm--;
}
}
}
// 3. Поочерёдный кроссфейд каналов через VOL
if (state == MIX_CROSSFADE) {
double halfFade = std::max(1.5, (double)mixCfg.crossfadeSec * 0.5);
xfTimer += dtSec;
float t = std::clamp((float)(xfTimer / halfFade), 0.0f, 1.0f);
// Плавная S-кривая (smoothstep) для абсолютного отсутствия щелчков
float smoothT = t * t * (3.0f - 2.0f * t);
if (xfSubPhase == 0) {
// Уводим VOL текущего канала в 0
channels[xfChannel].vol = xfStartVol * (1.0f - smoothT);
if (t >= 1.0f) {
channels[xfChannel].vol = 0.0f;
channels[xfChannel].smoothedVol = 0.0f;
// На нулевой громкости подгружаем новый тембр этого канала
loadFreshFreeVoiceOnZeroVol(xfChannel);
xfSubPhase = 1;
xfTimer = 0.0;
}
} else {
// Плавно поднимаем VOL нового голоса канала
float dst = xfTargetActive[xfChannel] ? xfTargetVol[xfChannel] : 0.0f;
channels[xfChannel].vol = dst * smoothT;
if (t >= 1.0f) {
channels[xfChannel].vol = dst;
xfChannel++;
if (xfChannel < 3) {
if (isInitialIntro) {
xfSubPhase = 1;
xfTimer = 0.0;
} else {
xfSubPhase = 0;
xfTimer = 0.0;
xfStartVol = channels[xfChannel].vol;
}
} else {
// Все 3 канала введены! Запускаем таймер жизни цельного пресета (0.5 .. 3.0 мин)
state = MIX_HOLD_PLAY;
holdElapsed = 0.0;
settleCountdown = (double)mixCfg.settleSec; // 10..15 сек тишины для ручек
activePlayCh = 0;
cutSweepActive = false;
freqBreathActive = false;
}
}
}
return;
}
// 4. Фаза звучания цельного пресета (0.5 .. 3.0 мин ПОСЛЕ ввода всех каналов)
if (state == MIX_HOLD_PLAY) {
holdElapsed += dtSec;
// Сначала выдерживаем паузу 10..15 сек после ввода каналов, не трогая ручки
if (settleCountdown > 0.0) {
settleCountdown -= dtSec;
return;
}
// Если идёт игра на фильтре среза (6..20 сек) — плавный уход и возврат в исходную точку
if (cutSweepActive) {
cutSweepTimer += dtSec;
double p = std::clamp(cutSweepTimer / cutSweepDuration, 0.0, 1.0);
// Колоколообразная полусинусоида sin(pi * p): 0 -> 1 -> 0 (точный возврат в cutBaseVal)
float envCurve = std::sin((float)(p * M_PI));
float newCut = cutBaseVal + cutDelta * envCurve;
channels[activePlayCh].cutoff = std::clamp(newCut, 0.18f, 0.96f);
if (p >= 1.0) {
channels[activePlayCh].cutoff = cutBaseVal;
cutSweepActive = false;
// Передаём эстафету следующему каналу по очереди
activePlayCh = (activePlayCh + 1) % 3;
}
}
// Если идёт дыхание частоты Перлином (8..20 сек) — плавное затухание контраста и возврат в MANUAL
else if (freqBreathActive) {
freqBreathTimer += dtSec;
double p = std::clamp(freqBreathTimer / freqBreathDuration, 0.0, 1.0);
float maxD = (float)mixCfg.freqDepthPct / 100.0f;
// Затухание глубины во второй половине интервала
float fadeEnvelope = (p < 0.5) ? (float)(p * 2.0) : (float)((1.0 - p) * 2.0);
channels[activePlayCh].freqMod.perlinDepth = maxD * fadeEnvelope;
if (p >= 1.0) {
finishFreqBreathIfActive();
activePlayCh = (activePlayCh + 1) % 3;
}
}
// Если оба жеста завершены, а время удержания пресета ещё не вышло — запускаем следующий жест на очередном канале
else {
if (holdElapsed + 6.0 < (double)mixCfg.presetHoldSec) {
triggerNextGestureOnChannel(activePlayCh);
}
}
// Когда цельный пресет отзвучал положенные 0.5 .. 3.0 минуты — переходим к следующему пресету
if (!cutSweepActive && !freqBreathActive && holdElapsed >= (double)mixCfg.presetHoldSec) {
beginNextPresetCrossfade();
}
}
}
};
EndlessMixEngine endlessMix;

void stepModulator(ParamModulator& m, float baseVal, float glideAmt, bool allowSeq, int bpm, double masterBeatPhase) {
    m.stepJustTriggered = false;

    if (m.mode == MOD_MANUAL) {
        m.currentOutput = baseVal;
        m.smoothedOutput = baseVal;
        return;
    }

    if (m.mode == MOD_PERLIN) {
        m.perlinPos += (double)m.getPerlinRateHz() / (double)SAMPLE_RATE;
        float offset = evalPerlinMod(m.perlinPos, m.perlinScale, m.perlinContrast) * m.perlinDepth;
        m.currentOutput = std::clamp(baseVal + offset, 0.0f, 1.0f);
        m.smoothedOutput = m.currentOutput;
        return;
    }

    if (m.mode == MOD_SEQ && allowSeq) {
        bool stepAdvanced = false;
        int nextStep = m.currentStep;

        if (m.seqSync) {
            const double stepsPerBeat[4] = { 1.0, 2.0, 4.0, 8.0 };
            double totalSteps = masterBeatPhase * stepsPerBeat[m.seqDivIdx];
            int syncStepIdx = (int)std::floor(totalSteps) % m.seqLen;
            if (syncStepIdx != m.lastSyncStep) {
                m.lastSyncStep = syncStepIdx;
                nextStep = syncStepIdx;
                stepAdvanced = true;
            }
        } else {
            m.freeStepPhase += (double)m.getFreeStepsPerSec() / (double)SAMPLE_RATE;
            if (m.freeStepPhase >= 1.0) {
                m.freeStepPhase -= 1.0;
                nextStep = (m.currentStep + 1) % m.seqLen;
                stepAdvanced = true;
            }
        }

        m.currentStep = nextStep;
        if (stepAdvanced) {
            int prob = m.stepProb[m.currentStep];
            bool fires = false;
            if (prob == STEP_100) fires = true;
            else if (prob == STEP_75) fires = ((rand() % 100) < 75);
            else if (prob == STEP_50) fires = ((rand() % 100) < 50);

            m.currentStepPlaying = fires;
            if (fires) {
                m.stepJustTriggered = true;
            }
        }

        if (m.currentStepPlaying) {
            float stVal = m.stepVal[m.currentStep];
            m.currentOutput = quantizeStepToFreqNorm(stVal, baseVal, m.seqRangeOct, m.seqScale, m.seqRoot, nullptr);
        }

        if (glideAmt <= 0.01f) {
            m.smoothedOutput = m.currentOutput;
        } else {
            float glideCoeff = 1.0f / (1.0f + glideAmt * SAMPLE_RATE * 0.08f);
            m.smoothedOutput += (m.currentOutput - m.smoothedOutput) * glideCoeff;
        }
    }
}

float processChannel(SynthChannel& ch, float prevChOut, bool proMode, int bpm, double masterBeatPhase) {
    // Анти-щелчковый мягкий сброс при переходе канала из MUTE в ON
    if (ch.active && !ch.prevActive) {
        if (ch.gateEnv < 0.02f) {
            ch.svfLow = 0.0f;
            ch.svfBand = 0.0f;
            std::fill(ch.delayBuf.begin(), ch.delayBuf.end(), 0.0f);
        }
    }
    ch.prevActive = ch.active;

    // Ультра-мягкое сглаживание включения (gateEnv) и громкости (smoothedVol) без щелчков
    float targetGate = ch.active ? 1.0f : 0.0f;
    ch.gateEnv += (targetGate - ch.gateEnv) * 0.0007f;
    ch.smoothedVol += (ch.vol - ch.smoothedVol) * 0.0008f;

    stepModulator(ch.freqMod, ch.freq, ch.glide, proMode, bpm, masterBeatPhase);
    stepModulator(ch.cutMod, ch.cutoff, ch.glide, proMode, bpm, masterBeatPhase);

    if (ch.active && (ch.freqMod.stepJustTriggered || ch.cutMod.stepJustTriggered)) {
        ch.triggerEnvelope();
    }

    float effFreqNorm = proMode ? ch.freqMod.smoothedOutput : ch.freq;
    float effCutNorm  = proMode ? ch.cutMod.smoothedOutput  : ch.cutoff;

    bool seqDriving = (proMode && (ch.freqMod.mode == MOD_SEQ || ch.cutMod.mode == MOD_SEQ));

    if (seqDriving && ch.active) {
        if (ch.envAttackPhase) {
            float atkSamples = (ch.getAtkMs() / 1000.0f) * SAMPLE_RATE;
            ch.trigEnv += 1.0f / std::max(1.0f, atkSamples);
            if (ch.trigEnv >= 1.0f) {
                ch.trigEnv = 1.0f;
                ch.envAttackPhase = false;
            }
        } else {
            float decSamples = (ch.getDecMs() / 1000.0f) * SAMPLE_RATE;
            ch.trigEnv -= ch.trigEnv / std::max(1.0f, decSamples * 0.35f);
            if (ch.trigEnv < 0.0001f) ch.trigEnv = 0.0f;
        }
    } else {
        if (ch.envAttackPhase) {
            float atkSamples = (ch.getAtkMs() / 1000.0f) * SAMPLE_RATE;
            ch.trigEnv += 1.0f / std::max(1.0f, atkSamples);
            if (ch.trigEnv >= 1.0f) {
                ch.trigEnv = 1.0f;
                ch.envAttackPhase = false;
            }
        } else if (ch.trigEnv > 0.0001f) {
            float decSamples = (ch.getDecMs() / 1000.0f) * SAMPLE_RATE;
            ch.trigEnv -= ch.trigEnv / std::max(1.0f, decSamples * 0.35f);
        }
    }

    float envGain = seqDriving ? ch.trigEnv : (1.0f + ch.trigEnv * 0.45f);
    if (ch.gateEnv < 0.0001f && ch.delayMix < 0.01f && ch.trigEnv < 0.0001f) {
        return 0.0f;
    }

    float lfoHz = ch.getLfoHz();
    ch.lfoPhase += lfoHz / SAMPLE_RATE;
    if (ch.lfoPhase >= 1.0) ch.lfoPhase -= 1.0;
    float lfoVal = std::sin(ch.lfoPhase * 2.0 * M_PI);

    float pitchMult = 1.0f + (proMode ? (ch.envPitch * ch.trigEnv * 2.5f) : 0.0f);
    float baseFreq = (30.0f * std::pow(66.666f, effFreqNorm)) * pitchMult;
    float osc = 0.0f;
    int wType = ch.getWaveIndex();

    if (wType < 5) {
        double dt = baseFreq / SAMPLE_RATE;
        ch.phase += dt;
        if (ch.phase >= 1.0) ch.phase -= 1.0;

        float p = (float)ch.phase;
        switch (wType) {
            case 0: osc = std::sin(p * 2.0f * (float)M_PI); break;
            case 1: osc = 4.0f * std::abs(p - 0.5f) - 1.0f; break;
            case 2: osc = 2.0f * p - 1.0f; break;
            case 3: osc = (p < 0.5f) ? 1.0f : -1.0f; break;
            case 4: {
                float pw = 0.5f + lfoVal * ch.lfoDepth * 0.42f;
                osc = (p < pw) ? 1.0f : -1.0f;
                break;
            }
        }
    } else if (wType == 5) {
        osc = ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f;
    } else if (wType == 6) {
        float white = ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f;
        ch.pinkB0 = 0.99765f * ch.pinkB0 + white * 0.0990460f;
        ch.pinkB1 = 0.96300f * ch.pinkB1 + white * 0.2965164f;
        ch.pinkB2 = 0.57000f * ch.pinkB2 + white * 1.0526913f;
        osc = (ch.pinkB0 + ch.pinkB1 + ch.pinkB2 + white * 0.1848f) * 0.22f;
    } else {
        const float ratios[6] = { 1.0f, 1.483f, 1.932f, 2.546f, 3.112f, 4.217f };
        float sum = 0.0f;
        for (int i = 0; i < 6; i++) {
            ch.metalPhases[i] += (baseFreq * ratios[i]) / SAMPLE_RATE;
            if (ch.metalPhases[i] >= 1.0) ch.metalPhases[i] -= 1.0;
            sum += (ch.metalPhases[i] < 0.5) ? 1.0f : -1.0f;
        }
        osc = sum / 6.0f;
    }

    int dType = ch.getDistIndex();
    float amt = ch.distAmt;
    float driven = osc;

    if (amt > 0.01f) {
        switch (dType) {
            case 0: driven = std::tanh(osc * (1.0f + amt * 9.0f)); break;
            case 1: driven = std::clamp(osc * (1.0f + amt * 14.0f), -1.0f, 1.0f); break;
            case 2: {
                float foldGain = 1.0f + amt * 6.0f;
                driven = std::sin(osc * foldGain * (float)M_PI * 0.5f);
                break;
            }
            case 3: {
                float levels = 2.0f + (1.0f - amt) * 30.0f;
                driven = std::round(osc * levels) / levels;
                break;
            }
            case 4: {
                int holdSamples = 1 + (int)(amt * amt * 55.0f);
                if (++ch.holdCounter >= holdSamples) {
                    ch.holdCounter = 0;
                    ch.holdSample = osc;
                }
                driven = ch.holdSample;
                break;
            }
            case 5: {
                float ring = osc * prevChOut * 2.5f;
                driven = osc * (1.0f - amt) + ring * amt;
                break;
            }
        }
    }

    // Мультирежимный SVF-фильтр (LP / BP / HP) с защитой от NaN
    float envCutBoost = proMode ? (ch.envCut * ch.trigEnv * 0.65f) : 0.0f;
    float modCut = std::clamp(effCutNorm + envCutBoost + lfoVal * ch.lfoDepth * 0.45f, 0.02f, 0.99f);
    float cutHz = 60.0f * std::pow(180.0f, modCut);
    float f = 2.0f * std::sin((float)M_PI * std::min(cutHz, SAMPLE_RATE * 0.24f) / SAMPLE_RATE);
    float q = std::max(0.18f, 1.0f - ch.res * 0.85f);

    ch.svfLow += f * ch.svfBand;
    float svfHigh = driven - ch.svfLow - q * ch.svfBand;
    ch.svfBand += f * svfHigh;

    if (!std::isfinite(ch.svfLow) || !std::isfinite(ch.svfBand) || !std::isfinite(svfHigh)) {
        ch.svfLow = 0.0f;
        ch.svfBand = 0.0f;
        svfHigh = 0.0f;
    }

    float rawFiltered = ch.svfLow;
    if (ch.filterMode == FLT_BP) rawFiltered = ch.svfBand * 1.15f;
    else if (ch.filterMode == FLT_HP) rawFiltered = svfHigh;

    float filtered = std::clamp(rawFiltered, -2.0f, 2.0f);

    // Используем S-образную gateEnv и сглаженную smoothedVol для абсолютного отсутствия щелчков
    float smoothGate = ch.gateEnv * ch.gateEnv * (3.0f - 2.0f * ch.gateEnv);
    float voiceSignal = filtered * ch.smoothedVol * smoothGate * envGain;

    int delaySamples = (int)((ch.getDelayMs() / 1000.0f) * SAMPLE_RATE);
    delaySamples = std::clamp(delaySamples, 1, MAX_DELAY_SAMPLES - 1);

    int readIdx = ch.delayWriteIdx - delaySamples;
    if (readIdx < 0) readIdx += MAX_DELAY_SAMPLES;

    float delayed = ch.delayBuf[readIdx];
    float fbSignal = std::tanh(voiceSignal + delayed * (ch.delayFb * 0.88f));
    ch.delayBuf[ch.delayWriteIdx] = fbSignal;

    ch.delayWriteIdx++;
    if (ch.delayWriteIdx >= MAX_DELAY_SAMPLES) ch.delayWriteIdx = 0;

    float out = voiceSignal * (1.0f - ch.delayMix * 0.4f) + delayed * ch.delayMix;
    ch.lastOut = out;
    return out;
}

double globalBeatPhase = 0.0;

void renderAudioBuffer(Sint16* outStereo, int frames) {
    lockDSP();

    double dtSec = (double)frames / (double)SAMPLE_RATE;
endlessMix.stepBlock(dtSec);
float mixFade = endlessMix.isRunningOrFading() ? endlessMix.mixMasterGain : 1.0f;
float targetMasterVol = masterVolume.load() * GAIN_MODE_MULTS[appCfg.outputGainMode] * mixFade;
bool pro = appCfg.proMode;
int bpm = appCfg.masterBpm;
double beatsPerSample = (double)bpm / (60.0 * (double)SAMPLE_RATE);
for (int i = 0; i < frames; i++) {
globalBeatPhase += beatsPerSample;
float c0 = processChannel(channels[0], channels[2].lastOut, pro, bpm, globalBeatPhase);
float c1 = processChannel(channels[1], c0, pro, bpm, globalBeatPhase);
float c2 = processChannel(channels[2], c1, pro, bpm, globalBeatPhase);
float chVals[3] = { c0, c1, c2 };
float mixL = 0.0f;
float mixR = 0.0f;
for (int c = 0; c < 3; c++) {
float p = pro ? channels[c].pan : 0.5f;
float angle = p * (float)(M_PI * 0.5);
mixL += chVals[c] * std::cos(angle);
mixR += chVals[c] * std::sin(angle);
}
float revL = mixL;
float revR = mixR;
masterReverb.process(mixL, mixR, revL, revR);
if (startupFadeGain < 1.0f) {
startupFadeGain += 1.0f / (SAMPLE_RATE * 0.05f);
if (startupFadeGain > 1.0f) startupFadeGain = 1.0f;
}
float gain = targetMasterVol * startupFadeGain * 0.65f;
float outL = std::tanh(revL * gain);
float outR = std::tanh(revR * gain);
if (!std::isfinite(outL)) outL = 0.0f;
if (!std::isfinite(outR)) outR = 0.0f;
outStereo[i * 2]     = (Sint16)(outL * 32000.0f);
outStereo[i * 2 + 1] = (Sint16)(outR * 32000.0f);
// Осциллограф берёт сигнал ДО аттенюатора громкости
if (i % 6 == 0) {
float scopeSample = std::tanh((revL + revR) * 0.35f);
scopeBuffer[scopeWriteIdx] = std::isfinite(scopeSample) ? scopeSample : 0.0f;
scopeWriteIdx = (scopeWriteIdx + 1) % SCREEN_W;
}
}
unlockDSP();
}
// === [PART 3B START] ===
inline void putPixel(SDL_Surface* s, int x, int y, Uint32 col) {
    if ((unsigned)x >= (unsigned)s->w || (unsigned)y >= (unsigned)s->h) return;
    // Конвертация из 0xAARRGGBB в аппаратный формат 0xAABBGGRR экрана RG35XX
    Uint32 rbSwapped = (col & 0xFF00FF00) | ((col & 0x00FF0000) >> 16) | ((col & 0x000000FF) << 16);
    Uint32* pixels = (Uint32*)s->pixels;
    pixels[y * (s->pitch / 4) + x] = rbSwapped;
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
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) putPixel(s, i, j, col);
}

void drawCircle(SDL_Surface* s, int cx, int cy, int r, Uint32 col) {
    int x = r, y = 0, err = 0;
    while (x >= y) {
        putPixel(s, cx + x, cy + y, col); putPixel(s, cx + y, cy + x, col);
        putPixel(s, cx - y, cy + x, col); putPixel(s, cx - x, cy + y, col);
        putPixel(s, cx - x, cy - y, col); putPixel(s, cx - y, cy - x, col);
        putPixel(s, cx + y, cy - x, col); putPixel(s, cx + x, cy - y, col);
        y += 1; err += 1 + 2 * y;
        if (2 * (err - x) + 1 > 0) { x -= 1; err += 1 - 2 * x; }
    }
}

void drawArc(SDL_Surface* s, int cx, int cy, int r, float startDeg, float endDeg, Uint32 col, int thickness = 2) {
    float step = 2.0f;
    for (float deg = startDeg; deg <= endDeg; deg += step) {
        float rad = deg * (float)M_PI / 180.0f;
        for (int t = 0; t < thickness; t++) {
            int px = cx + (int)(std::cos(rad) * (r - t));
            int py = cy + (int)(std::sin(rad) * (r - t));
            putPixel(s, px, py, col);
        }
    }
}

void drawChar(SDL_Surface* s, int x, int y, char c, Uint32 col, int scale = 1) {
    if (c >= 'a' && c <= 'z') c -= 32;
    const uint8_t* cols = nullptr;
    for (const auto& g : FONT_5X7) {
        if (g.c == c) { cols = g.cols; break; }
    }
    if (!cols) return;
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 7; j++) {
            if (cols[i] & (1 << j)) {
                drawFillRect(s, x + i * scale, y + j * scale, scale, scale, col);
            }
        }
    }
}

void drawTextLeft(SDL_Surface* s, int x, int y, const char* str, Uint32 col, int scale = 1) {
    int len = (int)std::strlen(str);
    for (int i = 0; i < len; i++) {
        drawChar(s, x + i * (6 * scale), y, str[i], col, scale);
    }
}

void drawTextCentered(SDL_Surface* s, int cx, int y, const char* str, Uint32 col, int scale = 1) {
    int len = (int)std::strlen(str);
    int totalW = len * (6 * scale) - scale;
    int startX = cx - totalW / 2;
    for (int i = 0; i < len; i++) {
        drawChar(s, startX + i * (6 * scale), y, str[i], col, scale);
    }
}

void drawKnob(SDL_Surface* s, int cx, int cy, float normVal, const char* label, const char* valText,
              Uint32 accentCol, Uint32 bgArcCol, Uint32 textCol, Uint32 focusCol, bool selected, bool channelActive) {
    int radius = 21;
    Uint32 activeCol = channelActive ? accentCol : 0xFF4A505E;

    if (selected) {
        drawRectOutline(s, cx - 37, cy - 34, 74, 75, focusCol);
    }

    drawArc(s, cx, cy, radius, 135.0f, 405.0f, bgArcCol, 3);
    float valAngle = 135.0f + normVal * 270.0f;
    if (normVal > 0.01f) {
        drawArc(s, cx, cy, radius, 135.0f, valAngle, activeCol, 3);
    }

    drawCircle(s, cx, cy, radius - 5, 0xFF1D1F23);

    float rad = valAngle * (float)M_PI / 180.0f;
    int x1 = cx + (int)(std::cos(rad) * 5);
    int y1 = cy + (int)(std::sin(rad) * 5);
    int x2 = cx + (int)(std::cos(rad) * (radius - 6));
    int y2 = cy + (int)(std::sin(rad) * (radius - 6));
    drawLine(s, x1, y1, x2, y2, selected ? focusCol : activeCol);

    drawTextCentered(s, cx, cy - 31, label, selected ? focusCol : 0xFF8A909A, 1);
    drawTextCentered(s, cx, cy + 26, valText, selected ? 0xFFE6E8EE : textCol, 1);
}

void drawVSlider(SDL_Surface* s, int cx, int cy, float normVal, const char* label, const char* valText,
                 Uint32 accentCol, Uint32 trackCol, Uint32 textCol, Uint32 focusCol, bool selected, bool channelActive) {
    Uint32 activeCol = channelActive ? accentCol : 0xFF4A505E;
    int trackH = 74;
    int trackTop = cy - 36;
    int trackBot = trackTop + trackH;

    if (selected) {
        drawRectOutline(s, cx - 28, cy - 52, 56, 108, focusCol);
    }

    drawTextCentered(s, cx, cy - 48, label, selected ? focusCol : 0xFF8A909A, 1);

    drawFillRect(s, cx - 2, trackTop, 4, trackH, trackCol);
    int fillH = (int)(normVal * (float)trackH);
    if (fillH > 0) {
        drawFillRect(s, cx - 2, trackBot - fillH, 4, fillH, activeCol);
    }

    int thumbY = trackBot - fillH;
    drawFillRect(s, cx - 10, thumbY - 4, 20, 8, selected ? focusCol : activeCol);
    drawRectOutline(s, cx - 10, thumbY - 4, 20, 8, 0xFF111215);

    drawTextCentered(s, cx, trackBot + 8, valText, selected ? 0xFFE6E8EE : textCol, 1);
}

void drawTopButton(SDL_Surface* s, int x, int y, int w, int h, const char* title,
                   Uint32 idleBorderCol, Uint32 focusCol, Uint32 activeFillCol,
                   bool focused, int flashFrames, bool activeState = false) {
    bool isLit = (flashFrames > 0 || activeState);
    Uint32 bg = isLit ? activeFillCol : 0xFF1C1E22;
    Uint32 border = focused ? focusCol : (isLit ? activeFillCol : idleBorderCol);
    Uint32 textCol = isLit ? 0xFF111215 : (focused ? focusCol : 0xFFB8BDC4);

    drawFillRect(s, x, y, w, h, bg);
    drawRectOutline(s, x, y, w, h, border);
    if (focused) {
        drawRectOutline(s, x - 1, y - 1, w + 2, h + 2, focusCol);
    }
    drawTextCentered(s, x + w / 2, y + (h - 7) / 2, title, textCol, 1);
}
// === [PART 4A START] ===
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
    loadAutoMixConfig();
    loadPresetsFromFile();

    if (presets[0].used) {
        appCfg.masterBpm = std::clamp(presets[0].masterBpm, 60, 240);
        for (int i = 0; i < 3; i++) channels[i].fromPreset(presets[0].ch[i]);
        // Мастер-ревербератор и хорус не перезаписываются пресетами (остаются постоянными из конфига)
    }

    // Навигация главного экрана
    int curCol = 0;
    int curRow = 0;
    int subCol3 = 0; // колонка слайдера на 3-й странице (0, 1 или 2)
    int topBtnIdx = 3;

    int rndFlashFrames = 0;
    int setFlashFrames = 0;
    int pstFlashFrames = 0;
    int revFlashFrames = 0;

    // Состояние модальных окон
    bool setupMode = false;
    int setupPage = 0;     // 0: GENERAL & SOUND (5 пунктов), 1: ENDLESS MIX & SCOPE (6 пунктов)
    int setupItemIdx = 0;

    bool mixCfgMode = false; // Отдельное окно всех настроек автомикса (automix.cfg)
    int mixCfgItemIdx = 0;
    const int MIX_CFG_ITEMS = 10;

    bool debugMode = false;
    bool reverbMode = false;
    int revKnobIdx = 0; // 0: SIZE, 1: DAMP, 2: MOD, 3: MIX, 4: CHORUS

    // Окно модулятора (Select + B на FREQ или CUT)
    int modChIdx = -1;
    int modTargetType = 0; // 0 = FREQ, 1 = CUT
    int modRow = 0;
    int modCol = 0;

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

    auto getSeqTopCols = [&]() -> int {
        return (modTargetType == 0) ? 8 : 6;
    };

    auto getSetupPageCount = [&](int p) -> int {
        return (p == 0) ? 5 : 6;
    };

    auto adjustParam = [&](float delta) {
        int dirSign = (delta > 0.0f) ? 1 : -1;

        if (mixCfgMode) {
            int bigStep = (std::abs(delta) > 0.05f) ? 10 : 1;
            switch (mixCfgItemIdx) {
                case 0: { // PRESET HOLD TIME (30 .. 180 сек шагом 15 сек)
                    int stepS = (std::abs(delta) > 0.05f) ? 30 : 15;
                    mixCfg.presetHoldSec = std::clamp(mixCfg.presetHoldSec + dirSign * stepS, 30, 180);
                    break;
                }
                case 1: // BPM DRIFT
                    mixCfg.bpmDrift = !mixCfg.bpmDrift;
                    break;
                case 2: // CROSSFADE SEC (3 .. 15 сек)
                    mixCfg.crossfadeSec = std::clamp(mixCfg.crossfadeSec + dirSign, 3, 15);
                    break;
                case 3: // SETTLE PAUSE SEC (10 .. 15 сек)
                    mixCfg.settleSec = std::clamp(mixCfg.settleSec + dirSign, 10, 15);
                    break;
                case 4: // CUT SWEEP MIN (4 .. 15 сек)
                    mixCfg.cutSweepMinSec = std::clamp(mixCfg.cutSweepMinSec + dirSign, 4, 15);
                    if (mixCfg.cutSweepMaxSec < mixCfg.cutSweepMinSec) mixCfg.cutSweepMaxSec = mixCfg.cutSweepMinSec;
                    break;
                case 5: // CUT SWEEP MAX (8 .. 25 сек)
                    mixCfg.cutSweepMaxSec = std::clamp(mixCfg.cutSweepMaxSec + dirSign, 8, 25);
                    if (mixCfg.cutSweepMinSec > mixCfg.cutSweepMaxSec) mixCfg.cutSweepMinSec = mixCfg.cutSweepMaxSec;
                    break;
                case 6: // CUT FILTER RANGE % (5 .. 40%)
                    mixCfg.cutRangePct = std::clamp(mixCfg.cutRangePct + dirSign * (bigStep > 1 ? 5 : 1), 5, 40);
                    break;
                case 7: // FREQ PERLIN MIN (6 .. 15 сек)
                    mixCfg.freqModMinSec = std::clamp(mixCfg.freqModMinSec + dirSign, 6, 15);
                    if (mixCfg.freqModMaxSec < mixCfg.freqModMinSec) mixCfg.freqModMaxSec = mixCfg.freqModMinSec;
                    break;
                case 8: // FREQ PERLIN MAX (10 .. 25 сек)
                    mixCfg.freqModMaxSec = std::clamp(mixCfg.freqModMaxSec + dirSign, 10, 25);
                    if (mixCfg.freqModMinSec > mixCfg.freqModMaxSec) mixCfg.freqModMinSec = mixCfg.freqModMaxSec;
                    break;
                case 9: // FREQ PERLIN DEPTH % (1 .. 10% макс)
                    mixCfg.freqDepthPct = std::clamp(mixCfg.freqDepthPct + dirSign, 1, 10);
                    break;
            }
            saveAutoMixConfig();
            return;
        }

        if (setupMode) {
            if (setupPage == 0) {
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
                    appCfg.themeIdx = 1 - appCfg.themeIdx;
                    saveConfig();
                } else if (setupItemIdx == 2) {
                    int bpmStep = (std::abs(delta) > 0.05f) ? 10 : 1;
                    lockDSP();
                    appCfg.masterBpm = std::clamp(appCfg.masterBpm + dirSign * bpmStep, 60, 240);
                    unlockDSP();
                    saveConfig();
                } else if (setupItemIdx == 3) {
                    appCfg.rndArchetype = (appCfg.rndArchetype + (dirSign > 0 ? 1 : (RND_COUNT - 1))) % RND_COUNT;
                    saveConfig();
                } else if (setupItemIdx == 4) {
                    lockDSP();
                    appCfg.outputGainMode = (appCfg.outputGainMode + (dirSign > 0 ? 1 : 2)) % 3;
                    unlockDSP();
                    saveConfig();
                }
            } else {
                if (setupItemIdx == 0) {
                    // Кнопка запуска/остановки автомикса с плавным 3.5-сек нарастанием/затуханием
                    lockDSP();
                    if (endlessMix.state == EndlessMixEngine::MIX_OFF || endlessMix.state == EndlessMixEngine::MIX_FADE_OUT) {
                        endlessMix.startMix();
                    } else {
                        endlessMix.stopMix();
                    }
                    unlockDSP();
                } else if (setupItemIdx == 1) {
                    // Переход в окно всех настроек автомикса
                    setupMode = false;
                    mixCfgMode = true;
                    mixCfgItemIdx = 0;
                } else if (setupItemIdx == 2) {
                    // Быстрый выбор длительности удержания пресета (30..180 сек)
                    mixCfg.presetHoldSec = std::clamp(mixCfg.presetHoldSec + dirSign * 15, 30, 180);
                    saveAutoMixConfig();
                } else if (setupItemIdx == 3) {
                    appCfg.scopeStyle = 1 - appCfg.scopeStyle;
                    saveConfig();
                } else if (setupItemIdx == 4) {
                    appCfg.scopeColorIdx = (appCfg.scopeColorIdx + (dirSign > 0 ? 1 : 5)) % 6;
                    saveConfig();
                } else if (setupItemIdx == 5) {
                    setupMode = false;
                    debugMode = true;
                }
            }
            return;
        }

        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (!m) return;
            lockDSP();
            if (modRow == 0) {
                if (modCol == 0) {
                    m->mode = (m->mode + (dirSign > 0 ? 1 : 2)) % 3;
                } else if (m->mode == MOD_PERLIN) {
                    if (modCol == 1) m->perlinSpeed    = std::clamp(m->perlinSpeed + delta, 0.0f, 1.0f);
                    if (modCol == 2) m->perlinScale    = std::clamp(m->perlinScale + delta, 0.0f, 1.0f);
                    if (modCol == 3) m->perlinContrast = std::clamp(m->perlinContrast + delta, 0.0f, 1.0f);
                } else if (m->mode == MOD_SEQ) {
                    if (modCol == 1) m->seqLen = (m->seqLen == 8) ? 16 : 8;
                    if (modCol == 2) m->seqSync = !m->seqSync;
                    if (modCol == 3) {
                        if (m->seqSync) {
                            m->seqDivIdx = (m->seqDivIdx + (dirSign > 0 ? 1 : 3)) % 4;
                        } else {
                            m->seqFreeRate = std::clamp(m->seqFreeRate + delta, 0.0f, 1.0f);
                        }
                    }
                    if (modCol == 4) {
                        m->seqRangeOct = 1 + ((m->seqRangeOct - 1 + (dirSign > 0 ? 1 : 2)) % 3);
                    }
                    if (modTargetType == 0) {
                        if (modCol == 5) {
                            m->seqScale = (m->seqScale + (dirSign > 0 ? 1 : (SCALE_COUNT - 1))) % SCALE_COUNT;
                        }
                        if (modCol == 6) {
                            m->seqRoot = (m->seqRoot + (dirSign > 0 ? 1 : 11)) % 12;
                        }
						}
}
} else if (modRow == 1 && m->mode == MOD_SEQ) {
int st = std::clamp(modCol, 0, m->seqLen - 1);
if (modTargetType == 0 && m->seqScale != SCALE_FREE) {
int degStep = (std::abs(delta) > 0.05f) ? 3 : 1;
m->nudgeStepDegree(st, dirSign * degStep);
} else {
m->stepVal[st] = std::clamp(m->stepVal[st] + delta, 0.0f, 1.0f);
}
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
case 4: target = &masterReverb.chorus; break;
}
if (target) {
lockDSP();
*target = std::clamp(*target + delta, 0.0f, 1.0f);
unlockDSP();
saveConfig(); // Постоянное сохранение настроек RVRB и CHORUS
}
return;
}
if (curRow < 0 || curRow > 2) return;
int chIdx = curCol / 2;
int subCol = curCol % 2;
SynthChannel& ch = channels[chIdx];
int paramIdx = (ch.page == 2) ? (curRow * 3 + subCol3) : (curRow * 2 + subCol);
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
applySmartRandomChannel(idx, appCfg.rndArchetype);
unlockDSP();
};
    auto triggerRandomAll = [&]() {
        for (int i = 0; i < 3; i++) randomizeChannel(i);
        rndFlashFrames = 10;
    };

    auto browsePresetSlot = [&](int slot) {
        currentPresetIdx = (slot + NUM_PRESETS) % NUM_PRESETS;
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
            unlockDSP();
            if (channels[curCol / 2].page == 2 && curRow == 2) curRow = 1;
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
        presets[slot].rev = { masterReverb.size, masterReverb.damp, masterReverb.mod, masterReverb.mix, masterReverb.chorus };
        unlockDSP();
        savePresetsToFile();
        pstFlashFrames = 12;
        pushDebugLog("[PRESET] SAVED TO P" + std::to_string(slot + 1));
    };

    auto moveLeft = [&]() {
        if (mixCfgMode) return;
        if (setupMode) {
            setupPage = 1 - setupPage;
            setupItemIdx = 0;
            return;
        }
        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (modRow == 0) {
                int maxCols = (m->mode == MOD_MANUAL) ? 1 : (m->mode == MOD_PERLIN ? 4 : getSeqTopCols());
                modCol = (modCol + maxCols - 1) % maxCols;
            } else {
                modCol = (modCol + m->seqLen - 1) % m->seqLen;
            }
        } else if (reverbMode) {
            revKnobIdx = (revKnobIdx + 4) % 5;
        } else if (curRow == -1) {
            topBtnIdx = (topBtnIdx + 3) % 4;
        } else {
            int chIdx = curCol / 2;
            if (curRow >= 0 && curRow <= 1 && channels[chIdx].page == 2) {
                if (subCol3 > 0) {
                    subCol3--;
                } else {
                    int prevCh = (chIdx + 2) % 3;
                    curCol = prevCh * 2 + 1;
                    subCol3 = (channels[prevCh].page == 2) ? 2 : 0;
                }
            } else {
                curCol = (curCol + 5) % 6;
                int newCh = curCol / 2;
                subCol3 = (channels[newCh].page == 2) ? 2 : 0;
            }
        }
    };

    auto moveRight = [&]() {
        if (mixCfgMode) return;
        if (setupMode) {
            setupPage = 1 - setupPage;
            setupItemIdx = 0;
            return;
        }
        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (modRow == 0) {
                int maxCols = (m->mode == MOD_MANUAL) ? 1 : (m->mode == MOD_PERLIN ? 4 : getSeqTopCols());
                modCol = (modCol + 1) % maxCols;
            } else {
                modCol = (modCol + 1) % m->seqLen;
            }
        } else if (reverbMode) {
            revKnobIdx = (revKnobIdx + 1) % 5;
        } else if (curRow == -1) {
            topBtnIdx = (topBtnIdx + 1) % 4;
        } else {
            int chIdx = curCol / 2;
            if (curRow >= 0 && curRow <= 1 && channels[chIdx].page == 2) {
                if (subCol3 < 2) {
                    subCol3++;
                } else {
                    int nextCh = (chIdx + 1) % 3;
                    curCol = nextCh * 2;
                    subCol3 = 0;
                }
            } else {
                curCol = (curCol + 1) % 6;
                int newCh = curCol / 2;
                subCol3 = 0;
            }
        }
    };

    auto moveUp = [&]() {
        if (mixCfgMode) {
            mixCfgItemIdx = (mixCfgItemIdx + MIX_CFG_ITEMS - 1) % MIX_CFG_ITEMS;
            return;
        }
        if (setupMode) {
            int cnt = getSetupPageCount(setupPage);
            setupItemIdx = (setupItemIdx + cnt - 1) % cnt;
            return;
        }
        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (m->mode == MOD_SEQ) {
                modRow = 1 - modRow;
                int maxTop = getSeqTopCols();
                if (modRow == 0 && modCol >= maxTop) modCol = maxTop - 1;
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
            int chIdx = curCol / 2;
            curRow = (channels[chIdx].page == 2) ? 1 : 2;
        }
    };

    auto moveDown = [&]() {
        if (mixCfgMode) {
            mixCfgItemIdx = (mixCfgItemIdx + 1) % MIX_CFG_ITEMS;
            return;
        }
        if (setupMode) {
            int cnt = getSetupPageCount(setupPage);
            setupItemIdx = (setupItemIdx + 1) % cnt;
            return;
        }
        if (modChIdx >= 0) {
            ParamModulator* m = getActiveMod();
            if (m->mode == MOD_SEQ) {
                modRow = 1 - modRow;
                int maxTop = getSeqTopCols();
                if (modRow == 0 && modCol >= maxTop) modCol = maxTop - 1;
            }
            return;
        }
        if (reverbMode) return;
        int chIdx = curCol / 2;
        int maxParamRow = (channels[chIdx].page == 2) ? 1 : 2;
        if (curRow == -1) {
            curRow = 0;
        } else if (curRow < maxParamRow) {
            curRow++;
        } else if (curRow == maxParamRow) {
            curRow = 3;
        } else {
            curRow = -1;
            topBtnIdx = (curCol <= 1) ? 0 : (curCol == 2 ? 1 : (curCol <= 4 ? 2 : 3));
        }
    };

    BacklightManager backlight;
    backlight.init();
    bool screenLocked = false;

    int pwrFd = open("/dev/input/event0", O_RDONLY | O_NONBLOCK);
    if (pwrFd < 0) pwrFd = open("/dev/input/event1", O_RDONLY | O_NONBLOCK);

    auto toggleScreenLock = [&]() {
        screenLocked = !screenLocked;
        if (screenLocked) {
            backlight.setOff();
            pushDebugLog("[LOCK] PLAYER MODE ON");
        } else {
            backlight.restore();
            pushDebugLog("[LOCK] PLAYER MODE OFF");
        }
    };


    while (running.load()) {
        cpuMon.update();

        if (pwrFd >= 0) {
            struct input_event ie;
            while (read(pwrFd, &ie, sizeof(ie)) == (ssize_t)sizeof(ie)) {
                if (ie.type == EV_KEY && ie.code == KEY_POWER && ie.value == 1) {
                    toggleScreenLock();
                }
            }
        }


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
			
			            if (ev.type == SDL_KEYDOWN) {
                if (ev.key.keysym.sym == SDLK_POWER || ev.key.keysym.sym == SDLK_END) {
                    toggleScreenLock();
                    continue;
                }
            }

            if (screenLocked) {
                if (ev.type == SDL_JOYBUTTONDOWN) {
                    int code = (int)ev.jbutton.button;
                    if (code == JOY_VOL_UP) {
                        float mv = std::clamp(masterVolume.load() + MASTER_VOLUME_STEP, 0.0f, 1.0f);
                        masterVolume.store(mv);
                        saveConfig();
                    } else if (code == JOY_VOL_DOWN) {
                        float mv = std::clamp(masterVolume.load() - MASTER_VOLUME_STEP, 0.0f, 1.0f);
                        masterVolume.store(mv);
                        saveConfig();
                    }
                }
                continue; // Все остальные кнопки в заблокированном режиме игнорируются
            }

			
            if (ev.type == SDL_JOYHATMOTION) {
                bool selectHeld = (joy && SDL_JoystickGetButton(joy, JOY_SELECT));
                bool anyModal = (debugMode || setupMode || mixCfgMode || reverbMode || modChIdx >= 0);

                if (!debugMode) {
                    if (selectHeld && !anyModal) {
						if (ev.jhat.value & SDL_HAT_LEFT)  browsePresetSlot(currentPresetIdx - 1);
						if (ev.jhat.value & SDL_HAT_RIGHT) browsePresetSlot(currentPresetIdx + 1);

                        if ((ev.jhat.value & SDL_HAT_UP) || (ev.jhat.value & SDL_HAT_DOWN)) {
                            int chIdx = curCol / 2;
                            int maxPages = appCfg.proMode ? 3 : 2;
                            channels[chIdx].page = (channels[chIdx].page + 1) % maxPages;
                            if (channels[chIdx].page == 2 && curRow == 2) curRow = 1;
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
                    setupMode = false;
                    mixCfgMode = false;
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
                } else if (mixCfgMode) {
                    float step = selectHeld ? 0.12f : 0.02f;
                    switch (code) {
                        case JOY_L1: adjustParam(-step); break;
                        case JOY_R1: adjustParam(+step); break;
                        case JOY_A:  adjustParam(+0.02f); break;
                        case JOY_B:
                        case JOY_Y:
                            mixCfgMode = false;
                            setupMode = true;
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
                } else if (setupMode) {
                    float step = selectHeld ? 0.12f : 0.02f;
                    switch (code) {
                        case JOY_L1: adjustParam(-step); break;
                        case JOY_R1: adjustParam(+step); break;
                        case JOY_A:
                            if (selectHeld) {
                                setupPage = 1 - setupPage;
                                setupItemIdx = 0;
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
                    float step = selectHeld ? 0.12f : 0.02f;
                    ParamModulator* m = getActiveMod();
                    SynthChannel& mch = channels[modChIdx];
                    int randBtnCol = (modTargetType == 0) ? 7 : 5;

                    switch (code) {
                        case JOY_L1: adjustParam(-step); break;
                        case JOY_R1: adjustParam(+step); break;
                        case JOY_A:
                            if (modRow == 0) {
                                if (m->mode == MOD_SEQ && modCol == randBtnCol) {
                                    lockDSP();
                                    m->randomizeSeq();
                                    unlockDSP();
                                } else {
                                    adjustParam(+0.02f);
                                }
                            } else if (modRow == 1 && m->mode == MOD_SEQ) {
                                // Цикл вероятностей шага Riffer: 100% -> 75% -> 50% -> MUTE
                                int st = std::clamp(modCol, 0, m->seqLen - 1);
                                lockDSP();
                                if (m->stepProb[st] == STEP_100) m->stepProb[st] = STEP_75;
                                else if (m->stepProb[st] == STEP_75) m->stepProb[st] = STEP_50;
                                else if (m->stepProb[st] == STEP_50) m->stepProb[st] = STEP_MUTE;
                                else m->stepProb[st] = STEP_100;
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
                        case JOY_X:
                            // Переключение типа фильтра LP -> BP -> HP прямо из окна модулятора CUT
                            if (modTargetType == 1) {
								lockDSP();
								mch.filterMode = (mch.filterMode + 1) % FLT_COUNT;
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
saveConfig();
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
// Select + X на канале переключает тип фильтра LP -> BP -> HP
if (selectHeld && code == JOY_X) {
lockDSP();
channels[chIdx].filterMode = (channels[chIdx].filterMode + 1) % FLT_COUNT;
unlockDSP();
continue;
}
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
if (channels[chIdx].page == 2 && curRow == 2) curRow = 1;
continue;
}
switch (code) {
case JOY_L1:
    if (curRow == -1 && topBtnIdx == 1) {
        browsePresetSlot(currentPresetIdx - (selectHeld ? 10 : 1));
    } else {
        adjustParam(-step);
    }
    break;
case JOY_R1:
    if (curRow == -1 && topBtnIdx == 1) {
        browsePresetSlot(currentPresetIdx + (selectHeld ? 10 : 1));
    } else {
        adjustParam(+step);
    }
    break;

case JOY_A:
if (curRow == -1) {
if (topBtnIdx == 0) {
setupMode = true;
setupPage = 0;
setupItemIdx = 0;
setFlashFrames = 8;
} else if (topBtnIdx == 1) {
    loadPresetSlot(currentPresetIdx);

} else if (topBtnIdx == 2) {
reverbMode = true;
revFlashFrames = 8;
} else {
triggerRandomAll();
}
} else if (curRow == 3) {
int maxPages = appCfg.proMode ? 3 : 2;
channels[chIdx].page = (channels[chIdx].page + 1) % maxPages;
if (channels[chIdx].page == 2 && curRow == 2) curRow = 1;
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

        if (screenLocked) {
            SDL_LockSurface(screen);
            drawFillRect(screen, 0, 0, SCREEN_W, SCREEN_H, 0xFF000000);
            SDL_UnlockSurface(screen);
            SDL_Flip(screen);
            SDL_Delay(100); // 10 FPS в кармане для экономии заряда батареи
            continue;
        }

        const UITheme& th = THEMES[appCfg.themeIdx];
        Uint32 activeScopeCol = (appCfg.scopeColorIdx == 0) ? th.scopeCol : SCOPE_CUSTOM_COLS[appCfg.scopeColorIdx];

        SDL_LockSurface(screen);
        drawFillRect(screen, 0, 0, SCREEN_W, SCREEN_H, th.bg);

        int scopeH = 112;
        drawRectOutline(screen, 10, 8, SCREEN_W - 20, scopeH, th.grid);
        drawLine(screen, 11, 8 + scopeH / 2, SCREEN_W - 11, 8 + scopeH / 2, th.panelBg);

        drawTextCentered(screen, 72, 15, "NOISEBRICK // V2", th.titleCol, 1);

        {
            float mv = masterVolume.load();
            const char* gainShort[3] = { "LO", "MED", "HI" };
            char volStr[32];
            std::snprintf(volStr, sizeof(volStr), "VOL %d%% [%s]",
                          (int)(mv * 100.0f + 0.5f), gainShort[appCfg.outputGainMode]);
            drawTextCentered(screen, 72, 26, volStr, th.textMain, 1);
        }

        // Отрисовка осциллографа (LINES или DOTS)
        int prevX = 12;
        int prevY = 8 + scopeH / 2;
        for (int x = 12; x < SCREEN_W - 12; x++) {
            int idx = (scopeWriteIdx + x) % SCREEN_W;
            float valS = scopeBuffer[idx];
            int y = (8 + scopeH / 2) - (int)(valS * (scopeH * 0.42f));
            y = std::clamp(y, 10, 8 + scopeH - 2);
            if (appCfg.scopeStyle == 0) {
                drawLine(screen, prevX, prevY, x, y, activeScopeCol);
            } else {
                putPixel(screen, x, y, activeScopeCol);
                putPixel(screen, x, y + 1, activeScopeCol);
            }
            prevX = x; prevY = y;
        }

        // Мигающий мелкий оранжевый квадратик в левом нижнем углу осциллографа при автомиксе
        if (endlessMix.isRunningOrFading()) {
            bool blinkOn = ((frameCounter / 18) % 2) == 0;
            if (blinkOn) {
                drawFillRect(screen, 16, 8 + scopeH - 12, 6, 6, 0xFFF26430);
            } else {
                drawRectOutline(screen, 16, 8 + scopeH - 12, 6, 6, 0xFF686D76);
            }
        }

        // BPM в правом нижнем углу рамки осциллографа
        {
            char bpmStr[20];
            std::snprintf(bpmStr, sizeof(bpmStr), "%d BPM", appCfg.masterBpm);
            drawTextLeft(screen, SCREEN_W - 66, 8 + scopeH - 12, bpmStr, th.textMain, 1);
        }

        bool modalOpen = (debugMode || setupMode || mixCfgMode || reverbMode || modChIdx >= 0);

        drawTopButton(screen, SCREEN_W - 332, 13, 64, 22, "SETUP", th.grid, th.focusCol, th.setupCol,
                      (!modalOpen && curRow == -1 && topBtnIdx == 0), setFlashFrames, (setupMode || mixCfgMode));

        char presetLabel[24];
        std::snprintf(presetLabel, sizeof(presetLabel), "< P%03d%s >",
                      currentPresetIdx + 1, presets[currentPresetIdx].used ? "*" : "");
        drawTopButton(screen, SCREEN_W - 262, 13, 82, 22, presetLabel, th.grid, th.focusCol, th.presetCol,
                      (!modalOpen && curRow == -1 && topBtnIdx == 1), pstFlashFrames);

        drawTopButton(screen, SCREEN_W - 174, 13, 56, 22, "RVRB", th.grid, th.focusCol, th.revCol,
                      (!modalOpen && curRow == -1 && topBtnIdx == 2), revFlashFrames,
                      (reverbMode || masterReverb.mix > 0.01f || masterReverb.chorus > 0.01f));

        drawTopButton(screen, SCREEN_W - 112, 13, 96, 22, "RANDOM [Y]", th.grid, th.focusCol, th.rndCol,
                      (!modalOpen && curRow == -1 && topBtnIdx == 3), rndFlashFrames);

        if (mixCfgMode) {
            // Отдельное окно детальных настроек автомикса (сохраняется в automix.cfg)
            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, th.grid);
            drawFillRect(screen, boxX, boxY, boxW, 18, th.setupCol);
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, "ENDLESS MIX SETTINGS (AUTOMIX.CFG)", 0xFF111215, 1);

            const char* mLabels[MIX_CFG_ITEMS] = {
                "PRESET HOLD TIME",
                "TEMPO DRIFT MODE",
                "CHANNEL CROSSFADE",
                "SETTLE PAUSE (NO KNOBS)",
                "FILTER SWEEP MIN",
                "FILTER SWEEP MAX",
                "FILTER SWEEP RANGE",
                "FREQ PERLIN MIN",
                "FREQ PERLIN MAX",
                "FREQ PERLIN DEPTH (MAX 10%)"
            };
            char mVals[MIX_CFG_ITEMS][36];
            std::snprintf(mVals[0], 36, "%.1f MIN (%dS)", mixCfg.presetHoldSec / 60.0f, mixCfg.presetHoldSec);
            std::snprintf(mVals[1], 36, "%s", mixCfg.bpmDrift ? "DRIFT (72..140)" : "FIXED BPM");
            std::snprintf(mVals[2], 36, "%d SEC", mixCfg.crossfadeSec);
            std::snprintf(mVals[3], 36, "%d SEC", mixCfg.settleSec);
            std::snprintf(mVals[4], 36, "%d SEC", mixCfg.cutSweepMinSec);
            std::snprintf(mVals[5], 36, "%d SEC", mixCfg.cutSweepMaxSec);
            std::snprintf(mVals[6], 36, "+-%d%%", mixCfg.cutRangePct);
            std::snprintf(mVals[7], 36, "%d SEC", mixCfg.freqModMinSec);
            std::snprintf(mVals[8], 36, "%d SEC", mixCfg.freqModMaxSec);
            std::snprintf(mVals[9], 36, "%d%%", mixCfg.freqDepthPct);

            for (int i = 0; i < MIX_CFG_ITEMS; i++) {
                int iy = boxY + 26 + i * 26;
                bool sel = (mixCfgItemIdx == i);
                if (sel) {
                    drawFillRect(screen, boxX + 20, iy - 3, boxW - 40, 20, 0xFF262A34);
                    drawRectOutline(screen, boxX + 20, iy - 3, boxW - 40, 20, th.focusCol);
                }
                drawTextLeft(screen, boxX + 34, iy + 3, mLabels[i], sel ? 0xFFE6E8EE : th.textMain, 1);
                drawTextLeft(screen, boxX + 360, iy + 3, mVals[i], sel ? th.focusCol : th.textDim, 1);
            }

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 14,
                             "DPAD U/D:SELECT   L1/R1:ADJUST   B/Y:BACK TO SETUP",
                             th.focusCol, 1);

        } else if (setupMode) {
            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, th.grid);
            drawFillRect(screen, boxX, boxY, boxW, 18, th.setupCol);

            char setupHeader[64];
            std::snprintf(setupHeader, sizeof(setupHeader), "SYSTEM SETUP // PAGE %d OF 2 (%s)",
                          setupPage + 1, setupPage == 0 ? "GENERAL & SOUND" : "ENDLESS MIX & SCOPE");
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, setupHeader, 0xFF111215, 1);

            if (setupPage == 0) {
                const char* items[5] = {
                    "INTERFACE MODE",
                    "COLOR THEME",
                    "MASTER TEMPO (BPM)",
                    "RANDOM ENGINE ARCHETYPE",
                    "HEADPHONE / OUTPUT GAIN"
                };
                char vals[5][48];
                std::snprintf(vals[0], 48, "%s", appCfg.proMode ? "PRO (PERLIN + RIFFER + ENV)" : "SIMPLE (CLASSIC 2-PAGE)");
                std::snprintf(vals[1], 48, "%s", th.name);
                std::snprintf(vals[2], 48, "%d BPM", appCfg.masterBpm);
                std::snprintf(vals[3], 48, "%s", RND_ARCH_NAMES[appCfg.rndArchetype]);
                std::snprintf(vals[4], 48, "%s", GAIN_MODE_NAMES[appCfg.outputGainMode]);

                for (int i = 0; i < 5; i++) {
                    int iy = boxY + 38 + i * 42;
                    bool sel = (setupItemIdx == i);
                    if (sel) {
                        drawFillRect(screen, boxX + 20, iy - 6, boxW - 40, 28, 0xFF262A34);
                        drawRectOutline(screen, boxX + 20, iy - 6, boxW - 40, 28, th.focusCol);
                    }
                    drawTextLeft(screen, boxX + 34, iy + 4, items[i], sel ? 0xFFE6E8EE : th.textMain, 1);
                    drawTextLeft(screen, boxX + 300, iy + 4, vals[i], sel ? th.focusCol : th.textDim, 1);
                }
            } else {
                bool mixActive = (endlessMix.state != EndlessMixEngine::MIX_OFF && endlessMix.state != EndlessMixEngine::MIX_FADE_OUT);
                const char* items[6] = {
                    "ENDLESS MIX AUTOPLAY",
                    "ENDLESS MIX PARAMETERS",
                    "PRESET HOLD DURATION",
                    "OSCILLOSCOPE STYLE",
                    "OSCILLOSCOPE COLOR",
                    "HARDWARE & CPU DEBUG"
                };
                char vals[6][48];
                if (endlessMix.state == EndlessMixEngine::MIX_FADE_OUT) {
                    std::snprintf(vals[0], 48, "FADING OUT (3.5S)...");
                } else if (mixActive) {
                    std::snprintf(vals[0], 48, "[ STOP MIX ] (RUNNING)");
                } else {
                    std::snprintf(vals[0], 48, "[ START MIX ] (3.5S FADE)");
                }
                std::snprintf(vals[1], 48, "PRESS [A] TO CONFIGURE");
                std::snprintf(vals[2], 48, "%.1f MIN (%d SEC)", mixCfg.presetHoldSec / 60.0f, mixCfg.presetHoldSec);
                std::snprintf(vals[3], 48, "%s", appCfg.scopeStyle == 0 ? "LINES (SMOOTH)" : "DOTS (LOW CPU)");
                std::snprintf(vals[4], 48, "%s", SCOPE_COLOR_NAMES[appCfg.scopeColorIdx]);
                std::snprintf(vals[5], 48, "PRESS [A] TO OPEN");

                for (int i = 0; i < 6; i++) {
                    int iy = boxY + 32 + i * 36;
                    bool sel = (setupItemIdx == i);
                    if (sel) {
                        drawFillRect(screen, boxX + 20, iy - 5, boxW - 40, 26, 0xFF262A34);
                        drawRectOutline(screen, boxX + 20, iy - 5, boxW - 40, 26, th.focusCol);
                    }
                    Uint32 valCol = sel ? th.focusCol : th.textDim;
if (i == 0 && mixActive) valCol = th.setupCol;
drawTextLeft(screen, boxX + 34, iy + 4, items[i], sel ? 0xFFE6E8EE : th.textMain, 1);
drawTextLeft(screen, boxX + 300, iy + 4, vals[i], valCol, 1);
}
}
drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 14,
"DPAD L/R:PAGE [1/2]   U/D:SELECT   L1/R1/A:ACTIVATE   B/Y:CLOSE",
th.focusCol, 1);
} else if (debugMode) {
int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
drawRectOutline(screen, boxX, boxY, boxW, boxH, th.grid);
drawFillRect(screen, boxX, boxY, boxW, 18, th.setupCol);
drawTextCentered(screen, SCREEN_W / 2, boxY + 5, "HARDWARE, AUDIO & CPU DEBUG MONITOR", 0xFF111215, 1);
char infoLine1[96];
std::snprintf(infoLine1, sizeof(infoLine1), "CPU LOAD: SYS %.1f%%  (NOISEBRICK PROCESS: %.1f%%)",
cpuMon.sysCpuPct, cpuMon.appCpuPct);
drawTextLeft(screen, boxX + 12, boxY + 26, infoLine1, th.focusCol, 1);
char infoLine2[96];
std::snprintf(infoLine2, sizeof(infoLine2), "AUDIO: %s  |  JOY: %s",
audioStatusStr, joy ? SDL_JoystickName(0) : "NONE");
drawTextLeft(screen, boxX + 12, boxY + 40, infoLine2, th.textMain, 1);
char infoLine3[96];
std::snprintf(infoLine3, sizeof(infoLine3), "LAST BUTTON: %d (%s)", lastBtnCode, lastEventStr.c_str());
drawTextLeft(screen, boxX + 12, boxY + 54, infoLine3, th.setupCol, 1);
drawLine(screen, boxX + 10, boxY + 68, boxX + boxW - 10, boxY + 68, th.grid);
int logY = boxY + 76;
for (size_t i = 0; i < debugHistory.size(); i++) {
drawTextLeft(screen, boxX + 14, logY + (int)i * 14, debugHistory[i].c_str(), th.textMain, 1);
}
drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 16,
"B:TEST 440HZ TONE   A / SEL+VOL+:CLOSE DEBUG   MENU:EXIT",
th.focusCol, 1);
} else if (modChIdx >= 0) {
SynthChannel& mch = channels[modChIdx];
ParamModulator* m = getActiveMod();
Uint32 mAccent = th.ch[modChIdx];
int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
drawRectOutline(screen, boxX, boxY, boxW, boxH, th.grid);
drawFillRect(screen, boxX, boxY, boxW, 18, mAccent);
char titleStr[64];
if (modTargetType == 0) {
std::snprintf(titleStr, sizeof(titleStr), "CH %d // FREQUENCY (RIFFER)", modChIdx + 1);
} else {
std::snprintf(titleStr, sizeof(titleStr), "CH %d // FILTER CUTOFF [MODE: %s - PRESS X]",
modChIdx + 1, FLT_NAMES[mch.filterMode]);
}
drawTextCentered(screen, SCREEN_W / 2, boxY + 5, titleStr, 0xFF111215, 1);
const char* modeNames[3] = { "MANUAL", "PERLIN", "SEQ" };
int topY = boxY + 26;
bool sel0 = (modRow == 0 && modCol == 0);
int modeW = (modTargetType == 0 && m->mode == MOD_SEQ) ? 74 : 96;
drawFillRect(screen, boxX + 10, topY, modeW, 22, sel0 ? mAccent : 0xFF1E222B);
drawRectOutline(screen, boxX + 10, topY, modeW, 22, sel0 ? th.focusCol : th.grid);
char modeLbl[24];
if (modTargetType == 0 && m->mode == MOD_SEQ) std::snprintf(modeLbl, sizeof(modeLbl), "%s", modeNames[m->mode]);
else std::snprintf(modeLbl, sizeof(modeLbl), "MODE:%s", modeNames[m->mode]);
drawTextCentered(screen, boxX + 10 + modeW / 2, topY + 7, modeLbl, sel0 ? 0xFF111215 : th.textMain, 1);
if (m->mode == MOD_MANUAL) {
drawTextCentered(screen, SCREEN_W / 2, boxY + 135,
"STATIC MANUAL KNOB MODE (USE L1/R1 TO SWITCH TO PERLIN OR SEQ)",
th.textDim, 1);
} else if (m->mode == MOD_PERLIN) {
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
drawFillRect(screen, pPrevX - 2, pPrevY - 2, 5, 5, th.focusCol);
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
mAccent, th.bgArc, th.textMain, th.focusCol, (modRow == 0 && modCol == k + 1), true);
}
} else if (m->mode == MOD_SEQ) {
const char* divNames[4] = { "1/4", "1/8", "1/16", "1/32" };
int numTopBtns = (modTargetType == 0) ? 7 : 5;
char seqBtns[7][18];
int btnWidths[7];
if (modTargetType == 0) {
std::snprintf(seqBtns[0], 18, "ST:%d", m->seqLen);
std::snprintf(seqBtns[1], 18, "%s", m->seqSync ? "SYNC" : "FREE");
if (m->seqSync) std::snprintf(seqBtns[2], 18, "%s", divNames[m->seqDivIdx]);
else std::snprintf(seqBtns[2], 18, "%.1fH", m->getFreeStepsPerSec());
std::snprintf(seqBtns[3], 18, "%dOCT", m->seqRangeOct);
std::snprintf(seqBtns[4], 18, "%s", SCALE_NAMES[m->seqScale]);
std::snprintf(seqBtns[5], 18, "%s", (m->seqScale == SCALE_FREE) ? "--" : NOTE_NAMES[m->seqRoot]);
std::snprintf(seqBtns[6], 18, "RND");
int wArr[7] = { 56, 54, 54, 54, 72, 46, 52 };
for (int i = 0; i < 7; i++) btnWidths[i] = wArr[i];
} else {
std::snprintf(seqBtns[0], 18, "STEPS:%d", m->seqLen);
std::snprintf(seqBtns[1], 18, "%s", m->seqSync ? "SYNC:BPM" : "FREE:HZ");
if (m->seqSync) std::snprintf(seqBtns[2], 18, "DIV:%s", divNames[m->seqDivIdx]);
else std::snprintf(seqBtns[2], 18, "%.1f ST/S", m->getFreeStepsPerSec());
std::snprintf(seqBtns[3], 18, "RNG:%d OCT", m->seqRangeOct);
std::snprintf(seqBtns[4], 18, "RAND SEQ");
int wArr[5] = { 76, 80, 84, 84, 84 };
for (int i = 0; i < 5; i++) btnWidths[i] = wArr[i];
}
int curX = boxX + modeW + 16;
for (int b = 0; b < numTopBtns; b++) {
bool bSel = (modRow == 0 && modCol == b + 1);
bool isRand = (b == numTopBtns - 1);
Uint32 bCol = isRand ? th.focusCol : mAccent;
drawFillRect(screen, curX, topY, btnWidths[b], 22, bSel ? bCol : 0xFF1E222B);
drawRectOutline(screen, curX, topY, btnWidths[b], 22, bSel ? th.focusCol : th.grid);
drawTextCentered(screen, curX + btnWidths[b] / 2, topY + 7, seqBtns[b],
bSel ? 0xFF111215 : th.textMain, 1);
curX += btnWidths[b] + 5;
}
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
int prob = m->stepProb[s];
bool activeStep = (prob != STEP_MUTE);
Uint32 cellBorder = isStepSel ? th.focusCol : (isPlaying ? mAccent : 0xFF262A34);
drawRectOutline(screen, cx, cy, cw, ch, cellBorder);
if (isStepSel) {
drawRectOutline(screen, cx - 1, cy - 1, cw + 2, ch + 2, th.focusCol);
}
int barH = (int)(m->stepVal[s] * (ch - 6));
if (barH < 4) barH = 4;
Uint32 barCol = activeStep ? (isPlaying ? 0xFFE6E8EE : mAccent) : 0xFF2D323E;
// Визуальное отображение вероятности: 100% сплошной, 75% с полосой, 50% пунктирный
if (prob == STEP_100 || prob == STEP_MUTE) {
drawFillRect(screen, cx + 2, cy + ch - 2 - barH, cw - 4, barH, barCol);
} else if (prob == STEP_75) {
drawFillRect(screen, cx + 2, cy + ch - 2 - barH, cw - 4, barH, barCol);
drawFillRect(screen, cx + 2, cy + ch - 2 - barH, cw - 4, 3, 0xFF101216);
} else {
for (int py = cy + ch - 2 - barH; py < cy + ch - 2; py += 4) {
drawFillRect(screen, cx + 2, py, cw - 4, 2, barCol);
}
}
char stLbl[8];
if (modTargetType == 0 && m->seqScale != SCALE_FREE) {
int midiNote = 60;
quantizeStepToFreqNorm(m->stepVal[s], mch.freq, m->seqRangeOct, m->seqScale, m->seqRoot, &midiNote);
formatMidiNote(midiNote, stLbl, sizeof(stLbl));
} else {
std::snprintf(stLbl, sizeof(stLbl), "%d", s + 1);
}
drawTextCentered(screen, cx + cw / 2, cy + ch + 5, stLbl,
activeStep ? (isStepSel ? th.focusCol : th.textMain) : th.textDim, 1);
}
}
drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 16,
"DPAD:NAV  L1/R1:NOTE/VAL  A:PROB(100/75/50/OFF)  B:TRIG  Y:BACK",
th.focusCol, 1);
        } else if (reverbMode) {
            int boxX = 16, boxY = 128, boxW = SCREEN_W - 32, boxH = SCREEN_H - 152;
            drawFillRect(screen, boxX, boxY, boxW, boxH, th.panelBg);
            drawRectOutline(screen, boxX, boxY, boxW, boxH, th.grid);
            drawFillRect(screen, boxX, boxY, boxW, 18, th.revCol);
            drawTextCentered(screen, SCREEN_W / 2, boxY + 5, "MASTER STEREO REVERB & BBD CHORUS (PERSISTENT)", 0xFF111215, 1);

            const char* rLabels[5] = { "SIZE", "DAMP", "MOD", "MIX", "CHORUS" };
            float rVals[5] = { masterReverb.size, masterReverb.damp, masterReverb.mod, masterReverb.mix, masterReverb.chorus };
            char rValStr[5][16];
            std::snprintf(rValStr[0], 16, "%d%%", (int)(masterReverb.size * 100));
            std::snprintf(rValStr[1], 16, "%d%%", (int)(masterReverb.damp * 100));
            std::snprintf(rValStr[2], 16, "%d%%", (int)(masterReverb.mod  * 100));
            std::snprintf(rValStr[3], 16, "%d%%", (int)(masterReverb.mix  * 100));
            std::snprintf(rValStr[4], 16, "%d%%", (int)(masterReverb.chorus * 100));

            int spacing = boxW / 5;
            int knobY = boxY + 135;
            for (int k = 0; k < 5; k++) {
                int kx = boxX + spacing / 2 + k * spacing;
                bool isLit = (k == 4) ? (masterReverb.chorus > 0.01f) : (masterReverb.mix > 0.01f);
                drawKnob(screen, kx, knobY, rVals[k], rLabels[k], rValStr[k],
                         th.revCol, th.bgArc, th.textMain, th.focusCol, (revKnobIdx == k), isLit);
            }

            drawTextCentered(screen, SCREEN_W / 2, boxY + boxH - 18,
                             "DPAD L/R:SELECT   L1/R1:ADJUST   X:REVERB 45%   A/Y:CLOSE",
                             th.focusCol, 1);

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
                char cutLabelBuf[16];

                if (ch.page == 0) {
                    std::snprintf(cutLabelBuf, sizeof(cutLabelBuf), "CUT-%s%s",
                                  FLT_NAMES[ch.filterMode],
                                  (appCfg.proMode && ch.cutMod.mode != MOD_MANUAL) ? "*" : "");

                    labels[0] = "WAVE";
                    labels[1] = (appCfg.proMode && ch.freqMod.mode != MOD_MANUAL) ? "FREQ*" : "FREQ";
                    labels[2] = "TYPE";
                    labels[3] = "DIST";
                    labels[4] = cutLabelBuf;
                    labels[5] = "VOL";

                    vals[0] = ch.wave;
                    vals[1] = (appCfg.proMode && ch.freqMod.mode != MOD_MANUAL) ? ch.freqMod.smoothedOutput : ch.freq;
                    vals[2] = ch.distType;
                    vals[3] = ch.distAmt;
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

                    vals[0] = ch.res;       vals[1] = ch.lfoRate;
                    vals[2] = ch.lfoDepth;  vals[3] = ch.delayTime;
                    vals[4] = ch.delayFb;   vals[5] = ch.delayMix;

                    std::snprintf(valStr[0], 16, "%d%%", (int)(ch.res * 100));
                    std::snprintf(valStr[1], 16, "%.1f HZ", ch.getLfoHz());
                    std::snprintf(valStr[2], 16, "%d%%", (int)(ch.lfoDepth * 100));
                    std::snprintf(valStr[3], 16, "%d MS", ch.getDelayMs());
                    std::snprintf(valStr[4], 16, "%d%%", (int)(ch.delayFb * 100));
                    std::snprintf(valStr[5], 16, "%d%%", (int)(ch.delayMix * 100));
                } else {
                    labels[0] = "ATK";   labels[1] = "DEC";   labels[2] = "ENV-C";
                    labels[3] = "ENV-P"; labels[4] = "GLIDE"; labels[5] = "PAN";

                    vals[0] = ch.atk;      vals[1] = ch.dec;    vals[2] = ch.envCut;
                    vals[3] = ch.envPitch; vals[4] = ch.glide;  vals[5] = ch.pan;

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
                                     accent, th.bgArc, th.textMain, th.focusCol, isSel, ch.active);
                        }
                    }
                } else {
                    int selParam = (curRow >= 0 && curRow <= 1) ? (curRow * 3 + subCol3) : -1;
                    bool chFocused = ((curCol / 2) == c);

                    for (int sIdx = 0; sIdx < 6; sIdx++) {
                        int sr = sIdx / 3;
                        int sc = sIdx % 3;
                        int sx = x0 + (colW / 6) + sc * (colW / 3);
                        int sy = topY + 78 + sr * 136;
                        bool isSel = chFocused && (selParam == sIdx);

                        drawVSlider(screen, sx, sy, vals[sIdx], labels[sIdx], valStr[sIdx],
                                    accent, th.grid, th.textMain, th.focusCol, isSel, ch.active);
                    }
                }

                int pagY = bottomY - 13;
                int centerX = x0 + colW / 2;
                bool pagFocused = (curRow == 3) && ((curCol / 2) == c);
                int numPages = appCfg.proMode ? 3 : 2;
                int totalW = numPages * 14 - 6;
                int startPx = centerX - totalW / 2;

                if (pagFocused) {
                    drawRectOutline(screen, startPx - 5, pagY - 3, totalW + 10, 12, th.focusCol);
                }

                for (int p = 0; p < numPages; p++) {
                    int px = startPx + p * 14;
                    if (ch.page == p) drawFillRect(screen, px, pagY, 8, 6, accent);
                    else drawRectOutline(screen, px, pagY, 8, 6, th.textDim);
                }
            }
        }

        if (modChIdx >= 0) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "DPAD:NAV  L1/R1:NOTE/VAL  A:PROB  X:FLT-MODE  B:TRIG  Y:BACK",
                             th.focusCol, 1);
        } else if (reverbMode) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "DPAD:KNOB  L1/R1:FINE  SEL+L1/R1:FAST  X:REVERB 45%  B:TRIG  A:BACK",
                             th.focusCol, 1);
        } else if (!debugMode && !setupMode && !mixCfgMode && curRow == -1 && topBtnIdx == 1) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "L1/R1:BROWSE (+-1)  SEL+L1/R1:BROWSE (+-10)  A:LOAD  SEL+Y:SAVE",
                             th.focusCol, 1);
        } else if (!debugMode && !setupMode && !mixCfgMode && appCfg.proMode && channels[curCol / 2].page == 0 &&
                   ((curRow == 0 && (curCol % 2) == 1) || (curRow == 2 && (curCol % 2) == 0))) {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "SEL+B:RIFFER/PERLIN  SEL+X:LP/BP/HP  L1/R1:VAL  A:MUTE  X:RND-CH",
                             th.focusCol, 1);
        } else {
            drawTextCentered(screen, SCREEN_W / 2, SCREEN_H - 14,
                             "SEL+A:PAGE  SEL+X:LP/BP/HP  SEL+Y:SAVE  A:MUTE  B:TRIG  X:RND-CH  Y:RND-ALL",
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
							

