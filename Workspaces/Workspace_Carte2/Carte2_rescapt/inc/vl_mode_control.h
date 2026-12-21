#ifndef VL_MODE_CONTROL_H
#define VL_MODE_CONTROL_H
#include <stdint.h>
typedef struct {
    uint32_t since;
    uint8_t initialized, candidate, stable, selected;
} VLModeControl;
/* Modes du protocole: 0 luminosite, 1 distance; 255 sans commande.
 * Le switch doit rester stable 30 ms. Une position immobile ne remplace
 * jamais une commande distante. Un mouvement confirme reprend la main. */
uint8_t vl_mode_update(VLModeControl *state, uint8_t physical,
                       uint8_t command, uint32_t now);
#endif
