/* one mode of a monitor (edid.c). hz: pictures a second * 10; khz and the rest: how the line has to be timed, khz 0 when it is only known that the mode exists; first: what the monitor prefers */
typedef struct { int w, h, hz, khz, W, H, hf, hs, vf, vs, hneg, vneg, first; } MonMode;
int edid_modes(const u8 *e, int size, MonMode *o, int max); int edid_native(const u8 *e, int size, int *w, int *h); int edid_fastest(const u8 *e, int size); int edid_pick(const int *s, int n, int w, int h);
