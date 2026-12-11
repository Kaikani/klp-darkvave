/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kai Laigo Productions */
/* KLP EBM. Seven beats on the seven keys F3..B3; the keys from middle C up play a lead over them. Each beat runs
 * up to four drum lanes and a 16th-note bassline, whose root either follows the lowest lead key held or sits where
 * the player put it. The drum voices are KLP Space Cowboy's, re-derived to synthesise in real time instead of
 * rendering into buffers, which there is no room for here.
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope. */
#include <stddef.h>
#include "fastmath.h"

#define SR 44100.0f
#define DT (1.0f / SR)
#define NBEATS 7
#define NTRIG 7u                         /* keys 0..6 (F3..B3) fire beats */
#define LEAD_KEY0 7u                     /* the first playable key */
#define NLEAD 6u                         /* lead voices: a six-note chord */
#define LEAD_NOTE0 60                    /* middle C with octave 0 (key 0 is F3 = 53) */
#define NLANES 4
#define NDVOICE 6                        /* drum voices sounding at once */
#define REST (-128)

#define NWAVE 19
enum { WV_SINE, WV_TRI, WV_SAW, WV_SQUARE, WV_PULSE25, WV_PULSE12, WV_SUBGROWL, WV_REZ,
       WV_BUZZ, WV_BRASS, WV_HOLLOW, WV_ORGAN, WV_STRINGS, WV_VOX, WV_GLASS, WV_BELL,
       WV_METAL, WV_SYNCSAW, WV_FOLD };
static const char *const WAVE_NAME[NWAVE] = {
    "SINE", "TRI", "SAW", "SQUARE", "PULSE25", "PULSE12", "SUBGROWL", "REZ",
    "BUZZ", "BRASS", "HOLLOW", "ORGAN", "STRINGS", "VOX", "GLASS", "BELL",
    "METAL", "SYNCSAW", "FOLD"};

/* --------------------------------------------------------------- presets --- */
/* A reduced parameter set: two layers, one filter, two envelopes, one LFO. Space Cowboy's unison, sixteen filter
 * types, arpeggiator and FX sends are left out -- they do not fit the CPU here, and EBM leads do not need them. */
typedef struct {
    uint8_t wa, wb;                      /* layer waves */
    int8_t semi_b, fine_b;               /* layer B transpose, detune in cents */
    uint8_t lvl_a, lvl_b;                /* 0..100 */
    uint8_t ftype, cutoff, reso;         /* 0 LP, 1 BP, 2 HP; 0..100 */
    int8_t fenv;                         /* -100..100 */
    uint8_t fa, fd, fs, fr;              /* filter envelope */
    uint8_t aa, ad, asus, ar;            /* amp envelope */
    uint8_t lfo_dest, lfo_rate, lfo_depth;   /* 0 off 1 pitch 2 filter 3 amp */
    uint8_t glide, drive, noise, vel_amp;
} patch_t;
typedef struct { const char *name; patch_t p; } preset_t;

#define NPRESET 21
static const preset_t PRESET[NPRESET] = {
/*  name          wa          wb          sb fb  la  lb  ft  cut rez fenv fa fd fs fr  aa ad as ar  ld lr ldp gl dr nz va */
{"BODY LEAD", {WV_SAW,      WV_SAW,      0, 12, 90, 70, 0,  55, 30,  45, 0,18, 20,15,  0,40,90,12,  0, 0,  0,  0,35, 0, 60}},
{"RIVETHEAD", {WV_SQUARE,   WV_PULSE25,  0,  9, 85, 75, 0,  45, 45,  60, 0,12, 10,12,  0,30,85,10,  0, 0,  0,  0,55, 0, 65}},
{"STAB 242", {WV_BRASS,    WV_SAW,      0,  7, 95, 55, 0,  60, 25,  55, 0, 9,  0,10,  0,16, 0,10,  0, 0,  0,  0,45, 0, 75}},
{"HOOVER", {WV_BUZZ,     WV_SAW,    -12, 14, 85, 70, 0,  65, 35,  35, 2,30, 40,20,  3,25,80,18,  1,30, 14,  0,50, 0, 55}},
{"ACID SNEER", {WV_REZ,      WV_SAW,      0,  5, 95, 35, 0,  38, 72,  70, 0, 8,  5, 8,  0,24,70, 8,  0, 0,  0, 14,40, 0, 70}},
{"PULSE LEAD", {WV_PULSE12,  WV_PULSE25,  0, 11, 85, 60, 0,  58, 38,  40, 0,14, 25,14,  0,34,88,12,  2,52, 20,  0,30, 0, 60}},
{"SYNC EDGE", {WV_SYNCSAW,  WV_SQUARE,   0,  8, 85, 55, 0,  42, 45,  55, 0,10, 12,12,  0,26,78,10,  0, 0,  0,  0,48, 0, 66}},
{"COLD LEAD", {WV_TRI,      WV_SINE,    12,  6, 85, 45, 0,  48, 20,  30, 4,34, 45,25,  6,40,85,30,  1,24, 10, 10,15, 0, 55}},
{"SUB GROWL", {WV_SUBGROWL, WV_SINE,   -12,  0, 95, 45, 0,  30, 15,  35, 0,14, 10,10,  0,30,80,10,  0, 0,  0,  8,30, 0, 60}},
{"RUBBER BASS", {WV_SAW,      WV_SQUARE, -12,  4, 90, 50, 0,  34, 55,  65, 0,10,  0,10,  0,22,60, 8,  0, 0,  0,  6,38, 0, 70}},
{"ACID BASS", {WV_REZ,      WV_SINE,   -12,  0, 95, 40, 0,  26, 80,  78, 0, 7,  0, 8,  0,20,55, 8,  0, 0,  0, 20,45, 0, 72}},
{"SAW BASS", {WV_SAW,      WV_SUBGROWL,-12, 3, 85, 60, 0,  32, 25,  50, 0,12,  5,10,  0,26,70, 9,  0, 0,  0,  0,32, 0, 66}},
{"COLD PAD", {WV_STRINGS,  WV_SAW,      0, 13, 80, 55, 0,  42, 18,  28, 30,55,60,50, 35,60,90,55,  2,16, 16,  0,10, 0, 40}},
{"GLASS PAD", {WV_GLASS,    WV_SINE,    12,  9, 70, 55, 0,  52, 15,  25, 26,50,55,48, 30,55,88,50,  2,20, 18,  0, 8, 0, 42}},
{"CHOIR VOX", {WV_VOX,      WV_STRINGS,  0, 10, 80, 50, 0,  46, 20,  22, 34,58,62,52, 38,62,92,58,  2,14, 14,  0, 6, 0, 40}},
{"NIGHT STR", {WV_STRINGS,  WV_VOX,    -12,  7, 85, 45, 0,  38, 22,  30, 28,52,58,46, 32,58,90,54,  1,12, 10,  0,10, 0, 42}},
{"ORGAN DUSK", {WV_ORGAN,    WV_SINE,    12,  4, 85, 40, 0,  56, 18,  12, 2,20, 85,25,  2,24,92,22,  2,18, 12,  0,14, 0, 48}},
{"BELL TOLL", {WV_BELL,     WV_METAL,    0,  4, 80, 55, 0,  34, 25,  30, 0,55, 12,60,  0,70, 6,66,  0, 0,  0,  0,20, 0, 55}},
{"METAL STAB", {WV_METAL,    WV_SYNCSAW,  0,  6, 90, 65, 0,  52, 42,  60, 0, 8,  0, 9,  0,15, 0, 9,  0, 0,  0,  0,60, 0, 75}},
{"NOISE SWELL", {WV_SAW,      WV_SAW,      0, 20, 50, 50, 1,  50, 45,  55, 40,60,50,55, 45,70,85,60,  2,10, 24,  0,12,60, 35}},
{"FOLDER", {WV_FOLD,     WV_SUBGROWL,-12, 4, 85, 60, 0,  36, 50,  62, 0,10,  5,10,  0,24,62, 9,  0, 0,  0,  0,52, 0, 70}},
};




/* The drum bus drive, and the master's soft knee. */
#define DRUM_DRIVE 2.5f
#define DRUM_NORM 1.0135f                /* 1/tanh(DRUM_DRIVE): a lone peak comes through at its own height */
#define LIM_C 8300000.0f
#define LIM_T 7000000.0f
#define LIM_R (LIM_C - LIM_T)

/* --------------------------------------------------------------- drums --- */
enum { DR_KICK8, DR_KICK9, DR_KICKHARD, DR_SNARE9, DR_CLAP, DR_SNAP,
       DR_HATC, DR_HATO, DR_RIM, DR_ZAP, DR_IMPACT, DR_CRASH, DR_NUM };
enum { DT_KICK, DT_SNARE, DT_CLAP, DT_HAT, DT_RIM, DT_ZAP, DT_CYM, DT_SNAP, DT_IMPACT };

typedef struct {
    uint8_t type;
    const char *tag;                     /* four characters for the screen */
    float a, b, c, d, e, f;              /* meaning depends on the type */
    float trim;                          /* stands in for the renderer's peak normalisation */
} ddef_t;

/* The numbers are Space Cowboy's. Its renderer normalised each drum to peak 1, which cannot be done a sample at a
 * time, so trim stands in for it, set by ear: the balance may want a nudge. */
static const ddef_t DRUM[DR_NUM] = {
    /* KICK: f0, f1, drop secs, amp decay secs, drive, click */
    {DT_KICK,   "KICK", 160.0f,  46.0f, 0.035f, 0.30f, 1.4f, 0.10f, 0.95f},
    {DT_KICK,   "KICK", 300.0f,  52.0f, 0.020f, 0.16f, 3.2f, 0.35f, 0.95f},
    {DT_KICK,   "KICK", 600.0f,  47.0f, 0.008f, 0.085f, 9.0f, 0.75f, 0.95f},
    /* SNARE: f1, f2, tone decay, noise decay, noise mix */
    {DT_SNARE,  "SNR ", 220.0f, 390.0f, 0.05f,  0.23f, 0.85f, 0.0f, 0.70f},
    {DT_CLAP,   "CLAP", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.55f},
    {DT_SNAP,   "SNAP", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.60f},
    /* HAT: decay secs */
    {DT_HAT,    "HAT ", 0.030f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.55f},
    {DT_HAT,    "HATO", 0.190f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.50f},
    {DT_RIM,    "RIM ", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.60f},
    {DT_ZAP,    "ZAP ", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.55f},
    {DT_IMPACT, "IMP ", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.70f},
    /* CYM: decay secs, noise amount */
    {DT_CYM,    "CRSH", 0.9f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.45f},
};

static float K_HAT, K_CYM, K_IMP;        /* one-pole coefficients, fixed: worked out once at boot */
static const float HAT_F[6] = {2637.0f, 3830.0f, 4370.0f, 5310.0f, 6420.0f, 8100.0f};
static const float CYM_F[8] = {1930.0f, 2450.0f, 3170.0f, 3990.0f, 5230.0f, 6710.0f, 8420.0f, 10370.0f};

typedef struct {
    uint8_t busy, id;
    float t;                             /* seconds since the hit, for the staged shapes */
    float env, env2, f, fk, lvl, norm;
    float k1, k2;                        /* the decay per sample: exp() belongs at the hit, not in the loop */
    float ph[8];
    float lp, hp, bp1, bp2;
    float cb, ct;                        /* CLAP: its bursts and its tail, each decaying on its own */
    uint8_t cn, ctail;
} dvoice_t;
static dvoice_t dv[NDVOICE];

/* ---------------------------------------------------------------- beats --- */
typedef struct { uint8_t drum, lvl; uint16_t mask; } lane_t;   /* lvl 0..100 */
typedef struct {
    lane_t lane[NLANES];
    uint8_t nlanes;
    int8_t bass[16];
} pattern_t;
typedef struct { const char *name; pattern_t p; } beat_t;

