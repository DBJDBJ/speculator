#ifndef DBJ_RESULT_H
#define DBJ_RESULT_H

/*
 * dbj_result.h — tagged-union result types, C23
 *
 * ---------------------------------------------------------------------
 * Design notes
 * ---------------------------------------------------------------------
 *
 * 1. The result type name is decoupled from the C type it wraps, so
 *    pointer / qualified / array element types work:
 *
 *        DBJ_MAKERESULT_DECL(Int,     int)
 *        DBJ_MAKERESULT_DECL(PtrInt,  int *)
 *        DBJ_MAKERESULT_DECL(ConstStr, const char *)
 *
 *    (If the type were pasted into the struct name, `int *` would not
 *     compile: `int *##Result` is a syntax error.)
 *
 * 2. The ERR branch is shared by every instantiation. It is a single
 *    named struct, so the layout is identical everywhere and the error
 *    code space is common across result types.
 *
 * 3. `location` is a `const char *`, not a fixed buffer. It is almost
 *    always `__func__` or a string literal — both static, both already
 *    zero-copy. Copying them into 512 bytes per error is waste and a
 *    truncation hazard. If you need an owned location, point it at a
 *    static string or pass a literal.
 *
 * 4. `message` is a fixed buffer because runtime-formatted messages are
 *    the common case. Truncation is *detected* and reported via
 *    DBJ_ERR_TRUNCATED.
 *
 * 5. Construction is atomic: the RT macro builds a temporary and
 *    assigns once, so no observer ever sees tag=ERR with a half-filled
 *    payload.
 *
 * 6. The tag/payload pairing is a convention, not enforced by the
 *    language. Use the DBJ_RESULT_IS_OK / _IS_ERR predicates and
 *    the accessors below; do not hand-write `r.tag = ...`.
 *
 * ---------------------------------------------------------------------
 * Usage
 * ---------------------------------------------------------------------
 *
 *   DBJ_MAKERESULT_DECL(Int, int)
 *   DBJ_MAKERESULT_DECL(PtrInt, int *)
 *
 *   IntResult r = DBJ_RESULT_OK(Int, 42);
 *   if (DBJ_RESULT_IS_OK(r)) use(r.ok.my_value);
 *
 *   IntResult e = DBJ_RESULT_ERR(Int, 7, __func__, "literal message");
 *
 *   IntResult e2;
 *   DBJ_RESULT_ERR_RT(Int, e2, 9, __func__, runtime_msg);
 *   if (DBJ_RESULT_IS_ERR(e2) && e2.err.code == DBJ_ERR_TRUNCATED) ...
 */

#include <stddef.h>   /* size_t */
#include <stdio.h>    /* snprintf */

/* ================================================================== */
/* Tags and error codes                                                */
/* ================================================================== */

typedef enum : unsigned short
{
    DBJ_RESULT_OK  = 0,
    DBJ_RESULT_ERR = 1,
    DBJ_RESULT_WARN = 2,
    DBJ_RESULT_FATAL = 3
} DBJResultTag;

/*
 * Reserved values in the shared error code space.
 * User codes start at DBJ_ERR_USER.
 */
enum : unsigned short
{
    DBJ_ERR_NONE      = 0,
    DBJ_ERR_TRUNCATED = 1,   /* message was truncated by snprintf */
    DBJ_ERR_USER      = 100, /* user-defined codes >= this */
};

/* ================================================================== */
/* Generic ERR payload                                                 */
/* ================================================================== */

#define DBJ_RESULT_MESSAGE_SIZE 512

typedef struct DBJResultErr
{
    unsigned short code;
    const char    *location;                      /* static: __func__, literal */
    char           message[DBJ_RESULT_MESSAGE_SIZE];
} DBJResultErr;

/* ================================================================== */
/* Result type generator                                               */
/* ================================================================== */

/*
 * DBJ_MAKERESULT_DECL(Name_, T_)
 *
 *   Name_  identifier for the result type: emits `Name_Result`.
 *          Must be a valid C identifier; must not collide with another
 *          instantiation.
 *   T_     the wrapped C type, verbatim. May contain spaces, `*`, `const`.
 */
#define DBJ_MAKERESULT_DECL(Name_, T_)                                   \
    typedef struct Name_##Result Name_##Result;                          \
                                                                         \
    struct Name_##Result                                                 \
    {                                                                    \
        DBJResultTag tag;                                                \
        union                                                            \
        {                                                                \
            struct                                                       \
            {                                                            \
                T_ my_value;                                             \
            } ok;                                                        \
            DBJResultErr err;                                            \
        };                                                               \
    }

/* ================================================================== */
/* Constructors                                                        */
/* ================================================================== */

/*
 * DBJ_RESULT_OK(Name_, v_)
 *
 * Compound-literal expression. v_ is assigned to the wrapped type;
 * the usual initializer constraints apply (no narrowing warnings
 * beyond what the compiler already gives you for `T_ x = v_`).
 */
#define DBJ_RESULT_OK(Name_, v_)                                         \
    ((Name_##Result){                                                    \
        .tag = DBJ_RESULT_OK,                                            \
        .ok  = { .my_value = (v_) },                                     \
    })

