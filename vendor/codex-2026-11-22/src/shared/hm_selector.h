/* Hyrule Masquerade - original platform-independent selector. */
#ifndef HM_SELECTOR_H
#define HM_SELECTOR_H
#include <stdint.h>

enum { HM_MASKS = 8, HM_TILES = 9, HM_UNEQUIP = 8, HM_NO_SELECTION = 255 };
typedef enum { HM_IDLE, HM_PENDING, HM_OPEN, HM_DRAIN } HmPhase;
typedef enum { HM_NONE, HM_EQUIP, HM_CLEAR } HmIntent;
typedef enum { HM_LOCKED, HM_INELIGIBLE, HM_AVAILABLE, HM_EQUIPPED, HM_EMPTY } HmTileStatus;
typedef struct {
    uint64_t now_ms, session;
    uint8_t up, cancel, connected, allowed;
    int16_t right_x, right_y; /* positive y points UP; normalized -32767..32767 */
    uint8_t owned, eligible, equipped; /* bit masks; equipped is mask id or HM_UNEQUIP */
} HmFrame;
typedef struct {
    HmPhase phase;
    uint64_t started_ms, previous_ms, session;
    uint16_t hold_ms;
    int16_t deadzone;
    int8_t axis_x, axis_y;
    uint8_t selected, prior_up, armed, aimed;
} HmSelector;
typedef struct {
    uint8_t visible, consume_up, consume_cancel, consume_right, replay_up_tap;
    uint8_t selected, changed, rejected;
    HmIntent intent;
    uint8_t mask;
    uint64_t session;
} HmResult;
typedef struct {
    uint8_t id, selected, equipped;
    HmTileStatus status;
    int16_t x, y;
    const char *label, *actor;
} HmTile;
typedef struct { uint8_t visible; HmTile tiles[HM_TILES]; } HmView;

void hm_init(HmSelector *s, uint16_t hold_ms);
void hm_step(HmSelector *s, const HmFrame *f, HmResult *out);
void hm_view(const HmFrame *f, const HmResult *r, HmView *v);
int hm_can_equip(const HmFrame *f, uint8_t mask);
extern const char *const hm_labels[HM_TILES];
extern const char *const hm_actors[HM_MASKS];
#endif