/* Seven of Space Cowboy's ninety-six, curated for EBM and darkwave: its drum patterns verbatim, the basslines new. */
static const beat_t BEAT[NBEATS] = {
    {"DRIVING", {{{DR_KICK9, 100, 0x1111u}, {DR_HATO, 60, 0x4444u},
                 {DR_CLAP, 85, 0x1010u}, {DR_HATC, 26, 0xFFFFu}}, 4,
     {0, 0, 0, 12, 0, 0, 0, 12, 0, 0, 0, 12, 0, 0, 7, 12}}},
    {"GRINDER", {{{DR_KICKHARD, 100, 0x9111u}, {DR_SNARE9, 95, 0x5010u},
                 {DR_ZAP, 60, 0x4924u}, {DR_HATC, 40, 0xFFFFu}}, 4,
     {0, 0, 12, 0, 0, 0, 12, 0, 0, 0, 10, 0, 0, 0, 12, 0}}},
    {"RIVET", {{{DR_KICKHARD, 100, 0x3333u}, {DR_SNAP, 85, 0x1010u},
                 {DR_HATC, 32, 0xFFFFu}, {DR_HATO, 45, 0x0808u}}, 4,
     {0, 0, REST, REST, 0, 0, REST, REST, 12, 12, REST, REST, 0, 0, 10, 12}}},
    {"HAMMER", {{{DR_KICKHARD, 100, 0x5555u}, {DR_IMPACT, 85, 0x0101u},
                 {DR_HATC, 38, 0xAAAAu}, {DR_SNARE9, 90, 0x1010u}}, 4,
     {0, REST, 0, REST, 0, REST, 12, REST, 0, REST, 0, REST, 10, REST, 12, REST}}},
    {"PRESS", {{{DR_KICKHARD, 100, 0x1249u}, {DR_SNARE9, 100, 0x1010u},
                 {DR_IMPACT, 80, 0x0001u}, {DR_HATC, 22, 0xFFFFu}}, 4,
     {0, REST, REST, 0, REST, REST, 0, REST, REST, 0, REST, REST, 12, REST, 10, REST}}},
    {"CORRODE", {{{DR_KICKHARD, 100, 0x0511u}, {DR_SNARE9, 92, 0x1010u},
                 {DR_CRASH, 60, 0x0001u}, {DR_HATO, 50, 0x4444u}}, 4,
     {0, REST, REST, REST, REST, REST, 0, REST, 12, REST, REST, REST, 10, REST, REST, REST}}},
    {"NIGHTDR", {{{DR_KICK8, 90, 0x1111u}, {DR_RIM, 60, 0x4040u},
                 {DR_HATC, 30, 0x4444u}}, 3,
     {0, REST, REST, REST, 7, REST, REST, REST, 10, REST, REST, REST, 7, REST, REST, REST}}},
};

#define SET_MAGIC 0x4B454238u            /* "KEB8": the beats were rewritten, so stored ones are retired */
typedef struct {
    uint32_t magic;
    uint8_t tempo;                       /* 60..200 BPM */
    uint8_t beat;
    uint8_t drum_lvl, bass_lvl, lead_lvl;    /* 0..16 */
    uint8_t preset;                      /* lead patch */
    uint8_t bass_preset;                 /* bassline patch, same bank */
    uint8_t edited;                      /* bit 0 lead, bit 1 bass: the copy below is the live one */
    patch_t wc_lead, wc_bass;            /* the working copies the editor changes */
    uint8_t beats_edited;                /* one bit per beat: the copy below is the live one */
    pattern_t wc_beat[NBEATS];           /* the sequencer's editable patterns */
    uint8_t fx_ld, fx_lr, fx_dr;         /* lead->delay, lead->reverb, drums->reverb, 0..100 */
    uint8_t fx_div, fx_fb, fx_size, fx_damp;
    uint8_t bass_follow;                 /* 1 FOLLOW, 0 FIXED */
    int8_t bass_root;                    /* FIXED root, MIDI note */
    int8_t octave;
    uint8_t ble_off;
    uint8_t rsv[2];
} settings_t;
static settings_t set;
static uint8_t set_dirty;

/* ------------------------------------------------------------ wavetables --- */
/* Space Cowboy's harmonic recipes, which are formulas rather than data, so they cross over exactly. What cannot
 * cross is its table size: ten full-length mips per wave is 80 KB each. Here each mip halves, so a wave is 4 KB. */
#define WT_MIPS 8
#define WT_TOTAL 1020u
static const uint16_t WT_LEN[WT_MIPS] = {512u, 256u, 128u, 64u, 32u, 16u, 8u, 4u};
static const uint16_t WT_OFF[WT_MIPS] = {0u, 512u, 768u, 896u, 960u, 992u, 1008u, 1016u};
static float wt_data[NWAVE][WT_TOTAL] PLAT_POOL;



/* SyncSaw and Fold are time-domain shapes in Space Cowboy, not harmonic recipes, so their spectra are
 * precomputed here rather than transformed on the device. */
typedef struct { uint16_t h; float a, b; } wcoef_t;
static const wcoef_t WC_SYNCSAW[] = {
    {1u,-0.01814f,0.21023f}, {2u,-0.07966f,0.39219f}, {3u,0.17277f,-0.37292f}, {4u,0.08204f,-0.03524f},
    {5u,0.26130f,0.16430f}, {6u,-0.05366f,-0.02871f}, {7u,-0.04548f,0.02486f}, {8u,0.16358f,-0.10213f},
    {9u,0.03624f,0.01658f}, {10u,0.05163f,0.11205f}, {11u,-0.01454f,-0.07128f}, {12u,-0.00115f,-0.01708f},
    {13u,0.12732f,0.00044f}, {14u,-0.00161f,0.01540f}, {15u,-0.01058f,0.05231f}, {16u,0.03252f,-0.06981f},
    {17u,0.01941f,-0.00781f}, {18u,0.07246f,0.04589f}, {19u,-0.01714f,-0.00897f}, {20u,-0.01574f,0.00879f},
    {21u,0.06242f,-0.03870f}, {22u,0.01474f,0.00716f}, {23u,0.02236f,0.04880f}, {24u,-0.00669f,-0.03266f},
    {25u,-0.00038f,-0.00798f}, {26u,0.06366f,0.00044f}, {27u,-0.00100f,0.00818f}, {28u,-0.00565f,0.02804f},
    {29u,0.01801f,-0.03846f}, {30u,0.01106f,-0.00415f}, {31u,0.04201f,0.02679f}, {32u,-0.01029f,-0.00527f},
    {33u,-0.00943f,0.00538f}, {34u,0.03861f,-0.02377f}, {35u,0.00921f,0.00473f}, {36u,0.01423f,0.03123f},
    {37u,-0.00436f,-0.02118f}, {38u,-0.00014f,-0.00511f}, {39u,0.04244f,0.00044f}, {40u,-0.00079f,0.00565f},
    {41u,-0.00384f,0.01916f}, {42u,0.01248f,-0.02651f}, {43u,0.00776f,-0.00270f}, {44u,0.02955f,0.01898f},
    {45u,-0.00740f,-0.00371f}, {46u,-0.00669f,0.00390f}, {47u,0.02798f,-0.01710f}, {48u,0.00667f,0.00362f},
    {49u,0.01041f,0.02298f}, {50u,-0.00324f,-0.01567f}, {52u,0.03183f,0.00044f}, {53u,-0.00068f,0.00437f},
    {54u,-0.00291f,0.01455f}, {55u,0.00957f,-0.02022f}, {56u,0.00599f,-0.00193f}, {57u,0.02277f,0.01473f},
    {58u,-0.00581f,-0.00285f}, {59u,-0.00515f,0.00307f}, {60u,0.02195f,-0.01332f}, {61u,0.00521f,0.00299f},
    {62u,0.00820f,0.01819f}, {63u,-0.00258f,-0.01243f}, {65u,0.02546f,0.00044f}, {67u,-0.00234f,0.01173f},
    {68u,0.00777f,-0.01633f}, {69u,0.00489f,-0.00144f}, {70u,0.01851f,0.01206f}, {71u,-0.00480f,-0.00230f},
    {72u,-0.00418f,0.00254f}, {73u,0.01807f,-0.01089f}, {74u,0.00427f,0.00257f}, {75u,0.00675f,0.01506f},
    {76u,-0.00215f,-0.01030f}, {78u,0.02122f,0.00044f}, {80u,-0.00195f,0.00983f}, {81u,0.00654f,-0.01369f},
    {82u,0.00413f,-0.00111f}, {83u,0.01558f,0.01022f}, {84u,-0.00410f,-0.00193f}, {86u,0.01536f,-0.00919f},
    {88u,0.00573f,0.01286f}, {89u,-0.00185f,-0.00879f}, {91u,0.01819f,0.00044f}, {93u,-0.00167f,0.00846f},
    {94u,0.00566f,-0.01178f}, {96u,0.01345f,0.00888f}, {99u,0.01337f,-0.00794f}, {101u,0.00497f,0.01122f},
    {102u,-0.00162f,-0.00767f}, {104u,0.01591f,0.00044f}, {106u,-0.00146f,0.00743f}, {107u,0.00499f,-0.01033f},
    {109u,0.01183f,0.00787f}, {112u,0.01183f,-0.00698f}, {114u,0.00438f,0.00996f}, {115u,-0.00144f,-0.00680f},
    {117u,0.01415f,0.00044f}, {119u,-0.00130f,0.00662f}, {120u,0.00446f,-0.00920f}, {122u,0.01055f,0.00707f},
    {125u,0.01062f,-0.00622f}, {127u,0.00392f,0.00895f}, {128u,-0.00130f,-0.00611f}, {130u,0.01273f,0.00044f},
    {132u,-0.00117f,0.00597f}, {133u,0.00404f,-0.00829f}, {135u,0.00952f,0.00642f}, {138u,0.00963f,-0.00560f},
    {140u,0.00354f,0.00814f}, {141u,-0.00119f,-0.00555f}, {143u,0.01157f,0.00044f}, {145u,-0.00106f,0.00544f},
    {146u,0.00369f,-0.00754f}, {148u,0.00867f,0.00589f}, {151u,0.00882f,-0.00509f}, {153u,0.00322f,0.00746f},
    {154u,-0.00110f,-0.00508f}, {156u,0.01061f,0.00044f}, {158u,-0.00097f,0.00500f}, {159u,0.00340f,-0.00691f},
    {161u,0.00795f,0.00544f}, {164u,0.00813f,-0.00466f}, {166u,0.00296f,0.00689f}, {167u,-0.00102f,-0.00468f},
    {169u,0.00979f,0.00044f}, {171u,-0.00090f,0.00462f}, {172u,0.00316f,-0.00638f}, {174u,0.00734f,0.00506f},
    {177u,0.00755f,-0.00429f}, {179u,0.00273f,0.00640f}, {180u,-0.00095f,-0.00434f}, {182u,0.00909f,0.00044f},
    {184u,-0.00083f,0.00430f}, {185u,0.00294f,-0.00592f}, {187u,0.00682f,0.00473f}, {190u,0.00704f,-0.00398f},
    {192u,0.00253f,0.00597f}, {193u,-0.00089f,-0.00405f}, {195u,0.00849f,0.00044f}, {197u,-0.00078f,0.00402f},
    {198u,0.00276f,-0.00553f}, {200u,0.00637f,0.00445f}, {203u,0.00660f,-0.00370f}, {205u,0.00236f,0.00561f},
    {208u,0.00795f,0.00044f}, {211u,0.00260f,-0.00518f}, {213u,0.00597f,0.00420f}, {216u,0.00621f,-0.00346f},
    {218u,0.00221f,0.00528f}, {221u,0.00749f,0.00044f}, {224u,0.00245f,-0.00487f}, {226u,0.00561f,0.00398f},
    {229u,0.00587f,-0.00324f}, {231u,0.00208f,0.00499f}, {234u,0.00707f,0.00044f}, {237u,0.00233f,-0.00460f},
    {239u,0.00530f,0.00378f}, {242u,0.00556f,-0.00305f}, {244u,0.00196f,0.00473f}, {247u,0.00670f,0.00044f},
    {250u,0.00221f,-0.00435f}, {252u,0.00502f,0.00360f}, {255u,0.00529f,-0.00288f},
};
#define NWC_SYNCSAW 163
static const wcoef_t WC_FOLD[] = {
    {1u,0.35845f,0.00000f}, {3u,0.74678f,0.00000f}, {5u,0.14357f,0.00000f}, {7u,0.01126f,0.00000f},
};
#define NWC_FOLD 4

