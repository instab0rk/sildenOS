enum { FP_W = 70, FP_H = 57, FP_NONE = -128 };
typedef struct { int same, over, edge, bits, rank, dx, dy, turn; } FpHit;        /* how alike in grey (up to 1000), on how much of the picture (percent), how much better than everywhere else */
int fp_prepare(const unsigned char *raw, const unsigned char *flat, signed char *o); void fp_probe(const signed char *g), fp_compare(const signed char *t, FpHit *h);
