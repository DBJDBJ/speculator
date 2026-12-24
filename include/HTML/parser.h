#ifndef HTML_PARSER_H
#define HTML_PARSER_H

#include <stdatomic.h>
#include <dbj_result.h>
#include <dbj_tlsf_pool.h>

#include "HTML/layout.h"
#include "CSS/parser.h"
#include "utils/hashmap.h"

typedef struct ContentNode
{
    char* content;
    int len;
    struct ContentNode* next;
} ContentNode;

typedef struct TagNode{
    int isText;
    int isClosing;
    char* name;
    char* content;
    char* contentStorage;
    int type;
    Layout layout;
    Styles style;
    ContentNode* styleContentNodes;
    ContentNode* classes;
    char* attr_href;
    char* attr_id;
    char* attr_class;
    char* attr_style;
    HashMap* attributes;
    struct TagNode* next;
    struct TagNode* prev;
    struct TagNode* child;
    struct TagNode* parent;
    struct TagNode* lastChild;
    Text* text;
} TagNode;

/* a bare char* return can't be pasted into an identifier, so it is
   given a name first, same reason dbj_tlsf_pool.h names dbj_tlsf_block. */
typedef char *SerializedHtmlPtr;
DBJ_MAKERESULT_DECL(SerializedHtmlPtr, SerializedHtmlPtr);

typedef enum : unsigned short
{
    SERIALIZE_ERR_NONE = 0,
    SERIALIZE_ERR_NULL_TAB,
    SERIALIZE_ERR_ALLOC_FAILED,
} SerializeErrorCode;

void parseTag(TagNode *tag, dbj_tlsf_pool *pool);
void freePage(Tab *tab);
void createDOM(const char *source, Tab *tab, const atomic_bool *cancelled);
SerializedHtmlPtrResult serializeParsedHTML(const Tab *tab);

#endif
