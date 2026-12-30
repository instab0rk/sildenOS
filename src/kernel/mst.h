/* a monitor behind a dock or hub in DisplayPort's mode for several: src/kernel/mst.c. rad: the ports on the way there; full, free: how much its line carries (PBN, 54/64 MB a second each) */
typedef struct { u8 lct, rad[8], port, kind, ed[256]; int size, full, free; } MstPort;
int mst_find(MstPort *o, int max); int mst_payload(MstPort *p, int id, int start, int slots); int mst_allocate(MstPort *p, int id, int pbn); int mst_act(void); int mst_changed(const MstPort *p, int n); void mst_end(void); const char *mst_error(void);
