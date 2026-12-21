#include "vl_mode_control.h"
uint8_t vl_mode_update(VLModeControl *s, uint8_t physical,
                       uint8_t command, uint32_t now)
{
    if (!s->initialized) {
        s->initialized=1; s->candidate=s->stable=s->selected=physical;
        s->since=now;
    }
    if (command<=1) s->selected=command;
    if (physical!=s->candidate) {
        s->candidate=physical; s->since=now;
    }
    if (s->candidate!=s->stable && (uint32_t)(now-s->since)>=30u) {
        s->stable=s->candidate; s->selected=s->stable;
    }
    return s->selected;
}
