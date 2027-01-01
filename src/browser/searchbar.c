#include "browser/searchbar.h"
#include <dbj_log.h>

#include <pthread.h>

search_bar_t *search_bar_instance(void)
{
#if DBJ_DEBUG_BUILD
    /* First caller sets the rule; every later call is checked against it.
       Safe in practice because, today, the only caller before any
       background thread exists is main() itself setting up the first
       frame -- if that stops being true, this is exactly the kind of
       thing meant to catch it. */
    static pthread_t mainThread;
    static bool mainThreadSet = false;
    if (!mainThreadSet)
    {
        mainThread = pthread_self();
        mainThreadSet = true;
    }
    else if (!pthread_equal(pthread_self(), mainThread))
        DBJ_FATAL_LOG("%s: wrong thread", __func__);
#endif

    static search_bar_t instance = {
        .defaultText = "Search the web",
        .selectedSuggestion = -1,
    };
    return &instance;
}
