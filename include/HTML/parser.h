#ifndef HTML_PARSER_H
#define HTML_PARSER_H

#include <stdatomic.h>
#include <dbj_result.h>

#include "HTML/layout.h"
#include "HTML/html_element.h"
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
    /* An <img>'s actual decoded size in pixels, read by
       collectImageSize() when speculator.ini's render_images is true
       -- 0 (DBJ_CALLOC's zero-init, same as every other TagNode field)
       when that is off, the element has no "src", or the fetch/decode
       failed; style.c's "img" case falls back to the generic
       replaced-element placeholder size in that case. */
    int imagePixelWidth;
    int imagePixelHeight;
    /* The real decoded content behind imagePixelWidth/imagePixelHeight
       (an <img>'s fetched "src", or an inline <svg>'s own markup
       rasterized by SDL_image), when speculator.ini's render_images is
       true -- nullptr otherwise, or on any failure along the way.
       imageSurface is owned by this TagNode until renderLayout()
       (src/renderer/layout.c) lazily turns it into imageTexture on
       first paint and frees it, the same lazy surface-to-texture
       conversion src/HTML/inline_layout.c already does per word. */
    SDL_Surface* imageSurface;
    SDL_Texture* imageTexture;
    /* Roadmap step 2 of architecture/feasible/html_element/html_element.md: built
       once per TagNode, in buildDOM (src/HTML/parser.c), from the
       `name` string above -- both present, side by side, until a
       later step migrates a dispatch site to switch on element.enum_
       and drops its own tag->name comparison. A text node (isText) or
       a tag htmlElementFromName() doesn't recognize leaves this at
       its DBJ_CALLOC zero-init, HTML_ELEMENT_UNKNOWN. */
    HtmlElement element;
} TagNode;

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

void parseTag(TagNode *tag);
void freePage(Tab *tab);
void createDOM(const char *source, Tab *tab, const atomic_bool *cancelled);
SerializedHtmlPtrResult serializeParsedHTML(const Tab *tab);

#endif
