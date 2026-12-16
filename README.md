# Project 1: Interactive 2D Geometry

A textured square you can move, rotate and resize with the mouse, written in C++ with SDL3 and OpenGL 3.2 for CSCI 5607. The corners, edges, picking and the rotate and translate motors use 2D projective geometric algebra from the course's `pga.h`.

<p align="center">
  <img src="media/demo_basic.gif" alt="Moving, rotating and resizing the square" width="480">
</p>

## Controls

| Input | What it does |
|---|---|
| drag inside a shape | move it |
| drag an edge | rotate it |
| drag a corner | resize it |
| Shift + click | add a shape to the selection, or take it out |
| R | reset position, size and angle |
| N, Delete, A | new square, remove the selected shapes, select all |
| 3, 4 | selected shapes become triangles, squares |
| T, B, G | next texture, brightening on or off, next background color |
| Space | start or stop the animation |
| F, Esc | fullscreen, quit |

The keys that change shapes (3, 4, T) act on every shape when nothing is selected.

## Required features

**Move, rotate, resize.** Where you click decides the operation: a corner resizes, an edge rotates, anywhere else inside moves. The corner and edge zones reach a little outside the shape so they are easy to grab, and they shrink with the shape, so a small square can still be moved. Everything is measured from the moment of the click (position, angle and size at the click, plus how far the mouse has gone since), so nothing jumps when the button goes down.

**Texture from a PPM.** `loadImage()` reads ASCII (P3) PPM files, skips comment lines in the header, and checks the size and max value. PPM files start with the top row and OpenGL puts the first row it gets at the bottom, so the loader flips the rows to keep the image upright.

**Brightening without distorting colors.** Every pixel is scaled by 1.5, with the same factor on all three channels. For pixels where the brightest channel would pass 255, the factor is lowered just enough to fit. My first version clamped each channel separately, which changes the ratio between the channels, so bright areas shift color (the windows in the middle image turn cyan and white).

<p align="center">
  <img src="media/brighten.png" alt="Original, per-channel clamping, and the same factor per pixel" width="720">
</p>

**Reset.** R puts every shape back where it started, at its original size and angle.

## Extras

All six extra features are in.

1. **Keyboard changes the look.** T switches the texture (the checkerboard, Goldy, bricks, WALL-E), B turns the brightening on and off, and G changes the background color.
2. **Textured triangle.** 3 turns the selected shapes into textured equilateral triangles and 4 turns them back. Picking and dragging work the same for both, since they loop over however many corners and edges the shape has.
3. **Motion indicator.** Hovering highlights what a click would grab: the corner, the edge, or the outline. While dragging, a dashed ghost shows where the shape started, with a yellow arrow for a move, an arc around the center for a rotation, and arrows on the corner for a resize.
4. **Animation.** Space makes every shape drift and spin on its own, bouncing off the window edges. You can still grab a shape while the others keep moving.
5. **Multiple squares controlled together.** N adds squares, Shift+click selects several, and dragging any selected shape moves, rotates or resizes all of them at once, each around its own center.
6. **Any window shape.** The window can be resized or made fullscreen. The shorter side always spans -1 to 1, the drawing and the mouse use the same scale, and the squares stay square.

<p align="center">
  <img src="media/indicators.png" alt="The motion indicator for move, rotate and resize" width="720">
</p>

<p align="center">
  <img src="media/demo_extras.gif" alt="Adding squares, moving two at once, triangles, textures and the animation" width="480">
</p>

<p align="center">
  <img src="media/resize.png" alt="The same scene in a square, a wide and a tall window" width="720">
</p>

## Build and run

macOS with Homebrew SDL3:

```bash
clang -c glad/glad.c -o glad/glad.o
clang++ -std=c++17 -Wall squareStarter.cpp glad/glad.o \
  -I /opt/homebrew/include -L /opt/homebrew/lib \
  -lSDL3 -framework OpenGL \
  -o square
./square
```

Linux: `g++ -std=c++17 squareStarter.cpp glad/glad.c -o square $(pkg-config --cflags --libs sdl3)`

The textures (`test.ppm`, `goldy.ppm`, `brick.ppm`, `walle.ppm`) need to be in the folder you run it from.

## Difficulties Encountered

Installing SDL3 + OpenGL was the first step. Then I learned how to read **P3 PPM**s. The interactions were straightforward. I did some web browsing to get an idea how to brighten the image and I used linear brightness adjustment. Finally, packaging for submission took a few tries.

For the extras, the big change was going from one square stored in global variables to a list of shapes, so picking, dragging and drawing all loop over the shapes. The drag is measured on the shape I grabbed and then applied to every selected shape. Resizing the window only worked once the mouse and the drawing used the same scale, otherwise the clicks landed in the wrong place. Core profile OpenGL on macOS only draws 1 pixel wide lines, so the outlines and arrows are thin rectangles made of triangles.
