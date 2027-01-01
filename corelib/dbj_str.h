#pragma once

/** 
 * This is DEPRECATED, and crud operations bellow are for C strings only 
*/

// pay attention to this essential macro
#define DBJ_CSTR(s)   ((const char *)(s).data)

/*
Length: it isn't stored, so you need strlen((char *)x.data) at runtime.

DBJ String Type Definition
```c
#define dbjstr( sz ) struct { size_t size_; unsigned char data[sz]; }
typedef dbjstr(256) str256;

// for literals it is easy and fast -- but size_ is on you: a raw
// compound literal does not go through name##_create, so nothing sets
// it for you.
static_assert(sizeof(__FILE__) <= sizeof(((str256*)0)->data));
str256 me_literal = { .size_ = 256, .data = __FILE__ };

#define str256_literal(s_) ((str256){ .size_ = 256, .data = "" s_ "" })

str256 b = str256_literal("Hello");
b = me_literal;   // struct assignment copies the whole array

```

Generic CRUD Template

This implementation adheres to the principle of generating standard operations through macros,
ensuring type safety via `static` array constraints and maintaining a functional (non-OOP) data flow.

*/
#include <stddef.h>
#include <string.h>

#define DEFINE_DBJSTR_TYPE(name, sz)                                             \
    typedef struct                                                               \
    {                                                                            \
        size_t        size_;                                                    \
        unsigned char data[sz];                                                  \
    } name;                                                                      \
                                                                                 \
    /* Create: Factory method with static constraint. size_ is set here,         \
       once, to sz -- every instance of this type carries its own               \
       capacity rather than making every caller know the type name to           \
       find it out. A raw compound literal bypassing this factory (see          \
       str256_literal above) must set size_ itself or leave it                  \
       indeterminate. */                                                        \
    [[deprecated]] static inline name name##_create(const unsigned char src[static sz]) \
    {                                                                            \
        name s = {.size_ = sz};                                                 \
        memcpy(s.data, src, sz);                                                 \
        return s;                                                                \
    }                                                                            \
                                                                                 \
    /* Read: Direct access, data returned by value */                            \
    [[deprecated]] static inline void name##_read(const name *s, unsigned char dest[static sz]) \
    {                                                                            \
        memcpy(dest, s->data, sz);                                               \
    }                                                                            \
                                                                                 \
    /* Update: Functional modification, returning new data */                    \
    [[deprecated]] static inline name name##_update(name s, const unsigned char src[static sz]) \
    {                                                                            \
        memcpy(s.data, src, sz);                                                 \
        return s;                                                                \
    }                                                                            \
                                                                                 \
    /* Delete: Clear the data (Reset to default) */                              \
    [[deprecated]] static inline name name##_delete(name s)                      \
    {                                                                            \
        memset(s.data, 0, sz);                                                   \
        return s;                                                                \
    }

/*
// Usage Example
DEFINE_DBJSTR_TYPE(str256, 256)

int main(void) {
unsigned char init_data[256] = "Initial Data";
str256 my_str = str256_create(init_data);

// Update operation
unsigned char new_data[256] = "Updated Data";
my_str = str256_update(my_str, new_data);

// Delete operation
my_str = str256_delete(my_str);

return 0;
}

*/