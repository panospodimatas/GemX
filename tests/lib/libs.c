/* libs.c - the lib0 gate's program (X4; the NetBSD edition's N5 test): the libraries in /System/lib
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * From the bare-metal edition's tests/sdk/cairotest.c, by way of the NetBSD edition: pixman alone; cairo's
 * image surfaces in RGB16_565 and ARGB32, read back pixel by pixel; one
 * glyph of Noto Sans through FreeType and cairo_ft_font_face_create_for_ft_face;
 * a page of the PDF surface (its streams zlib's); fribidi_log2vis on Hebrew
 * and on Arabic beside Latin; libcurl: its features (OpenSSL, zlib, IPv6, the
 * threaded resolver), a file: URL, a refused connection, and OpenSSL's
 * certificate bundle (/etc/ssl/cert.pem).  With "net": an HTTPS request
 * with the bundle verifying the server (skipped when there is no network).
 * Prints "LIB: ok ..." for each check, "LIB: every check passed" and returns
 * 13 when all pass.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <pixman.h>
#include <cairo.h>
#include <cairo-ft.h>
#include <cairo-pdf.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <fribidi.h>
#include <curl/curl.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>

#define FONT "/System/Fonts/NOTOSANS.TTF"

static int failures;

static void check(int ok, const char *what)
{
	if (ok)
		printf("LIB: ok %s\n", what);
	else {
		printf("LIB: FAILED %s\n", what);
		failures++;
	}
}

static uint32_t argb_at(cairo_surface_t *s, int x, int y)
{
	const unsigned char *d = cairo_image_surface_get_data(s);
	return *(const uint32_t *)(d + y * cairo_image_surface_get_stride(s) + x * 4);
}

static void pixman(void)
{
	uint32_t bits[16 * 16];
	pixman_image_t *img;
	pixman_color_t red = { 0xffff, 0, 0, 0xffff };
	pixman_rectangle16_t r = { 4, 4, 8, 8 };
	char what[64];

	snprintf(what, sizeof what, "pixman %s", pixman_version_string());
	check(pixman_version() >= PIXMAN_VERSION_ENCODE(0, 46, 0), what);
	memset(bits, 0, sizeof bits);
	img = pixman_image_create_bits(PIXMAN_a8r8g8b8, 16, 16, bits, 16 * 4);
	check(img != NULL, "pixman_image_create_bits a8r8g8b8 16x16");
	if (!img)
		return;
	check(pixman_image_fill_rectangles(PIXMAN_OP_SRC, img, &red, 1, &r), "pixman_image_fill_rectangles");
	check(bits[5 * 16 + 5] == 0xffff0000 && bits[1 * 16 + 1] == 0, "pixman: red inside, clear outside");
	pixman_image_unref(img);
}

static void rgb565(void)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB16_565, 64, 32);
	cairo_t *cr = cairo_create(s);
	const unsigned char *d;
	int stride;

	check(cairo_surface_status(s) == CAIRO_STATUS_SUCCESS, "RGB16_565 surface 64x32");
	cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_paint(cr);
	cairo_set_source_rgb(cr, 1, 0, 0);
	cairo_rectangle(cr, 8, 8, 16, 16);
	cairo_fill(cr);
	check(cairo_status(cr) == CAIRO_STATUS_SUCCESS, "RGB16_565 fill");
	cairo_surface_flush(s);
	d = cairo_image_surface_get_data(s);
	stride = cairo_image_surface_get_stride(s);
	check(*(const uint16_t *)(d + 10 * stride + 10 * 2) == 0xF800, "RGB16_565 red inside the rectangle");
	check(*(const uint16_t *)(d + 4 * stride + 40 * 2) == 0x0000, "RGB16_565 black outside it");
	cairo_destroy(cr);
	cairo_surface_destroy(s);
}

static void argb32(void)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 64, 64);
	cairo_t *cr = cairo_create(s);

	check(cairo_surface_status(s) == CAIRO_STATUS_SUCCESS, "ARGB32 surface 64x64");
	cairo_set_source_rgb(cr, 0, 1, 0);
	cairo_rectangle(cr, 4, 4, 8, 8);
	cairo_fill(cr);
	cairo_set_source_rgb(cr, 0, 0, 1);
	cairo_set_line_width(cr, 1);
	cairo_move_to(cr, 0, 32.5);
	cairo_line_to(cr, 64, 32.5);
	cairo_stroke(cr);
	check(cairo_status(cr) == CAIRO_STATUS_SUCCESS, "ARGB32 fill and stroke");
	cairo_surface_flush(s);
	check(argb_at(s, 5, 5) == 0xFF00FF00, "ARGB32 green rectangle");
	check(argb_at(s, 10, 32) == 0xFF0000FF, "ARGB32 blue line");
	check(argb_at(s, 40, 10) == 0, "ARGB32 transparent elsewhere");
	cairo_destroy(cr);
	cairo_surface_destroy(s);
}

static void done_face(void *face)
{
	FT_Done_Face((FT_Face)face);
}

static void glyph(void)
{
	static const cairo_user_data_key_t key;
	FT_Library ft;
	FT_Face face = NULL;
	FT_Int maj, min, pat;
	cairo_font_face_t *ff;
	cairo_surface_t *s;
	cairo_t *cr;
	cairo_glyph_t g;
	int x, y, inked = 0;
	char what[160];

	if (FT_Init_FreeType(&ft)) {
		check(0, "FT_Init_FreeType");
		return;
	}
	FT_Library_Version(ft, &maj, &min, &pat);
	snprintf(what, sizeof what, "FreeType %d.%d.%d", maj, min, pat);
	check(maj == 2 && min == 14, what);
	if (FT_New_Face(ft, FONT, 0, &face) != 0)
		face = NULL;
	check(face != NULL, "FT_New_Face " FONT);
	if (!face)
		return;
	ff = cairo_ft_font_face_create_for_ft_face(face, 0);
	check(cairo_font_face_status(ff) == CAIRO_STATUS_SUCCESS, "cairo_ft_font_face_create_for_ft_face");
	cairo_font_face_set_user_data(ff, &key, face, done_face);
	s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 48, 48);
	cr = cairo_create(s);
	cairo_set_font_face(cr, ff);
	cairo_set_font_size(cr, 32);
	cairo_set_source_rgb(cr, 1, 1, 1);
	g.index = FT_Get_Char_Index(face, 'A');
	g.x = 8;
	g.y = 38;
	check(g.index != 0, "the face has an A");
	cairo_show_glyphs(cr, &g, 1);
	check(cairo_status(cr) == CAIRO_STATUS_SUCCESS, "cairo_show_glyphs");
	cairo_surface_flush(s);
	for (y = 0; y < 48; y++)
		for (x = 0; x < 48; x++)
			inked += argb_at(s, x, y) != 0;
	snprintf(what, sizeof what, "the glyph inked %d of 2304 pixels", inked);
	check(inked > 40 && inked < 2000, what);
	cairo_destroy(cr);
	cairo_surface_destroy(s);
	cairo_font_face_destroy(ff);
}

static void pdf(void)
{
	static const char path[] = "/tmp/libs-test.pdf";
	cairo_surface_t *s = cairo_pdf_surface_create(path, 200, 100);
	cairo_t *cr = cairo_create(s);
	char head[8] = {0};
	long size = 0;
	FILE *f;

	cairo_set_source_rgb(cr, 0.2, 0.4, 0.8);
	cairo_rectangle(cr, 10, 10, 180, 80);
	cairo_fill(cr);
	cairo_show_page(cr);
	cairo_destroy(cr);
	cairo_surface_finish(s);
	check(cairo_surface_status(s) == CAIRO_STATUS_SUCCESS, "PDF surface, one page");
	cairo_surface_destroy(s);
	f = fopen(path, "rb");
	if (f) {
		if (fread(head, 1, 5, f) != 5)
			head[0] = 0;
		fseek(f, 0, SEEK_END);
		size = ftell(f);
		fclose(f);
	}
	check(f && memcmp(head, "%PDF-", 5) == 0 && size > 200, "PDF file written (/tmp/libs-test.pdf)");
	unlink(path);
}

static void bidi(void)
{
	/* shalom, logical order: shin lamed vav final-mem */
	static const FriBidiChar heb[] = { 0x05E9, 0x05DC, 0x05D5, 0x05DD };
	static const FriBidiChar heb_vis[] = { 0x05DD, 0x05D5, 0x05DC, 0x05E9 };
	/* "abc " then salam (seen lam alef meem), in UTF-8 */
	static const char mixed[] = "abc \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85";
	FriBidiChar in[16], out[16];
	FriBidiParType dir = FRIBIDI_PAR_ON;
	FriBidiStrIndex n;
	FriBidiLevel max;
	char what[96];

	snprintf(what, sizeof what, "FriBidi %.*s", (int)strcspn(fribidi_version_info, "\n"),
	    fribidi_version_info);
	check(strstr(fribidi_version_info, ") " FRIBIDI_VERSION "\n") != NULL, what);
	max = fribidi_log2vis(heb, 4, &dir, out, NULL, NULL, NULL);
	check(max != 0 && dir == FRIBIDI_PAR_RTL, "fribidi_log2vis: Hebrew is right-to-left");
	check(memcmp(out, heb_vis, sizeof heb_vis) == 0, "fribidi_log2vis: Hebrew reordered");
	n = fribidi_charset_to_unicode(FRIBIDI_CHAR_SET_UTF8, mixed, (FriBidiStrIndex)strlen(mixed), in);
	check(n == 8, "fribidi_charset_to_unicode: UTF-8, 8 characters");
	dir = FRIBIDI_PAR_ON;
	max = fribidi_log2vis(in, n, &dir, out, NULL, NULL, NULL);
	check(max != 0 && dir == FRIBIDI_PAR_LTR, "fribidi_log2vis: Latin first, left-to-right");
	check(memcmp(out, in, 4 * sizeof(FriBidiChar)) == 0, "fribidi_log2vis: the Latin part in place");
	check(out[4] != in[4] && out[7] != in[7] && out[4] >= 0x0600, "fribidi_log2vis: the Arabic part reordered");
}

