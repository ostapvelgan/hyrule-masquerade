#include "hm_game_input.h"

void hm_game_input_init(HmGameInput *state,uint16_t threshold_ms) {
    hm_init(&state->selector,threshold_ms);state->cancel_latched=0;
}
void hm_game_input_step(HmGameInput *state,const HmFrame *snapshot,uint32_t raw,
                        uint32_t staged,HmGameInputResult *out) {
    HmFrame input=*snapshot;
    input.up=(raw&HM_PAD_UP)!=0;input.cancel=(raw&HM_PAD_B)!=0;
    hm_step(&state->selector,&input,&out->selection);
    out->held=raw;out->staged_directions=staged;out->mute_right=out->selection.consume_right;
    if(out->selection.consume_up)out->held&=~HM_PAD_UP;
    if(out->selection.replay_up_tap)out->held|=HM_PAD_UP;
    /* Once B cancels, keep its entire physical press hidden, including frames
     * after the overlay closes. Otherwise held B would appear as a NEW native
     * press on the next frame and could roll/attack behind the canceled menu. */
    if(out->selection.consume_cancel)state->cancel_latched=1;
    if(state->cancel_latched) {
        out->held&=~HM_PAD_B;
        if(!(raw&HM_PAD_B))state->cancel_latched=0;
    }
    if(out->mute_right) {
        out->held&=~HM_PAD_RIGHT_DIRECTIONS;
        /* At main+0x36A320 the native routine already has stick-derived bits
         * staged in w21. It ORs those back into held before deriving edges.
         * Filtering only the controller memory would therefore leak them. */
        out->staged_directions&=~HM_PAD_RIGHT_DIRECTIONS;
    }
}
