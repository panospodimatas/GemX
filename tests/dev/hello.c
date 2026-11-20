/* hello.c - the dev0 gate's C program, built on GemX by its developer component (the NetBSD edition's N9f; GemX X9e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <string.h>

static int sum(int n)
{
    int s = 0;
    for (int k = 1; k <= n; k++)
        s += k;
    return s;
}

int main(int argc, char **argv)
{
    printf("HELLO: built on GemX, sum(100) = %d, %s\n", sum(100), argc > 1 ? argv[1] : "no argument");
    return strcmp("GemX", "GemX");
}