static float wave_harm(uint32_t w, uint32_t h)   /* amplitude of harmonic h, h >= 1 */
{
    float fh = (float)h, g;
    switch (w) {
    case WV_SINE:     return h == 1u ? 1.0f : 0.0f;
    case WV_TRI:      if (h & 1u) { g = 1.0f / (fh * fh); return (((h - 1u) / 2u) & 1u) ? -g : g; } return 0.0f;
    case WV_SAW:      return 1.0f / fh;
    case WV_SQUARE:   return (h & 1u) ? 1.0f / fh : 0.0f;
    case WV_PULSE25:  return fm_sin_turns(0.25f * fh * 0.5f) / fh;     /* sin(pi*h*d)/h, d = 0.25 */
    case WV_PULSE12:  return fm_sin_turns(0.125f * fh * 0.5f) / fh;
    case WV_SUBGROWL: return h == 1u ? 1.0f : h == 2u ? 0.28f : h == 3u ? 0.14f : h == 5u ? 0.05f : 0.0f;
    case WV_REZ:      { float d = (fh - 16.0f) * 0.5f; return 1.0f / fh + 0.9f * fm_expf(-d * d); }
    case WV_BUZZ:     g = 1.0f / fh; if (h >= 7u && h <= 24u) g *= 1.9f; return g;
    case WV_BRASS:    { float d = (fh - 9.0f) / 2.5f; g = 1.0f / fh; if (h >= 2u && h <= 6u) g *= 1.75f;
                        return g + 0.25f * fm_expf(-d * d); }
    case WV_HOLLOW:   if (h & 1u) { g = 1.0f / fh; if (h >= 5u && h <= 11u) g *= 0.25f; return g; } return 0.0f;
    case WV_ORGAN:    switch (h) { case 1u: return 0.9f; case 2u: return 1.0f; case 3u: return 0.45f;
                                   case 4u: return 0.55f; case 6u: return 0.3f; case 8u: return 0.25f;
                                   case 12u: return 0.12f; default: return 0.0f; }
    case WV_STRINGS:  g = (1.0f / fh) * fm_expf(-fh / 22.0f); if (h % 7u == 0u) g *= 0.4f; return g;
    case WV_VOX:      { float d1 = (fh - 1.0f) / 1.2f, d2 = (fh - 7.0f) / 1.6f, d3 = (fh - 15.0f) / 2.2f;
                        return (1.0f / fh) * 0.2f + fm_expf(-d1 * d1) + 0.9f * fm_expf(-d2 * d2)
                               + 0.55f * fm_expf(-d3 * d3); }
    case WV_GLASS:    switch (h) { case 1u: return 0.5f; case 4u: return 1.0f; case 7u: return 0.7f;
                                   case 11u: return 0.5f; case 18u: return 0.35f; case 27u: return 0.22f;
                                   case 36u: return 0.12f; default: return 0.0f; }
    case WV_BELL:     switch (h) { case 1u: return 1.0f; case 3u: return 0.6f; case 5u: return 0.42f;
                                   case 8u: return 0.3f; case 13u: return 0.18f; case 19u: return 0.1f;
                                   default: return 0.0f; }
    case WV_METAL:    switch (h) { case 1u: return 0.7f; case 6u: return 1.0f; case 10u: return 0.75f;
                                   case 17u: return 0.55f; case 23u: return 0.4f; case 31u: return 0.3f;
                                   case 41u: return 0.2f; default: return 0.0f; }
    default:          return 0.0f;
    }
}

static void wavetables_build(void)       /* additive, band-limited per mip; a fraction of a second at boot */
{
    uint32_t w, m, i, h, nwc;
    const wcoef_t *wc;
    for (w = 0; w < NWAVE; w++) {
        wc = w == WV_SYNCSAW ? WC_SYNCSAW : (w == WV_FOLD ? WC_FOLD : 0);
        nwc = w == WV_SYNCSAW ? NWC_SYNCSAW : (w == WV_FOLD ? NWC_FOLD : 0u);
        for (m = 0; m < WT_MIPS; m++) {
            float *t = &wt_data[w][WT_OFF[m]];
            uint32_t len = WT_LEN[m], nh = len / 2u - 1u;
            float peak = 0.0f, inv;
            for (i = 0; i < len; i++)
                t[i] = 0.0f;
            if (wc) {
                for (h = 0; h < nwc; h++) {
                    uint32_t hh = wc[h].h;
                    if (hh > nh)
                        break;
                    for (i = 0; i < len; i++) {
                        float ph = (float)(hh * i & (len - 1u)) / (float)len, c = ph + 0.25f;
                        if (c >= 1.0f)
                            c -= 1.0f;
                        t[i] += wc[h].a * fm_sin_turns(ph) + wc[h].b * fm_sin_turns(c);
                    }
                }
            } else {
                for (h = 1u; h <= nh; h++) {
                    float a = wave_harm(w, h);
                    if (a > -0.0005f && a < 0.0005f)
                        continue;
                    for (i = 0; i < len; i++)
                        t[i] += a * fm_sin_turns((float)(h * i & (len - 1u)) / (float)len);
                }
            }
            for (i = 0; i < len; i++) {
                float v = fm_fabsf(t[i]);
                if (v > peak)
                    peak = v;
            }
            inv = peak > 0.0001f ? 1.0f / peak : 0.0f;
            for (i = 0; i < len; i++)
                t[i] *= inv;
        }
    }
}

static float wt_read(uint32_t w, uint32_t m, float ph)   /* ph in turns, 0..1 */
{
    const float *t = &wt_data[w][WT_OFF[m]];
    uint32_t len = WT_LEN[m];
    float x = ph * (float)len;
    uint32_t i = (uint32_t)x;
    float fr = x - (float)i;
    uint32_t j = (i + 1u) & (len - 1u);
    i &= len - 1u;
    return t[i] + (t[j] - t[i]) * fr;
}

static uint32_t wt_mip(float inc)        /* the largest table that will not alias at this increment */
{
    uint32_t m;
    for (m = 0; m < WT_MIPS - 1u; m++)
        if ((float)WT_LEN[m] * inc <= 1.0f)
            return m;
    return WT_MIPS - 1u;
}

/* ---------------------------------------------------------------- voices --- */
static volatile int32_t lead_note = -1;
static volatile float lead_vel = 1.0f;
static volatile int32_t bass_root_live = 40;

static volatile uint8_t tr_play;
static volatile uint32_t tr_step;
static volatile uint32_t tr_beat;
static volatile uint32_t tr_pending = 0xFFu;static pattern_t *cur_pat(void) { return &set.wc_beat[tr_beat < (uint32_t)NBEATS ? tr_beat : 0u]; }

static float step_acc;
static float gain_now;
static float bass_step_len = 8000.0f;
static int32_t bass_gate;
static uint32_t klp_rng = 0x4B4C5021u;

static float klp_noise(void)
{
    klp_rng ^= klp_rng << 13;
    klp_rng ^= klp_rng >> 17;
    klp_rng ^= klp_rng << 5;
    return (float)(int32_t)klp_rng * (1.0f / 2147483648.0f);
}

static float decay_k(float secs)         /* one sample of exp(-t/secs), as a multiplier */
{
    return fm_expf(-DT / (secs > 0.0001f ? secs : 0.0001f));
}

static float note_inc(int32_t note)      /* turns per sample */
{
    return 440.0f * fm_exp2f((float)(note - 69) / 12.0f) * DT;
}

static void drum_hit(uint32_t id, float lvl)
{
    const ddef_t *d;
    dvoice_t *v = 0;
    uint32_t i;
    float oldest = -1.0f;
    if (id >= (uint32_t)DR_NUM)
        return;
    for (i = 0; i < NDVOICE; i++)        /* a free voice, else the one running longest */
        if (!dv[i].busy) {
            v = &dv[i];
            break;
        } else if (dv[i].t > oldest) {
            oldest = dv[i].t;
            v = &dv[i];
        }
    d = &DRUM[id];
    for (i = 0; i < 8u; i++)
        v->ph[i] = 0.0f;
    v->busy = 1;
    v->id = (uint8_t)id;
    v->t = 0.0f;
    v->env = 1.0f;
    v->env2 = 1.0f;
    v->lp = v->hp = v->bp1 = v->bp2 = 0.0f;
    v->lvl = lvl * d->trim;
    v->norm = 1.0f;
    v->cb = v->ct = 0.0f;
    v->cn = v->ctail = 0u;
    v->k1 = v->k2 = 1.0f;
    v->f = 0.0f;
    v->fk = 0.0f;
    switch (d->type) {
    case DT_KICK:
        v->f = d->a;                     /* starts high, falls to d->b */
        v->fk = 1.0f - decay_k(d->c);
        v->k1 = decay_k(d->d);
        v->k2 = decay_k(0.004f);
        v->norm = 1.0f / fm_tanhf(d->e);
        break;
    case DT_SNARE:
        v->k1 = decay_k(d->c);
        v->k2 = decay_k(d->d);
        break;
    case DT_CLAP:
        v->k1 = decay_k(0.006f);
        v->k2 = decay_k(0.09f);
        break;
    case DT_HAT:
    case DT_CYM:
        v->k1 = decay_k(d->a);
        break;
    case DT_RIM:
        v->k1 = decay_k(0.012f);
        v->k2 = decay_k(0.002f);
        break;
    case DT_ZAP:
        v->f = 3860.0f;
        v->fk = 1.0f - decay_k(0.03f);
        v->k1 = decay_k(0.12f);
        break;
    case DT_SNAP:
        v->k1 = decay_k(0.035f);
        v->k2 = decay_k(0.014f);
        break;
    case DT_IMPACT:
        v->f = 298.0f;
        v->fk = 1.0f - decay_k(0.02f);
        v->k1 = decay_k(0.5f);
        v->k2 = decay_k(0.06f);
        break;
    default:
        break;
    }
}

static float drum_run(dvoice_t *v)       /* one sample of one drum voice */
{
    const ddef_t *d = &DRUM[v->id];
    float s = 0.0f, n, a, e;
    uint32_t k;
    v->t += DT;
    switch (d->type) {
    case DT_KICK:
        v->f += (d->b - v->f) * v->fk;
        v->ph[0] += v->f * DT;
        if (v->ph[0] >= 1.0f)
            v->ph[0] -= 1.0f;
        v->env *= v->k1;
        v->env2 *= v->k2;
        s = fm_tanhf(d->e * (fm_sin_turns(v->ph[0]) * v->env + klp_noise() * d->f * v->env2)) * v->norm;
        if (v->env < 0.0006f)
            v->busy = 0;
        break;
    case DT_SNARE:
        v->ph[0] += d->a * DT;
        v->ph[1] += d->b * DT;
        if (v->ph[0] >= 1.0f) v->ph[0] -= 1.0f;
        if (v->ph[1] >= 1.0f) v->ph[1] -= 1.0f;
        v->env *= v->k1;
        v->env2 *= v->k2;
        s = (0.6f * fm_sin_turns(v->ph[0]) + 0.4f * fm_sin_turns(v->ph[1])) * v->env;
        n = klp_noise();
        a = 6.2831853f * 2600.0f * DT;   /* the snare's noise band, up where it cuts */
        v->bp1 += a * (n - v->bp1);
        v->bp2 += a * (v->bp1 - v->bp2);
        s = fm_tanhf(s * (1.0f - d->e) + (v->bp1 - v->bp2) * 4.0f * v->env2 * d->e);
        if (v->env2 < 0.0006f)
            v->busy = 0;
        break;
    case DT_CLAP:                        /* three retriggered bursts, then a tail */
        while (v->cn < 3u && v->t >= (float)v->cn * 0.011f) {
            v->cb += 1.0f;               /* each burst joins the sum as it is struck */
            v->cn++;
        }
        v->cb *= v->k1;
        if (v->t >= 0.033f) {
            if (!v->ctail) {
                v->ctail = 1u;
                v->ct = 1.1f;
            }
            v->ct *= v->k2;
        }
        e = v->cb + v->ct;
        n = klp_noise();
        a = 6.2831853f * 1200.0f * DT;
        v->bp1 += a * (n - v->bp1);
        v->bp2 += a * (v->bp1 - v->bp2);
        s = fm_tanhf((v->bp1 - v->bp2) * 6.0f * e);
        if (v->t > 0.55f)
            v->busy = 0;
        break;
    case DT_HAT:
        for (k = 0; k < 6u; k++) {
            v->ph[k] += HAT_F[k] * DT;
            if (v->ph[k] >= 1.0f)
                v->ph[k] -= fm_floorf(v->ph[k]);
            s += v->ph[k] < 0.5f ? 1.0f : -1.0f;
        }
        s *= (1.0f / 6.0f);
        v->hp = K_HAT * v->hp + (1.0f - K_HAT) * s;
        v->env *= v->k1;
        s = fm_tanhf((s - v->hp) * 2.2f * v->env);
        if (v->env < 0.0006f)
            v->busy = 0;
        break;
    case DT_RIM:
        v->ph[0] += 1750.0f * DT;
        if (v->ph[0] >= 1.0f)
            v->ph[0] -= fm_floorf(v->ph[0]);
        v->env *= v->k1;
        v->env2 *= v->k2;
        s = fm_tanhf(1.8f * (fm_sin_turns(v->ph[0]) * v->env + 0.5f * klp_noise() * v->env2));
        if (v->t > 0.12f)
            v->busy = 0;
        break;
    case DT_ZAP:
        v->f += (60.0f - v->f) * v->fk;
        v->ph[0] += v->f * DT;
        if (v->ph[0] >= 1.0f)
            v->ph[0] -= fm_floorf(v->ph[0]);
        v->env *= v->k1;
        s = fm_tanhf(2.2f * fm_sin_turns(v->ph[0]) * v->env);
        if (v->env < 0.0006f)
            v->busy = 0;
        break;
    case DT_CYM:
        for (k = 0; k < 8u; k++) {
            v->ph[k] += CYM_F[k] * DT;
            if (v->ph[k] >= 1.0f)
                v->ph[k] -= fm_floorf(v->ph[k]);
            s += v->ph[k] < 0.5f ? 1.0f : -1.0f;
        }
        s = s * (1.0f / 8.0f) + d->b * klp_noise();
        v->hp = K_CYM * v->hp + (1.0f - K_CYM) * s;
        v->env *= v->k1;
        s = fm_tanhf((s - v->hp) * 2.4f * v->env);
        if (v->env < 0.0004f)
            v->busy = 0;
        break;
    case DT_SNAP:
        n = klp_noise();
        a = 6.2831853f * 1600.0f * DT;
        v->bp1 += a * (n - v->bp1);
        v->bp2 += a * (v->bp1 - v->bp2);
        v->ph[0] += 820.0f * DT;
        if (v->ph[0] >= 1.0f)
            v->ph[0] -= 1.0f;
        v->env *= v->k1;
        v->env2 *= v->k2;
        s = fm_tanhf((v->bp1 - v->bp2) * 5.0f * v->env + fm_sin_turns(v->ph[0]) * v->env2 * 0.6f);
        if (v->env < 0.0006f)
            v->busy = 0;
        break;
    case DT_IMPACT:
        v->f += (38.0f - v->f) * v->fk;
        v->ph[0] += v->f * DT;
        if (v->ph[0] >= 1.0f)
            v->ph[0] -= 1.0f;
        v->env *= v->k1;
        v->env2 *= v->k2;
        v->lp = K_IMP * v->lp + (1.0f - K_IMP) * klp_noise();
        s = fm_tanhf(1.8f * (fm_sin_turns(v->ph[0]) * v->env + v->lp * 2.0f * v->env2));
        if (v->env < 0.0004f)
            v->busy = 0;
        break;
    default:
        v->busy = 0;
        break;
    }
    return s * v->lvl;
}

