#include "hand.h"

#include <stddef.h>

//==============================================================================
// RANDOM NUMBERS
//==============================================================================

static uint32_t next_random(uint32_t *state) {  // xorshift32
  uint32_t x = *state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return *state = x;
}

static uint32_t seed_random(uint32_t seed) {
  // Spread consecutive seeds apart; xorshift must never start at zero.
  seed = (seed ^ (seed >> 16)) * 0x45d9f3bu;
  seed = (seed ^ (seed >> 16)) * 0x45d9f3bu;
  seed ^= seed >> 16;
  return seed ? seed : 1;
}

static int between(uint32_t *rng, int low, int high) {
  return low + (int)((next_random(rng) >> 8) % (uint32_t)(high - low + 1));
}

// Like between(), but values near the middle are more likely.
static int around(uint32_t *rng, int middle, int spread) {
  return middle + (between(rng, -spread, spread) + between(rng, -spread, spread)) / 2;
}

//==============================================================================
// LETTER SKELETONS
//==============================================================================

// Pen positions in units: baseline 0, x-height 20, ascenders 43, descenders
// -19. Letters have no explicit joins: the spline runs from the last point of
// one letter straight into the first point of the next.

typedef struct {
  char letter;
  uint8_t form;      // bit in Hand.forms that selects this shape, 0 = default
  uint8_t advance;
  uint8_t count;
  int8_t lead;       // y of the lead-in when the letter starts a stroke, -1 = none
  const int8_t *points;
} Glyph;

#define GLYPH(letter, form, advance, lead, ...) \
  { letter, form, advance, sizeof((const int8_t[]){__VA_ARGS__}) / 2, lead, \
    (const int8_t[]){__VA_ARGS__} }

enum { FormR = 1, FormS = 2, FormF = 4, FormE = 8, FormT = 16 };

// Alternatives come before the default shape of the same letter.
static const Glyph GLYPHS[] = {
  GLYPH('c', 0, 15, -1, 13,15, 9,20, 3,14, 3,5, 8,0, 16,5),
  GLYPH('e', FormE, 15, 4, 4,8, 11,12, 11,19, 6,20, 2,12, 4,2, 10,0, 16,5),
  GLYPH('e', 0, 14, 4, 3,7, 10,14, 8,20, 3,16, 2,6, 6,0, 11,1, 15,6),
  GLYPH('f', FormF, 17, -1, 18,35, 13,42, 8,36, 6,18, 5,2, 3,-12, -3,-17, -4,-10, 5,0, 17,6),
  GLYPH('f', 0, 16, 5, 8,18, 13,35, 9,43, 5,33, 4,10, 3,-10, 6,-19, 12,-11, 10,0, 4,4, 17,6),
  GLYPH('g', 0, 19, -1, 14,17, 8,20, 2,13, 3,3, 8,1, 13,8, 15,19, 14,0, 12,-14, 6,-19, 2,-12, 8,-3, 20,6),
  GLYPH('h', 0, 22, 5, 8,18, 13,35, 9,43, 5,33, 3,14, 2,0, 4,10, 10,19, 15,16, 15,5, 18,0, 23,5),
  GLYPH('i', 0, 11, 8, 5,19, 4,6, 7,0, 12,5),
  GLYPH('k', 0, 20, 5, 8,18, 13,35, 9,43, 5,33, 3,14, 2,0, 4,10, 11,19, 14,14, 6,9, 12,2, 16,0, 21,5),
  GLYPH('l', 0, 13, 5, 7,15, 12,33, 9,43, 5,35, 3,14, 5,2, 9,0, 14,5),
  GLYPH('n', 0, 22, 15, 4,19, 4,9, 3,0, 6,11, 12,19, 16,15, 15,5, 18,0, 23,5),
  GLYPH('o', 0, 18, -1, 11,20, 4,16, 2,7, 7,0, 14,5, 15,14, 10,20, 12,16, 19,18),
  GLYPH('r', FormR, 15, 15, 4,19, 4,9, 3,0, 5,11, 10,19, 16,17),
  GLYPH('r', 0, 19, 8, 5,21, 7,17, 13,17, 12,6, 15,0, 20,5),
  GLYPH('s', FormS, 15, 6, 8,21, 9,14, 12,6, 8,0, 2,2, 9,1, 16,5),
  GLYPH('s', 0, 15, -1, 12,18, 7,20, 4,15, 9,10, 11,4, 6,0, 2,2, 9,1, 16,5),
  GLYPH('t', FormT, 13, 5, 6,18, 9,32, 7,33, 5,18, 4,6, 8,0, 14,5),
  GLYPH('t', 0, 13, -1, 7,33, 6,18, 5,6, 8,0, 14,5),
  GLYPH('u', 0, 21, 15, 4,19, 3,7, 7,0, 13,7, 15,19, 15,6, 17,0, 22,5),
  GLYPH('v', 0, 19, 15, 3,18, 6,9, 9,0, 14,10, 15,19, 20,17),
  GLYPH('w', 0, 26, 15, 4,19, 3,6, 7,0, 12,6, 14,17, 14,5, 18,0, 23,8, 22,19, 27,17),
  GLYPH('x', 0, 18, 15, 5,19, 9,10, 13,1, 19,5),
  GLYPH('y', 0, 19, 15, 4,19, 3,7, 7,1, 13,7, 15,19, 14,0, 11,-15, 5,-19, 2,-12, 8,-3, 20,6),
};

