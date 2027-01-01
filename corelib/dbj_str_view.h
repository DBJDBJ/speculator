#pragma once
/*
    dbjstrview.h    (c) dbj@dbj.org

    dbj_str_view : a borrowed string, pointer + length. Owns nothing.
    C23.

    Adapted from Chris Wellons' `Str`:
        https://nullprogram.com/blog/2025/01/19/    (public domain)

    dbjstr.h      str256, ...      owned, fixed size, no stored length
    this header   dbj_str_view     borrowed, any size, length stored

        static const dbj_str_view hello = DBJ_SS_INIT("Hello");

        if (dbj_str_view_equals(name, hello))
            printf("%.*s\n", DBJ_VIEW(name));

    Rules:

    - Not necessarily '\0' terminated. Never use plain %s, strlen, strcpy.
    - The text must outlive the view.
    - len is in bytes and must not be negative. If it is, the functions
      here read nothing.
    - If len > 0, data must point to at least len readable bytes.
    - All-bits-zero is a valid empty view: dbj_str_view v = {0};
*/
#include <dbj_required_compile_time.h>

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct
{
    const char *data;
    ptrdiff_t   len;
} dbj_str_view;

/*
String literal -> dbj_str_view, length at compile time.

    static const dbj_str_view hello = DBJ_SS_INIT("Hello");   // initialiser
    static const dbj_str_view all[] = { DBJ_SS_INIT("a"), DBJ_SS_INIT("b") };

    dbj_str_view_equals(name, DBJ_SS("Hello"));               // expression

- Literals only. A pointer or an array is a compile error.
- At global scope use DBJ_SS_INIT. DBJ_SS there is a GNU extension.
*/
#define DBJ_SS_INIT(s_) { .data = "" s_ "", .len = sizeof("" s_ "") - 1 }
#define DBJ_SS(s_) ((dbj_str_view)DBJ_SS_INIT(s_))

/*
DBJ_VIEW(view) : the two arguments for printf %.*s

    printf("%.*s", DBJ_VIEW(n->name));

- Prints at most INT_MAX bytes, and stops at the first '\0' in the text.
- v_ is evaluated more than once: no side effects in the argument.
*/
#define DBJ_VIEW(v_) \
    dbj_str_view_precision_((v_).len), ((v_).data ? (v_).data : "")

/* printf ignores a negative precision and reads on, so clamp both ends. */
static inline int dbj_str_view_precision_(ptrdiff_t len)
{
    if (len < 0) return 0;
    if (len > INT_MAX) return INT_MAX;
    return (int)len;
}

/* Byte equality. Empty views never reach memcmp, which forbids null
   pointers even for a zero count. */
[[nodiscard]] static inline bool
dbj_str_view_equals(dbj_str_view left, dbj_str_view right)
{
    if (left.len != right.len) return false;
    return left.len <= 0 || !memcmp(left.data, right.data, (size_t)left.len);
}

/*
FNV-style multiplicative hash. For hash tables with trusted keys.

- Take the bits from the top, they are the well mixed ones.
- seed varies the result, 0 means the default seed. It is not protection
  against an attacker who controls the keys: use SipHash for that.
- The cast makes the result independent of the signedness of char.
*/
[[nodiscard]] static inline uint64_t
dbj_str_view_hash(dbj_str_view text, uint64_t seed)
{
    uint64_t hash = seed ? seed : 0x100;
    for (ptrdiff_t i = 0; i < text.len; i++)
    {
        hash ^= (unsigned char)text.data[i];
        hash *= 1111111111111111111u;
    }
    return hash;
}