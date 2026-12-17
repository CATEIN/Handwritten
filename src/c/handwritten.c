/*

   Handwritten watch

   Writes the time out in words, in handwriting invented on the watch. Every
   hour brings a new hand, and no word is ever written the same way twice.

 */

#include <pebble.h>

#include "hand.h"

//==============================================================================
// DEFINES
//==============================================================================

#define MAX_WORDS 3

#define INVERTED_PKEY 0

#define FRAME_MS 33
#define FRAMES_PER_WORD 24

//==============================================================================
// PROPERTIES
//==============================================================================

static const char *const NUMBERS[] = {
  "o'clock", "one", "two", "three", "four", "five", "six", "seven", "eight",
  "nine", "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen",
  "sixteen", "seventeen", "eighteen", "nineteen",
};
static const char *const TENS[] = { "twenty", "thirty", "forty", "fifty" };

typedef struct {
  const char *text;  // NULL when the line is empty
  uint32_t seed;     // redraws the word exactly as it was first written
  bool pending;      // still has to be written out
} Word;

static Window *s_window;
static Layer *s_page_layer;

// Everything is inked into this bitmap, so a frame only costs the new ink.
static GBitmap *s_page;
static HandCanvas s_canvas;
#ifdef PBL_COLOR
static GColor s_palette[4];
#endif

static Word s_words[MAX_WORDS];
static Hand s_hand;
static HandPath s_path;  // the word being written
static int s_steps_per_frame;
static AppTimer *s_timer;

static bool s_inverted;

//==============================================================================
// WRITING
//==============================================================================

static uint32_t new_seed(void) {
  static uint32_t count;
  time_t seconds;
  uint16_t ms;
  time_ms(&seconds, &ms);
  return (uint32_t)seconds * 1000 + ms + (++count) * 0x9e3779b9;
}

#ifdef PBL_ROUND
// Width of the round screen at a given distance from its middle.
static int chord(int radius, int distance) {
  int half = 0;
  while ((half + 1) * (half + 1) <= radius * radius - distance * distance) {
    half++;
  }
  return 2 * half;
}
#endif

static void compose_word(int index) {
  GRect bounds = layer_get_bounds(s_page_layer);
#if PBL_API_EXISTS(layer_get_unobstructed_bounds)
  bounds = layer_get_unobstructed_bounds(s_page_layer);
#endif

#ifdef PBL_ROUND
  const int lines = s_words[2].text ? 3 : 2;
  const int pitch = bounds.size.h * (lines == 3 ? 25 : 30) / 100;
  // Offset of the line's middle from the middle of the screen.
  const int offset = (2 * index - (lines - 1)) * pitch / 2;
  const int width = chord(bounds.size.w / 2, abs(offset) + pitch / 3);
  const HandAlign align = HandAlignCenter;
#else
  const int pitch = bounds.size.h / 4;
  const int offset = (index - 1) * pitch;
  const int width = bounds.size.w;
  const HandAlign align = HandAlignLeft;
#endif

  const HandBox box = {
    .x = (bounds.size.w - width) / 2,
    .width = width,
    .baseline = bounds.size.h / 2 + offset + pitch / 4,
    .line = pitch,
    .align = align,
  };
  hand_compose(&s_path, s_words[index].text, &s_hand, &box, s_words[index].seed);
}

static int next_pending_word(void) {
  for (int i = 0; i < MAX_WORDS; i++) {
    if (s_words[i].pending) {
      return i;
    }
  }
  return -1;
}

static void start_next_word(void);

static void handle_frame(void *context) {
  s_timer = NULL;
  const bool more = hand_ink(&s_path, &s_canvas, s_steps_per_frame);
  layer_mark_dirty(s_page_layer);
  if (more) {
    s_timer = app_timer_register(FRAME_MS, handle_frame, NULL);
  } else {
    s_words[next_pending_word()].pending = false;
    start_next_word();
  }
}

static void start_next_word(void) {
  const int index = next_pending_word();
  if (index < 0) {
    return;
  }
  compose_word(index);
  s_steps_per_frame = hand_length(&s_path) / FRAMES_PER_WORD + 1;
  s_timer = app_timer_register(FRAME_MS, handle_frame, NULL);
}

// Put the words that stay on a blank page, then write out the pending ones.
static void draw_page(void) {
  if (s_timer) {
    app_timer_cancel(s_timer);
    s_timer = NULL;
  }
  memset(s_canvas.data, 0, s_canvas.stride * s_canvas.height);
  for (int i = 0; i < MAX_WORDS; i++) {
    if (s_words[i].text && !s_words[i].pending) {
      compose_word(i);
      hand_ink(&s_path, &s_canvas, INT16_MAX);
    }
  }
  layer_mark_dirty(s_page_layer);
  start_next_word();
}

