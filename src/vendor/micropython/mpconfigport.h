/* What of MicroPython sildenOS uses. The directories py, extmod and lib are as they were published; genhdr was made by its own scripts with this file (tools/micropython.sh). */
#ifdef __TINYC__
#include "port.h"
#define __MINGW32__ 1                                                    /* 1LL, not Microsoft's 1i64 */
#undef NAN
#define NAN (0.0 / 0.0)
#define nan(x) NAN
#define nearbyint jm_rint
#endif
#include <stdint.h>
#define MICROPY_CONFIG_ROM_LEVEL            (MICROPY_CONFIG_ROM_LEVEL_EXTRA_FEATURES)
#define MICROPY_ENABLE_COMPILER             (1)
#define MICROPY_ENABLE_GC                   (1)
#define MICROPY_ENABLE_EXTERNAL_IMPORT      (1)
#define MICROPY_READER_POSIX                (0)
#define MICROPY_READER_VFS                  (0)
#define MICROPY_VFS                         (0)
#define MICROPY_NLR_SETJMP                  (1)
#define MICROPY_GCREGS_SETJMP               (1)
#define MICROPY_OPT_COMPUTED_GOTO           (0)
#define MICROPY_EMIT_X64                    (0)
#define MICROPY_PERSISTENT_CODE_LOAD        (0)
#define MICROPY_ALLOC_PATH_MAX              (512)
#define MICROPY_LONGINT_IMPL                (MICROPY_LONGINT_IMPL_MPZ)
#define MICROPY_FLOAT_IMPL                  (MICROPY_FLOAT_IMPL_DOUBLE)
#define MICROPY_ENABLE_SOURCE_LINE          (1)
#define MICROPY_ENABLE_SCHEDULER            (0)
#define MICROPY_KBD_EXCEPTION               (0)
#define MICROPY_ENABLE_FINALISER            (0)
#define MICROPY_HELPER_REPL                 (1)
#define MICROPY_REPL_EMACS_KEYS             (0)
#define MICROPY_ERROR_REPORTING             (MICROPY_ERROR_REPORTING_DETAILED)
#define MICROPY_WARNINGS                    (0)
#define MICROPY_ENABLE_VM_ABORT             (0)
#define MICROPY_USE_INTERNAL_ERRNO          (1)
#define MICROPY_USE_INTERNAL_PRINTF         (0)
#define MICROPY_PY_ALL_SPECIAL_METHODS      (1)
#define MICROPY_PY_REVERSE_SPECIAL_METHODS  (1)
#define MICROPY_PY_ALL_INPLACE_SPECIAL_METHODS (1)
#define MICROPY_PY_BUILTINS_HELP            (0)
#define MICROPY_PY_BUILTINS_INPUT           (0)
#define MICROPY_PY_BUILTINS_EXECFILE        (0)
#define MICROPY_PY_BUILTINS_COMPILE         (1)
#define MICROPY_PY_BUILTINS_NOTIMPLEMENTED  (1)
#define MICROPY_PY_BUILTINS_NEXT2           (1)
#define MICROPY_PY_BUILTINS_RANGE_BINOP     (1)
#define MICROPY_PY_BUILTINS_FROZENSET       (1)
#define MICROPY_PY_BUILTINS_SLICE_INDICES   (1)
#define MICROPY_PY_FUNCTION_ATTRS           (1)
#define MICROPY_PY_DESCRIPTORS              (1)
#define MICROPY_PY_DELATTR_SETATTR          (1)
#define MICROPY_PY_COLLECTIONS_NAMEDTUPLE__ASDICT (1)
#define MICROPY_PY_MATH_SPECIAL_FUNCTIONS   (0)
#define MICROPY_PY_MATH_FACTORIAL           (1)
#define MICROPY_PY_MATH_ISCLOSE             (1)
#define MICROPY_PY_CMATH                    (1)
#define MICROPY_PY_THREAD                   (0)
#define MICROPY_PY_SYS_STDFILES             (1)
#define MICROPY_PY_SYS_EXIT                 (1)
#define MICROPY_PY_SYS_EXC_INFO             (0)
#define MICROPY_PY_SYS_PLATFORM             "sildenos"
#define MICROPY_PY_SYS_PATH_ARGV_DEFAULTS   (1)
#define MICROPY_PY_ERRNO                    (1)
#define MICROPY_PY_TIME                     (0)
#define MICROPY_PY_OS                       (0)
#define MICROPY_PY_SELECT                   (0)
#define MICROPY_PY_ASYNCIO                  (0)
#define MICROPY_PY_UCTYPES                  (0)
#define MICROPY_PY_DEFLATE                  (0)
#define MICROPY_PY_FRAMEBUF                 (0)
#define MICROPY_PY_MACHINE                  (0)
#define MICROPY_PY_PLATFORM                 (0)
#define MICROPY_PY_CRYPTOLIB                (0)
#define MICROPY_PY_MARSHAL                  (0)
#define MICROPY_PY_HASHLIB                  (1)
#define MICROPY_PY_HASHLIB_MD5              (0)
#define MICROPY_PY_HASHLIB_SHA1             (0)
#define MICROPY_PY_HASHLIB_SHA256           (1)
#define MICROPY_PY_JSON                     (1)
#define MICROPY_PY_JSON_SEPARATORS          (1)
#define MICROPY_PY_RE                       (1)
#define MICROPY_PY_RE_SUB                   (1)
#define MICROPY_PY_RE_MATCH_GROUPS          (1)
#define MICROPY_PY_RE_MATCH_SPAN_START_END  (1)
#define MICROPY_PY_HEAPQ                    (1)
#define MICROPY_PY_BINASCII                 (1)
#define MICROPY_PY_BINASCII_CRC32           (0)
#define MICROPY_PY_RANDOM                   (1)
#define MICROPY_PY_RANDOM_EXTRA_FUNCS       (1)
unsigned long long ticks_us(void); void py_poll(void);
#define MICROPY_VM_HOOK_LOOP                { static unsigned turns; if (!(++turns & 1023)) py_poll(); }
#define MICROPY_VM_HOOK_RETURN              { static unsigned calls; if (!(++calls & 1023)) py_poll(); }
#define MICROPY_PY_RANDOM_SEED_INIT_FUNC    ((unsigned)ticks_us())
#define MICROPY_HW_BOARD_NAME               "sildenOS"
#define MICROPY_HW_MCU_NAME                 "x86-64"
#define MICROPY_MPHALPORT_H                 "mphalport.h"
typedef long long mp_int_t;
typedef unsigned long long mp_uint_t;
typedef long mp_off_t;
#define INT_FMT                     "%lld"
#define UINT_FMT                    "%llu"
#define HEX_FMT                     "%llx"
#define MP_SSIZE_MAX                        (0x7fffffffffffffffLL)
#define MP_STATE_PORT MP_STATE_VM
#ifndef __TINYC__
#include <alloca.h>
#endif
