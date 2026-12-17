#include "steam_library_ui.h"
#include "../launcher_ui.h"
#include "steam_content.h"
#include "steam_provider.h"
#include "steam_storage.h"
#include "steam_artwork.h"
#include "steam_ui.h"
#include "steam_prerequisites_ui.h"
#include <stdio.h>
#include <string.h>
static void artwork_draw(struct ui *,struct steam_artwork *,uint32_t,SDL_Rect,int,int);
static void bytes(char out[40], uint64_t n) {
  snprintf(out, 40, "%.2f %s",
           n >= UINT64_C(1073741824) ? (double)n / 1073741824
                                     : (double)n / 1048576,
           n >= UINT64_C(1073741824) ? "GiB" : "MiB");
}
static int register_game(struct ui *ui, const char *root,
                         const struct steam_game *g,
                         const struct steam_launcher_adapter *a) {
  char exe[512], base[512];
  int n;
  if (!a->register_executable) {
    ui_message(ui, "Steam", "Launcher adapter unavailable.");
    return 0;
  }
  if (!steam_install_executable(root, g->app_id, exe)) {
    ui_message(
        ui, "Choose executable",
        "Select the main .exe inside this game's installed Steam folder.");
    if (!a->choose_executable ||
        !a->choose_executable(a->context, exe, sizeof(exe)))
      return 0;
  }
  if (!steam_storage_directory(root, g->app_id, base))
    return 0;
  n = (int)strlen(base);
  if (n + 1 >= (int)sizeof(base))
    return 0;
  base[n++] = '/';
  base[n] = 0;
  if (n < 0 || (size_t)n >= sizeof(base) || strncmp(exe, base, (size_t)n) ||
      !steam_content_path(exe + n)) {
    ui_message(ui, "Steam",
               "Choose an executable inside the installed game folder.");
    return 0;
  }
  if (!a->register_executable(a->context, exe, g->name)) {
    ui_message(ui, "Steam",
               "Could not add executable to CorkDeck. Downloaded files were "
               "preserved.");
    return 0;
  }
  if(!steam_install_select_executable(root,g->app_id,exe))ui_toast(ui,"Added to CorkDeck; could not save Steam executable selection.",4000);
  ui_message(ui, "Added to CorkDeck",
             "Use Play and the existing per-game settings in CorkDeck's "
             "library. Compatibility is Unknown until tested. Steam or a "
             "third-party launcher may be required.");
  return 1;
}
/* The page of one Steam game, laid out as the shell's own game page (shell.inc,
 * sh_page): its picture across the top, chips and the name over it, cards of
 * what is known at the right, and a band of buttons under it. The buttons are
 * moved between with left and right; X, Y and + still do their own. */
#define PAGE_GREEN   (SDL_Color){ 92, 194, 74, 255 }
#define PAGE_GREEN_D (SDL_Color){ 47, 143, 47, 255 }
#define PAGE_AMBER   (SDL_Color){ 224, 166, 60, 255 }
#define PAGE_MARGIN  48
enum page_action { PAGE_MAIN, PAGE_DEPENDENCIES, PAGE_DELETE, PAGE_RETRY, PAGE_ACTIONS };
/* Where the last frame drew the buttons, for a tap. */
static SDL_Rect page_hits[PAGE_ACTIONS];
static const char *tr(struct ui *ui, const char *text) {
  return ui->translate && text ? ui->translate(text) : text;
}
static int page_chip(struct ui *ui, int x, int y, const char *text, SDL_Color color) {
  int w = ui_text_width(ui, ui->small, tr(ui, text)) + 24, h = TTF_FontHeight(ui->small) + 8;
  ui_rounded(ui, x, y, w, h, h / 2, UI_HOVER);
  ui_text(ui, ui->small, x + 12, y + 4, text, color);
  return w + 8;
}
/* A button of the band: the green one that does what the page is for, or a
 * plain one. Returns its width; *rect gets where a tap finds it. */
