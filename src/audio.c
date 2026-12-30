/* 1-bit "ZX beeper": a single square-wave voice driven by note tables. */
#include <pspkernel.h>
#include <pspaudio.h>
#include "audio.h"

#define RATE 44100
#define SAMPLES 1024
#define AMP 5200

typedef struct { int from, to, ms, crackle; } Note;   /* from == 0: rest */

static const Note fill_s[] = { {140, 260, 60, 1}, {0, 0, 0, 0} };
static const Note dig_s[]  = { {1400, 500, 90, 1}, {700, 160, 140, 1}, {0, 0, 0, 0} };
static const Note gold_s[] = { {1320, 1320, 40, 0}, {1976, 1976, 70, 0}, {0, 0, 0, 0} };
static const Note exit_s[] = { {523, 523, 80, 0}, {659, 659, 80, 0}, {784, 784, 80, 0},
                               {1047, 1047, 80, 0}, {1319, 1568, 220, 0}, {0, 0, 0, 0} };
static const Note clear_s[] = { {784, 784, 90, 0}, {988, 988, 90, 0}, {1175, 1175, 90, 0},
                                {1568, 1568, 260, 0}, {0, 0, 0, 0} };
static const Note caught_s[] = { {900, 700, 120, 0}, {700, 450, 140, 0}, {450, 110, 360, 0},
                                 {0, 0, 0, 0} };
static const Note over_s[] = { {392, 392, 320, 0}, {0, 0, 40, 0}, {392, 392, 240, 0},
                               {0, 0, 40, 0}, {392, 392, 90, 0}, {0, 0, 30, 0},
                               {466, 466, 320, 0}, {440, 440, 240, 0}, {392, 392, 200, 0},
                               {370, 370, 240, 0}, {392, 330, 800, 0}, {0, 0, 0, 0} };

static const Note *const table[] = { 0, fill_s, dig_s, gold_s, exit_s, clear_s, caught_s, over_s };

static volatile int request = SFX_NONE;
static volatile int running = 0;
static int channel = -1;
static SceUID thread = -1;
static short __attribute__((aligned(64))) buffer[2][SAMPLES * 2];

static int audio_thread(SceSize args, void *argp)
{
    const Note *note = 0;
    int current = SFX_NONE, pos = 0, len = 0, buf = 0, level = AMP, i;
    unsigned int phase = 0, noise = 0xACE1u;
    (void)args;
    (void)argp;

    while (running) {
        int req = request;
        if (req != SFX_NONE) {
            request = SFX_NONE;
            if (req >= current) {
                current = req;
                note = table[req];
                pos = 0;
                len = note->ms * RATE / 1000;
            }
        }
        for (i = 0; i < SAMPLES; i++) {
            short out = 0;
            if (note && pos >= len) {
                note++;
                pos = 0;
                len = note->ms * RATE / 1000;
                if (note->ms == 0) { note = 0; current = SFX_NONE; }
            }
            if (note) {
                if (note->from) {
                    int freq = note->from + (int)((long long)(note->to - note->from) * pos / len);
                    unsigned int next = phase + (unsigned int)(((unsigned long long)freq << 32) / RATE);
                    if (next < phase && note->crackle) {
                        noise = (noise >> 1) ^ (-(noise & 1u) & 0xB400u);
                        level = (noise & 3u) ? AMP : 0;
                    } else if (!note->crackle) {
                        level = AMP;
                    }
                    phase = next;
                    out = (short)((phase & 0x80000000u) ? level : -level);
                }
                pos++;
            }
            buffer[buf][i * 2] = out;
            buffer[buf][i * 2 + 1] = out;
        }
        sceAudioOutputPannedBlocking(channel, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, buffer[buf]);
        buf ^= 1;
    }
    sceKernelExitThread(0);
    return 0;
}

void audio_init(void)
{
    channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, SAMPLES, PSP_AUDIO_FORMAT_STEREO);
    if (channel < 0) return;
    running = 1;
    thread = sceKernelCreateThread("beeper", audio_thread, 0x12, 0x2000, PSP_THREAD_ATTR_USER, 0);
    if (thread >= 0) sceKernelStartThread(thread, 0, 0);
}

void audio_play(int sfx)
{
    if (sfx > request) request = sfx;
}

void audio_shutdown(void)
{
    running = 0;
    if (thread >= 0) {
        sceKernelWaitThreadEnd(thread, 0);
        sceKernelDeleteThread(thread);
    }
    if (channel >= 0) sceAudioChRelease(channel);
}
