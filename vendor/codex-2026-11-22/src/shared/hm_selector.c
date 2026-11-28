#include "hm_selector.h"
#include "hm_memory.h"

const char *const hm_labels[HM_TILES] = {
    "Keaton Mask", "Skull Mask", "Spooky Mask", "Bunny Hood", "Goron Mask",
    "Zora Mask", "Gerudo Mask", "Mask of Truth", "Unequip Mask"
};
/* Identifiers observed in the user's base game, not copied from a mod. */
const char *const hm_actors[HM_MASKS] = {
    "Armor_Child_Mask_Keaton", "Armor_Child_Mask_Skull", "Armor_Child_Mask_Spooky",
    "Armor_Child_Mask_Bunny", "Armor_Child_Mask_Goron", "Armor_Child_Mask_Zora",
    "Armor_Child_Mask_Gerudo", "Armor_Child_Mask_Truth"
};
static const uint8_t grid[HM_TILES] = {0, 1, 2, 3, HM_UNEQUIP, 4, 5, 6, 7};

int hm_can_equip(const HmFrame *f, uint8_t mask) {
    return f->connected && f->allowed && (mask == HM_UNEQUIP ||
        (mask < HM_MASKS && (f->owned & f->eligible & (1u << mask))));
}
void hm_init(HmSelector *s, uint16_t hold_ms) {
    hm_zero(s, sizeof(*s));
    s->hold_ms = hold_ms ? hold_ms : 200;
    s->deadzone = 14745; /* 45% axial deadzone */
    s->selected = HM_UNEQUIP;
    /* Observe an Up release first: loading with Up held must not open. */
}
static int8_t axis(int16_t value, int8_t previous, int16_t enter) {
    const int16_t leave = (int16_t)(enter * 2 / 3);
    if (value > enter) return 1;
    if (value < -enter) return -1;
    if ((previous > 0 && value > leave) || (previous < 0 && value < -leave)) return previous;
    return 0;
}
static void aim(HmSelector *s, const HmFrame *f) {
    int x = s->axis_x = axis(f->right_x, s->axis_x, s->deadzone);
    int y = s->axis_y = axis(f->right_y, s->axis_y, s->deadzone);
    if (x || y) s->aimed = 1;
    if (s->aimed) s->selected = grid[(1-y)*3+(x+1)];
}
static void drain(HmSelector *s, const HmFrame *f, HmResult *o) {
    o->consume_up = 1;
    s->phase = f->up ? HM_DRAIN : HM_IDLE;
    s->armed = !f->up;
}
void hm_step(HmSelector *s, const HmFrame *f, HmResult *o) {
    hm_zero(o, sizeof(*o));
    o->selected = s->selected;
    o->mask = HM_NO_SELECTION;
    o->session = f->session;
    int backwards = f->now_ms < s->previous_ms;
    s->previous_ms = f->now_ms;
    if (s->phase == HM_DRAIN) {
        drain(s, f, o);
        goto done;
    }
    if (s->phase != HM_IDLE && (!f->allowed || !f->connected ||
            backwards || f->session != s->session)) {
        drain(s, f, o);
        goto done;
    }
    if (s->phase == HM_IDLE) {
        if (!f->up) s->armed = 1;
        if (!f->connected || !f->allowed) {
            s->armed = !f->up;
            goto done;
        }
        if (f->up && !s->prior_up && s->armed) {
            s->phase = HM_PENDING;
            s->started_ms = f->now_ms;
            s->session = f->session;
            s->selected = f->equipped <= HM_UNEQUIP ? f->equipped : HM_NO_SELECTION;
            s->aimed = 0;
            s->axis_x = s->axis_y = 0;
            s->armed = 0;
        } else goto done;
    }
    o->consume_up = 1; /* suppress down/hold/repeat/release from the FIRST press */
    if (s->phase == HM_PENDING) {
        if (f->cancel) {
            o->consume_cancel = 1;
            drain(s, f, o);
            goto done;
        }
        if (f->now_ms - s->started_ms >= s->hold_ms) s->phase = HM_OPEN;
        else if (!f->up) {
            o->replay_up_tap = 1;
            s->phase = HM_IDLE;
            s->armed = 1;
            goto done;
        }
    }
    if (s->phase == HM_OPEN) {
        o->consume_right = 1;
        o->consume_cancel = !!f->cancel;
        if (f->cancel) { drain(s, f, o); goto done; }
        uint8_t previous = s->selected;
        aim(s, f);
        o->changed = previous != s->selected;
        if (!f->up) {
            if (hm_can_equip(f, s->selected)) {
                o->intent = s->selected == HM_UNEQUIP ? HM_CLEAR : HM_EQUIP;
                o->mask = s->selected;
            } else if (s->selected != HM_NO_SELECTION) o->rejected = 1;
            s->phase = HM_IDLE;
            s->armed = 1;
        } else o->visible = 1;
    }
done:
    o->selected = s->selected;
    s->prior_up = !!f->up;
}
void hm_view(const HmFrame *f, const HmResult *r, HmView *v) {
    hm_zero(v, sizeof(*v));
    v->visible = r->visible;
    for (int pos = 0; pos < HM_TILES; ++pos) {
        uint8_t id = grid[pos];
        HmTile *t = &v->tiles[pos];
        t->id = id;
        t->label = hm_labels[id];
        t->actor = id < HM_MASKS ? hm_actors[id] : 0;
        t->selected = r->selected == id;
        t->equipped = f->equipped == id;
        t->x = (int16_t)((pos % 3 - 1) * 84);
        t->y = (int16_t)((1 - pos / 3) * 84);
        t->status = id == HM_UNEQUIP ? HM_EMPTY :
            !(f->owned & (1u << id)) ? HM_LOCKED :
            !(f->eligible & (1u << id)) ? HM_INELIGIBLE :
            t->equipped ? HM_EQUIPPED : HM_AVAILABLE;
    }
}