static int page_button(struct ui *ui, int x, int y, const char *label, int main, int focused, SDL_Rect *rect) {
  TTF_Font *font = main ? ui->normal : ui->small;
  int w = ui_text_width(ui, font, tr(ui, label)) + (main ? 68 : 44), h = main ? 58 : 48;
  if (main) {
    ui_rounded(ui, x, y, w, h, 9, PAGE_GREEN_D);
    ui_rounded(ui, x, y, w, h - 4, 9, focused ? (SDL_Color){132, 226, 110, 255} : PAGE_GREEN);
    ui_text(ui, font, x + 34, y + (h - 4 - TTF_FontHeight(font)) / 2, label, (SDL_Color){6, 32, 10, 255});
  } else {
    /* The frame is the cards' alone: a button in focus lights up instead. */
    ui_rounded(ui, x, y, w, h, 9, focused ? ui->value : UI_HOVER);
    ui_text(ui, font, x + 22, y + (h - TTF_FontHeight(font)) / 2, label, focused ? UI_CANVAS : ui->text);
  }
  *rect = (SDL_Rect){x, y, w, h};
  return w;
}
/* A card of labels and values at the right, as the shell's side cards. */
static int page_card(struct ui *ui, int x, int y, int w, const char *title, const char *labels[],
                     const char *values[], const SDL_Color colors[], int count) {
  int line = TTF_FontHeight(ui->small) + 6, h = 22 + line * (count + 1), i;
  ui_rounded(ui, x, y, w, h, 10, (SDL_Color){24, 33, 44, 235});
  ui_text(ui, ui->small, x + 16, y + 11, title, ui->dim);
  for (i = 0; i < count; i++) {
    int vw = ui_text_width(ui, ui->small, tr(ui, values[i]));
    ui_text_fit(ui, ui->small, x + 16, y + 11 + line * (i + 1), w - 44 - vw, labels[i], ui->text, 0);
    ui_text_right(ui, ui->small, x + w - 16, y + 11 + line * (i + 1), values[i], colors[i]);
  }
  return h + 12;
}
static int game_details(struct ui *ui, struct steam_provider *p,
                         const char *root, const struct steam_game *g,
                         const struct steam_launcher_adapter *adapter,struct steam_artwork *art) {
  char text[768], size[40], language[32], heading[200];
  int prerequisite_queued = 0, focus = 0, i;
  struct steam_app_view app;
  struct steam_remove_view removal;
  Uint32 opened = SDL_GetTicks();
  steam_provider_inspect(p, g->app_id);
  ui_start_screen(ui);
  while (ui_begin_frame(ui)) {
    struct ui_input input;
    enum page_action actions[PAGE_ACTIONS];
    int count = 0, ready;
    steam_provider_app_status(p, &app);
    steam_provider_remove_status(p, &removal);
    steam_artwork_request(art,g->app_id);steam_artwork_tick(art,ui->renderer);
    ready = app.app_id == g->app_id && app.state == 2;
    /* The band: what the page is for first, then what else can be done here. */
    actions[count++] = PAGE_MAIN;
    if (g->installed == 1) actions[count++] = PAGE_DEPENDENCIES;
    if (g->installed) actions[count++] = PAGE_DELETE;
    else actions[count++] = PAGE_RETRY;
    if (focus >= count) focus = count - 1;
    while (ui_poll(ui, &input)) {
      enum page_action action = PAGE_ACTIONS;
      if (input.button == UI_B || (input.touch == UI_TOUCH_TAP && input.y < 64))
        goto done;
      if (input.button == UI_LEFT && focus > 0) { focus--; ui_sound(ui, LAUNCHER_SOUND_MOVE); }
      if (input.button == UI_RIGHT && focus + 1 < count) { focus++; ui_sound(ui, LAUNCHER_SOUND_MOVE); }
      if (input.button == UI_A) action = actions[focus];
      if (input.button == UI_X && g->installed == 1) action = PAGE_DEPENDENCIES;
      if (input.button == UI_Y && g->installed) action = PAGE_DELETE;
      if (input.button == UI_PLUS) action = PAGE_RETRY;
      if (input.touch == UI_TOUCH_TAP) {
        SDL_Point point = {input.x, input.y};
        for (i = 0; i < count; i++)
          if (SDL_PointInRect(&point, &page_hits[i])) { focus = i; action = actions[i]; }
      }
      if (action == PAGE_DEPENDENCIES) {
        struct steam_download_view download;
        steam_provider_download_status(p,&download);
        if(steam_download_active(download.state)||removal.busy){
          ui_message(ui,"Game dependencies","Finish the active download or removal first.");
        }else{
          prerequisite_queued=steam_prerequisites_ui(ui,root,g->app_id,
            ready?app.installscript:NULL,adapter);
          if(prerequisite_queued)goto done;
        }
        ui_start_screen(ui);break;
      }
      if (action == PAGE_RETRY) {
        steam_provider_refresh_library(p);
        steam_provider_inspect(p, g->app_id);
        ui_toast(ui, "Asking Steam about the game again", 2000);
        break;
      }
      if (action == PAGE_MAIN && !removal.busy) {
        if (g->installed == 2) {
          ui_toast(ui, "Removal is incomplete. Choose Delete game to finish.",
                   4000);
          break;
        }
        if (g->installed) {
          register_game(ui, root, g, adapter);
          goto done;
        }
        if (!ready) {
          ui_toast(ui, "Wait for Steam metadata, or press + to retry.", 3000);
          break;
        }
        if (!app.windows) {
          ui_message(ui, "Steam",
                     "Steam does not list a supported Windows installation.");
          goto done;
        }
        const char *override = NULL;
        if(app.language_missing){
          /* As Steam does: a game that has no files in the chosen language
           * is installed in English when it has them. Only a game with
           * neither is asked about. Installing none of its language files
           * leaves it unable to start (Call of Duty 4 looks for
           * zone\<language> and finds no language at all). */
          if(app.english_available){
            strcpy(language,"english");
            ui_toast(ui,"This game has no files in the chosen language. Installing it in English.",4000);
          }else if(!steam_ui_install_language_picker(ui,app.available_languages,language)){
            ui_start_screen(ui);break;
          }
          override=language;
        }
        if (steam_provider_install_language(p, g->app_id, override)) {
          ui_toast(ui, app.english_fallback && !override
                           ? "This game has no files in the chosen language. Installing it in English."
                           : "Installation started. Open Downloads to view progress.",
                   4000);
          goto done;
        }
        ui_toast(ui,
                 "Another operation is active or the Steam account is offline.",
                 4000);
      }
      if (action == PAGE_DELETE && g->installed && !removal.busy) {
        snprintf(
            text, sizeof(text),
            tr(ui, "Delete %s and all files in its Steam installation folder? Saves "
            "or modifications inside that folder will also be deleted. Other "
            "games and the shared Wine runtime are preserved."),
            g->name);
        if (ui_confirm(ui, "Uninstall Steam game", text, "Delete game")) {
          if (!steam_provider_uninstall(p, g->app_id))
            ui_message(ui, "Steam",
                       "Cannot start uninstall. Finish the current download "
                       "and check the SD card.");
          else {
            ui_toast(ui, "Removing Steam installation...", 4000);
            goto done;
          }
        }
        ui_start_screen(ui);
      }
    }

    /* The picture across the top, darkened toward the page as the shell's. */
    ui_background(ui);
    artwork_draw(ui, art, g->app_id, (SDL_Rect){0, 64, 878, 470}, 0, 175);
    ui_gradient(ui, 0, 64, 878, 470, (SDL_Color){14, 20, 27, 50}, UI_CANVAS, 0);
    ui_header(ui, "Library", g->name);
    ui_enter_begin(ui, opened);

    {
      const char *state = g->installed == 2 ? "Removal pending" : g->installed ? "Installed" : "Not installed";
      int x = PAGE_MARGIN, y = 250;
      x += page_chip(ui, x, y, "Steam", ui->dim);
      x += page_chip(ui, x, y, g->shared ? "Steam Families" : "Owned library", ui->dim);
      page_chip(ui, x, y, state, g->installed == 1 ? PAGE_GREEN : g->installed ? PAGE_AMBER : ui->dim);
      ui_text_fit(ui, ui->large, PAGE_MARGIN, y + 44, 780, g->name, ui->value, 0);
      y += 44 + TTF_FontHeight(ui->large) + 16;
      ui_text_wrapped(ui, ui->small, PAGE_MARGIN, y, 780, 2,
                      g->installed ? "Add to the library makes it a program of CorkDeck: Play and the per-game settings are there."
                                   : "Exact installation size and free SD space are checked before downloading.",
                      ui->text, 0);
      y += 2 * (TTF_FontHeight(ui->small) + 4) + 8;
      /* What went wrong, where it is seen first. */
      if (removal.error && removal.app_id == g->app_id) {
        snprintf(text, sizeof(text), tr(ui, "Uninstall error %u. Retry Delete game; check SD permissions "
                 "and filesystem."), removal.error);
        ui_text_fit(ui, ui->small, PAGE_MARGIN, y, 780, text, ui->danger, 0);
        y += TTF_FontHeight(ui->small) + 6;
      }
      if (app.state == 3 && app.app_id == g->app_id) {
        snprintf(text, sizeof(text), tr(ui, "Steam metadata error %u"), app.error);
        ui_text_fit(ui, ui->small, PAGE_MARGIN, y, 780, text, ui->danger, 0);
      }
    }

    /* What is known of the installation, at the right. */
    {
      const char *labels[3], *values[3];
      SDL_Color colors[3];
      char language_text[96];
      int cx = 880, cy = 104, cw = 336;
      labels[0] = "Size";
      bytes(size, app.size);
      if (!ready) {
        values[0] = app.app_id == g->app_id && app.state == 3 ? "Unavailable" : "Reading Steam metadata...";
        colors[0] = app.app_id == g->app_id && app.state == 3 ? ui->danger : ui->dim;
      } else if (app.language_missing) {
        values[0] = "Choose language first";
        colors[0] = PAGE_AMBER;
      } else if (!app.size) {
        values[0] = "Size unavailable";
        colors[0] = ui->dim;
      } else {
        snprintf(heading, sizeof(heading), "%s %s", size, tr(ui, "(estimate)"));
        values[0] = heading;
        colors[0] = ui->text;
      }
      labels[1] = "Language";
      steam_provider_language(p, language);
      /* English stands in by itself for a language the game has no files in. */
      if (ready && app.english_fallback) {
        snprintf(language_text, sizeof(language_text), tr(ui, "English (no files in %s)"), language);
        colors[1] = PAGE_AMBER;
      } else if (ready && app.language_missing) {
        snprintf(language_text, sizeof(language_text), tr(ui, "%s (choose alternative)"), language);
        colors[1] = PAGE_AMBER;
      } else {
        snprintf(language_text, sizeof(language_text), "%s", language);
        colors[1] = ui->text;
      }
      values[1] = language_text;
      labels[2] = "Library";
      values[2] = g->shared ? "Steam Families" : "Owned library";
      colors[2] = ui->dim;
      cy += page_card(ui, cx, cy, cw, "INSTALLATION", labels, values, colors, 3);

      labels[0] = "Windows version";
      values[0] = !ready ? "unknown yet" : app.windows ? "listed" : "not listed";
      colors[0] = !ready ? ui->dim : app.windows ? PAGE_GREEN : ui->danger;
      labels[1] = "Compatibility";
      values[1] = "Unknown";
      colors[1] = ui->dim;
      page_card(ui, cx, cy, cw, "CHECKS", labels, values, colors, 2);
    }

    /* The band of buttons. */
    ui_fill(ui, 0, 534, ui->width, 128, UI_RAIL);
    {
      int x = PAGE_MARGIN, y = 560;
      for (i = 0; i < count; i++) {
        const char *label = actions[i] == PAGE_MAIN ? (g->installed ? "Add to the library" : "Install")
                          : actions[i] == PAGE_DEPENDENCIES ? "Dependencies"
                          : actions[i] == PAGE_DELETE ? "Delete game" : "Retry metadata";
        x += page_button(ui, x, i ? y + 5 : y, label, actions[i] == PAGE_MAIN, focus == i, &page_hits[i]) + 14;
      }
    }
    ui_enter_end(ui, opened);
    if (g->installed) {
      const struct ui_hint h[] = {{UI_X, "Dependencies"}, {UI_Y, "Delete game"}, {UI_B, "Back"}, {UI_A, "Choose"}};
      ui_footer(ui, h + (g->installed == 1 ? 0 : 1), g->installed == 1 ? 4 : 3);
    } else {
      const struct ui_hint h[] = {{UI_PLUS, "Retry metadata"}, {UI_B, "Back"}, {UI_A, "Choose"}};
      ui_footer(ui, h, 3);
    }
    ui_draw_toast(ui);
    ui_present(ui);
    ui_wait(ui);
  }
done:
  ui_start_screen(ui);
  return prerequisite_queued;
}
static void artwork_draw(struct ui *ui, struct steam_artwork *art, uint32_t app,
                         SDL_Rect rect, int radius, int bright) {
  int w = 0, h = 0;
  SDL_Texture *texture = steam_artwork_texture(art, app, &w, &h);
  if (texture) {
    SDL_Rect source = {0, 0, w, h};
    /* Fill the card without stretching. Captions always remain outside art. */
    if ((int64_t)w * rect.h > (int64_t)h * rect.w) {
      source.w = h * rect.w / rect.h;
      source.x = (w - source.w) / 2;
    } else {
      source.h = w * rect.h / rect.w;
      source.y = (h - source.h) / 2;
    }
    ui_rounded_texture(ui, texture, &source, rect, radius,
                       (SDL_Color){bright, bright, bright, 255});
  } else
    ui_rounded(ui, rect.x, rect.y, rect.w, rect.h, radius, ui->card);
}
int steam_library_ui_game(struct ui *ui, struct steam_provider *p, const char *root, const struct steam_game *g,
                          const struct steam_launcher_adapter *a) {
  struct steam_artwork *art = steam_artwork_create(root);
  int result = game_details(ui, p, root, g, a, art);
  steam_artwork_destroy(art);
  return result;
}
