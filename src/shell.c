#include "kb_shell.h"

#include "kb_session.h"
#include "kb_profile.h"
#include "kitty_keyboard.h"

bool kb_shell_content_valid(const kb_runtime_content *c)
{
    return c && kb_physics_profile_valid(&c->physics) &&
           kb_rules_manifest_v1_matches_canonical(&c->rules_manifest) &&
           kb_table_manifest_v1_matches_canonical(&c->table_manifest) &&
           c->physics_id == kb_physics_profile_hash(&c->physics) &&
           c->rules_id == kb_rules_manifest_v1_identity(&c->rules_manifest) &&
           c->table_id == kb_table_manifest_v1_identity(&c->table_manifest) &&
           c->compatibility_id == kb_content_compatibility_id(c->physics_id, c->rules_id, c->table_id);
}

kb_runtime_content kb_shell_content_from_profile(const kb_physics_profile *p)
{
    kb_runtime_content c = {0};
    if (p) c.physics = *p;
    c.rules_manifest = kb_rules_manifest_v1_canonical();
    c.table_manifest = kb_table_manifest_v1_canonical();
    c.physics_id = kb_physics_profile_hash(&c.physics);
    c.rules_id = kb_rules_manifest_v1_identity(&c.rules_manifest);
    c.table_id = kb_table_manifest_v1_identity(&c.table_manifest);
    c.compatibility_id = kb_content_compatibility_id(c.physics_id, c.rules_id, c.table_id);
    return c;
}

uint32_t kb_shell_key_from_terminal(uint32_t key)
{
    switch (key) {
    case KITTYKB_KEY_UP: return KB_KEY_UP;
    case KITTYKB_KEY_DOWN: return KB_KEY_DOWN;
    case KITTYKB_KEY_LEFT: return KB_KEY_LEFT;
    case KITTYKB_KEY_RIGHT: return KB_KEY_RIGHT;
    case KITTYKB_KEY_ENTER:
    case '\r':
    case '\n': return KB_KEY_ENTER;
    case KITTYKB_KEY_ESCAPE:
    case 27: return KB_KEY_ESCAPE;
    case KITTYKB_KEY_TAB:
    case '\t': return KB_KEY_TAB;
    case KITTYKB_KEY_BACKSPACE:
    case 127:
    case 8: return KB_KEY_BACKSPACE;
    case KITTYKB_KEY_PAGE_UP: return KB_KEY_PAGE_UP;
    case KITTYKB_KEY_PAGE_DOWN: return KB_KEY_PAGE_DOWN;
    case KITTYKB_KEY_HOME: return KB_KEY_HOME;
    case KITTYKB_KEY_END: return KB_KEY_END;
    case KITTYKB_KEY_F1: return KB_KEY_F1;
    case '+': return '=';
    case '_': return '-';
    case '{': return '[';
    case '}': return ']';
    default: break;
    }
    if (key >= 'A' && key <= 'Z') return key - 'A' + 'a';
    if (key >= 32 && key < 127) return key;
    return 0;
}

uint32_t kb_shell_key_from_gpu(kb_gpu_key key)
{
    switch (key) {
    case KB_GPU_KEY_NONE: return 0;
    case KB_GPU_KEY_ESCAPE: return KB_KEY_ESCAPE;
    case KB_GPU_KEY_ENTER: return KB_KEY_ENTER;
    case KB_GPU_KEY_SPACE: return KB_KEY_SPACE;
    case KB_GPU_KEY_LEFT: return KB_KEY_LEFT;
    case KB_GPU_KEY_RIGHT: return KB_KEY_RIGHT;
    case KB_GPU_KEY_UP: return KB_KEY_UP;
    case KB_GPU_KEY_DOWN: return KB_KEY_DOWN;
    case KB_GPU_KEY_TAB: return KB_KEY_TAB;
    case KB_GPU_KEY_BACKSPACE: return KB_KEY_BACKSPACE;
    case KB_GPU_KEY_F1: return KB_KEY_F1;
    case KB_GPU_KEY_LEFT_BRACKET: return '[';
    case KB_GPU_KEY_RIGHT_BRACKET: return ']';
    case KB_GPU_KEY_MINUS: return '-';
    case KB_GPU_KEY_EQUAL: return '=';
    case KB_GPU_KEY_A: return 'a';
    case KB_GPU_KEY_B: return 'b';
    case KB_GPU_KEY_C: return 'c';
    case KB_GPU_KEY_D: return 'd';
    case KB_GPU_KEY_E: return 'e';
    case KB_GPU_KEY_F: return 'f';
    case KB_GPU_KEY_G: return 'g';
    case KB_GPU_KEY_H: return 'h';
    case KB_GPU_KEY_I: return 'i';
    case KB_GPU_KEY_J: return 'j';
    case KB_GPU_KEY_K: return 'k';
    case KB_GPU_KEY_L: return 'l';
    case KB_GPU_KEY_M: return 'm';
    case KB_GPU_KEY_N: return 'n';
    case KB_GPU_KEY_O: return 'o';
    case KB_GPU_KEY_P: return 'p';
    case KB_GPU_KEY_Q: return 'q';
    case KB_GPU_KEY_R: return 'r';
    case KB_GPU_KEY_S: return 's';
    case KB_GPU_KEY_T: return 't';
    case KB_GPU_KEY_U: return 'u';
    case KB_GPU_KEY_V: return 'v';
    case KB_GPU_KEY_W: return 'w';
    case KB_GPU_KEY_X: return 'x';
    case KB_GPU_KEY_Y: return 'y';
    case KB_GPU_KEY_Z: return 'z';
    }
    return 0;
}
