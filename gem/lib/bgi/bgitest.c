/* OpenTOS's G10c BGITEST.PRG (OpenTOS C9b6e): Turbo C's BGI over GEM, as a
 * Turbo C 2.01 program draws.  Built by otcc -mcompat=turboc -lgraphics;
 * tests/qemu/gem64.py runs it from the console and photographs it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Draws, in the window's coordinates: a red bar 20,20-119,69 in a yellow
 * rectangle 10,10-129,79; a white circle at 200,50 of radius 30 flood-
 * filled blue; "BGI on OpenTOS" in white at 20,100; a hatched bar
 * 150,100-249,139 in light green; then waits for a key and ends.
 */
#include <graphics.h>
#include <conio.h>
#include <stdio.h>
#include <stdlib.h>

main()
{
    int gd = DETECT, gm, err, k;
    initgraph(&gd, &gm, "C:\\TC\\BGI");
    err = graphresult();
    if (err != grOk) {
        printf("BGITEST: %s\n", grapherrormsg(err));
        return 1;
    }
    printf("BGITEST: %s, %s, %d by %d, %d colours\n", getdrivername(), getmodename(gm), getmaxx() + 1,
           getmaxy() + 1, getmaxcolor() + 1);
    setcolor(YELLOW);
    rectangle(10, 10, 129, 79);
    setfillstyle(SOLID_FILL, RED);
    bar(20, 20, 119, 69);
    setcolor(WHITE);
    circle(200, 50, 30);
    setfillstyle(SOLID_FILL, BLUE);
    floodfill(200, 50, WHITE);
    settextstyle(DEFAULT_FONT, HORIZ_DIR, 1);
    outtextxy(20, 100, "BGI on OpenTOS");
    setfillstyle(HATCH_FILL, LIGHTGREEN);
    bar(150, 100, 249, 139);
    k = getch();
    closegraph();
    printf("BGITEST: key %d, done\n", k);
    return 0;
}
