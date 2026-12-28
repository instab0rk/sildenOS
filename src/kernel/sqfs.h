/* sqfs.c: reads a squashfs image (read only), for programs from Linux */
#ifndef SQFS_H
#define SQFS_H
typedef struct { u64 ref, start, size; u32 no, mode, mtime, frag, fragoff, list, dirat, diroff; int type; } SqNode;      /* type: 1 folder, 2 file, 3 link, 4 to 7 devices and such; mode as Linux has it. list: where its list of blocks begins */
extern int (*sq_raw)(u64 at, void *b, u64 n);                                /* reads the image itself: 1 when all came */
int sq_mount(void); void sq_drop(void); int sq_root(SqNode *n), sq_find(const SqNode *dir, const char *name, int len, SqNode *o); i64 sq_read(const SqNode *n, u64 at, void *b, u64 len); int sq_link(const SqNode *n, char *o, int cap);
int sq_list(const SqNode *dir, u32 *at, char *name, int *type, u32 *no);     /* at begins with 0. 1: one more name; 0: that was all */
#endif
