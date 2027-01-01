#ifndef DBJSTR_H
#define DBJSTR_H

#include <stddef.h>
#include <string.h>

/*
DBJSTR(sz) : fixed capacity string, a value type. C23.

    static_assert(sizeof(__FILE__) <= sizeof(str256));
    str256 a = { .data = __FILE__ };
    str256 b = a;                     // copies all 256 bytes

    sizeof(a)                         // capacity: 256, compile time
    strlen((const char *)a.data)      // text length, run time

- Initialise from a literal only, not from a pointer.
- Max text length is sz - 1, the last byte is for '\0'.
- Does not decay: sizeof works on a str256 function parameter too.
- Each DBJSTR(sz) is a new type, even for the same sz. Always typedef it.

static_assert, before each initialisation:

    static_assert(sizeof("literal") <= sizeof(str256));

- Without it, a literal that is too long is truncated, with only a warning.
- <= is right: sizeof a literal already counts the '\0'.
- Use the literal itself. After  auto p = "literal";  sizeof(p) is the
  pointer size, so the assert always passes and checks nothing.
*/
#define DBJSTR(sz) struct { unsigned char data[sz]; }

typedef DBJSTR(256) str256;

/*
copy_to_dbjstr(destination, source) : copy a char * string into a DBJSTR.

    bool some_function(const char * name_)
    {
        str256 nme;
        if (!copy_to_dbjstr(nme, name_)) return false;   // did not fit
        ...
    }

- destination is the DBJSTR itself, not a pointer to it. Any capacity.
- source is a '\0' terminated char *. It must not be null: [static 1].
- Returns false if source is longer than capacity - 1.
  destination is then unchanged.
- No static_assert possible: the length is known at run time only.
*/
#define copy_to_dbjstr(destination_, source_) \
    copy_to_dbjstr_((destination_).data, sizeof((destination_).data), (source_))

[[nodiscard]] static inline bool
copy_to_dbjstr_(void *data, size_t capacity, const char source[restrict static 1])
{
    // GCC warns on this if parameter is as it is in here (!source) return false;
    size_t len = strlen(source);
    if (len >= capacity) return false;
    memmove(data, source, len + 1);   // + 1 for the '\0'
    return true;
}

// pay attention to this essential comfort macro
// when needing C str from DBJSTR
#define DBJ_CSTR(s)   ((const char *)(s).data)

/*
DBJSTR_LIT(name, literal) : declare and initialise in one go, 
sized to fit.

    DBJSTR_LIT(thisfile, __FILE__);
    static const DBJSTR_LIT(hello, "Hello");
    constexpr    DBJSTR_LIT(bye, "Bye");

    puts((const char *)thisfile.data);

    sizeof(hello.data)                // 6: text + '\0', compile time
    sizeof(hello.data) - 1            // 5: text length, compile time

- Literals only. No static_assert needed, the size comes from the literal.
- Works at global scope and inside functions.
- To assign to e.g. str256, copy the text:
  copy_to_dbjstr(a, (const char *)hello.data)
- constexpr and non-ASCII text: use u8"..."
*/
#define DBJSTR_LIT(name_, s_)                                \
    typeof(struct { unsigned char data[sizeof("" s_ "")]; }) \
    name_ = { .data = "" s_ "" }

/*
DBJSTR_CAST_TO(Type_, literal) : cast a literal to an already-named
DBJSTR(sz), for a table of same-kind literals that must share one type.

    typedef DBJSTR(8) BorderStyleName;
    static_assert(sizeof("dashed") <= sizeof(BorderStyleName));

    static const BorderStyleName styles[] = {
        DBJSTR_CAST_TO(BorderStyleName, "solid"),
        DBJSTR_CAST_TO(BorderStyleName, "dashed"),
    };

you might need array of sam DBJSTR types made from different literals, use this

*/
#define DBJSTR_CAST_TO(Type_, s_) ((Type_){.data = "" s_ ""})

#endif /* DBJSTR_H */