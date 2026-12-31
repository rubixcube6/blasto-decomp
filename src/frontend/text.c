/* text.c: the menu's pictures and text: the menu slots, the fonts and the text printer. */
#include <sys/types.h>	/* u_char, u_short */
#include <libgte.h>	/* CVECTOR */
#include <libgpu.h>	/* TIM_IMAGE, getTPage, getClut, LoadImage, LoadClut, DrawSync */
#include <string.h>	/* strcpy, strlen */
#include <stdarg.h>	/* va_list, va_start, va_arg */
#include "frontend.h"	/* the front end's shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

int TextBuffersAreInUse;	/* set: the text is built in the two text buffers */
CVECTOR MenuTextRgbNow;	/* the text colour */
static MenuObject *text_font;	/* the font the text calls draw with */
static int text_scale;	/* 4096: as large as the font's picture */
static int text_unused_word;	/* nothing uses it */
static void *menu_text_buffers[2];
static short text_glyph_slots;	/* how many glyphs a frame may have */
static short text_glyphs_used;
static int text_ot_depth;	/* the slot of the ordering table the text goes to */
short text_proportional = 0;
short text_semi_transparent = 0;
u_short text_blend_mode = 1;
short text_buffer_index = 0;
char *text_unused_hex_digits = "0123456789ABCDEF";	/* nothing reads it */
u_char text_buffers_released = 1;
/* The big menu font: where each character from '!' on lies in its picture (the 96th record is empty). */
MenuObject big_menu_font_glyphs = {
	0, 0, 0, 0, 0, 0, 0, 33, 31, 18, 2, 33, 95, 128, 128, 128,
	{
		{ 18, 0, 12, 31 }, { 30, 0, 23, 31 }, { 84, 0, 27, 31 }, { 53, 0, 31, 31 }, { 111, 0, 28, 31 }, { 139, 0, 24, 31 }, { 163, 0, 14, 31 }, { 177, 0, 12, 31 },
		{ 189, 0, 12, 31 }, { 201, 0, 17, 31 }, { 218, 0, 20, 31 }, { 0, 31, 9, 31 }, { 9, 31, 19, 31 }, { 28, 31, 9, 31 }, { 37, 31, 24, 31 }, { 61, 31, 26, 31 },
		{ 87, 31, 15, 31 }, { 102, 31, 26, 31 }, { 128, 31, 24, 31 }, { 152, 31, 23, 31 }, { 175, 31, 22, 31 }, { 197, 31, 20, 31 }, { 217, 31, 23, 31 }, { 0, 62, 25, 31 },
		{ 25, 62, 25, 31 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
		{ 50, 62, 24, 31 }, { 74, 62, 25, 31 }, { 99, 62, 28, 31 }, { 127, 62, 26, 31 }, { 153, 62, 22, 31 }, { 175, 62, 22, 31 }, { 197, 62, 29, 31 }, { 226, 62, 24, 31 },
		{ 0, 93, 12, 31 }, { 12, 93, 18, 31 }, { 30, 93, 27, 31 }, { 57, 93, 18, 31 }, { 75, 93, 25, 31 }, { 100, 93, 24, 31 }, { 124, 93, 26, 31 }, { 150, 93, 27, 31 },
		{ 177, 93, 29, 31 }, { 206, 93, 26, 31 }, { 0, 124, 31, 31 }, { 31, 124, 25, 31 }, { 56, 124, 26, 31 }, { 82, 124, 27, 31 }, { 109, 124, 31, 31 }, { 140, 124, 27, 31 },
		{ 167, 124, 29, 31 }, { 196, 124, 29, 31 }, { 0, 155, 11, 31 }, { 11, 155, 24, 31 }, { 35, 155, 11, 31 }, { 46, 155, 17, 31 }, { 63, 155, 19, 31 }, { 82, 155, 14, 31 },
		{ 50, 62, 24, 31 }, { 74, 62, 25, 31 }, { 99, 62, 28, 31 }, { 127, 62, 26, 31 }, { 153, 62, 22, 31 }, { 175, 62, 22, 31 }, { 197, 62, 29, 31 }, { 226, 62, 24, 31 },
		{ 0, 93, 12, 31 }, { 12, 93, 18, 31 }, { 30, 93, 27, 31 }, { 57, 93, 18, 31 }, { 75, 93, 25, 31 }, { 100, 93, 24, 31 }, { 124, 93, 26, 31 }, { 150, 93, 27, 31 },
		{ 177, 93, 29, 31 }, { 206, 93, 26, 31 }, { 0, 124, 31, 31 }, { 31, 124, 25, 31 }, { 56, 124, 26, 31 }, { 82, 124, 27, 31 }, { 109, 124, 31, 31 }, { 140, 124, 27, 31 },
		{ 167, 124, 29, 31 }, { 196, 124, 29, 31 }, { 96, 155, 11, 31 }, { 107, 155, 12, 31 }, { 119, 155, 11, 31 }, { 130, 155, 17, 31 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
	}
};

/* The small menu font: where each character from '!' on lies in its picture (the 96th record is empty). */
MenuObject menu_font = {
	0, 0, 0, 0, 0, 0, 0, 12, 12, 6, 1, 33, 95, 255, 160, 64,
	{
		{ 6, 0, 6, 12 }, { 11, 0, 9, 8 }, { 19, 0, 12, 11 }, { 30, 0, 11, 11 }, { 90, 35, 7, 11 }, { 52, 0, 9, 12 }, { 60, 0, 6, 8 }, { 65, 0, 6, 12 },
		{ 70, 0, 6, 12 }, { 75, 0, 7, 9 }, { 81, 0, 9, 12 }, { 89, 0, 5, 12 }, { 93, 0, 8, 7 }, { 100, 0, 4, 12 }, { 103, 0, 10, 11 }, { 112, 0, 11, 12 },
		{ 0, 12, 6, 13 }, { 5, 12, 11, 13 }, { 15, 12, 10, 13 }, { 24, 12, 9, 13 }, { 32, 12, 9, 13 }, { 40, 12, 9, 13 }, { 48, 12, 9, 13 }, { 56, 12, 11, 13 },
		{ 66, 12, 10, 13 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
		{ 75, 12, 10, 13 }, { 84, 12, 11, 13 }, { 94, 12, 11, 13 }, { 104, 12, 11, 13 }, { 0, 24, 8, 13 }, { 7, 24, 9, 13 }, { 16, 24, 11, 13 }, { 26, 24, 10, 13 },
		{ 36, 24, 6, 13 }, { 41, 24, 8, 13 }, { 48, 24, 11, 13 }, { 58, 24, 8, 13 }, { 65, 24, 10, 13 }, { 74, 24, 10, 13 }, { 83, 24, 11, 13 }, { 93, 24, 11, 13 },
		{ 103, 24, 12, 13 }, { 114, 24, 11, 13 }, { 0, 35, 12, 13 }, { 11, 35, 11, 13 }, { 21, 35, 10, 13 }, { 30, 35, 11, 13 }, { 40, 35, 13, 13 }, { 52, 35, 11, 13 },
		{ 62, 35, 12, 13 }, { 73, 35, 12, 13 }, { 85, 35, 4, 11 }, { 40, 0, 13, 12 }, { 98, 35, 4, 11 }, { 103, 35, 5, 11 }, { 109, 35, 6, 11 }, { 0, 47, 6, 8 },
		{ 75, 12, 10, 13 }, { 84, 12, 11, 13 }, { 94, 12, 11, 13 }, { 104, 12, 11, 13 }, { 0, 24, 8, 13 }, { 7, 24, 9, 13 }, { 16, 24, 11, 13 }, { 26, 24, 10, 13 },
		{ 36, 24, 6, 13 }, { 41, 24, 8, 13 }, { 48, 24, 11, 13 }, { 58, 24, 8, 13 }, { 65, 24, 10, 13 }, { 74, 24, 10, 13 }, { 83, 24, 11, 13 }, { 93, 24, 11, 13 },
		{ 103, 24, 12, 13 }, { 114, 24, 11, 13 }, { 0, 35, 12, 13 }, { 11, 35, 11, 13 }, { 21, 35, 10, 13 }, { 30, 35, 11, 13 }, { 40, 35, 13, 13 }, { 52, 35, 11, 13 },
		{ 62, 35, 12, 13 }, { 73, 35, 12, 13 }, { 5, 47, 5, 11 }, { 9, 47, 5, 12 }, { 13, 47, 5, 11 }, { 17, 47, 8, 8 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
	}
};

/* Menu object slots: menu_slot_allocate hands out indices 0-7. */
static MenuObject *menu_slots[8];

/* Reset the menu text state: clear the 8 palette slots and the text
 * settings, and (when `enabled`) allocate the two text buffers of
 * `slots` * 40 bytes (500 slots by default). */
void menu_text_init(int slots, int enabled)
{
	short index;

	if (enabled == 0)
		slots = 500;
	TextBuffersAreInUse = enabled;
	MenuTextRgbNow.r = MenuTextRgbNow.g = MenuTextRgbNow.b = 128;
	for (index = 0; index < 8; index++)
		menu_slots[index] = 0;
	text_font = 0;
	text_proportional = 0;
	text_scale = 4096;
	text_buffer_index = 0;
	text_ot_depth = 0;
	if (TextBuffersAreInUse)
		for (index = 0; index < 2; index++)
			menu_text_buffers[index] = heap_allocate_clear((short)slots * 5 * 8, 0, 1);
	text_glyph_slots = slots;
	text_glyphs_used = 0;
	text_buffers_released = 0;
}

/* Frees the two menu text buffers, when they were allocated. */
void menu_text_buffers_free(void)
{
	int buffer;

	if (TextBuffersAreInUse != 0) {
		for (buffer = 0; buffer < 2; buffer++)
			if (menu_text_buffers[buffer])
				heap_free_if_set(menu_text_buffers[buffer]);
	}
	text_buffers_released = 1;
}

/* Gives a menu picture its texture from the TIM at `data`, reading <name>.TIM when there is none.  A small picture
   becomes a texture shared by name; a larger one goes to the place its TIM names, with a palette line of its own. */
void menu_picture_texture_init(MenuObject *picture, char *name, u_long *data)
{
    char path[104];
    TIM_IMAGE tim;
    TextureNode *texture;
    u_long *tim_data;
    u_char loaded_here = 0;
    int slot;

    if (data == 0) {
        strcpy(path, file_lookup(name, "TIM"));
        tim_data = file_load2(path);
        loaded_here = 1;
    } else {
        tim_data = data;
    }
    tim_stream_set(tim_data);
    tim_stream_next(&tim);
    if (tim.prect->w < 128 && tim.prect->h < 128) {
        texture = tim_to_vram(name, tim_data);
        picture->tpage = getTPage(tim.mode & 3, 0, texture->image.x, texture->image.y);
        picture->clut = getClut(CLUT_X(texture->image.clut), CLUT_Y(texture->image.clut));
        picture->u = (texture->image.x % 64) << (2 - (tim.mode & 3));
        picture->v = (u_char)texture->image.y;
        picture->clut_slot = -1;
        picture->node = texture;
    } else {
        slot = clut_allocate_256_colours();
        tim.crect->x = 768;
        tim.crect->y = slot & 0xFF;
        picture->tpage = getTPage(tim.mode & 3, 0, tim.prect->x, tim.prect->y);
        picture->clut = getClut(tim.crect->x, tim.crect->y);
        picture->u = (tim.prect->x % 64) << (2 - (tim.mode & 3));
        picture->v = (u_char)tim.prect->y;
        picture->clut_slot = slot;
        picture->node = 0;
        LoadClut(tim.caddr, tim.crect->x, tim.crect->y);
        DrawSync(0);
        LoadImage(tim.prect, tim.paddr);
        DrawSync(0);
    }
    if (loaded_here)
        file_load2(0);
}

/* Gives back a menu picture's texture: the shared texture, or its own palette line. */
void menu_picture_texture_release(MenuObject *picture)
{
	if (picture->node) {
		texture_node_release(picture->node);
		picture->node = 0;
	} else {
		clut_slot_release(picture->clut_slot);
	}
}

/* Registers a menu picture in the first free menu slot and returns the slot (0 when all are taken). */
int menu_slot_allocate(MenuObject *picture)
{
	short slot;

	for (slot = 0; slot < 8; slot++) {
		if (menu_slots[slot] == 0) {
			menu_slots[slot] = picture;
			return slot;
		}
	}
	return 0;
}

/* Empties menu slot `slot` (and drops it as the current font); 0 when it was out of range or empty. */
int menu_slot_free(unsigned int slot)
{
	MenuObject *held;

	if ((short)slot < 0 || (short)slot >= 8)
		return 0;
	held = menu_slots[(short)slot];
	if (held == 0)
		return 0;
	menu_slots[(short)slot] = 0;
	if (held == text_font)
		text_font = 0;
	return 1;
}

/* Starts a new frame of menu text: the other text buffer, emptied. */
void text_tick(void)
{
    short current = text_buffer_index;
    text_glyphs_used = 0;
    text_buffer_index = 1 - current;
}

/* Set the menu text colour; (-1, -1, -1) takes the current menu object's colour. */
void menu_rgb_set(int red, int green, int blue)
{
    if (red == -1 && green == red && blue == green) {
        MenuTextRgbNow.r = text_font->red;
        MenuTextRgbNow.g = text_font->green;
        MenuTextRgbNow.b = text_font->blue;
    } else {
        MenuTextRgbNow.r = red;
        MenuTextRgbNow.g = green;
        MenuTextRgbNow.b = blue;
    }
}

/* Sets the menu font slot and the text drawing settings; -1 keeps a setting. Then takes the font's colour. */
void menu_font_select(int slot, int proportional, int scale, int semi_transparent, short blend_mode, int depth)
{
    int value = proportional;

    proportional <<= 16;
    proportional >>= 16;
    if (proportional != -1)
        text_proportional = value;
    if (scale != -1)
        text_scale = scale;
    if ((short)slot != -1) {
        if ((short)slot < 0 || (short)slot >= 8)
            text_font = 0;
        else
            text_font = menu_slots[(short)slot];
    }
    if ((short)semi_transparent != -1)
        text_semi_transparent = semi_transparent;
    if (blend_mode != -1)
        text_blend_mode = blend_mode;
    if (depth != -1)
        text_ot_depth = depth;
    menu_rgb_set(-1, -1, -1);
}

/* The line height of the font in menu slot `slot` at the current text scale; 0 for a slot out of range. */
short font_line_height(short slot)
{
    short height;

    if (slot < 0 || slot >= 8)
        return 0;
    height = menu_slots[slot]->height;
    return (height * text_scale * 16) >> 16;
}

/* Width in pixels of `text` in the current font at the current scale, skipping the % and ~ codes. */
short text_width(u_char *text)
{
    short total = 0;
    short skip;
    int count;
    u_char character;

    if (text_font == 0)
        return 0;
    while ((character = *text++) != 0) {
        skip = 0;
        if (character == '%') {
            while ((u_long)(*text++ - '0') < 10)
                ;
            text--;
            switch (*text) {
            case 'C': case 'D': case 'F': case 'J': case 'S': case 'U': case 'X':
            case 'c': case 'd': case 'f': case 'j': case 's': case 'u': case 'x':
                text++;
                skip = 1;
                break;
            }
        }
        if (character == '~') {
            switch (*text) {
            case 'C': case 'c':
                for (count = 0; count < 4 && *text != 0; count++)
                    text++;
                skip = 1;
                break;
            case 'I': case 'i':
                text++;
                skip = 1;
                break;
            case 'J': case 'j':
                text++;
                if (*text == '-')
                    text++;
                for (count = 0; count < 2 && *text != 0; count++)
                    text++;
                skip = 1;
                break;
            }
        }
        if (!skip) {
            if (text_proportional != 0) {
                if (character == ' ')
                    total += text_font->space_width * text_scale >> 12;
                else
                    total += (text_font->glyph[character - text_font->first_char].width + text_font->base_width) * text_scale >> 12;
            } else
                total += text_font->width * text_scale >> 12;
        }
    }
    return total;
}

/* Draws the character `character` at (x, y). */
void character_draw(int x, int y, int character)
{
    text_draw(x, y, "%c", character & 0xFF);
}

/* Draws formatted text with one value at (x, y). */
void text_draw_value(int x, int y, u_char *format, int value) {
    text_draw(x, y, format, value);
}

/* Set: text_draw draws each glyph and its shadow at once with DrawPrim instead of adding them to the ordering table. */
int text_draw_immediate = 0;

/* Sets whether text_draw draws its glyphs at once (DrawPrim) or through the ordering table. */
void text_draw_immediate_set(int value)
{
    text_draw_immediate = value;
}

/* The next int argument of text_draw's list. */
static inline int next_argument(va_list *cursor)
{
    return va_arg(*cursor, int);
}

/* Draws formatted text as sprites at (x, y), each letter with a shadow: %d, %c, %s and %j with a field width.  %j puts the code ~J
   into the text, after which the letters stand that many lines below and above y in turn. */
void text_draw(int x, int y, u_char *format, ...)
{
    char digits[100];
    char out[100];
    POLY_FT4 glyph_primitive;
    POLY_FT4 shadow_primitive;
    va_list arguments;
    POLY_FT4 *primitive;
    POLY_FT4 *copy_from;
    char *emit;
    char *cursor;
    short length;
    int character;
    u_char red, green, blue, base_u, base_v, negative;
    u_long magnitude;
    int format_character;
    int count, width, value, left, glyph_height, glyph_width;
    int jitter, shade;

    primitive = 0;
    va_start(arguments, format);
    if (text_font == 0)
        return;
    length = 0;
    emit = out;
    jitter = 0;
    while ((format_character = *format) != 0) {
        if (length >= 99)
            break;
        if ((u_char)format_character != '%') {
            *emit++ = *format++;
            length++;
        } else if ((format_character = *++format) == '%') {
            *emit++ = *format++;
            length++;
        } else {
            width = 0;
            while ((u_long)(format_character - '0') < 10) {
                width = format_character - '0' + width * 10;
                format_character = *++format;
            }
            if (width <= 0)
                width = 1;
            cursor = digits + 100;
            if ((u_char)format_character != 0)
                format++;
            switch ((u_char)format_character - 'C') {
            case 'D' - 'C': case 'd' - 'C':
                magnitude = next_argument(&arguments);
                negative = 0;
                if ((int)magnitude < 0) {
                    magnitude = -magnitude;
                    negative = 1;
                }
                count = 0;
                /* the digits from the last one up, at least one */
                while (magnitude | !count) {
                    *--cursor = magnitude % 10 + '0';
                    count++;
                    magnitude /= 10;
                }
                if (negative) {
                    *--cursor = '-';
                    count++;
                }
                break;
            case 'C' - 'C': case 'c' - 'C':
                *--cursor = next_argument(&arguments);
                count = 1;
                break;
            case 'S' - 'C': case 's' - 'C':
                cursor = (char *)next_argument(&arguments);
                count = strlen(cursor);
                break;
            case 'J' - 'C': case 'j' - 'C':
                value = next_argument(&arguments);
                count = 4;
                if (value < 0) {
                    value = -value;
                    count = 5;
                    *--cursor = value % 10 + '0';
                    *--cursor = value / 10 % 10 + '0';
                    *--cursor = '-';
                } else {
                    *--cursor = value % 10 + '0';
                    *--cursor = value / 10 % 10 + '0';
                }
                *--cursor = 'J';
                *--cursor = '~';
                break;
            default:
                count = 0;
            }
            if (count < width) {
                do {
                    *emit++ = ' ';
                    length++;
                    if (length >= 99)
                        break;
                } while (count < --width);
            }
            while (--count != -1) {
                if (length >= 99)
                    break;
                *emit++ = *cursor++;
                length++;
            }
        }
    }
    *emit = 0;
    if (TextBuffersAreInUse) {
        primitive = (POLY_FT4 *)menu_text_buffers[text_buffer_index];
        primitive += text_glyphs_used;
    }
    red = MenuTextRgbNow.r;
    green = MenuTextRgbNow.g;
    blue = MenuTextRgbNow.b;
    shade = (red + green + blue) / 3;
    base_u = text_font->u;
    base_v = text_font->v;
    cursor = out;
    while (*cursor != 0) {
        if (text_glyphs_used >= text_glyph_slots)
            break;
        character = *cursor++;
        switch (character) {
        case '~':
            format_character = *cursor++;
            if ((u_char)format_character == 'j' || (u_char)format_character == 'J') {
                if (*cursor == '-') {
                    jitter = -((cursor[1] - '0') * 10 + cursor[2] - '0');
                    cursor += 3;
                } else {
                    jitter = (cursor[0] - '0') * 10 + cursor[1] - '0';
                    cursor += 2;
                }
                jitter = jitter * text_scale >> 12;
            }
            break;
        case ' ':
            if (text_proportional != 0)
                x += text_font->space_width * text_scale >> 12;
            else
                x += text_font->width * text_scale >> 12;
            break;
        default:
            if (character >= text_font->first_char && character < text_font->first_char + text_font->glyph_count) {
                count = character - text_font->first_char;
                glyph_width = text_font->glyph[count].width * text_scale >> 12;
                glyph_height = text_font->glyph[count].height * text_scale >> 12;
                if (TextBuffersAreInUse == 0) {
                    primitive = &glyph_primitive;
                    if (text_draw_immediate == 0) {
                        primitive = (POLY_FT4 *)NextPrimitive;
                        setPolyFT4(NextPrimitive);
                        NextPrimitive += sizeof(POLY_FT4);
                    }
                }
                setPolyFT4(primitive);
                if (text_semi_transparent)
                    setcode(primitive, 0x2E);
                else
                    setcode(primitive, 0x2C);
                /* the right and bottom edges: the glyph's last texel and pixel, one less than its edge as a byte or a short, plus its size */
                setUV4(primitive, base_u + text_font->glyph[count].u, base_v + text_font->glyph[count].v, (u_char)(base_u + text_font->glyph[count].u - 1) + text_font->glyph[count].width, base_v + text_font->glyph[count].v,
                       base_u + text_font->glyph[count].u, (u_char)(base_v + text_font->glyph[count].v - 1) + text_font->glyph[count].height, (u_char)(base_u + text_font->glyph[count].u - 1) + text_font->glyph[count].width, (u_char)(base_v + text_font->glyph[count].v - 1) + text_font->glyph[count].height);
                setRGB0(primitive, red, green, blue);
                left = x;
                if (text_proportional == 0)
                    left = x + ((text_font->width * text_scale >> 12) - (text_font->glyph[count].width * text_scale >> 12) >> 1);
                setXY4(primitive, left, y + jitter, (short)(left - 1) + glyph_width, y + jitter,
                       left, (short)(y + jitter - 1) + glyph_height, (short)(left - 1) + glyph_width, (short)(y + jitter - 1) + glyph_height);
                primitive->clut = text_font->clut;
                primitive->tpage = (text_font->tpage & ~0x60) | ((text_blend_mode & 3) << 5);
                if (text_draw_immediate == 0)
                    addPrim(FrameOt + (text_ot_depth & 2047), primitive);
                if (text_draw_immediate != 0) {
                    primitive = &shadow_primitive;
                    copy_from = &glyph_primitive;
                    memory_copy(primitive, copy_from, sizeof(POLY_FT4));
                } else {
                    copy_from = primitive;
                    if (TextBuffersAreInUse == 0) {
                        primitive = (POLY_FT4 *)NextPrimitive;
                        setPolyFT4(NextPrimitive);
                        NextPrimitive += sizeof(POLY_FT4);
                    } else
                        primitive++;
                    memory_copy(primitive, copy_from, sizeof(POLY_FT4));
                }
                setXY4(primitive, left - (glyph_width + 7) / 8, y + jitter + (glyph_height + 15) / 16, (short)(left - (glyph_width + 7) / 8 - 1) + glyph_width, y + jitter + (glyph_height + 15) / 16,
                       left - (glyph_width + 7) / 8, (short)(y + jitter + (glyph_height + 15) / 16 - 1) + glyph_height, (short)(left - (glyph_width + 7) / 8 - 1) + glyph_width, (short)(y + jitter + (glyph_height + 15) / 16 - 1) + glyph_height);
                setRGB0(primitive, shade, shade, shade);
                setSemiTrans(primitive, 1);
                primitive->tpage = (text_font->tpage & ~0x60) | 2 << 5;
                if (text_draw_immediate != 0) {
                    DrawPrim(primitive);
                    DrawPrim(&glyph_primitive);
                } else
                    addPrim(FrameOt + ((text_ot_depth + 1) & 2047), primitive);
                if (text_draw_immediate == 0)
                    text_glyphs_used += 2;
                jitter = -jitter;
                if (TextBuffersAreInUse)
                    primitive++;
                if (text_proportional != 0)
                    x += (text_font->glyph[count].width + text_font->base_width) * text_scale >> 12;
                else
                    x += text_font->width * text_scale >> 12;
            }
        }
    }
}

/* Draw `text` centred on x; its letters stand `sway` lines above and below y in turn. */
void text_draw_centred(int x, int y, void *text, int sway)
{
    char unused[8]; /* nothing uses it */
    short width = text_width(text);
    text_draw(x - width / 2, y, "%j%s", sway, text);
}
