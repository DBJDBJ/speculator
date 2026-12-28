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
/* Takes over source, allocated with DBJ_MALLOC: the tab keeps it as long as its DOM, whose
   text and attributes point into it. */
void createDOM(char *source, Tab *tab, const atomic_bool *cancelled);
/* Lays out the page again if the window has another size than it was laid out for, and
   first styles it again if that changes the condition of an @media block. */
void fitPage(Tab *tab);
/* Styles and lays out tab's whole page again from scratch -- what fitPage() does when an
   @media condition changes, also needed when an @font-face file arrives. */
void restylePage(Tab *tab);
SerializedHtmlPtrResult serializeParsedHTML(const Tab *tab);

#endif
