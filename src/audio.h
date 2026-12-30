#ifndef AUDIO_H
#define AUDIO_H

/* ordered by priority: a sound never cuts off a more important one */
enum { SFX_NONE, SFX_FILL, SFX_DIG, SFX_GOLD, SFX_EXIT, SFX_CLEAR, SFX_CAUGHT, SFX_GAMEOVER };

void audio_init(void);
void audio_play(int sfx);
void audio_shutdown(void);

#endif
