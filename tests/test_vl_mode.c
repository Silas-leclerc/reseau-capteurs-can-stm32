#include "vl_mode_control.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    VLModeControl s={0};
    assert(vl_mode_update(&s,0,255,0)==0);
    assert(vl_mode_update(&s,0,1,1)==1); /* IHM sans deplacer le switch */
    assert(vl_mode_update(&s,0,255,100)==1); /* pas de retour force */
    assert(vl_mode_update(&s,1,255,101)==1);
    assert(vl_mode_update(&s,1,255,131)==1); /* nouvelle position confirmee */
    assert(vl_mode_update(&s,1,0,132)==0);
    assert(vl_mode_update(&s,0,255,140)==0);
    assert(vl_mode_update(&s,1,255,150)==0); /* rebond */
    assert(vl_mode_update(&s,0,255,160)==0);
    assert(vl_mode_update(&s,0,255,190)==0); /* mouvement physique reprend la main */
    assert(vl_mode_update(&s,0,1,191)==1);
    assert(vl_mode_update(&s,0,255,300)==1);
    /* Rebonds ne doivent pas basculer le mode distant. */
    assert(vl_mode_update(&s,1,255,301)==1);
    assert(vl_mode_update(&s,0,255,310)==1);
    assert(vl_mode_update(&s,0,255,350)==1);
    /* Overflow de HAL_GetTick. */
    assert(vl_mode_update(&s,1,255,0xfffffff0u)==1);
    assert(vl_mode_update(&s,1,0,15u)==1);
    puts("VL: commande distante, switch, rebonds et overflow OK");
}