struct buf {
	char data[256];
	size_t len;
};

static size_t collect(char *p, size_t size, size_t n, void *arg)
{
	struct buf *b = arg;
	size_t k = size * n;

	if (k > sizeof b->data - 1 - b->len)
		k = sizeof b->data - 1 - b->len;
	memcpy(b->data + b->len, p, k);
	b->len += k;
	b->data[b->len] = 0;
	return size * n;
}

static int has_protocol(const curl_version_info_data *v, const char *name)
{
	const char *const *p;

	for (p = v->protocols; *p; p++)
		if (strcmp(*p, name) == 0)
			return 1;
	return 0;
}

static void curl(int net)
{
	const curl_version_info_data *v;
	char what[200];
	struct buf b = { "", 0 };
	CURL *c;
	CURLcode rc;
	FILE *f;
	X509_STORE *store;
	int n;
	long code = 0;

	check(curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK, "curl_global_init");
	v = curl_version_info(CURLVERSION_NOW);
	snprintf(what, sizeof what, "libcurl %s, %s, zlib %s", v->version, v->ssl_version ? v->ssl_version : "no TLS",
	    v->libz_version ? v->libz_version : "none");
	check(strcmp(v->version, "8.23.0") == 0 && v->ssl_version && strncmp(v->ssl_version, "OpenSSL/3", 9) == 0 &&
	    v->libz_version, what);
	check((v->features & (CURL_VERSION_SSL | CURL_VERSION_LIBZ | CURL_VERSION_IPV6 | CURL_VERSION_ASYNCHDNS |
	    CURL_VERSION_UNIX_SOCKETS | CURL_VERSION_THREADSAFE)) == (CURL_VERSION_SSL | CURL_VERSION_LIBZ |
	    CURL_VERSION_IPV6 | CURL_VERSION_ASYNCHDNS | CURL_VERSION_UNIX_SOCKETS | CURL_VERSION_THREADSAFE),
	    "libcurl features: SSL, libz, IPv6, AsynchDNS, UnixSockets, threadsafe");
	check(has_protocol(v, "https") && has_protocol(v, "ftp") && has_protocol(v, "file") && !has_protocol(v, "ldap"),
	    "libcurl protocols: https, ftp, file; no ldap");

	/* file: */
	f = fopen("/tmp/libs-curl.txt", "w");
	if (f) {
		fputs("GemX curl file test\n", f);
		fclose(f);
	}
	c = curl_easy_init();
	curl_easy_setopt(c, CURLOPT_URL, "file:///tmp/libs-curl.txt");
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, collect);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
	rc = curl_easy_perform(c);
	check(rc == CURLE_OK && strcmp(b.data, "GemX curl file test\n") == 0, "curl: a file: URL read back");
	curl_easy_cleanup(c);
	unlink("/tmp/libs-curl.txt");

	/* nothing listens on 127.0.0.1:1 */
	c = curl_easy_init();
	curl_easy_setopt(c, CURLOPT_URL, "https://127.0.0.1:1/");
	rc = curl_easy_perform(c);
	snprintf(what, sizeof what, "curl: https://127.0.0.1:1/ refused (%s)", curl_easy_strerror(rc));
	check(rc == CURLE_COULDNT_CONNECT, what);
	curl_easy_cleanup(c);

	/* the certificates OpenSSL and curl use */
	store = X509_STORE_new();
	n = store && X509_STORE_load_file(store, "/etc/ssl/cert.pem") == 1 ?
	    sk_X509_OBJECT_num(X509_STORE_get0_objects(store)) : 0;
	snprintf(what, sizeof what, "/etc/ssl/cert.pem: %d certificates", n);
	check(n >= 100, what);
	X509_STORE_free(store);

	if (net) {
		c = curl_easy_init();
		curl_easy_setopt(c, CURLOPT_URL, "https://curl.se/");
		curl_easy_setopt(c, CURLOPT_NOBODY, 1L);
		curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
		rc = curl_easy_perform(c);
		curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
		if (rc == CURLE_COULDNT_RESOLVE_HOST || rc == CURLE_COULDNT_CONNECT || rc == CURLE_OPERATION_TIMEDOUT)
			printf("LIB: skipped HTTPS to curl.se (%s)\n", curl_easy_strerror(rc));
		else {
			snprintf(what, sizeof what, "curl: HTTPS to curl.se, the server verified (%s, HTTP %ld)",
			    curl_easy_strerror(rc), code);
			check(rc == CURLE_OK && code >= 200 && code < 400, what);
		}
		curl_easy_cleanup(c);
	}
	curl_global_cleanup();
}

int main(int argc, char **argv)
{
	int net = argc > 1 && strcmp(argv[1], "net") == 0;

	printf("LIB: cairo %s\n", cairo_version_string());
	pixman();
	rgb565();
	argb32();
	glyph();
	pdf();
	bidi();
	curl(net);
	if (failures) {
		printf("LIB: %d checks failed\n", failures);
		return 1;
	}
	printf("LIB: every check passed\n");
	return 13;
}
