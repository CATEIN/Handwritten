// Renders sheets of random handwriting on a PC, to judge and tune hand.c:
//   gcc -O2 -fsanitize=address,undefined -Isrc/c tools/preview.c src/c/hand.c -o preview
//   ./preview [seed] [line height] [1|2 bits per pixel] [care 0-3] > sheet.pgm
// Each row of the sheet is one randomly invented hand.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hand.h"

static const char *WORDS[] = {
  "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
  "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen",
  "eighteen", "nineteen", "twenty", "thirty", "forty", "fifty", "o'clock",
};
enum { WORD_COUNT = sizeof(WORDS) / sizeof(WORDS[0]), COLUMNS = 6, ROWS = 12 };

int main(int argc, char **argv) {
  uint32_t seed = argc > 1 ? strtoul(argv[1], NULL, 0) : 1;
  const int line = argc > 2 ? atoi(argv[2]) : 42;
  const int bpp = argc > 3 ? atoi(argv[3]) : 2;
  const HandCare care = argc > 4 ? atoi(argv[4]) : HandCasual;
  const int cell_w = line * 144 / 42, cell_h = line * 3 / 2;

  HandCanvas canvas = {
    .width = cell_w * COLUMNS, .height = cell_h * ROWS, .bpp = bpp,
  };
  canvas.stride = (canvas.width * bpp + 7) / 8;
  canvas.data = calloc(canvas.stride, canvas.height);
  uint8_t *blank = calloc(canvas.stride, canvas.height);

  int most = 0;
  for (int i = 0; i < ROWS * COLUMNS; i++) {
    Hand hand;
    hand_random(&hand, care, seed + i / COLUMNS);
    const HandBox box = {
      .x = i % COLUMNS * cell_w, .width = cell_w,
      .baseline = i / COLUMNS * cell_h + line, .line = line,
    };
    HandPath path;
    hand_compose(&path, WORDS[(i + seed * 7) % WORD_COUNT], &hand, &box, seed * 1000 + i);
    // Only here so that the sanitizers get to see the eraser too.
    HandEraser eraser;
    hand_erase_start(&eraser, &path, line);
    while (hand_erase(&eraser, &canvas, blank, 25)) {
    }
    if (path.count > most) most = path.count;
    while (hand_ink(&path, &canvas, 25)) {
    }
  }
  fprintf(stderr, "most points: %d of %d\n", most, HAND_MAX_POINTS);

  printf("P5 %d %d 255\n", canvas.width, canvas.height);
  for (int y = 0; y < canvas.height; y++) {
    for (int x = 0; x < canvas.width; x++) {
      const uint8_t *row = canvas.data + y * canvas.stride;
      putchar(bpp == 1 ? (row[x >> 3] >> (x & 7) & 1) * 255
                       : (row[x >> 2] >> (6 - 2 * (x & 3)) & 3) * 85);
    }
  }
  free(canvas.data);
  free(blank);
}