/* ------------------------------------------------------------ lead voice --- */
typedef struct { uint8_t stage; float v, a, d, s, r; } adsr_t;

static float secs_from(uint8_t p) { return 0.002f * fm_expf((float)p * 0.0724f); }   /* 2 ms .. 2.7 s */
static float rate_from(uint8_t p) { return 1.0f - fm_expf(-DT / secs_from(p)); }

static void adsr_set(adsr_t *e, uint8_t a, uint8_t d, uint8_t su, uint8_t r)
{
    e->a = rate_from(a);
    e->d = rate_from(d);
    e->r = rate_from(r);
    e->s = (float)su / 100.0f;
}
static void adsr_gate(adsr_t *e, int on) { e->stage = on ? 1u : 4u; }
static float adsr_run(adsr_t *e)
{
    switch (e->stage) {
    case 1u: e->v += (1.08f - e->v) * e->a; if (e->v >= 1.0f) { e->v = 1.0f; e->stage = 2u; } break;
    case 2u: e->v += (e->s - e->v) * e->d; if (fm_fabsf(e->v - e->s) < 0.001f) { e->v = e->s; e->stage = 3u; } break;
    case 3u: e->v = e->s; break;
    case 4u: e->v += -e->v * e->r; if (e->v < 0.0004f) { e->v = 0.0f; e->stage = 0u; } break;
    default: e->v = 0.0f; break;
    }
    return e->v;
}

typedef struct {
    float pha, phb, inc_cur, inc_tgt, ratio_b, glide_k;
    uint32_t wa, wb, ma, mb;
    float lva, lvb, vel, drive, noise_amt;
    adsr_t amp, flt;
    float ic1, ic2, k_, a1, a2, a3;
    float lfo_ph, lfo_inc, lfo_depth, lfo_s;
    uint8_t lfo_dest, ftype;
    float cut_base, fenv_amt;
    uint32_t tick;
} voice_t;
static voice_t bv;                       /* the bassline: one note at a time, by design */
static voice_t lvs[NLEAD];               /* the lead: a voice per held note */
static int16_t lvs_note[NLEAD];          /* the note each one holds, -1 for none */
static uint32_t lvs_age[NLEAD], lv_age, lead_cap = NLEAD, lead_room;
static const float LEAD_SCALE[NLEAD + 1u] = {1.0f, 1.0f, 0.707f, 0.577f, 0.5f, 0.447f, 0.408f};
static float lead_scale = 1.0f, lead_scale_tgt = 1.0f;

static void voice_apply(voice_t *v, const patch_t *p)
{
    v->wa = p->wa;
    v->wb = p->wb;
    v->lva = (float)p->lvl_a / 100.0f;
    v->lvb = (float)p->lvl_b / 100.0f;
    v->ratio_b = fm_exp2f(((float)p->semi_b + (float)p->fine_b / 100.0f) / 12.0f);
    adsr_set(&v->amp, p->aa, p->ad, p->asus, p->ar);
    adsr_set(&v->flt, p->fa, p->fd, p->fs, p->fr);
    v->ftype = p->ftype;
    v->cut_base = (float)p->cutoff / 100.0f;
    v->fenv_amt = (float)p->fenv / 100.0f;
    v->k_ = 1.0f / (0.62f + (float)p->reso * 0.085f);
    v->drive = 1.0f + (float)p->drive * 0.09f;
    v->noise_amt = (float)p->noise / 100.0f * 0.25f;
    v->lfo_dest = p->lfo_dest;
    v->lfo_inc = (0.05f + (float)p->lfo_rate * 0.2f) * DT;
    v->lfo_depth = (float)p->lfo_depth / 100.0f;
    v->lfo_s = 0.0f;
    v->glide_k = p->glide ? (1.0f - fm_expf(-DT / (0.004f * (float)p->glide))) : 1.0f;
    v->tick = 0u;
}

static void voice_note_on(voice_t *v, const patch_t *p, int32_t note, uint32_t vel)
{
    float ia = note_inc(note);
    v->inc_tgt = ia;
    if (v->amp.stage == 0u)
        v->inc_cur = ia;
    v->ma = wt_mip(ia);
    v->mb = wt_mip(ia * v->ratio_b);
    v->vel = 1.0f - (float)p->vel_amp / 100.0f + (float)p->vel_amp / 100.0f * ((float)vel / 127.0f);
    adsr_gate(&v->amp, 1);
    adsr_gate(&v->flt, 1);
}

static float voice_run(voice_t *v)       /* one sample, pre-level */
{
    float lfo = 0.0f, o, ae, fe, ia, ib;
    if (v->amp.stage == 0u)              /* silent: skip the whole voice, so a spare one is nearly free */
        return 0.0f;
    if (v->lfo_dest) {
        v->lfo_ph += v->lfo_inc;
        if (v->lfo_ph >= 1.0f)
            v->lfo_ph -= 1.0f;
        if (v->lfo_dest != 2u)
            v->lfo_s = fm_sin_turns(v->lfo_ph);
        else if ((v->tick & 15u) == 0u)
            v->lfo_s = fm_sin_turns(v->lfo_ph);   /* to the filter, which is only recomputed every 16 samples */
        lfo = v->lfo_s * v->lfo_depth;
    }
    v->inc_cur += (v->inc_tgt - v->inc_cur) * v->glide_k;
    ia = v->inc_cur;
    ib = ia * v->ratio_b;
    if (v->lfo_dest == 1u) {
        float m = fm_exp2f(lfo * 0.17f);
        ia *= m;
        ib *= m;
    }
    v->pha += ia;
    if (v->pha >= 1.0f)
        v->pha -= 1.0f;
    v->phb += ib;
    if (v->phb >= 1.0f)
        v->phb -= 1.0f;
    ae = adsr_run(&v->amp);
    fe = adsr_run(&v->flt);
    if (ae <= 0.0002f)
        return 0.0f;
    o = wt_read(v->wa, v->ma, v->pha) * v->lva + wt_read(v->wb, v->mb, v->phb) * v->lvb;
    if (v->noise_amt > 0.0f)
        o += klp_noise() * v->noise_amt;
    if ((v->tick++ & 15u) == 0u) {
        float oct = v->cut_base * 9.0f + v->fenv_amt * fe * 6.0f + (v->lfo_dest == 2u ? lfo * 4.0f : 0.0f);
        float g = fm_tanf(3.14159265f * 30.0f * fm_exp2f(fm_clampf(oct, 0.0f, 9.1f)) * DT);
        v->a1 = 1.0f / (1.0f + g * (g + v->k_));
        v->a2 = g * v->a1;
        v->a3 = g * v->a2;
    }
    {
        float v3 = o - v->ic2;
        float v1 = v->a1 * v->ic1 + v->a2 * v3;
        float v2 = v->ic2 + v->a2 * v->ic1 + v->a3 * v3;
        v->ic1 = 2.0f * v1 - v->ic1;
        v->ic2 = 2.0f * v2 - v->ic2;
        o = v->ftype == 0u ? v2 : (v->ftype == 1u ? v1 : (o - v->k_ * v1 - v2));
    }
    o = fm_tanhf(o * v->drive);
    if (v->lfo_dest == 3u)
        ae *= 1.0f - v->lfo_depth * 0.5f * (1.0f - fm_sin_turns(v->lfo_ph));
    return o * ae * v->vel;
}

/* Which voice takes a note: the one already on that note, else a silent one, else the one that has been
 * releasing longest, else the oldest note of all. A patch with glide is a mono lead, so it keeps one voice
 * and the new note slides from the old one. */
static void lead_voice_on(int32_t note, uint32_t vel)
{
    const patch_t *p = &set.wc_lead;
    uint32_t k, pick = 0u, bestc = 9u, bestage = 0xFFFFFFFFu, live = 0u;
    if (note < 0 || note > 127)
        return;
    if (p->glide) {
        for (k = 1u; k < NLEAD; k++)
            if (lvs_note[k] >= 0) {
                lvs_note[k] = -1;
                adsr_gate(&lvs[k].amp, 0);
                adsr_gate(&lvs[k].flt, 0);
            }
        lvs_note[0] = (int16_t)note;
        lvs_age[0] = ++lv_age;
        voice_note_on(&lvs[0], p, note, vel);
        return;
    }
    for (k = 0; k < NLEAD; k++) {
        if (lvs[k].amp.stage)
            live++;
        if (lvs_note[k] == (int16_t)note) {
            pick = k;
            bestc = 0u;
            break;
        }
    }
    if (bestc) {
        for (k = 0; k < NLEAD; k++) {
            uint32_t c = lvs[k].amp.stage == 0u ? 0u : (lvs[k].amp.stage == 4u ? 1u : 2u);
            if (live >= lead_cap && c == 0u)   /* at the cap: reuse a sounding voice, do not add one */
                c = 3u;
            if (c < bestc || (c == bestc && lvs_age[k] < bestage)) {
                bestc = c;
                bestage = lvs_age[k];
                pick = k;
            }
        }
    }
    lvs_note[pick] = (int16_t)note;
    lvs_age[pick] = ++lv_age;
    voice_note_on(&lvs[pick], p, note, vel);
}

static void lead_voice_off(int32_t note)
{
    uint32_t k;
    for (k = 0; k < NLEAD; k++)
        if (lvs_note[k] == (int16_t)note) {
            lvs_note[k] = -1;
            adsr_gate(&lvs[k].amp, 0);
            adsr_gate(&lvs[k].flt, 0);
        }
}

static void step_fire(void)
{
    const pattern_t *b = cur_pat();
    uint32_t s = tr_step, bit = 1u << s, i;
    int8_t off = b->bass[s];
    for (i = 0; i < b->nlanes; i++)
        if (b->lane[i].mask & bit)
            drum_hit(b->lane[i].drum, (float)b->lane[i].lvl / 100.0f);
    if (off != REST) {
        voice_note_on(&bv, &set.wc_bass, clamp(bass_root_live + off, 12, 96), 110u);
        bass_gate = (int32_t)(bass_step_len * 0.72f);
    }
}

static void transport_advance(void)
{
    tr_step = (tr_step + 1u) & 15u;
    if (tr_step == 0u && tr_pending != 0xFFu) {
        tr_beat = tr_pending;
        tr_pending = 0xFFu;
    }
    step_fire();
}

#define LEV_N 32u
static volatile uint32_t lev_w, lev_r;
static volatile uint32_t lev[LEV_N];     /* note | vel << 8 | on << 16 */

static void lead_patch_apply(void)
{
    uint32_t k;
    for (k = 0; k < NLEAD; k++)
        voice_apply(&lvs[k], &set.wc_lead);
}

