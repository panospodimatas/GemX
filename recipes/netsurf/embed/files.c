/*
 * files.c - NetSurf's embedding (the NetBSD edition's N8c; first the bare-metal edition's): its fetch table
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A file's type is its name's; a resource: address is a file in
 * /System/share/netsurf (nsembed_init's resources), netsurf-gtk3's.
 * Paths and file: addresses are the core's POSIX file table's (the bare-metal edition's
 * own, with drive letters, is not needed here).
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "utils/utils.h"
#include "utils/corestrings.h"
#include "utils/file.h"
#include "utils/nsurl.h"
#include "utils/string.h"
#include "utils/url.h"
#include "netsurf/fetch.h"

#include "ot.h"

char ot_resources[256] = "/System/share/netsurf/";	/* the NetBSD edition's; nsembed_init's */
char ot_home[256] = "/tmp/";

/* ---- types and resources -------------------------------------------------------------------- */

static const char *ot_filetype(const char *path)
{
	static const struct { const char *ext, *type; } types[] = {
		{ "html", "text/html" }, { "htm", "text/html" }, { "shtml", "text/html" },
		{ "xhtml", "application/xhtml+xml" }, { "xht", "application/xhtml+xml" },
		{ "css", "text/css" }, { "txt", "text/plain" }, { "text", "text/plain" },
		{ "png", "image/png" }, { "jpg", "image/jpeg" }, { "jpeg", "image/jpeg" }, { "jpe", "image/jpeg" },
		{ "gif", "image/gif" }, { "bmp", "image/bmp" }, { "ico", "image/x-icon" },
		{ "svg", "image/svg+xml" }, { "xml", "text/xml" }, { "js", "application/javascript" },
		{ "json", "application/json" }, { "c", "text/plain" }, { "h", "text/plain" }, { "md", "text/plain" },
		{ "inf", "text/plain" }, { "ini", "text/plain" },
	};
	const char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
	size_t i;

	if (dot == NULL || (slash != NULL && dot < slash))
		return "text/plain";
	for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
		if (strcasecmp(dot + 1, types[i].ext) == 0)
			return types[i].type;
	return "application/octet-stream";
}

static struct nsurl *ot_get_resource_url(const char *path)
{
	char name[512];
	struct nsurl *url = NULL;

	if (strcmp(path, "favicon.ico") == 0) {
		nsurl_create("resource:favicon.png", &url);
		return url;
	}
	snprintf(name, sizeof(name), "%s%s", ot_resources, path);
	if (access(name, R_OK) != 0)
		return NULL;
	netsurf_path_to_nsurl(name, &url);	/* the core's file table's */
	return url;
}

struct gui_fetch_table ot_fetch_table = {
	.filetype = ot_filetype,
	.get_resource_url = ot_get_resource_url,
};
