/* A picture that sildenOS sends to a monitor itself: src/kernel/dcn.c. off: where it begins in the memory for them; pitch: points from one row to the next; want: the mode that somebody chose (w 0: the
 * monitor's own); ed, size: what the monitor says about itself */
enum { DCN_PICS = 3 }; typedef struct { int w, h, hz, pitch, size; u64 off; MonMode want; u8 ed[256]; } DcnPic;
extern void (*dcn_ask)(DcnPic *p, int k); int dcn_many(void);      /* dcn_ask: what this monitor is to show, into p->want */
int dcn_modes(const u8 *e, int size, MonMode *o, int max, int many);