static void lead_push(int32_t note, uint32_t vel, uint32_t on)
{
    uint32_t w = lev_w;
    if ((uint32_t)(w - lev_r) >= LEV_N)   /* full: the render thread is behind, drop the event */
        return;
    lev[w & (LEV_N - 1u)] = (uint32_t)note | vel << 8 | on << 16;
    lev_w = w + 1u;
}
static void lead_on(int32_t note, uint32_t vel)
{
    lead_vel = (float)vel / 127.0f;
    lead_note = note;
    lead_push(note, vel, 1u);
}
static void lead_off(int32_t note)
{
    if (lead_note == note)
        lead_note = -1;
    lead_push(note, 0u, 0u);
}


/* -------------------------------------------------------------------- FX --- */
/* A tempo-synced delay and a small Schroeder reverb on a send bus. The delay line is 16-bit to halve its pool
 * cost; the reverb stays float because its buffers are short. The bass is always dry: reverb on it only muddies. */
#define DLY_LEN 44100u
static int16_t dly_buf[DLY_LEN] PLAT_POOL;
static uint32_t dly_w, dly_n = 11025u;
static float rv_c[4][1620] PLAT_POOL;
static float rv_a[2][560] PLAT_POOL;
static uint32_t rv_ci[4], rv_ai[2];
static float rv_lp[4];
static const uint16_t RV_CN[4] = {1557u, 1617u, 1491u, 1422u};
static const uint16_t RV_AN[2] = {556u, 441u};
static const float DLY_BEATS[6] = {0.25f, 0.3333f, 0.5f, 0.6667f, 1.0f, 1.5f};
static const char *const DLY_NAME[6] = {"1/16", "1/8T", "1/8", "1/4T", "1/4", "1/4.."};

static float fx_delay(float in, float fb)
{
    uint32_t r = dly_w + DLY_LEN - dly_n;   /* no %: one subtract, the sum cannot reach twice the length */
    if (r >= DLY_LEN)
        r -= DLY_LEN;
    float out = (float)dly_buf[r] * (1.0f / 32768.0f);
    float v = in + out * fb;
    if (v > 0.999f)
        v = 0.999f;
    else if (v < -0.999f)
        v = -0.999f;
    dly_buf[dly_w] = (int16_t)(v * 32767.0f);
    if (++dly_w >= DLY_LEN)
        dly_w = 0u;
    return out;
}

static float fx_reverb(float in, float room, float damp)
{
    float acc = 0.0f, o;
    uint32_t k;
    for (k = 0; k < 4u; k++) {
        o = rv_c[k][rv_ci[k]];
        acc += o;
        rv_lp[k] = fm_flush(o * (1.0f - damp) + rv_lp[k] * damp);
        rv_c[k][rv_ci[k]] = fm_flush(in + rv_lp[k] * room);
        if (++rv_ci[k] >= RV_CN[k])
            rv_ci[k] = 0u;
    }
    acc *= 0.25f;
    for (k = 0; k < 2u; k++) {
        o = rv_a[k][rv_ai[k]];
        rv_a[k][rv_ai[k]] = fm_flush(acc + o * 0.5f);
        acc = o - acc;
        if (++rv_ai[k] >= RV_AN[k])
            rv_ai[k] = 0u;
    }
    return fm_flush(acc);
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, k, pkt;
    int port;
    float step_len = SR * 15.0f / (float)(set.tempo ? set.tempo : 120u);
    float gain = (float)master_q12 / 4096.0f * 7600000.0f;
    float dl = (float)set.drum_lvl / 16.0f, bl = (float)set.bass_lvl / 16.0f, ll = (float)set.lead_lvl / 16.0f;
    float s_ld = (float)set.fx_ld / 100.0f, s_lr = (float)set.fx_lr / 100.0f, s_dr = (float)set.fx_dr / 100.0f;
    float fb = (float)set.fx_fb / 100.0f, room = 0.70f + (float)set.fx_size * 0.0028f;
    float damp = (float)set.fx_damp / 100.0f * 0.6f;
    uint32_t dn = (uint32_t)(60.0f / (float)(set.tempo ? set.tempo : 120u) * DLY_BEATS[set.fx_div] * SR);
    dly_n = dn < 64u ? 64u : (dn >= DLY_LEN ? DLY_LEN - 1u : dn);
    bass_step_len = step_len;

    if (lead_cap < NLEAD && plat_cpu_pct() < 70u && ++lead_room > 120u) {
        lead_room = 0u;                  /* quiet for a good while: take a voice back */
        lead_cap++;
    }
    while (lev_r != lev_w) {
        uint32_t e = lev[lev_r & (LEV_N - 1u)];
        lev_r++;
        if (e & 1u << 16)
            lead_voice_on((int32_t)(e & 0x7Fu), (e >> 8) & 0x7Fu);
        else
            lead_voice_off((int32_t)(e & 0x7Fu));
    }

    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if ((st & 0xF0u) == 0x90u && d2) {          /* the render thread owns the voices: no ring needed here */
            lead_note = (int32_t)d1;
            lead_vel = (float)d2 / 127.0f;
            lead_voice_on((int32_t)d1, d2);
        } else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) {
            if (lead_note == (int32_t)d1)
                lead_note = -1;
            lead_voice_off((int32_t)d1);
        }
    }
    {   /* a chord sums equal-power, so one note keeps its level and six do not clip the master */
        uint32_t live = 0u;
        for (k = 0; k < NLEAD; k++)
            live += lvs[k].amp.stage ? 1u : 0u;
        lead_scale_tgt = LEAD_SCALE[live];
    }

    for (i = 0; i < n; i++) {
        float mix, dmix = 0.0f, bmix, lmix;
        if (tr_play) {
            step_acc += 1.0f;
            if (step_acc >= step_len) {
                step_acc -= step_len;
                transport_advance();
            }
        }
        for (k = 0; k < NDVOICE; k++)
            if (dv[k].busy)
                dmix += drum_run(&dv[k]) * dl;
        /* The drum bus, driven as a group. What makes these records hit is not level but saturation: the kit
         * slammed through a desk until the hits glue and the body comes up behind the transient. The curve
         * leaves a peak alone and lifts everything under it, so the loudness arrives without the clipping. */
        dmix = fm_tanhf(dmix * DRUM_DRIVE) * DRUM_NORM;
        if (bass_gate > 0 && --bass_gate == 0)
            adsr_gate(&bv.amp, 0), adsr_gate(&bv.flt, 0);
        bmix = voice_run(&bv) * bl;
        lmix = 0.0f;
        for (k = 0; k < NLEAD; k++)
            lmix += voice_run(&lvs[k]);
        lead_scale += (lead_scale_tgt - lead_scale) * 0.0015f;
        lmix *= ll * lead_scale;
        mix = dmix + bmix + lmix
            + fx_delay(lmix * s_ld, fb) * 0.9f
            + fx_reverb(lmix * s_lr + dmix * s_dr, room, damp) * 0.75f;
        gain_now += (gain - gain_now) * 0.004f;
        mix *= gain_now;
        /* A soft knee rather than the brick wall this used to hit: driven drums reach the ceiling often, and
         * a hard clip there rasps. Below the threshold nothing is touched. */
        if (mix > LIM_T)
            mix = LIM_C - LIM_R * fm_expf((LIM_T - mix) * (1.0f / LIM_R));
        else if (mix < -LIM_T)
            mix = LIM_R * fm_expf((LIM_T + mix) * (1.0f / LIM_R)) - LIM_C;
        lr[2 * i] = (int32_t)mix;
        lr[2 * i + 1] = (int32_t)mix;
    }
}

void app_panic(void)
{
    uint32_t k;
    tr_play = 0;
    lead_note = -1;
    for (k = 0; k < NLEAD; k++) {
        lvs_note[k] = -1;
        adsr_gate(&lvs[k].amp, 0);
        adsr_gate(&lvs[k].flt, 0);
    }
    lev_r = lev_w;
    adsr_gate(&bv.amp, 0);
    adsr_gate(&bv.flt, 0);
    bass_gate = 0;
    for (k = 0; k < NDVOICE; k++)
        dv[k].busy = 0;
}

/* ----------------------------------------------------------- boot screen --- */
/* Letter-spaced capitals, a red ghost behind them and a slipped band through the middle, over a decaying
 * wave. Drawn once at boot, before anything else of the app is up, so it touches no state. */
#define SP_RED   RGB(224, 72, 74)
#define SP_DEEP  RGB(104, 20, 24)
#define SP_AXIS  RGB(58, 14, 16)
#define SP_WHITE RGB(238, 234, 232)
#define SP_DIM   RGB(96, 90, 94)
#define SP_LIT   RGB(255, 152, 148)

static int32_t sp_w(const felucca_font_t *f, const char *s, int32_t track)
{
    int32_t w = 0, n = 0;
    char one[2];
    one[1] = 0;
    for (; *s; s++, n++) {
        one[0] = *s;
        w += text_w(f, one) + track;
    }
    return n ? w - track : 0;
}

static void sp_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c, int32_t track)
{
    char one[2];
    one[1] = 0;
    for (; *s; s++) {
        one[0] = *s;
        cv_text(x, y, f, one, c);
        x += text_w(f, one) + track;
    }
}

void app_splash(void)
{
    const char *mark = "DARKVAVE";
    const char *tag = "EBM / DARKWAVE SYNTH";
    int32_t x0, x, i;

    lcd_fill(0, 0, 240, 240, C_BLACK);
    lcd_fill(0, 0, 240, 4, SP_RED);                       /* a solid rule over, a broken one under */
    for (i = 0; i < 240; i += 15)
        lcd_fill(i, 234, 9, 4, SP_RED);

    x0 = (240 - sp_w(&FONT_B, "KLP", 10)) / 2;            /* the brand, small and wide */
    cv_begin(240, 16, C_BLACK);
    sp_text(x0, 0, &FONT_B, "KLP", SP_RED, 10);
    cv_blit(0, 30);

    x0 = (240 - sp_w(&FONT_L, mark, 6)) / 2;              /* the wordmark, torn across by a red band */
    cv_begin(240, 34, C_BLACK);
    sp_text(x0, 1, &FONT_L, mark, SP_WHITE, 6);
    cv_band(18, 4);
    cv_rect(0, 0, 240, 4, C_BLACK);
    sp_text(x0 - 4, 1 - 18, &FONT_L, mark, SP_RED, 6);
    cv_band(0, 34);
    cv_blit(0, 62);

    lcd_fill(26, 110, 188, 1, SP_DEEP);

    cv_begin(240, 72, C_BLACK);                           /* a sound, struck and dying away */
    cv_rect(14, 36, 212, 1, SP_AXIS);
    for (x = 14; x < 226; x++) {
        float t = (float)(x - 14) / 212.0f;
        float env = fm_expf(-t * 3.4f) * (1.0f - fm_expf(-t * 70.0f));
        int32_t a = (int32_t)(env * (0.54f + 0.46f * fm_fabsf(fm_sin_turns(t * 25.0f))) * 33.0f);
        if (a < 1)
            a = 1;
        cv_rect(x, 36 - a, 1, 2 * a, SP_RED);
        if (a > 5) {                                      /* a lit edge while there is still a wave to light */
            cv_rect(x, 36 - a, 1, 1, SP_LIT);
            cv_rect(x, 35 + a, 1, 1, SP_LIT);
        }
    }
    cv_blit(0, 124);

    x0 = (240 - sp_w(&FONT_T, tag, 4)) / 2;
    cv_begin(240, 12, C_BLACK);
    sp_text(x0, 0, &FONT_T, tag, SP_DIM, 4);
    cv_blit(0, 208);
}

/* --------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    uint32_t i;
    set.magic = SET_MAGIC;
    set.tempo = 132u;
    set.beat = 0u;
    set.drum_lvl = 12u;
    set.bass_lvl = 12u;
    set.lead_lvl = 10u;
    set.preset = 0u;                     /* BODY LEAD */
    set.bass_preset = 8u;                /* SUB GROWL */
    set.edited = 0u;
    set.wc_lead = PRESET[set.preset].p;
    set.wc_bass = PRESET[set.bass_preset].p;
    set.beats_edited = 0u;
    for (i = 0; i < (uint32_t)NBEATS; i++)
        set.wc_beat[i] = BEAT[i].p;
    set.fx_ld = 0u;                      /* the delay waits to be asked for; the reverb is always a little on */
    set.fx_lr = 30u;
    set.fx_dr = 10u;
    set.fx_div = 2u;
    set.fx_fb = 35u;
    set.fx_size = 70u;
    set.fx_damp = 40u;
    set.bass_follow = 1u;
    set.bass_root = 40;                  /* E2 */
    set.octave = 0;
    set.ble_off = 0u;
    set.rsv[0] = set.rsv[1] = 0u;
}

