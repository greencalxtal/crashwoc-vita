/* Native screen drawn straight on the display, before vitaGL: framebuffer,
 * system font, text, progress bar and button prompts. Used by the first-start
 * extractor (port_extract_ui.c), the updater (port_update.c) and the little
 * updater app (port/updater/main.c), so all three look the same. Vita only
 * (the whole platform layer is).
 *
 * Layout, 960 x 544, one column of 832 px at 64 px margins:
 *   title bar       top, small, dim: the game name
 *   heading         one line, tone-coloured (normal, warning, error, ok)
 *   body            wrapped paragraphs, plain text
 *   progress        label line and a bar (port_ui_progress)
 *   note            dim, under the progress bar
 *   footer          the buttons the player can press, with the Vita's own
 *                   shapes for X, O, square and triangle
 */
#ifndef PORT_UI_H_INCLUDED
#define PORT_UI_H_INCLUDED

#include <stdint.h>

#ifdef PORT_VITA

#define PORT_UI_W 960
#define PORT_UI_HEIGHT 544
#define PORT_UI_MARGIN 64
#define PORT_UI_COLUMN (PORT_UI_W - 2 * PORT_UI_MARGIN)

#define PORT_UI_TITLE_TEXT "Crash Bandicoot: The Wrath of Cortex"

/* sizes of the system font; each has its own line height */
enum { PORT_UI_SMALL, PORT_UI_BODY, PORT_UI_HEAD, PORT_UI_FONTS };

/* the tone of a heading */
enum { PORT_UI_NORMAL, PORT_UI_WARN, PORT_UI_ERROR, PORT_UI_OK };

/* a button prompt for the footer; button 0 is a plain text note */
struct port_ui_key { unsigned button; const char *label; };
#define PORT_UI_KEY(b, l) {(b), (l)}
/* a list of prompts as two arguments: a pointer and a count */
#define PORT_UI_KEYS(...) \
    (struct port_ui_key[]){__VA_ARGS__}, sizeof((struct port_ui_key[]){__VA_ARGS__}) / sizeof(struct port_ui_key)

/* colours are 0xAABBGGRR */
#define PORT_UI_BG 0xFF0F1114u     /* warm near-black */
#define PORT_UI_TEXT 0xFFEAEFF2u   /* 16:1 on the background */
#define PORT_UI_DIM 0xFF949DA5u    /* 6.7:1 */
#define PORT_UI_RULE 0xFF2A2E34u   /* hairlines only */
#define PORT_UI_TRACK 0xFF26282Cu  /* empty part of a bar */
#define PORT_UI_ACCENT 0xFF288CFFu /* the orange of the game: fills, the bar */
#define PORT_UI_WARN_COL 0xFF3CBEF5u
#define PORT_UI_ERROR_COL 0xFF555FEBu
#define PORT_UI_OK_COL 0xFF78C878u

/* the Vita's own button colours */
#define PORT_UI_CROSS_COL 0xFFFF965Au
#define PORT_UI_CIRCLE_COL 0xFF4646EBu
#define PORT_UI_TRIANGLE_COL 0xFF50C878u
#define PORT_UI_SQUARE_COL 0xFFE66EBEu

/* allocates the two framebuffers and the fonts; 0 on success */
int port_ui_open(void);
void port_ui_close(void);

/* a frame: background, the game's title bar */
void port_ui_begin(void);
void port_ui_end(void);

/* the parts of a frame, drawn between begin and end */
void port_ui_heading(int tone, const char *text);
/* wrapped text from under the heading; '\n' starts a new paragraph */
void port_ui_body(const char *text);
/* dim text under the progress bar */
void port_ui_note(const char *text);
/* a bar filled to done/total; `left` and `right` are optional labels above it */
void port_ui_progress(uint64_t done, uint64_t total, const char *left, const char *right);
/* the prompts along the bottom; n may be 0 */
void port_ui_footer(const struct port_ui_key *keys, int n);

/* buttons pressed since the previous call (a held button counts once) */
unsigned port_ui_pressed(void);

/* a whole screen: shows it until one of the prompts is pressed, returns that
 * button. Use PORT_UI_KEYS for the prompts. */
unsigned port_ui_message(int tone, const char *heading, const char *body, const struct port_ui_key *keys, int n);

#endif /* PORT_VITA */

#endif /* PORT_UI_H_INCLUDED */
