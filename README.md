# Handwritten

A Pebble watchface that writes the time out in words, in handwriting it makes
up as it goes.

| Pebble Time 2 | Pebble Round 2 | Pebble 2 Duo | Pebble Time | Time Round |
|---|---|---|---|---|
| ![emery](screenshots/2.0/emery.png) | ![gabbro](screenshots/2.0/gabbro.png) | ![flint](screenshots/2.0/flint.png) | ![basalt](screenshots/2.0/basalt.png) | ![chalk](screenshots/2.0/chalk.png) |

It runs on every Pebble: aplite, basalt, chalk, diorite, emery, flint and
gabbro.

## How the handwriting works

There are no fonts or pictures of words. Everything is generated on the watch
by `src/c/hand.c`, in about 6 KB of integer-only code:

1. Each letter is a skeleton of a few pen positions. Some have two shapes.
2. Every hour the watch invents a *hand*: slant, width, loops, roundness, nib
   size, pen pressure, messiness, and which letter shapes it prefers.
3. Each word is strung together from its letters, with random variation in
   every letter and pen position, then i's are dotted and t's are crossed.
4. A spline through those points is inked in writing order, so you see the word
   being written. Colour watches get antialiased edges.

Sloppiness is mostly speed: a hurried hand cuts corners, shrinks letters towards
the end of a word, arches off the line, and overshoots its t bars and tails.

A word is redrawn from its random seed, so the lines that are not changing stay
exactly as they were written.

## Settings

- **White background**
- **Handwriting**: neat, casual, sloppy, doctor's scrawl, or random, which picks
  from the styles you leave ticked for every new hand
- **Erase old words**: rub words out before writing new ones
- **Double wrist flick**: flick twice to write the time again in a new hand

## Build

With the [Pebble SDK](https://developer.repebble.com/sdk/) 4.44 or newer:

```text
pebble build
pebble install --emulator emery
```

To tune the lettering without a watch, render a sheet of samples on your PC:

```text
gcc -O2 -Isrc/c tools/preview.c src/c/hand.c -o preview
./preview 1 57 > sheet.pgm
```

## Credits

Fork of [Handwritten](https://github.com/etiennovski/Handwritten) by
etiennovski and contributors.