static uint8_t set_ready;                /* the live settings are in hand; do not reload over them */

static void settings_load(void)
{
    set_ready = 1u;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC)
        settings_defaults();
}

int klpebm_ble_off(void)
{
    if (!set_ready)                      /* asked before app_init: read them; after, use what is live */
        settings_load();
    return set.ble_off ? 1 : 0;
}

/* The render ran over 90 % of its block. Drop a voice at once and let the oldest note go: a note fewer is
 * better than a block that misses its deadline. */
void app_overload(void)
{
    uint32_t k, pick = 0u, oldest = 0xFFFFFFFFu;
    if (lead_cap > 3u)
        lead_cap--;
    lead_room = 0u;
    for (k = 0; k < NLEAD; k++)          /* a tail already fading: stopping it frees a whole voice now */
        if (lvs[k].amp.stage == 4u && lvs_age[k] < oldest) {
            oldest = lvs_age[k];
            pick = k;
        }
    if (oldest != 0xFFFFFFFFu) {
        lvs_note[pick] = -1;
        lvs[pick].amp.stage = 0u;        /* a fade cut short: next to nothing to hear */
        lvs[pick].flt.stage = 0u;
        return;
    }
    for (k = 0; k < NLEAD; k++)          /* nothing fading, so the oldest held note has to go */
        if (lvs[k].amp.stage && lvs_age[k] < oldest) {
            oldest = lvs_age[k];
            pick = k;
        }
    if (oldest != 0xFFFFFFFFu) {
        lvs_note[pick] = -1;
        adsr_gate(&lvs[pick].amp, 0);
        adsr_gate(&lvs[pick].flt, 0);
    }
}

void app_init(void)
{
    uint32_t k;
    K_HAT = fm_expf(-6.2831853f * 7000.0f * DT);
    K_CYM = fm_expf(-6.2831853f * 5200.0f * DT);
    K_IMP = fm_expf(-6.2831853f * 900.0f * DT);
    wavetables_build();
    settings_load();
    bass_root_live = set.bass_root;
    lead_patch_apply();
    voice_apply(&bv, &set.wc_bass);
    for (k = 0; k < NLEAD; k++)
        lvs_note[k] = -1;
}

/* --------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    int32_t held[NKEYS];
    uint8_t redraw;
    uint32_t last_step;
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void note_name(int32_t note, char *b)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[12];
    b[0] = 0;
    text_cat(b, N[note % 12]);
    int_text(note / 12 - 1, o);
    text_cat(b, o);
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

static void speak(void)
{
    char t[96], n[12];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". BEAT ");
        text_cat(t, BEAT[tr_beat].name);
        text_cat(t, tr_play ? ". PLAYING. TEMPO " : ". STOPPED. TEMPO ");
        int_text((int32_t)set.tempo, n);
        text_cat(t, n);
        text_cat(t, ". BASS ");
        text_cat(t, set.bass_follow ? "FOLLOW" : "FIXED");
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void bass_root_update(void)
{
    uint32_t k;
    int32_t low = -1;
    if (!set.bass_follow) {
        bass_root_live = set.bass_root;
        return;
    }
    for (k = LEAD_KEY0; k < NKEYS; k++)
        if (ui.held[k] >= 0 && (low < 0 || ui.held[k] < low))
            low = ui.held[k];
    if (low >= 0) {
        while (low >= 45)                /* bring it into the bass register: A1 .. G#2 */
            low -= 12;
        bass_root_live = low;
    }
}

static void transport_start(void)
{
    tr_step = 15u;
    step_acc = 0.0f;
    tr_play = 1;
    app_say("PLAY", BEAT[tr_beat].name);
}

static void transport_stop(void)
{
    uint32_t k;
    tr_play = 0;
    for (k = 0; k < NDVOICE; k++)
        dv[k].busy = 0;
    adsr_gate(&bv.amp, 0);
    adsr_gate(&bv.flt, 0);
    bass_gate = 0;
    app_say("STOP", "");
}

static void beat_pick(uint32_t b)
{
    if (b >= (uint32_t)NBEATS)
        return;
    set.beat = (uint8_t)b;
    set_dirty = 1;
    if (!tr_play) {
        tr_beat = b;
        transport_start();
    } else if (b == tr_beat && tr_pending == 0xFFu) {
        transport_stop();
    } else {
        tr_pending = b;
        app_say("NEXT", BEAT[b].name);
    }
}

static void octave_step(int32_t d)
{
    int32_t o = clamp(set.octave + d, -2, 2);
    char t[4];
    if (o == set.octave)
        return;
    lead_note = -1;
    set.octave = (int8_t)o;
    set_dirty = 1;
    t[0] = set.octave < 0 ? '-' : '+';
    t[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
    t[2] = 0;
    app_say("OCTAVE", t);
}

static void level_step(uint8_t *lvl, int32_t d, const char *name)
{
    int32_t v = clamp((int32_t)*lvl + d, 0, 16);
    char t[12];
    if (v == (int32_t)*lvl)
        return;
    *lvl = (uint8_t)v;
    set_dirty = 1;
    int_text(v, t);
    app_say(name, t);
}

/* ---------------------------------------------------------- patch editor --- */
#define PO(f) ((uint8_t)offsetof(patch_t, f))
enum { PK_U100, PK_WAVE, PK_FTYPE, PK_LFOD, PK_FENV, PK_SEMI, PK_FINE };
typedef struct { const char *name; uint8_t kind, off; } pparam_t;

#define NEPAGE 6
static const char *const EPAGE[NEPAGE] = {"OSC", "MIX", "FILTER", "FILT ENV", "AMP ENV", "MOD"};
static const pparam_t EPARAM[NEPAGE][4] = {
    {{"WAVE A", PK_WAVE, PO(wa)}, {"WAVE B", PK_WAVE, PO(wb)},
     {"SEMI B", PK_SEMI, PO(semi_b)}, {"FINE B", PK_FINE, PO(fine_b)}},
    {{"LEVEL A", PK_U100, PO(lvl_a)}, {"LEVEL B", PK_U100, PO(lvl_b)},
     {"DRIVE", PK_U100, PO(drive)}, {"NOISE", PK_U100, PO(noise)}},
    {{"TYPE", PK_FTYPE, PO(ftype)}, {"CUTOFF", PK_U100, PO(cutoff)},
     {"RESO", PK_U100, PO(reso)}, {"ENV AMT", PK_FENV, PO(fenv)}},
    {{"ATTACK", PK_U100, PO(fa)}, {"DECAY", PK_U100, PO(fd)},
     {"SUSTAIN", PK_U100, PO(fs)}, {"RELEASE", PK_U100, PO(fr)}},
    {{"ATTACK", PK_U100, PO(aa)}, {"DECAY", PK_U100, PO(ad)},
     {"SUSTAIN", PK_U100, PO(asus)}, {"RELEASE", PK_U100, PO(ar)}},
    {{"LFO DEST", PK_LFOD, PO(lfo_dest)}, {"LFO RATE", PK_U100, PO(lfo_rate)},
     {"LFO DEPTH", PK_U100, PO(lfo_depth)}, {"GLIDE", PK_U100, PO(glide)}},
};
static const char *const FTYPE_NAME[3] = {"LOWPASS", "BANDPASS", "HIGHPASS"};
static const char *const LFOD_NAME[4] = {"OFF", "PITCH", "FILTER", "AMP"};

static uint8_t ed_on, ed_page, ed_target;    /* target: 0 lead, 1 bass */

static patch_t *ed_patch(void) { return ed_target ? &set.wc_bass : &set.wc_lead; }

static int32_t pp_get(const patch_t *p, const pparam_t *d)
{
    const uint8_t *b = (const uint8_t *)p + d->off;
    if (d->kind == PK_FENV || d->kind == PK_SEMI || d->kind == PK_FINE)
        return (int32_t)*(const int8_t *)b;
    return (int32_t)*b;
}

static void pp_set(patch_t *p, const pparam_t *d, int32_t v)
{
    uint8_t *b = (uint8_t *)p + d->off;
    switch (d->kind) {
    case PK_WAVE:  *b = (uint8_t)(((v % NWAVE) + NWAVE) % NWAVE); break;
    case PK_FTYPE: *b = (uint8_t)(((v % 3) + 3) % 3); break;
    case PK_LFOD:  *b = (uint8_t)(((v % 4) + 4) % 4); break;
    case PK_FENV:  *(int8_t *)b = (int8_t)clamp(v, -100, 100); break;
    case PK_SEMI:  *(int8_t *)b = (int8_t)clamp(v, -24, 24); break;
    case PK_FINE:  *(int8_t *)b = (int8_t)clamp(v, -50, 50); break;
    default:       *b = (uint8_t)clamp(v, 0, 100); break;
    }
}

static void pp_text(const patch_t *p, const pparam_t *d, char *out)
{
    int32_t v = pp_get(p, d);
    out[0] = 0;
    if (d->kind == PK_WAVE)
        text_cat(out, WAVE_NAME[v]);
    else if (d->kind == PK_FTYPE)
        text_cat(out, FTYPE_NAME[v]);
    else if (d->kind == PK_LFOD)
        text_cat(out, LFOD_NAME[v]);
    else
        int_text(v, out);
}

static void ed_reapply(void)             /* push the edited patch at its voice */
{
    if (ed_target)
        voice_apply(&bv, &set.wc_bass);
    else
        lead_patch_apply();
    set.edited |= ed_target ? 2u : 1u;
    set_dirty = 1;
}

static void ed_draw(void)
{
    char t[40], v[24];
    uint32_t i;
    const patch_t *pa = ed_patch();

    cv_begin(240, 32, C_BLACK);
    cv_text(10, 6, &FONT_B, "EDIT", C_HI);
    cv_text(86, 10, &FONT_XS, ed_target ? "BASS" : "LEAD", C_WHITE);
    cv_text(140, 10, &FONT_XS, PRESET[ed_target ? set.bass_preset : set.preset].name, C_GRAY);
    cv_blit(0, 0);

    cv_begin(240, 26, C_BLACK);
    t[0] = 0;
    text_cat(t, EPAGE[ed_page]);
    cv_text(10, 2, &FONT_S, t, C_WHITE);
    int_text((int32_t)ed_page + 1, v);
    text_cat(v, "/6");
    cv_text(200, 6, &FONT_XS, v, C_DIM);
    cv_blit(0, 34);

    for (i = 0; i < 4u; i++) {
        const pparam_t *d = &EPARAM[ed_page][i];
        int32_t raw = pp_get(pa, d), w;
        cv_begin(240, 40, C_BLACK);
        t[0] = 0;
        text_cat(t, "K");
        int_text((int32_t)i + 1, v);
        text_cat(t, v);
        cv_text(8, 8, &FONT_XS, t, C_DIM);
        cv_text(30, 8, &FONT_XS, d->name, C_GRAY);
        pp_text(pa, d, v);
        cv_text(126, 4, &FONT_S, v, C_HI);
        w = d->kind == PK_WAVE ? raw * 100 / (NWAVE - 1)
          : (d->kind == PK_FTYPE ? raw * 50 : (d->kind == PK_LFOD ? raw * 33
          : (d->kind == PK_U100 ? raw : (raw + 100) / 2)));
        cv_rect(30, 28, 180, 4, C_LINE);
        if (w > 0)
            cv_rect(30, 28, clamp(w, 0, 100) * 180 / 100, 4, C_HI);
        cv_blit(0, 62 + (int32_t)i * 40);
    }

    cv_begin(240, 18, C_BLACK);
    cv_text(8, 1, &FONT_T, "PRESET=PAGE  SELECT=LEAD/BASS  ALGO=LOAD", C_DIM);
    cv_blit(0, 222);
}

static void ed_input(uint32_t btn)       /* the encoders while editing */
{
    uint32_t k;
    int32_t e;
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.redraw = 1;
        if (k <= EN_K4 && k >= EN_K1) {
            const pparam_t *d = &EPARAM[ed_page][k - EN_K1];
            char v[24];
            pp_set(ed_patch(), d, pp_get(ed_patch(), d) + e);
            ed_reapply();
            pp_text(ed_patch(), d, v);
            app_say(d->name, v);
        } else if (k == EN_PRESET) {
            ed_page = (uint8_t)(((int32_t)ed_page + e + NEPAGE * 8) % NEPAGE);
            app_say("PAGE", EPAGE[ed_page]);
        } else if (k == EN_SELECT) {
            ed_target = (uint8_t)!ed_target;
            app_say("EDIT", ed_target ? "BASS" : "LEAD");
        } else if (k == EN_ALGO) {       /* load another patch as a starting point */
            if (ed_target) {
                set.bass_preset = (uint8_t)(((int32_t)set.bass_preset + e + NPRESET * 8) % NPRESET);
                set.wc_bass = PRESET[set.bass_preset].p;
                voice_apply(&bv, &set.wc_bass);
                set.edited &= (uint8_t)~2u;
                app_say("LOAD", PRESET[set.bass_preset].name);
            } else {
                set.preset = (uint8_t)(((int32_t)set.preset + e + NPRESET * 8) % NPRESET);
                set.wc_lead = PRESET[set.preset].p;
                lead_patch_apply();
                set.edited &= (uint8_t)~1u;
                app_say("LOAD", PRESET[set.preset].name);
            }
            set_dirty = 1;
        }
    }
    (void)btn;
}

