#include "browser/app_t.h"

app_t *app_instance(void)
{
    static app_t instance;
    return &instance;
}
