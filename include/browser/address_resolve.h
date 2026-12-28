#ifndef BROWSER_ADDRESS_RESOLVE_H
#define BROWSER_ADDRESS_RESOLVE_H

/* Stage 0 of the pipeline (the_pipeline.md), ahead of Stage 1's own "takes a URL":
   turns the address bar's typed text into a URL to navigate to. See
   architecture/feasible/application/search_from_address_bar/search_from_address_bar.md. */

/* text: the address bar's content as typed, never nullptr. Returns a heap-allocated URL
   to navigate to, or nullptr on allocation failure. Caller takes ownership (DBJ_FREE),
   same convention as resolveURL()/fetchUrlSync(). */
char *resolveAddressBarInput(const char *text);

#endif
