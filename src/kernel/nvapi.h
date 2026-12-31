/* What sildenOS gives to NVIDIA's driver (Api) and what it gets from it (Drv). glue.c is compiled by gcc, src/kernel/nv.c by TinyCC, whose functions take their arguments as on Windows: hence MS.
 * Both have to be of the same version */
#ifdef __TINYC__
#define MS
#else
#define MS __attribute__((ms_abi))
#endif
enum { API_VERSION = 1 };
typedef struct { int version; MS void *(*mem)(unsigned long long n); MS void (*unmem)(void *p); MS void *(*pages)(unsigned long long n); MS void (*unpages)(void *p, unsigned long long n); MS unsigned long long (*ns)(void); MS void (*delay)(unsigned long long us);
    MS void (*say)(const char *line); MS void (*random)(void *p, int n); MS unsigned (*date)(void); MS int (*thread)(void); MS int (*cores)(void); } Api;
typedef struct { int version; MS int (*start)(void); MS void (*stop)(void); MS int (*lacking)(void); MS unsigned long long (*memory)(void); } Drv;      /* start: 0 = right, otherwise which step was refused */
