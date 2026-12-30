/* Floor curve, inverse MDCT and overlap in single precision. The spectrum enters as
 * integer residue; from the floor on, the same words hold floats. */
#ifndef SYNTHESIS_H
#define SYNTHESIS_H
#include "os_types.h"

/* Posts of floor 1 in order, x<<8|y with y below 256. */
typedef struct { ogg_uint32_t count, v[65]; } floor_posts;

/* Draws the curve and multiplies the n residues of d by it, leaving floats.
 * Past the last post each value is multiplied by tail. */
extern void synthesis_floor(const floor_posts *posts,ogg_int32_t *d,int n,int tail);
/* The same change of type for floor 0, which stays in integers. */
extern void synthesis_to_float(ogg_int32_t *d,int n);
#endif
