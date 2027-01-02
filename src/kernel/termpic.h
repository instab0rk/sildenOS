/* pictures in a terminal (termpic.c): the codes of their cells */
#define PIC0 0xE800
#define PIC1 0xF7FF
#define IS_PIC(c) ((c) >= PIC0 && (c) <= PIC1)
int pic_mark(u32 c), pic_code(u64 who, u32 id), pic_high(int code, int v), pic_cell(u32 *d, int w, int code, int row, int col); void termpic_tick(void); int pic_icon(int n, int cols); void pic_icon_is(int n, int cols, u8 *d, size_t len);
int pic_says(u64 who, char *s, size_t n, u8 *(*read)(const char *path, size_t most, size_t *n), char *o, int cap);
