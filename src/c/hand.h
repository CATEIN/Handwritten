// Procedural handwriting: turns a word into a randomised cursive pen path and
// inks it into a small bitmap. Integer only, no Pebble dependencies, so the
// same file also builds on a PC (see tools/preview.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define HAND_MAX_POINTS 128

// Somebody's handwriting. Q8 values are fixed point with 256 == 1.0.
typedef struct {
  int16_t slant;     // Q8 horizontal shear per unit of height
  int16_t width;     // Q8 letter width
  int16_t tall;      // Q8 length of ascenders and descenders
  int16_t loop;      // Q8 openness of the loops in l, h, f, g, y...
  int16_t curve;     // Q8 spline tension: low is angular, high is round
  int16_t spacing;   // extra units between letters
  int16_t pen;       // Q8 nib size
  int16_t contrast;  // Q8 how much heavier downstrokes are
  int16_t messy;     // Q8 amount of wobble
  int16_t haste;     // Q8 how far the pen cuts corners
  int16_t fade;      // Q8 how much letters shrink towards the end of a word
  int16_t bow;       // units a word may arch off its line
  int16_t fling;     // units that t bars and last strokes overshoot
  uint8_t lifts;     // chance in 256 of lifting the pen between two letters
  uint8_t forms;     // bit set: which alternative letter shapes are used
} Hand;

typedef enum { HandAlignLeft, HandAlignCenter } HandAlign;

// Where a word goes, in pixels.
typedef struct {
  int16_t x, width;   // horizontal space available
  int16_t baseline;
  int16_t line;       // distance between lines; sets the writing size
  HandAlign align;
} HandBox;

// Pixels are 1 bit (LSB first) or 2 bits of coverage (MSB first), which are
// GBitmapFormat1Bit and GBitmapFormat2BitPalette.
typedef struct {
  uint8_t *data;
  int16_t width, height, stride;
  uint8_t bpp;
} HandCanvas;

typedef struct {
  int16_t x[HAND_MAX_POINTS], y[HAND_MAX_POINTS];  // Q4 pixels
  bool start[HAND_MAX_POINTS];                     // pen touches down here
  uint8_t count;
  int16_t curve, contrast, radius;
  uint32_t rng;
  // Pen position, for writing the word a bit at a time.
  uint8_t seg;
  int16_t step;
  int16_t pressure;
} HandPath;

typedef enum { HandNeat, HandCasual, HandSloppy, HandScrawl } HandCare;

// Invent a new handwriting style.
void hand_random(Hand *hand, HandCare care, uint32_t seed);

// Write `word` in the given hand. The same seed always gives the same result.
void hand_compose(HandPath *path, const char *word, const Hand *hand,
                  const HandBox *box, uint32_t seed);

// Total number of ink steps (roughly pixels of pen travel) in the path.
int hand_length(const HandPath *path);

// Ink the next `steps` of the path, or fewer if the pen is lifted. Returns
// false once the word is finished.
bool hand_ink(HandPath *path, const HandCanvas *canvas, int steps);

// An eraser, rubbing up and down over an area.
typedef struct {
  int16_t x, y, width, height;  // Q4 pixels
  int16_t radius;
  int16_t step, steps;
} HandEraser;

// Prepare to rub out a composed word.
void hand_erase_start(HandEraser *eraser, const HandPath *path, int line);

// Rub for the next `steps`. What gets rubbed out is replaced by the contents
// of `under`, a canvas of the same format. Returns false once finished.
bool hand_erase(HandEraser *eraser, const HandCanvas *canvas,
                const uint8_t *under, int steps);
