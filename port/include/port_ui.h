/* Native screen drawn straight on the display, before vitaGL: framebuffer,
 * system font, text, progress bar and buttons. Used by the first-start
 * extractor (port_extract_ui.c) and the updater (port_update.c), and by the
 * little updater app (port/updater/main.c), so both can show the same
 * messages. Vita only (the whole platform layer is). */
#ifndef PORT_UI_H_INCLUDED
#define PORT_UI_H_INCLUDED

#include <stdint.h>

#ifdef PORT_VITA

#define PORT_UI_W 960
#define PORT_UI_HEIGHT 544
#define PORT_UI_TITLE_TEXT "Crash Bandicoot: The Wrath of Cortex"

/* colours are 0xAABBGGRR */
#define PORT_UI_TEXT 0xFFF0F0F0u
#define PORT_UI_DIM 0xFFB0A8A0u
#define PORT_UI_ACCENT 0xFF30A8FFu
#define PORT_UI_BG 0xFF2A1B14u
#define PORT_UI_BAR_BG 0xFF4A3A30u

/* allocates the two framebuffers and the font; 0 on success */
int port_ui_open(void);
void port_ui_close(void);

/* a frame: background, title bar and title text */
void port_ui_begin(void);
void port_ui_end(void);

/* text: UTF-8 (Latin-1 range), '\n' starts a new line */
void port_ui_text(int x, int y, uint32_t colour, const char *text);
void port_ui_rect(int x, int y, int w, int h, uint32_t colour);
/* a bar of `total` units with `done` filled */
void port_ui_progress(int x, int y, int w, int h, uint64_t done, uint64_t total);

/* buttons pressed since the previous call (a held button counts once) */
unsigned port_ui_pressed(void);

/* shows `body` until one of `mask` is pressed; returns the button */
unsigned port_ui_message(const char *body, const char *keys, unsigned mask);

#endif /* PORT_VITA */

#endif /* PORT_UI_H_INCLUDED */
