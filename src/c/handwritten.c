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
#define FLICK_PKEY 1
#define ERASE_PKEY 2
#define CARE_PKEY 3
#define STYLES_PKEY 4

// Value of the handwriting setting that comes after the HandCare values.
#define CARE_RANDOM (HandScrawl + 1)
#define ALL_STYLES ((1 << CARE_RANDOM) - 1)

#define FRAME_MS 33
#define FRAMES_PER_WORD 24
#define FRAMES_PER_ERASE 14

// Time between the two flicks of a double flick. Anything quicker is the
// same flick being reported twice.
#define FLICK_MIN_MS 200
#define FLICK_MAX_MS 1500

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
static HandEraser s_erasers[MAX_WORDS];  // done when step == steps
static uint8_t *s_under;                 // the page without the erased words
static int s_steps_per_frame;
static AppTimer *s_timer;

static enum { FlickIdle, FlickSettling, FlickListening } s_flick_state;
static AppTimer *s_flick_timer;

static bool s_inverted;
static bool s_flick = true;
static bool s_erase = true;
static int s_care = HandSloppy;        // a HandCare or CARE_RANDOM
static int s_styles = ALL_STYLES;      // bit set of HandCares for CARE_RANDOM

//==============================================================================
// WRITING
//==============================================================================

