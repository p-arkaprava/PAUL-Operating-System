/* src/gui/apps.c - the list of desktop apps (Days 37-39). The order here
 * is the order on the desktop and in the start menu. */
#include "apps.h"
#include "desktop.h"
#include "string.h"
#include "wm.h"

static void notepad_new(void) { notepad_open(NULL); }

const struct app app_list[] = {
    { "terminal", "Terminal",       "The Paul OS shell",         ICON_TERMINAL, terminal_open, 0 },
    { "files",    "Files",          "Browse the RAM disk",       ICON_FOLDER,   files_open,    1 },
    { "notepad",  "Notepad",        "Write and save text",       ICON_NOTEPAD,  notepad_new,   1 },
    { "sysmon",   "System Monitor", "CPU, memory, interrupts",   ICON_MONITOR,  sysmon_open,   0 },
    { "paint",    "Paint",          "Draw with the mouse",       ICON_PAINT,    paint_open,    0 },
    { "calc",     "Calculator",     "Sums, with brackets",       ICON_CALC,     calculator_open, 0 },
    { "snake",    "Snake",          "The classic game",          ICON_SNAKE,    snake_open,    0 },
    { "clock",    "Clock",          "Analog and digital time",   ICON_CLOCK,    clock_open, 0 },
    { "settings", "Settings",       "Wallpaper, colours, theme", ICON_SETTINGS, settings_open, 0 },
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
