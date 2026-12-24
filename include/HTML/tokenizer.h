#ifndef HTML_TOKENIZER_H
#define HTML_TOKENIZER_H

#include <dbj_result.h>

typedef struct ItemNode
{
    int isText;
    int isClosing;
    char *content;
    struct ItemNode *next;
} ItemNode;

/* a bare struct pointer can't be pasted into an identifier, so it is
   given a name first, same reason dbj_tlsf_pool.h names dbj_tlsf_block. */
typedef ItemNode *ItemNodePtr;
DBJ_MAKERESULT_DECL(ItemNodePtr, ItemNodePtr);

typedef enum : unsigned short
{
    TOKENIZER_ERR_NONE = 0,
    TOKENIZER_ERR_ALLOC_FAILED,
} TokenizerErrorCode;

ItemNodePtrResult tokenizeHTML(const char *source);
void freeTokens(ItemNode *tokens);

#endif
