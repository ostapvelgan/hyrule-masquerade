#ifndef HM_GAME_INPUT_H
#define HM_GAME_INPUT_H
#include "../shared/hm_selector.h"

/* E0F3CCFA guest-controller mapping. Up/B/axis polarity were observed in the
 * user's read-only Lichii field trace. Native gameplay remains untested. */
#define HM_PAD_UP UINT32_C(0x00010000)
#define HM_PAD_B UINT32_C(0x00000002)
#define HM_PAD_RIGHT_DIRECTIONS UINT32_C(0x0f000000)
typedef struct { HmSelector selector; uint8_t cancel_latched; } HmGameInput;
typedef struct {
    uint32_t held, staged_directions;
    uint8_t mute_right;
    HmResult selection; /* post this intent to the game/UI owner; no commit here */
} HmGameInputResult;

void hm_game_input_init(HmGameInput *state,uint16_t threshold_ms);
void hm_game_input_step(HmGameInput *state,const HmFrame *snapshot,uint32_t raw_held,
                        uint32_t staged_directions,HmGameInputResult *result);
#endif
