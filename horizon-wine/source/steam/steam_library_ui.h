#ifndef AUTORUN_STEAM_LIBRARY_UI_H
#define AUTORUN_STEAM_LIBRARY_UI_H
struct ui;
struct steam_provider;
struct steam_launcher_adapter;
struct steam_game;
/* One game's page, as the shell's library opens it (steam_ui_game). */
int steam_library_ui_game(struct ui *,struct steam_provider *,const char *root,const struct steam_game *,
                          const struct steam_launcher_adapter *);
#endif
