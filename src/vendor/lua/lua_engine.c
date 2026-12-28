/* Lua (see LICENSE) as one file for our small C library. The sources next to this one are as they were published; the libraries io and os are ours (lang/lib.lua). */
#include "port.h"
#include <locale.h>
#include <signal.h>
unsigned long long ticks_us(void); int lang_snprintf(char *b, size_t n, const char *f, ...);
#define LUA_CORE
#define LUA_LIB
#define luai_makeseed() ((unsigned)ticks_us())
#define snprintf lang_snprintf
#define freopen(name, mode, f) (fseek(f, 0, SEEK_SET), f)
#include "lprefix.h"
#include "luaconf.h"
#undef lua_number2strx                                              /* our printf has no %a */
#undef LUA_IDSIZE
#define LUA_IDSIZE 300
#undef LUAI_FUNC
#undef LUAI_DDEC
#undef LUAI_DDEF
#define LUAI_FUNC static
#define LUAI_DDEC(def)
#define LUAI_DDEF static
#include "lzio.c"
#include "lctype.c"
#include "lopcodes.c"
#include "lmem.c"
#include "lundump.c"
#include "ldump.c"
#include "lstate.c"
#include "lgc.c"
#include "llex.c"
#include "lcode.c"
#include "lparser.c"
#include "ldebug.c"
#include "lfunc.c"
#include "lobject.c"
#include "ltm.c"
#include "lstring.c"
#include "ltable.c"
#include "ldo.c"
#include "lvm.c"
#include "lapi.c"
#include "lauxlib.c"
#include "lbaselib.c"
#include "lcorolib.c"
#include "ldblib.c"
#include "lmathlib.c"
#include "loadlib.c"
#include "lstrlib.c"
#include "ltablib.c"
#include "lutf8lib.c"