/*
 * DBJ_RESULT_ERR(Name_, c_, loc_, msg_)
 *
 * Compile-time form. `msg_` must be a string literal or a brace-init
 * list (a char[] member cannot be initialized from a char *).
 * `loc_` is a pointer; literals and __func__ are the expected inputs.
 * For runtime strings use DBJ_RESULT_ERR_RT.
 */
#define DBJ_RESULT_ERR(Name_, c_, loc_, msg_)                            \
    ((Name_##Result){                                                    \
        .tag = DBJ_RESULT_ERR,                                           \
        .err = {                                                         \
            .code     = (c_),                                            \
            .location = (loc_),                                          \
            .message  = (msg_),                                          \
        },                                                               \
    })

/*
 * DBJ_RESULT_FATAL(Name_, c_, loc_, msg_)
 *
 * Same shape as DBJ_RESULT_ERR, tagged FATAL instead of ERR: for
 * conditions a caller must not paper over and keep going from, such as
 * an allocation failure. Shares the err payload -- there is nothing a
 * FATAL result needs that an ERR one doesn't already carry. Pair the
 * check with DBJ_FATAL_LOG (utils/dbj_browser_log.h), which exits in
 * debug builds; a release build still needs the caller to exit() right
 * after logging.
 */
#define DBJ_RESULT_FATAL(Name_, c_, loc_, msg_)                         \
    ((Name_##Result){                                                    \
        .tag = DBJ_RESULT_FATAL,                                        \
        .err = {                                                         \
            .code     = (c_),                                            \
            .location = (loc_),                                          \
            .message  = (msg_),                                          \
        },                                                               \
    })

/*
 * DBJ_RESULT_WARN(Name_, c_, loc_, msg_)
 *
 * Same shape again, tagged WARN instead of ERR: for a condition worth
 * surfacing (pair the check with DBJ_WARN_LOG) that is milder than an
 * outright ERR -- still no payload, same err fields, just a different
 * tag for the caller to switch on. Distinct from FATAL (the process
 * cannot continue at all).
 */
#define DBJ_RESULT_WARN(Name_, c_, loc_, msg_)                          \
    ((Name_##Result){                                                    \
        .tag = DBJ_RESULT_WARN,                                         \
        .err = {                                                         \
            .code     = (c_),                                            \
            .location = (loc_),                                          \
            .message  = (msg_),                                          \
        },                                                               \
    })

/*
 * DBJ_RESULT_ERR_RT(Name_, r_, c_, loc_, msg_)
 *
 * Runtime form. `r_` must be an lvalue of type `Name_##Result`.
 * `loc_` and `msg_` may be any `const char *` (NULL tolerated).
 *
 * Built into a temporary and assigned once, so `r_` never holds a
 * tag=ERR result with a partially written payload.
 *
 * Truncation of `message` is detected and reported by overwriting
 * `code` with DBJ_ERR_TRUNCATED (unless the caller already used that
 * code, in which case nothing is lost).
 */
#define DBJ_RESULT_ERR_RT(Name_, r_, c_, loc_, msg_)                     \
    do {                                                                 \
        Name_##Result _dbj_tmp = { .tag = DBJ_RESULT_ERR };              \
        _dbj_tmp.err.code     = (c_);                                    \
        _dbj_tmp.err.location = (loc_);                                  \
        int _dbj_n = snprintf(_dbj_tmp.err.message,                      \
                              sizeof _dbj_tmp.err.message,               \
                              "%s", (msg_) ? (msg_) : "");               \
        if (_dbj_n < 0 ||                                                \
            (size_t)_dbj_n >= sizeof _dbj_tmp.err.message)               \
            _dbj_tmp.err.code = DBJ_ERR_TRUNCATED;                       \
        (r_) = _dbj_tmp;                                                 \
    } while (0)

/* ================================================================== */
/* Predicates and accessors                                            */
/* ================================================================== */

#define DBJ_RESULT_IS_OK(r_)    ((r_).tag == DBJ_RESULT_OK)
#define DBJ_RESULT_IS_ERR(r_)   ((r_).tag == DBJ_RESULT_ERR)
#define DBJ_RESULT_IS_WARN(r_)  ((r_).tag == DBJ_RESULT_WARN)
#define DBJ_RESULT_IS_FATAL(r_) ((r_).tag == DBJ_RESULT_FATAL)

/*
 * Accessors return a pointer to the active payload, or nullptr if the
 * tag does not match. Use these when you want a single check.
 *
 *   int *v = DBJ_RESULT_OK_GET(Int, &r);
 *   if (v) use(*v);
 */
#define DBJ_RESULT_OK_GET(Name_, r_)                                     \
    ((r_) && (r_)->tag == DBJ_RESULT_OK ? &(r_)->ok.my_value : nullptr)

#define DBJ_RESULT_ERR_GET(r_)                                           \
    ((r_) && (r_)->tag == DBJ_RESULT_ERR ? &(r_)->err : nullptr)

#endif /* DBJ_RESULT_H */