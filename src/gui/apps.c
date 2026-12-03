/* src/gui/apps.c - the list of desktop apps (Days 37-39). The order here
 * is the order on the desktop and in the start menu. */
#include "apps.h"
#include "desktop.h"
#include "string.h"
#include "wm.h"

const struct app app_list[] = {
    { "clock",    "Clock",          "Analog and digital time",   ICON_CLOCK,    clock_open, 0 },
    { "about",    "About",          "This computer, Paul OS",    ICON_ABOUT,    about_open, 0 },
};
const int app_count = sizeof app_list / sizeof app_list[0];

const struct app *app_find(const char *id)
{
    for (int i = 0; i < app_count; i++)
        if (strcmp(app_list[i].id, id) == 0)
            return &app_list[i];
    return NULL;
}

void app_launch(const struct app *a)
{
    if (!a) {
        wm_toast("That app is not installed yet");
        return;
    }
    struct window *w = a->multi ? NULL : wm_find(a->id);
    if (w)
        wm_focus(w);                  /* already open: bring it forward */
    else
        a->launch();
}