/* ------------------------------------------------------------- sequencer --- */
/* The beat that is playing is the beat you edit. Keys 1..16 are its sixteen steps, ALGO walks the lanes, and the
 * bottom lane is the bassline, where a step is a semitone offset from the root rather than a hit. */
static uint8_t sq_on, sq_lane, sq_step;

static void sq_touched(void)
{
    set.beats_edited |= (uint8_t)(1u << tr_beat);
    set_dirty = 1;
    ui.redraw = 1;
}

static uint32_t sq_nlanes(void) { return cur_pat()->nlanes; }
static int sq_is_bass(void) { return sq_lane >= sq_nlanes(); }

static void sq_keys(uint32_t keys)
{
    uint32_t k;
    pattern_t *pa = cur_pat();
    for (k = 0; k < 16u && k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if (!((keys & bit) && !(ui.keys & bit)))
            continue;
        sq_step = (uint8_t)k;
        if (sq_is_bass())
            pa->bass[k] = pa->bass[k] == REST ? 0 : REST;
        else
            pa->lane[sq_lane].mask ^= (uint16_t)(1u << k);
        sq_touched();
    }
}

static void sq_input(void)
{
    uint32_t k;
    int32_t e;
    pattern_t *pa = cur_pat();
    char v[24];
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.redraw = 1;
        if (k == EN_ALGO) {
            int32_t n = (int32_t)sq_nlanes() + 1;
            sq_lane = (uint8_t)(((int32_t)sq_lane + e + n * 8) % n);
            app_say("LANE", sq_is_bass() ? "BASS" : DRUM[pa->lane[sq_lane].drum].tag);
        } else if (k == EN_SELECT) {
            sq_step = (uint8_t)(((int32_t)sq_step + e + 128) & 15);
            int_text((int32_t)sq_step + 1, v);
            app_say("STEP", v);
        } else if (k == EN_K1 && !sq_is_bass()) {
            pa->lane[sq_lane].drum = (uint8_t)(((int32_t)pa->lane[sq_lane].drum + e + DR_NUM * 8) % DR_NUM);
            sq_touched();
            app_say("DRUM", DRUM[pa->lane[sq_lane].drum].tag);
        } else if (k == EN_K2 && !sq_is_bass()) {
            pa->lane[sq_lane].lvl = (uint8_t)clamp((int32_t)pa->lane[sq_lane].lvl + e * 2, 0, 100);
            sq_touched();
            int_text((int32_t)pa->lane[sq_lane].lvl, v);
            app_say("LEVEL", v);
        } else if (k == EN_K3) {         /* the bass note under the cursor */
            int32_t cur = pa->bass[sq_step] == REST ? 0 : pa->bass[sq_step];
            pa->bass[sq_step] = (int8_t)clamp(cur + e, -24, 24);
            sq_touched();
            int_text((int32_t)pa->bass[sq_step], v);
            app_say("NOTE", v);
        } else if (k == EN_K4) {
            uint32_t n = (uint32_t)clamp((int32_t)pa->nlanes + e, 1, NLANES);
            if (n != pa->nlanes) {
                if (n > pa->nlanes && pa->lane[n - 1u].drum >= DR_NUM)
                    pa->lane[n - 1u].drum = DR_HATC;
                pa->nlanes = (uint8_t)n;
                if (sq_lane > n)
                    sq_lane = (uint8_t)n;
                sq_touched();
            }
            int_text((int32_t)pa->nlanes, v);
            app_say("LANES", v);
        }
    }
}

/* copy, paste, clear and revert. A drum lane and the bassline can be pasted into each other: the rhythm carries,
 * and a pasted drum lane lands on the bass as root notes, which is how an EBM bassline usually tracks the kick. */
static lane_t sq_clip_lane;
static int8_t sq_clip_bass[16];
static uint8_t sq_clip_kind;             /* 0 none, 1 a drum lane, 2 the bassline */

static void sq_copy(void)
{
    pattern_t *pa = cur_pat();
    uint32_t i;
    if (sq_is_bass()) {
        for (i = 0; i < 16u; i++)
            sq_clip_bass[i] = pa->bass[i];
        sq_clip_kind = 2u;
        app_say("COPY", "BASS");
    } else {
        sq_clip_lane = pa->lane[sq_lane];
        sq_clip_kind = 1u;
        app_say("COPY", DRUM[sq_clip_lane.drum].tag);
    }
}

static void sq_paste(void)
{
    pattern_t *pa = cur_pat();
    uint32_t i;
    if (!sq_clip_kind) {
        app_say("PASTE", "EMPTY");
        return;
    }
    if (sq_is_bass()) {
        if (sq_clip_kind == 2u) {
            for (i = 0; i < 16u; i++)
                pa->bass[i] = sq_clip_bass[i];
        } else {
            for (i = 0; i < 16u; i++)   /* the rhythm becomes root notes */
                pa->bass[i] = (sq_clip_lane.mask & (1u << i)) ? 0 : REST;
        }
    } else if (sq_clip_kind == 1u) {
        pa->lane[sq_lane] = sq_clip_lane;
    } else {
        uint16_t m = 0u;
        for (i = 0; i < 16u; i++)
            if (sq_clip_bass[i] != REST)
                m |= (uint16_t)(1u << i);
        pa->lane[sq_lane].mask = m;
    }
    sq_touched();
    app_say("PASTE", sq_is_bass() ? "BASS" : DRUM[pa->lane[sq_lane].drum].tag);
}

static void sq_clear(void)
{
    pattern_t *pa = cur_pat();
    uint32_t i;
    if (sq_is_bass()) {
        for (i = 0; i < 16u; i++)
            pa->bass[i] = REST;
    } else {
        pa->lane[sq_lane].mask = 0u;
    }
    sq_touched();
    app_say("CLEAR", sq_is_bass() ? "BASS" : DRUM[pa->lane[sq_lane].drum].tag);
}

static void sq_revert(void)
{
    set.wc_beat[tr_beat] = BEAT[tr_beat].p;
    set.beats_edited &= (uint8_t)~(1u << tr_beat);
    if (sq_lane > cur_pat()->nlanes)
        sq_lane = cur_pat()->nlanes;
    set_dirty = 1;
    ui.redraw = 1;
    app_say("REVERT", BEAT[tr_beat].name);
}

static void sq_draw(void)
{
    char t[40], v[24];
    uint32_t i, j, nl = sq_nlanes();
    const pattern_t *pa = cur_pat();

    cv_begin(240, 32, C_BLACK);
    cv_text(10, 6, &FONT_B, "SEQ", C_HI);
    cv_text(72, 10, &FONT_XS, BEAT[tr_beat].name, C_WHITE);
    cv_text(160, 10, &FONT_XS, sq_is_bass() ? "BASS" : DRUM[pa->lane[sq_lane].drum].tag, C_HI);
    cv_blit(0, 0);

    cv_begin(240, 100, C_BLACK);
    for (i = 0; i < 16u; i++) {
        int32_t x = 6 + (int32_t)i * 14;
        uint32_t bit = 1u << i;
        if (i == sq_step)
            cv_rect(x, 0, 12, 4, C_WHITE);
        if (tr_play && i == tr_step)
            cv_rect(x, 6, 12, 3, C_HI);
        for (j = 0; j < nl; j++) {
            int on = (pa->lane[j].mask & bit) != 0u;
            cv_rect(x, 14 + (int32_t)j * 13, 12, 11,
                    on ? (j == sq_lane ? C_HI : C_GRAY) : (j == sq_lane ? C_DIM : C_LINE));
        }
        cv_rect(x, 14 + (int32_t)nl * 13, 12, 11,
                pa->bass[i] != REST ? (sq_is_bass() ? C_HI : C_GRAY) : (sq_is_bass() ? C_DIM : C_LINE));
    }
    cv_blit(0, 34);

    cv_begin(240, 46, C_BLACK);
    if (!sq_is_bass()) {
        cv_text(8, 2, &FONT_XS, "K1 DRUM", C_GRAY);
        cv_text(8, 20, &FONT_S, DRUM[pa->lane[sq_lane].drum].tag, C_HI);
        cv_text(126, 2, &FONT_XS, "K2 LEVEL", C_GRAY);
        int_text((int32_t)pa->lane[sq_lane].lvl, v);
        cv_text(126, 20, &FONT_S, v, C_HI);
    } else {
        cv_text(8, 2, &FONT_XS, "BASS LANE", C_GRAY);
        cv_text(8, 20, &FONT_S, "KEYS TOGGLE", C_DIM);
    }
    cv_blit(0, 138);

    cv_begin(240, 42, C_BLACK);
    t[0] = 0;
    text_cat(t, "K3 NOTE @");
    int_text((int32_t)sq_step + 1, v);
    text_cat(t, v);
    cv_text(8, 2, &FONT_XS, t, C_GRAY);
    if (pa->bass[sq_step] == REST)
        cv_text(8, 18, &FONT_S, "REST", C_DIM);
    else {
        int_text((int32_t)pa->bass[sq_step], v);
        cv_text(8, 18, &FONT_S, v, C_HI);
    }
    cv_text(126, 2, &FONT_XS, "K4 LANES", C_GRAY);
    int_text((int32_t)pa->nlanes, v);
    cv_text(126, 18, &FONT_S, v, C_HI);
    cv_blit(0, 188);

    cv_begin(240, 10, C_BLACK);
    cv_text(4, 0, &FONT_T, "SEL COPY  ENV PASTE  REC CLEAR  HOME REVERT", C_DIM);
    cv_blit(0, 230);
}

/* the FX page */
static uint8_t fx_on;

static void fx_input(void)
{
    uint32_t k;
    int32_t e;
    char v[24];
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.redraw = 1;
        set_dirty = 1;
        if (k == EN_K1) {
            set.fx_ld = (uint8_t)clamp((int32_t)set.fx_ld + e * 2, 0, 100);
            int_text((int32_t)set.fx_ld, v);
            app_say("LEAD DLY", v);
        } else if (k == EN_K2) {
            set.fx_lr = (uint8_t)clamp((int32_t)set.fx_lr + e * 2, 0, 100);
            int_text((int32_t)set.fx_lr, v);
            app_say("LEAD REV", v);
        } else if (k == EN_K3) {
            set.fx_dr = (uint8_t)clamp((int32_t)set.fx_dr + e * 2, 0, 100);
            int_text((int32_t)set.fx_dr, v);
            app_say("DRUM REV", v);
        } else if (k == EN_K4) {
            set.fx_div = (uint8_t)(((int32_t)set.fx_div + e + 48) % 6);
            app_say("DLY TIME", DLY_NAME[set.fx_div]);
        } else if (k == EN_PRESET) {
            set.fx_fb = (uint8_t)clamp((int32_t)set.fx_fb + e * 2, 0, 92);
            int_text((int32_t)set.fx_fb, v);
            app_say("FEEDBACK", v);
        } else if (k == EN_SELECT) {
            set.fx_size = (uint8_t)clamp((int32_t)set.fx_size + e * 2, 0, 100);
            int_text((int32_t)set.fx_size, v);
            app_say("REV SIZE", v);
        } else if (k == EN_ALGO) {
            set.fx_damp = (uint8_t)clamp((int32_t)set.fx_damp + e * 2, 0, 100);
            int_text((int32_t)set.fx_damp, v);
            app_say("REV DAMP", v);
        }
    }
}

static void fx_row(int32_t y, const char *k, const char *name, const char *val, uint32_t pct)
{
    cv_begin(240, 30, C_BLACK);
    cv_text(8, 2, &FONT_XS, k, C_DIM);
    cv_text(30, 2, &FONT_XS, name, C_GRAY);
    cv_text(150, 0, &FONT_S, val, C_HI);
    cv_rect(30, 20, 180, 4, C_LINE);
    if (pct)
        cv_rect(30, 20, (int32_t)clamp((int32_t)pct, 0, 100) * 180 / 100, 4, C_HI);
    cv_blit(0, y);
}

