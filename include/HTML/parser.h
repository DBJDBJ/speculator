#ifndef HTML_PARSER_H
#define HTML_PARSER_H

#include <stdatomic.h>
#include <dbj_result.h>

typedef struct Tab Tab;

/* a bare char* return can't be pasted into an identifier, so it is
   given a name first. */
typedef char *SerializedHtmlPtr;
DBJ_MAKERESULT_DECL(SerializedHtmlPtr, SerializedHtmlPtr);

typedef enum : unsigned short
{
    SERIALIZE_ERR_NONE = 0,
    SERIALIZE_ERR_NULL_TAB,
    SERIALIZE_ERR_ALLOC_FAILED,
} SerializeErrorCode;

void freePage(Tab *tab);
void createDOM(const char *source, Tab *tab, const atomic_bool *cancelled);
SerializedHtmlPtrResult serializeParsedHTML(const Tab *tab);

#endif