static const Glyph *find_glyph(char letter, uint8_t forms) {
  for (unsigned i = 0; i < sizeof(GLYPHS) / sizeof(GLYPHS[0]); i++) {
    const Glyph *g = &GLYPHS[i];
    if (g->letter == letter && (!g->form || (g->form & forms))) {
      return g;
    }
  }
  return NULL;
}

//==============================================================================
// STYLE
//==============================================================================

void hand_random(Hand *hand, HandCare care, uint32_t seed) {
  // Sloppier writing is faster: it wobbles more, but mostly it cuts corners,
  // runs out of steam and overshoots.
  static const struct {
    int16_t messy, haste, fade, bow, fling;
  } CARE[] = {
    [HandNeat] = { 130, 0, 10, 1, 1 },
    [HandCasual] = { 220, 45, 50, 3, 4 },
    [HandSloppy] = { 320, 95, 90, 5, 9 },
    [HandScrawl] = { 430, 140, 125, 7, 14 },
  };
  uint32_t rng = seed_random(seed);
  *hand = (Hand) {
    .slant = around(&rng, 70, 80),
    .width = around(&rng, 310, 100),
    .tall = around(&rng, 175, 60),
    .loop = between(&rng, 60, 300),
    .curve = between(&rng, 85, 150),
    .spacing = between(&rng, -1, 3),
    .pen = between(&rng, 235, 430),
    .contrast = between(&rng, 0, 120),
    .messy = CARE[care].messy * between(&rng, 180, 300) / 256,
    .haste = CARE[care].haste * between(&rng, 180, 300) / 256,
    .fade = CARE[care].fade * between(&rng, 100, 300) / 256,
    .bow = CARE[care].bow,
    .fling = CARE[care].fling,
    .lifts = between(&rng, 0, 2) ? 0 : between(&rng, 40, 160),
    .forms = next_random(&rng) >> 24,
  };
}

//==============================================================================
// COMPOSING A WORD
//==============================================================================

// The pen path is first laid out in Q4 units, then scaled to Q4 pixels.

static void add_point(HandPath *path, int x, int y, bool start) {
  if (path->count < HAND_MAX_POINTS) {
    path->x[path->count] = x;
    path->y[path->count] = y;
    path->start[path->count++] = start;
  }
}