static void display_time(const struct tm *time) {
  const int hour = time->tm_hour % 12;
  const int minute = time->tm_min;

  const char *texts[MAX_WORDS] = { NUMBERS[hour ? hour : 12] };
  if (minute < 20) {
    texts[1] = NUMBERS[minute];
  } else {
    texts[1] = TENS[minute / 10 - 2];
    texts[2] = minute % 10 ? NUMBERS[minute % 10] : NULL;
  }

  const bool new_hour = texts[0] != s_words[0].text;
  // Two and three lines are centred differently on a round screen.
  const bool new_layout = PBL_IF_ROUND_ELSE(!texts[2] != !s_words[2].text, false);

  bool changed = false;
  for (int i = 0; i < MAX_WORDS; i++) {
    if (new_hour || new_layout || texts[i] != s_words[i].text) {
      s_words[i] = (Word) {
        .text = texts[i],
        .seed = new_seed(),
        .pending = texts[i] != NULL,
      };
      changed = true;
    }
  }

  if (new_hour) {
    hand_random(&s_hand, new_seed());
  }
  if (changed) {
    draw_page();
  }
}

static void handle_minute_tick(struct tm *tick_time, TimeUnits units_changed) {
  display_time(tick_time);
}

//==============================================================================
// PAGE
//==============================================================================

static void update_colors(void) {
#ifdef PBL_COLOR
  s_palette[0] = s_inverted ? GColorWhite : GColorBlack;
  s_palette[1] = s_inverted ? GColorLightGray : GColorDarkGray;
  s_palette[2] = s_inverted ? GColorDarkGray : GColorLightGray;
  s_palette[3] = s_inverted ? GColorBlack : GColorWhite;
#endif
  layer_mark_dirty(s_page_layer);
}

static void page_layer_update(Layer *layer, GContext *ctx) {
  graphics_context_set_compositing_mode(
      ctx, PBL_IF_COLOR_ELSE(GCompOpAssign,
                             s_inverted ? GCompOpAssignInverted : GCompOpAssign));
  graphics_draw_bitmap_in_rect(ctx, s_page, layer_get_bounds(layer));
}

#if PBL_API_EXISTS(unobstructed_area_service_subscribe)
static void unobstructed_did_change(void *context) {
  draw_page();
}
#endif

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  const GRect bounds = layer_get_bounds(root);

  s_page_layer = layer_create(bounds);
  layer_set_update_proc(s_page_layer, page_layer_update);
  layer_add_child(root, s_page_layer);

#ifdef PBL_COLOR
  s_page = gbitmap_create_blank_with_palette(
      bounds.size, GBitmapFormat2BitPalette, s_palette, false);
#else
  s_page = gbitmap_create_blank(bounds.size, GBitmapFormat1Bit);
#endif
  s_canvas = (HandCanvas) {
    .data = gbitmap_get_data(s_page),
    .width = bounds.size.w,
    .height = bounds.size.h,
    .stride = gbitmap_get_bytes_per_row(s_page),
    .bpp = PBL_IF_COLOR_ELSE(2, 1),
  };
  update_colors();

  // Avoids a blank screen on watch start.
  const time_t now = time(NULL);
  display_time(localtime(&now));

  tick_timer_service_subscribe(MINUTE_UNIT, handle_minute_tick);
#if PBL_API_EXISTS(unobstructed_area_service_subscribe)
  unobstructed_area_service_subscribe((UnobstructedAreaHandlers) {
    .did_change = unobstructed_did_change,
  }, NULL);
#endif
}

static void window_unload(Window *window) {
#if PBL_API_EXISTS(unobstructed_area_service_subscribe)
  unobstructed_area_service_unsubscribe();
#endif
  tick_timer_service_unsubscribe();
  if (s_timer) {
    app_timer_cancel(s_timer);
    s_timer = NULL;
  }
  layer_destroy(s_page_layer);
  gbitmap_destroy(s_page);
}

//==============================================================================
// SETTINGS
//==============================================================================

static void inbox_received(DictionaryIterator *iter, void *context) {
  const Tuple *inverted = dict_find(iter, MESSAGE_KEY_Inverted);
  if (inverted) {
    s_inverted = inverted->value->int32 != 0;
    persist_write_bool(INVERTED_PKEY, s_inverted);
    update_colors();
  }
}

//==============================================================================
// MAIN
//==============================================================================

static void init(void) {
  s_inverted = persist_read_bool(INVERTED_PKEY);

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);

  app_message_register_inbox_received(inbox_received);
  app_message_open(64, 16);
}

static void deinit(void) {
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