static void fx_draw(void)
{
    char v[24];
    cv_begin(240, 32, C_BLACK);
    cv_text(10, 6, &FONT_B, "FX", C_HI);
    cv_text(70, 10, &FONT_XS, "DELAY + REVERB", C_GRAY);
    cv_blit(0, 0);

    int_text((int32_t)set.fx_ld, v);
    fx_row(34, "K1", "LEAD > DELAY", v, set.fx_ld);
    int_text((int32_t)set.fx_lr, v);
    fx_row(66, "K2", "LEAD > REVERB", v, set.fx_lr);
    int_text((int32_t)set.fx_dr, v);
    fx_row(98, "K3", "DRUMS > REVERB", v, set.fx_dr);
    fx_row(130, "K4", "DELAY TIME", DLY_NAME[set.fx_div], (uint32_t)set.fx_div * 20u);
    int_text((int32_t)set.fx_fb, v);
    fx_row(162, "PRE", "FEEDBACK", v, set.fx_fb);
    int_text((int32_t)set.fx_size, v);
    fx_row(194, "SEL", "REVERB SIZE", v, set.fx_size);

    cv_begin(240, 12, C_BLACK);
    int_text((int32_t)set.fx_damp, v);
    cv_text(8, 0, &FONT_T, "ALGO  REVERB DAMP", C_DIM);
    cv_text(150, 0, &FONT_T, v, C_GRAY);
    cv_blit(0, 228);
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    if (sq_on)
        sq_keys(keys);
    else
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k, v;
        int down = (keys & bit) && !(ui.keys & bit), up = !(keys & bit) && (ui.keys & bit);
        if (k < NTRIG) {
            if (down)
                beat_pick(k);
            continue;
        }
        if (down) {
            int32_t note = LEAD_NOTE0 + (int32_t)(k - LEAD_KEY0) + 12 * set.octave;
            v = touch_vel(k);
            ui.held[k] = note;
            lead_on(note, v);
            bass_root_update();
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | v << 24, TO_USB | TO_BLE);
        } else if (up) {
            int32_t note = ui.held[k];
            ui.held[k] = -1;
            if (note >= 0) {
                lead_off(note);
                plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB | TO_BLE);
            }
            bass_root_update();
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        if (k == B_FX) {
            fx_on = (uint8_t)!fx_on;
            if (fx_on)
                ed_on = sq_on = 0u;
            lcd_fill(0, 0, 240, 240, C_BLACK);
            ui.redraw = 1;
            app_say(fx_on ? "FX" : "PLAY", fx_on ? "DELAY + REVERB" : "MODE");
        } else if (k == B_SEQ) {
            sq_on = (uint8_t)!sq_on;
            if (sq_on)
                ed_on = fx_on = 0u;
            lcd_fill(0, 0, 240, 240, C_BLACK);
            ui.redraw = 1;
            app_say(sq_on ? "SEQ" : "PLAY", sq_on ? BEAT[tr_beat].name : "MODE");
        } else if (sq_on && k == B_SEL) {
            sq_copy();
        } else if (sq_on && k == B_ENV) {
            sq_paste();
        } else if (sq_on && k == B_REC) {
            sq_clear();
        } else if (sq_on && k == B_HOME) {
            sq_revert();
        } else if (k == B_EDIT) {
            ed_on = (uint8_t)!ed_on;
            if (ed_on)
                sq_on = fx_on = 0u;
            lcd_fill(0, 0, 240, 240, C_BLACK);
            ui.redraw = 1;
            app_say(ed_on ? "EDIT" : "PLAY", ed_on ? (ed_target ? "BASS" : "LEAD") : "MODE");
        } else if (k == B_PLAY) {
            if (tr_play)
                transport_stop();
            else
                transport_start();
        } else if (k == B_GLO) {
            set.bass_follow = (uint8_t)!set.bass_follow;
            set_dirty = 1;
            bass_root_update();
            app_say("BASS", set.bass_follow ? "FOLLOW" : "FIXED");
        } else if (k == B_OCTDN) {
            octave_step(-1);
        } else if (k == B_OCTUP) {
            octave_step(1);
        } else if (k == B_SAVE) {
            set.beat = (uint8_t)tr_beat;
            if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
                set_dirty = 0;
                app_say("SAVED", "");
            } else {
                app_say("SAVE", "FAILED");
            }
        }
    }
    if (ed_on) {
        ed_input(btn);
    } else if (sq_on) {
        sq_input();
    } else if (fx_on) {
        fx_input();
    } else
    for (k = 0; k < NE; k++) {
        char t[12];
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.redraw = 1;
        if (k == EN_K1) {
            int32_t v = clamp((int32_t)set.tempo + e, 60, 200);
            set.tempo = (uint8_t)v;
            set_dirty = 1;
            int_text(v, t);
            app_say("TEMPO", t);
        } else if (k == EN_K2) {
            level_step(&set.drum_lvl, e, "DRUMS");
        } else if (k == EN_K3) {
            level_step(&set.bass_lvl, e, "BASS");
        } else if (k == EN_K4) {
            level_step(&set.lead_lvl, e, "LEAD");
        } else if (k == EN_PRESET) {
            set.preset = (uint8_t)(((int32_t)set.preset + e + NPRESET * 8) % NPRESET);
            set.wc_lead = PRESET[set.preset].p;
            set.edited &= (uint8_t)~1u;
            lead_patch_apply();
            set_dirty = 1;
            app_say("SOUND", PRESET[set.preset].name);
        } else if (k == EN_SELECT) {
            int32_t v = clamp((int32_t)set.bass_root + e, 24, 60);
            set.bass_root = (int8_t)v;
            set_dirty = 1;
            bass_root_update();
            note_name(v, t);
            app_say("ROOT", t);
        } else if (k == EN_ALGO) {
            set.bass_preset = (uint8_t)(((int32_t)set.bass_preset + e + NPRESET * 8) % NPRESET);
            set.wc_bass = PRESET[set.bass_preset].p;
            set.edited &= (uint8_t)~2u;
            voice_apply(&bv, &set.wc_bass);
            set_dirty = 1;
            app_say("BASS", PRESET[set.bass_preset].name);
        }
    }
    if (keys != ui.keys || btn != ui.btn)
        ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (set_dirty ? 1u << B_SAVE : 0u) | (tr_play ? 1u << B_PLAY : 0u), keys);
}

void app_input_only(void) { input(); }

static void klp_bar(int32_t x, int32_t y, int32_t w, const char *name, uint32_t lvl)
{
    cv_text(x, y, &FONT_XS, name, C_GRAY);
    cv_rect(x, y + 13, w, 5, C_LINE);
    if (lvl)
        cv_rect(x, y + 13, (int32_t)lvl * w / 16, 5, C_HI);
}

static void draw(void)
{
    char t[40];
    if (ed_on) {
        ed_draw();
        return;
    }
    if (sq_on) {
        sq_draw();
        return;
    }
    if (fx_on) {
        fx_draw();
        return;
    }
    uint32_t i, j, now = plat_ms();
    const pattern_t *b = cur_pat();

    cv_begin(240, 32, C_BLACK);
    if (now < ui.msg_until) {
        int32_t x = cv_text(10, 6, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], C_HI);
    } else {
        cv_text(10, 6, &FONT_B, APP_NAME, C_WHITE);
        if (tr_pending != 0xFFu) {
            t[0] = 0;
            text_cat(t, "> ");
            text_cat(t, BEAT[tr_pending].name);
            cv_text(140, 10, &FONT_XS, t, C_HI);
        } else {
            int_text((int32_t)set.tempo, t);
            cv_text(200, 10, &FONT_XS, t, C_GRAY);
            cv_text(164, 10, &FONT_XS, tr_play ? "PLAY" : "STOP", tr_play ? C_HI : C_DIM);
        }
    }
    cv_blit(0, 0);

    cv_begin(240, 36, C_BLACK);
    cv_text(10, 2, &FONT_L, BEAT[tr_beat].name, C_HI);
    cv_blit(0, 34);

    /* the lanes of this beat, then the bassline, with the playhead above */
    cv_begin(240, 78, C_BLACK);
    t[0] = 0;
    for (i = 0; i < b->nlanes; i++) {
        text_cat(t, DRUM[b->lane[i].drum].tag);
        text_cat(t, " ");
    }
    text_cat(t, "BASS");
    cv_text(6, 0, &FONT_T, t, C_DIM);
    for (i = 0; i < 16u; i++) {
        int32_t x = 6 + (int32_t)i * 14;
        uint32_t bit = 1u << i;
        if (tr_play && i == tr_step)
            cv_rect(x, 14, 12, 3, C_WHITE);
        for (j = 0; j < b->nlanes; j++)
            cv_rect(x, 19 + (int32_t)j * 12, 12, 10,
                    (b->lane[j].mask & bit) ? (j == 0 ? C_HI : C_WHITE) : C_LINE);
        cv_rect(x, 19 + (int32_t)b->nlanes * 12, 12, 10, (b->bass[i] != REST) ? C_HI : C_LINE);
    }
    cv_blit(0, 72);

    cv_begin(240, 30, C_BLACK);
    klp_bar(6, 0, 68, "DRUMS", set.drum_lvl);
    klp_bar(86, 0, 68, "BASS", set.bass_lvl);
    cv_blit(0, 152);
    cv_begin(240, 30, C_BLACK);
    klp_bar(6, 0, 68, "LEAD", set.lead_lvl);
    cv_text(86, 0, &FONT_XS, "PATCH", C_GRAY);
    cv_text(86, 13, &FONT_XS, PRESET[set.preset].name, C_HI);
    cv_blit(0, 184);

    cv_begin(240, 24, C_BLACK);
    cv_text(6, 2, &FONT_XS, set.bass_follow ? "FOLLOW" : "FIXED", C_GRAY);
    note_name(bass_root_live, t);
    cv_text(58, 2, &FONT_XS, t, C_WHITE);
    cv_text(96, 2, &FONT_XS, PRESET[set.bass_preset].name, C_HI);
    cv_blit(0, 216);
}

void app_ui_init(void)
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        ui.held[k] = -1;
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw = 1;
}

void app_frame(void)
{
    static uint32_t last_pct;
    uint32_t now = plat_ms(), pct = plat_master() * 100u / 4096u;
    input();
    speak();
    if (tr_play && tr_step != ui.last_step) {
        ui.last_step = tr_step;
        ui.redraw = 1;
    }
    if (pct != last_pct || (ui.msg_until && now >= ui.msg_until)) {
        last_pct = pct;
        if (now >= ui.msg_until)
            ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (ui.redraw) {
        ui.redraw = 0;
        draw();
    }
}

/* ------------------------------------------------------------ companion --- */
int app_file_busy(void) { return tr_play ? 1 : 0; }

void app_file_changed(uint32_t obj)
{
    if (obj != OBJ_SETTINGS)
        return;
    settings_load();
    set_dirty = 0;
    ui.redraw = 1;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    uint32_t k, busy = 0;
    for (k = 0; k < NDVOICE; k++)
        busy += dv[k].busy ? 1u : 0u;
    if (!strcmp(what, "tempo"))
        *got = set.tempo;
    else if (!strcmp(what, "beat"))
        *got = (int)tr_beat;
    else if (!strcmp(what, "playing"))
        *got = tr_play;
    else if (!strcmp(what, "note"))
        *got = lead_note;
    else if (!strcmp(what, "root"))
        *got = bass_root_live;
    else if (!strcmp(what, "follow"))
        *got = set.bass_follow;
    else if (!strcmp(what, "preset"))
        *got = set.preset;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "drumvoices"))
        *got = (int)busy;
    else if (!strcmp(what, "leadvoices")) {
        uint32_t n = 0;
        for (k = 0; k < NLEAD; k++)
            n += lvs[k].amp.stage ? 1u : 0u;
        *got = (int)n;
    } else if (!strcmp(what, "leadheld")) {
        uint32_t n = 0;
        for (k = 0; k < NLEAD; k++)
            n += lvs_note[k] >= 0 ? 1u : 0u;
        *got = (int)n;
    } else if (!strcmp(what, "leadcap"))
        *got = (int)lead_cap;
    else if (!strcmp(what, "fxpage"))
        *got = fx_on;
    else if (!strcmp(what, "fxld"))
        *got = set.fx_ld;
    else if (!strcmp(what, "fxlr"))
        *got = set.fx_lr;
    else if (!strcmp(what, "fxdr"))
        *got = set.fx_dr;
    else if (!strcmp(what, "fxdiv"))
        *got = set.fx_div;
    else if (!strcmp(what, "fxfb"))
        *got = set.fx_fb;
    else if (!strcmp(what, "fxsize"))
        *got = set.fx_size;
    else if (!strcmp(what, "fxdamp"))
        *got = set.fx_damp;
    else if (!strcmp(what, "dlysamples"))
        *got = (int)dly_n;
    else
        return 0;
    return 1;
}
#endif