void hand_compose(HandPath *path, const char *word, const Hand *hand,
                  const HandBox *box, uint32_t seed) {
  uint32_t rng = seed_random(seed);
  path->count = 0;
  path->seg = 0;
  path->step = 0;

  // Nobody writes two words quite the same way.
  const int slant = hand->slant + around(&rng, 0, 20);
  const int width = hand->width * around(&rng, 256, 20) / 256;
  const int wobble = 16 * hand->messy / 256;            // Q4 units
  const int slope = around(&rng, 6, 12 + hand->bow);    // Q8, baseline tilt
  const int bow = around(&rng, 0, 16 * hand->bow);      // Q4 units
  path->curve = hand->curve + around(&rng, 0, 12);
  path->contrast = hand->contrast;

  // i dots, t and f bars and x strokes are added after the rest of the word.
  struct { char letter; uint8_t tip; int16_t x, lift; } marks[4];
  int mark_count = 0;

  int pen_x = 0;
  int drift = 0, lean = 0;
  bool lifted = true;

  int letters = 0;
  while (word[letters]) {
    letters++;
  }

  for (const char *c = word; *c; c++) {
    if (*c == '\'') {
      pen_x += 16 * 5;
      int x = pen_x + around(&rng, 0, 2 * wobble);
      add_point(path, x + 36 * slant / 16, 16 * 36, true);
      add_point(path, x - 32 + 26 * slant / 16, 16 * 26 + around(&rng, 0, 32), false);
      pen_x += 16 * 4;
      lifted = true;
      continue;
    }

    // Now and then a letter comes out in the other shape.
    uint8_t forms = hand->forms ^ (between(&rng, 0, 4) ? 0 : next_random(&rng) >> 24);
    const Glyph *glyph = find_glyph(*c, forms);
    if (!glyph) {
      continue;
    }

    const int tired = 256 - hand->fade * (int)(c - word) / letters;  // Q8
    const int letter_width = width * around(&rng, 256, 20 + hand->messy / 8) / 256 *
                             (256 + tired) / 512;
    const int letter_height = around(&rng, tired, 12 + hand->messy / 11);
    lean = lean / 2 + around(&rng, 0, hand->messy / 10);
    const int letter_slant = slant + lean;
    const int loop = hand->loop * around(&rng, 256, 80) / 256;
    drift = drift / 2 + around(&rng, 0, wobble);

    if (mark_count < 4 &&
        (*c == 'i' || *c == 't' || *c == 'x' || (*c == 'f' && glyph->form))) {
      marks[mark_count].letter = *c;
      marks[mark_count].tip = path->count;
      marks[mark_count].x = pen_x;
      marks[mark_count++].lift = drift;
    }

    for (int i = lifted && glyph->lead >= 0 ? -1 : 0; i < glyph->count; i++) {
      int x, y;
      if (i < 0) {
        x = glyph->points[0] - 6;
        y = glyph->lead;
      } else {
        x = glyph->points[2 * i];
        y = glyph->points[2 * i + 1];
      }
      x *= 16;
      y *= 16;

      // Stretch whatever sticks out of the x-height band, and open or close
      // its loop around the stem.
      const int over = y > 16 * 22 ? y - 16 * 20 : y < -16 * 3 ? y : 0;
      if (over && *c != 't') {
        y += over * (hand->tall - 256) / 256;
        x = 16 * 5 + (x - 16 * 5) * loop / 256;
      }

      x = pen_x + x * letter_width / 256 + around(&rng, 0, wobble);
      y = y * letter_height / 256 + drift + around(&rng, 0, wobble);
      add_point(path, x + y * letter_slant / 256, y, lifted);
      lifted = false;
    }

    pen_x += 16 * (glyph->advance + hand->spacing) * letter_width / 256;
    lifted = (next_random(&rng) >> 24) < hand->lifts;
  }

  // Cut corners: pull every point towards the middle of its neighbours.
  for (int i = 1, px = path->x[0], py = path->y[0]; i + 1 < path->count; i++) {
    const int x = path->x[i], y = path->y[i];
    if (!path->start[i] && !path->start[i + 1]) {
      // Tall and deep strokes survive better; words are unreadable without.
      const int haste = y > 16 * 22 || y < -16 * 6 ? hand->haste / 3 : hand->haste;
      path->x[i] += ((px + path->x[i + 1]) / 2 - x) * haste / 256;
      path->y[i] += ((py + path->y[i + 1]) / 2 - y) * haste / 256;
    }
    px = x;
    py = y;
  }
  // The pen is already on its way out during the last stroke.
  if (path->count) {
    path->x[path->count - 1] += 16 * between(&rng, 0, hand->fling);
    path->y[path->count - 1] += around(&rng, 0, 8 * hand->fling);
  }

  for (int i = 0; i < mark_count; i++) {
    const int at = marks[i].x;
    int lift = marks[i].lift;
    // Bars cross the stem that was actually written: find its top.
    int top = 0;
    for (int j = marks[i].tip; j < path->count && j < marks[i].tip + 5; j++) {
      if (path->y[j] > top) top = path->y[j];
    }
    int x0, y0, x1, y1;
    switch (marks[i].letter) {
      case 'i':
        x0 = 16 * 6 + around(&rng, 0, 40) + 8 * between(&rng, 0, hand->fling);
        y0 = 16 * 29 + around(&rng, 0, 40);
        x1 = x0 + between(&rng, 4, 24 + 4 * hand->fling);
        y1 = y0 - between(&rng, 0, 20);
        break;
      case 't':
        x0 = -16 * between(&rng, 0, 6);
        y0 = top * 3 / 4 + around(&rng, 0, 40);
        lift = 0;
        x1 = 16 * between(&rng, 13, 23 + hand->fling);
        y1 = y0 + around(&rng, 16, 40 + 6 * hand->fling);
        break;
      case 'f':
        x0 = 16 * 1 + around(&rng, 0, 32);
        y0 = top / 2 + around(&rng, 0, 32);
        lift = 0;
        x1 = 16 * between(&rng, 11, 17);
        y1 = y0 + around(&rng, 8, 24);
        break;
      default:  // x
        x0 = 16 * 16 + around(&rng, 0, 24);
        y0 = 16 * 19 + around(&rng, 0, 24);
        x1 = 16 * 2 + around(&rng, 0, 24);
        y1 = around(&rng, 0, 24);
        break;
    }
    y0 += lift;
    y1 += lift;
    x0 = at + x0 * width / 256 + y0 * slant / 256;
    x1 = at + x1 * width / 256 + y1 * slant / 256;
    add_point(path, x0, y0, true);
    if (marks[i].letter != 'i') {
      add_point(path, (x0 + x1) / 2 + around(&rng, 0, 16),
                (y0 + y1) / 2 + around(&rng, 0, 16), false);
    }
    add_point(path, x1, y1, false);
  }

  // Fit the word into its box.
  int left = path->x[0], right = left;
  for (int i = 1; i < path->count; i++) {
    if (path->x[i] < left) left = path->x[i];
    if (path->x[i] > right) right = path->x[i];
  }

  // The nib follows the line height, so words squeezed to fit stay legible.
  path->radius = box->line * hand->pen / 256 * around(&rng, 256, 40) / 256 * 2 / 5;
  if (path->radius < 13) {
    path->radius = 13;
  }

  // Scales are Q8 pixels per unit. Long words are condensed, and only lose
  // half as much height as width.
  const int room = box->width * 16 - 4 * path->radius;
  int scale_y = box->line * 256 / 47 * between(&rng, 240, 275) / 256;
  int scale_x = scale_y;
  if ((right - left) * scale_x / 256 > room) {
    scale_x = room * 256 / (right - left);
    scale_y = (scale_x + scale_y) / 2;
  }

  const int length = (right - left) * scale_x / 256;
  int origin = box->x * 16 + 2 * path->radius;
  if (box->align == HandAlignCenter) {
    origin += (room - length) / 2;
  } else if (room > length) {
    origin += between(&rng, 0, (room - length) / 8);
  }

  for (int i = 0; i < path->count; i++) {
    const int x = path->x[i] - left;
    const int along = x * 256 / (right - left + 1);
    const int y = path->y[i] + x * slope / 256 +
                  bow * (along * (256 - along) / 64) / 256;
    path->x[i] = origin + x * scale_x / 256;
    path->y[i] = box->baseline * 16 - y * scale_y / 256;
  }

  path->pressure = path->radius;
  path->rng = rng;
}

