/* End-to-end check of the shipped cue bank: every WAV the runtime names must
 * load into the SDK bank (format, rate, channels), and playing a cue through
 * the real gain chain must put audible samples into the mixer output. */
#include "kb_audio_runtime.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static double rms(const int16_t *pcm, size_t samples)
{
    double total = 0.0;
    for (size_t i = 0; i < samples; ++i) total += (double)pcm[i] * (double)pcm[i];
    return samples ? sqrt(total / (double)samples) : 0.0;
}

static void start_offline(kilix_game_audio *audio)
{
    kilix_game_audio_options options;
    char error[200] = "";
    memset(audio, 0, sizeof *audio);
    kilix_game_audio_options_init(&options);
    options.cue_count = KB_AUDIO_CUE_COUNT;
    options.data.local_root = ".";
    options.data.environment_variable = NULL;
    options.cues = kb_audio_runtime_cues;
    options.cue_spec_count = kb_audio_runtime_cue_count;
    options.scenes = kb_audio_runtime_scenes;
    options.scene_count = kb_audio_runtime_scene_count;
    options.mixer = kb_audio_runtime_mixer_options();
    options.mixer.offline = true;
    if (!kilix_game_audio_init(audio, &options, error, sizeof error)) {
        fprintf(stderr, "audio init failed: %s\n", error);
        assert(0);
    }
}

static double play_and_measure(kilix_game_audio *audio, kb_audio_cue cue, float gain)
{
    static int16_t pcm[2u * 4096u];
    double level;
    assert(kilix_game_audio_play_pan(audio, (uint32_t)cue, KILIX_GAME_AUDIO_BUS_SFX, gain, 1.0f, 0.0f) >= 0);
    pcmmix_mix_block(&audio->mixer, pcm, 4096u);
    level = rms(pcm, 2u * 4096u);
    /* let the voice finish so the next measurement starts clean */
    for (int i = 0; i < 64; ++i) pcmmix_mix_block(&audio->mixer, pcm, 4096u);
    return level;
}

int main(void)
{
    kilix_game_audio audio;
    start_offline(&audio);
    /* every cue the runtime names is in the bank */
    if (audio.loaded_variants != kb_audio_runtime_cue_count) {
        fprintf(stderr, "loaded %zu of %zu cue files\n", audio.loaded_variants, kb_audio_runtime_cue_count);
        assert(0);
    }
    assert(kb_audio_runtime_bank_complete(&audio));
    assert(kilix_game_audio_is_running(&audio));
    /* typical in-game gains are clearly audible (> -40 dBFS RMS over 93 ms) */
    double click = play_and_measure(&audio, KB_AUDIO_CUE_BALL_CONTACT_MEDIUM, 0.6f);
    double strike = play_and_measure(&audio, KB_AUDIO_CUE_CUE_MEDIUM, 0.6f);
    double pocket = play_and_measure(&audio, KB_AUDIO_CUE_POCKET, 0.8f);
    double ui = play_and_measure(&audio, KB_AUDIO_CUE_UI_MOVE, 0.8f);
    printf("audio-assets cues=%zu click=%.0f strike=%.0f pocket=%.0f ui=%.0f\n",
           audio.loaded_variants, click, strike, pocket, ui);
    assert(click > 328.0 && strike > 328.0 && pocket > 328.0 && ui > 328.0);
    /* music scenes resolve to loaded samples */
    assert(kb_audio_runtime_set_music(&audio, true, KB_AUDIO_MUSIC_TITLE));
    assert(kb_audio_runtime_set_music(&audio, true, KB_AUDIO_MUSIC_MATCH));
    kilix_game_audio_shutdown(&audio);
    return 0;
}