static uint32_t new_seed(void) {
  // Ticks come at regular times, so the clock has to be scrambled well.
  static uint32_t state;
  time_t seconds;
  uint16_t ms;
  time_ms(&seconds, &ms);
  state += (uint32_t)seconds * 1000 + ms + 0x9e3779b9;
  state = (state ^ (state >> 16)) * 0x85ebca6b;
  state = (state ^ (state >> 13)) * 0xc2b2ae35;
  return state ^= state >> 16;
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

static void ink_word(int index, const HandCanvas *canvas) {
  compose_word(index);
  while (hand_ink(&s_path, canvas, INT16_MAX)) {
  }
}

// The words that are not about to change.
static void ink_settled_words(uint8_t *data) {
  HandCanvas canvas = s_canvas;
  canvas.data = data;
  memset(data, 0, canvas.stride * canvas.height);
  for (int i = 0; i < MAX_WORDS; i++) {
    if (s_words[i].text && !s_words[i].pending) {
      ink_word(i, &canvas);
    }
  }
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

static void stop_erasing(void) {
  memset(s_erasers, 0, sizeof(s_erasers));
  free(s_under);
  s_under = NULL;
}

static void stop_timer(void) {
  if (s_timer) {
    app_timer_cancel(s_timer);
    s_timer = NULL;
  }
}

// Put the words that stay on a blank page, then write out the pending ones.
static void draw_page(void) {
  stop_timer();
  stop_erasing();
  ink_settled_words(s_canvas.data);
  layer_mark_dirty(s_page_layer);
  start_next_word();
}

static void handle_erase_frame(void *context) {
  s_timer = NULL;
  for (int i = 0; i < MAX_WORDS; i++) {
    HandEraser *eraser = &s_erasers[i];
    if (eraser->step < eraser->steps) {
      hand_erase(eraser, &s_canvas, s_under, eraser->steps / FRAMES_PER_ERASE + 1);
      layer_mark_dirty(s_page_layer);
      s_timer = app_timer_register(FRAME_MS, handle_erase_frame, NULL);
      return;
    }
  }
  draw_page();  // also sweeps away the crumbs
}

static HandCare pick_care(void) {
  if (s_care != CARE_RANDOM) {
    return s_care;
  }
  // With everything disabled, anything goes.
  const int styles = s_styles ? s_styles : ALL_STYLES;
  HandCare care;
  do {
    care = new_seed() % CARE_RANDOM;
  } while (!(styles & (1 << care)));
  return care;
}

// Replace the words on the page. With `rewrite`, write all of them anew in
// another hand even if they stay the same.
static void set_words(const char *const texts[MAX_WORDS], bool rewrite) {
  // Two and three lines are centred differently on a round screen.
  const bool all = rewrite ||
      PBL_IF_ROUND_ELSE(!texts[2] != !s_words[2].text, false);

  // Find the ink to rub out first, while the old words can still be composed.
  // Of the pending words, only the one being written has left any.
  const int writing = s_timer && !s_under ? next_pending_word() : -1;
  bool change[MAX_WORDS], changed = false, erase = false;
  for (int i = 0; i < MAX_WORDS; i++) {
    change[i] = all || texts[i] != s_words[i].text;
    changed |= change[i];
    if (s_erase && change[i] && s_words[i].text &&
        (!s_words[i].pending || i == writing)) {
      compose_word(i);
      hand_erase_start(&s_erasers[i], &s_path, s_canvas.height / 4);
    }
    erase |= s_erasers[i].step < s_erasers[i].steps;
  }
  if (!changed) {
    return;
  }
  stop_timer();

  for (int i = 0; i < MAX_WORDS; i++) {
    if (change[i]) {
      s_words[i] = (Word) {
        .text = texts[i],
        .seed = new_seed(),
        .pending = texts[i] != NULL,
      };
    }
  }
  if (rewrite) {
    hand_random(&s_hand, pick_care(), new_seed());
  }

  if (erase && !s_under) {
    s_under = malloc(s_canvas.stride * s_canvas.height);
  }
  if (erase && s_under) {
    ink_settled_words(s_under);
    s_timer = app_timer_register(FRAME_MS, handle_erase_frame, NULL);
  } else {
    draw_page();
  }
}

static void display_time(const struct tm *time, bool rewrite) {
  const int hour = time->tm_hour % 12;
  const int minute = time->tm_min;

  const char *texts[MAX_WORDS] = { NUMBERS[hour ? hour : 12] };
  if (minute < 20) {
    texts[1] = NUMBERS[minute];
  } else {
    texts[1] = TENS[minute / 10 - 2];
    texts[2] = minute % 10 ? NUMBERS[minute % 10] : NULL;
  }
  // Every hour brings a new hand.
  set_words(texts, rewrite || texts[0] != s_words[0].text);
}

static void rewrite_time(void) {
  const time_t now = time(NULL);
  display_time(localtime(&now), true);
}

static void handle_minute_tick(struct tm *tick_time, TimeUnits units_changed) {
  display_time(tick_time, false);
}

// Flicking the wrist twice writes the time again. This is timed with timers
// because time_ms() can jump, even backwards.
static void handle_flick_timer(void *context) {
  if (s_flick_state == FlickSettling) {
    s_flick_state = FlickListening;
    s_flick_timer = app_timer_register(FLICK_MAX_MS - FLICK_MIN_MS, handle_flick_timer, NULL);
  } else {
    s_flick_state = FlickIdle;
    s_flick_timer = NULL;
  }
}

static void reset_flick(void) {
  if (s_flick_timer) {
    app_timer_cancel(s_flick_timer);
    s_flick_timer = NULL;
  }
  s_flick_state = FlickIdle;
}

static void handle_flick(AccelAxisType axis, int32_t direction) {
  if (s_flick_state == FlickIdle) {
    s_flick_state = FlickSettling;
    s_flick_timer = app_timer_register(FLICK_MIN_MS, handle_flick_timer, NULL);
  } else if (s_flick_state == FlickListening) {
    reset_flick();
    if (!s_timer) {  // not while the pen or the eraser is busy
      rewrite_time();
    }
  }
}

static void update_flick(void) {
  accel_tap_service_unsubscribe();
  reset_flick();
  if (s_flick) {
    accel_tap_service_subscribe(handle_flick);
  }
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
  rewrite_time();

  update_flick();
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
  accel_tap_service_unsubscribe();
  reset_flick();
  stop_timer();
  stop_erasing();
  layer_destroy(s_page_layer);
  gbitmap_destroy(s_page);
}

//==============================================================================
// SETTINGS
//==============================================================================

// Returns whether the setting was in the message.
static bool read_setting(DictionaryIterator *iter, uint32_t key, int *value) {
  const Tuple *tuple = dict_find(iter, key);
  if (!tuple) {
    return false;
  }
  // Clay sends the value of a select as text.
  *value = tuple->type == TUPLE_CSTRING ? atoi(tuple->value->cstring)
                                        : tuple->value->int32;
  return true;
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  int value;
  if (read_setting(iter, MESSAGE_KEY_Inverted, &value)) {
    s_inverted = value != 0;
    persist_write_bool(INVERTED_PKEY, s_inverted);
    update_colors();
  }
  if (read_setting(iter, MESSAGE_KEY_DoubleFlick, &value)) {
    s_flick = value != 0;
    persist_write_bool(FLICK_PKEY, s_flick);
    update_flick();
  }
  if (read_setting(iter, MESSAGE_KEY_Erase, &value)) {
    s_erase = value != 0;
    persist_write_bool(ERASE_PKEY, s_erase);
  }

  const int old_care = s_care, old_styles = s_styles;
  if (read_setting(iter, MESSAGE_KEY_Care, &value) &&
      value >= HandNeat && value <= CARE_RANDOM) {
    s_care = value;
    persist_write_int(CARE_PKEY, s_care);
  }
  for (int i = 0; i < CARE_RANDOM; i++) {
    if (read_setting(iter, MESSAGE_KEY_Styles + i, &value)) {
      s_styles = value ? s_styles | 1 << i : s_styles & ~(1 << i);
    }
  }
  if (s_styles != old_styles) {
    persist_write_int(STYLES_PKEY, s_styles);
  }
  if (s_care != old_care || (s_care == CARE_RANDOM && s_styles != old_styles)) {
    rewrite_time();
  }
}

static void load_settings(void) {
  s_inverted = persist_read_bool(INVERTED_PKEY);
  if (persist_exists(FLICK_PKEY)) {
    s_flick = persist_read_bool(FLICK_PKEY);
  }
  if (persist_exists(ERASE_PKEY)) {
    s_erase = persist_read_bool(ERASE_PKEY);
  }
  if (persist_exists(CARE_PKEY)) {
    s_care = persist_read_int(CARE_PKEY);
  }
  if (persist_exists(STYLES_PKEY)) {
    s_styles = persist_read_int(STYLES_PKEY);
  }
}

//==============================================================================
// MAIN
//==============================================================================

static void init(void) {
  load_settings();

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);

  app_message_register_inbox_received(inbox_received);
  app_message_open(128, 16);
}

static void deinit(void) {
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