//==============================================================================
// INKING
//==============================================================================

static void stamp(const HandCanvas *canvas, int cx, int cy, int r) {
  // Everything in Q4 pixels. Coverage comes from comparing the distance to
  // the pixel centre with three circles around the edge of the nib.
  const int solid = (r - 4) * (r - 4), half = r * r, faint = (r + 5) * (r + 5);
  int x0 = (cx - r - 5) >> 4, x1 = (cx + r + 5) >> 4;
  int y0 = (cy - r - 5) >> 4, y1 = (cy + r + 5) >> 4;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 >= canvas->width) x1 = canvas->width - 1;
  if (y1 >= canvas->height) y1 = canvas->height - 1;

  for (int y = y0; y <= y1; y++) {
    uint8_t *row = canvas->data + y * canvas->stride;
    const int dy = y * 16 + 8 - cy;
    for (int x = x0; x <= x1; x++) {
      const int dx = x * 16 + 8 - cx;
      const int d = dx * dx + dy * dy;
      if (canvas->bpp == 1) {
        if (d <= half) {
          row[x >> 3] |= 1 << (x & 7);
        }
      } else if (d <= faint) {
        const int level = d <= solid ? 3 : d <= half ? 2 : 1;
        const int shift = 6 - 2 * (x & 3);
        if (((row[x >> 2] >> shift) & 3) < level) {
          row[x >> 2] = (row[x >> 2] & ~(3 << shift)) | (level << shift);
        }
      }
    }
  }
}

static int distance(int dx, int dy) {  // octagonal approximation
  if (dx < 0) dx = -dx;
  if (dy < 0) dy = -dy;
  return dx > dy ? dx + dy * 3 / 8 : dy + dx * 3 / 8;
}

// Number of stamps between point i and the next one.
static int segment_steps(const HandPath *path, int i) {
  if (i + 1 >= path->count || path->start[i + 1]) {
    return 0;
  }
  return 2 + distance(path->x[i + 1] - path->x[i], path->y[i + 1] - path->y[i]) / 12;
}

int hand_length(const HandPath *path) {
  int total = 0;
  for (int i = 0; i < path->count; i++) {
    total += segment_steps(path, i);
  }
  return total;
}

