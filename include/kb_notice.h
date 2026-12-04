#ifndef KB_NOTICE_H
#define KB_NOTICE_H

#include <stdbool.h>
#include <stdint.h>

#define KB_NOTICE_TEXT_CAPACITY 96u

typedef enum kb_notice_severity {
    KB_NOTICE_INFO=0,
    KB_NOTICE_WARNING,
    KB_NOTICE_ERROR,
    KB_NOTICE_FATAL
} kb_notice_severity;

typedef enum kb_notice_code {
    KB_NOTICE_NONE=0,
    KB_NOTICE_SAVE_FAILED,
    KB_NOTICE_SAVE_INCOMPATIBLE,
    KB_NOTICE_AUDIO_UNAVAILABLE,
    KB_NOTICE_AUDIO_DEGRADED,
    KB_NOTICE_BACKEND_FALLBACK,
    KB_NOTICE_CONTENT_INVALID,
    KB_NOTICE_RUNTIME_FATAL
} kb_notice_code;

typedef struct kb_notice {
    kb_notice_code code;
    kb_notice_severity severity;
    uint32_t remaining_ms;
    bool active;
    bool latched;
    char text[KB_NOTICE_TEXT_CAPACITY];
} kb_notice;

void kb_notice_clear(kb_notice *notice);
bool kb_notice_post(kb_notice *notice,kb_notice_code code,
                    uint32_t lifetime_ms,bool latched);
void kb_notice_tick(kb_notice *notice,uint32_t elapsed_ms);
void kb_notice_dismiss(kb_notice *notice);
bool kb_notice_valid(const kb_notice *notice);
/* Returns true when diagnostics changed in a way that should be shown once:
 * a cue or loop that failed to play.  Frame overflow (more distinct sounds in
 * one frame than the frame holds; the quietest are dropped) is not a fault
 * the player can act on and does not count. */
bool kb_notice_audio_diagnostics_changed(uint64_t overflow_before,
                                         uint64_t playback_before,
                                         uint64_t loop_before,
                                         uint64_t overflow_after,
                                         uint64_t playback_after,
                                         uint64_t loop_after);

#endif
