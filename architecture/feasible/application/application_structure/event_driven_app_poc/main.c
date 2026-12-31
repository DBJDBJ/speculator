// SDL2 event driven application, Linux, C23, GCC 15
// gcc -std=c23 -Wall -Wextra -O2 main.c app.c -o app $(pkg-config --cflags --libs sdl2)

#include "app.h"

int main(void)
{
    return app_run();
}