// Cubic Hermite between b and c; the tangents come from the neighbours.
static int spline(int a, int b, int c, int d, int tension, int t) {
  const int m0 = (c - a) * tension / 256, m1 = (d - b) * tension / 256;
  const int k3 = 2 * (b - c) + m0 + m1;
  const int k2 = 3 * (c - b) - 2 * m0 - m1;
  return b + ((((k3 * t / 256 + k2) * t / 256) + m0) * t) / 256;
}

bool hand_ink(HandPath *path, const HandCanvas *canvas, int budget) {
  while (path->seg < path->count) {
    const int b = path->seg;
    const int steps = segment_steps(path, b);
    if (!steps) {
      path->seg++;
      path->step = 0;
      continue;
    }

    const int c = b + 1;
    const bool first = path->start[b];
    const bool last = c + 1 >= path->count || path->start[c + 1];
    const int a = first ? b : b - 1;
    const int d = last ? c : c + 1;

    // Press harder going down, lighter going up and at loose ends.
    const int dx = path->x[c] - path->x[b], dy = path->y[c] - path->y[b];
    const int weight = path->contrast * dy / (distance(dx, dy) + 1);
    int target = path->radius * (256 + weight + around(&path->rng, 0, 24)) / 256;
    if (last) {
      target = target * 3 / 4;
    }
    if (target < 11) {
      target = 11;
    }

    for (; path->step < steps; path->step++) {
      if (budget-- <= 0) {
        return true;
      }
      const int t = path->step * 256 / steps;
      path->pressure += (target - path->pressure) / 4;
      stamp(canvas,
            spline(path->x[a], path->x[b], path->x[c], path->x[d], path->curve, t),
            spline(path->y[a], path->y[b], path->y[c], path->y[d], path->curve, t),
            path->pressure);
    }
    path->seg++;
    path->step = 0;
    if (last && path->seg + 1 < path->count) {
      return true;  // moving the pen to the next stroke takes a moment
    }
  }
  return false;
}

//==============================================================================
// ERASING
//==============================================================================

void hand_erase_start(HandEraser *eraser, const HandPath *path, int line) {
  int left = INT16_MAX, right = 0, top = INT16_MAX, bottom = 0;
  for (int i = 0; i < path->count; i++) {
    if (path->x[i] < left) left = path->x[i];
    if (path->x[i] > right) right = path->x[i];
    if (path->y[i] < top) top = path->y[i];
    if (path->y[i] > bottom) bottom = path->y[i];
  }
  const int radius = line * 16 / 6;
  *eraser = (HandEraser) {
    .x = left - radius, .y = top - radius / 4,
    .width = right - left + 2 * radius, .height = bottom - top + radius / 2,
    .radius = radius,
  };
  // Each rub up or down moves on by a bit more than the eraser's radius.
  const int rubs = eraser->width / (radius * 5 / 4) + 2;
  eraser->steps = rubs * (eraser->height / (radius / 3) + 1);
}

bool hand_erase(HandEraser *eraser, const HandCanvas *canvas,
                const uint8_t *under, int budget) {
  const int r = eraser->radius;
  const int per_rub = eraser->height / (r / 3) + 1;

  for (; budget > 0 && eraser->step < eraser->steps; budget--, eraser->step++) {
    const int rub = eraser->step / per_rub;
    int along = eraser->step % per_rub;
    if (rub & 1) {
      along = per_rub - along;
    }
    const int cy = eraser->y + eraser->height * along / per_rub;
    // Rub at a slant, the way an arm moves.
    const int cx = eraser->x + eraser->width * eraser->step / eraser->steps +
                   (eraser->y + eraser->height / 2 - cy) / 3;

    int x0 = (cx - r) >> 4, x1 = (cx + r) >> 4;
    int y0 = (cy - r) >> 4, y1 = (cy + r) >> 4;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= canvas->width) x1 = canvas->width - 1;
    if (y1 >= canvas->height) y1 = canvas->height - 1;

    for (int y = y0; y <= y1; y++) {
      uint8_t *row = canvas->data + y * canvas->stride;
      const uint8_t *under_row = under + y * canvas->stride;
      const int dy = y * 16 + 8 - cy;
      for (int x = x0; x <= x1; x++) {
        const int dx = x * 16 + 8 - cx;
        if (dx * dx + dy * dy <= r * r) {
          const int at = canvas->bpp == 1 ? x >> 3 : x >> 2;
          const int mask = canvas->bpp == 1 ? 1 << (x & 7) : 3 << (6 - 2 * (x & 3));
          row[at] = (row[at] & ~mask) | (under_row[at] & mask);
        }
      }
    }
  }
  return eraser->step < eraser->steps;
}
