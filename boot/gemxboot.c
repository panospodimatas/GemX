/*
 * gemxboot.c - GemX's boot screen before the kernel: a UEFI program in front of each slot's kernel
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The firmware starts it through the slots' boot entries (Boot0A00: \EFI\GEMX\A.EFI, Boot0B00: B.EFI) or
 * its removable-media path (\EFI\BOOT\BOOTX64.EFI, BOOTAA64.EFI); the boot entries, BootNext and
 * BootOrder are the updater's as before (init/update.c).  It draws \EFI\GEMX\BOOT.IMG (tools/bootimage.py's
 * form: XRGB8888 in one zlib stream) on the firmware's screen (GOP, its current mode), fitted with its
 * aspect kept, nearest pixels, centred on black -- exactly as init/bootscreen.c does, so the picture stays
 * the same through the kernel's start (simpledrm keeps the firmware's framebuffer, fbcon's takeover is
 * deferred) until bootscreen draws it again.  Then it starts its kernel, named after itself, in its own
 * folder: A.EFI -> KERNELA.EFI, B.EFI -> KERNELB.EFI, any other name (the removable path) -> KERNEL.EFI --
 * or, started from a CD (X24a: the ISO's El Torito image; a CD-ROM node in its volume's device path),
 * KERNELCD.EFI when there is one: the live slot is read from the CD drive there, not by its partition's name.
 * If the picture cannot be read it starts the kernel all the same; if the kernel cannot, it returns the
 * error to the firmware, which goes on to its next entry (a trial's BootNext then falls back).
 *
 * X24d: on a disk, GemX's boot block (sector 40, init/update.c's; the one GemX's BIOS loader reads, X24e) has the
 * last word, for firmware that does not start GemX's boot entries -- a Mac's starts the disk's removable path, and
 * neither BootOrder nor BootNext moves it.  A slot once in the block is started whatever this program's name, and
 * taken off the block first (a trial that fails starts the first slot again); started through the removable path,
 * the block's slot first.  Their kernels are EFI\GEMX\KERNELA.EFI and KERNELB.EFI; with no block, or one it cannot
 * read, or a kernel not there, it starts the one named after itself as before.  The block is read through the
 * disk's Block IO (the volume's device path up to its partition's node), at its byte 20480 whatever the sector size.
 *
 * Freestanding: its own UEFI declarations (the specification's tables, only what is used) and its own
 * inflate (RFC 1950/1951), built by tools/efiboot.py with clang for x86_64/aarch64/i686-unknown-windows and
 * lld's PE linker (IA-32's UEFI too, X27e: UINTN and the status the size of a pointer).
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef __UINTPTR_TYPE__ uintn;
typedef uintn status_t;
typedef void *handle_t;
typedef u16 char16;

#define EFIAPI			/* (x86_64-unknown-windows: the Microsoft convention UEFI wants, by default) */
#define ERR(n)			(((uintn)1 << (sizeof(uintn) * 8 - 1)) | (n))
#define E_LOAD_ERROR		ERR(1)
#define E_NOT_FOUND		ERR(14)
#define E_OUT_OF_RESOURCES	ERR(9)

typedef struct { u32 a; u16 b, c; u8 d[8]; } guid_t;

struct table_header { u64 signature; u32 revision, header_size, crc32, reserved; };

struct text_out {
	void *reset;
	status_t (EFIAPI *output_string)(struct text_out *self, const char16 *s);
};

struct boot_services {
	struct table_header hdr;
	void *raise_tpl, *restore_tpl;
	void *allocate_pages, *free_pages, *get_memory_map;
	status_t (EFIAPI *allocate_pool)(u32 type, uintn size, void **buf);
	status_t (EFIAPI *free_pool)(void *buf);
	void *create_event, *set_timer, *wait_for_event, *signal_event, *close_event, *check_event;
	void *install_protocol_interface, *reinstall_protocol_interface, *uninstall_protocol_interface;
	status_t (EFIAPI *handle_protocol)(handle_t h, const guid_t *g, void **iface);
	void *reserved, *register_protocol_notify, *locate_handle;
	status_t (EFIAPI *locate_device_path)(const guid_t *g, u8 **path, handle_t *dev);
	void *install_configuration_table;
	status_t (EFIAPI *load_image)(u8 boot_policy, handle_t parent, void *path, void *src, uintn size, handle_t *img);
	status_t (EFIAPI *start_image)(handle_t img, uintn *exit_size, char16 **exit_data);
	void *exit, *unload_image, *exit_boot_services;
	void *get_next_monotonic_count, *stall, *set_watchdog_timer;
	void *connect_controller, *disconnect_controller;
	void *open_protocol, *close_protocol, *open_protocol_information;
	void *protocols_per_handle, *locate_handle_buffer;
	status_t (EFIAPI *locate_protocol)(const guid_t *g, void *registration, void **iface);
};

struct system_table {
	struct table_header hdr;
	char16 *firmware_vendor;
	u32 firmware_revision;
	handle_t console_in_handle;
	void *con_in;
	handle_t console_out_handle;
	struct text_out *con_out;
	handle_t standard_error_handle;
	void *std_err;
	struct runtime_services *runtime_services;
	struct boot_services *boot_services;
};

struct runtime_services {
	struct table_header hdr;
	void *get_time, *set_time, *get_wakeup_time, *set_wakeup_time;
	void *set_virtual_address_map, *convert_pointer;
	void *get_variable, *get_next_variable_name;
	status_t (EFIAPI *set_variable)(const char16 *name, const guid_t *g, u32 attrs, uintn size, void *data);
};
#define VAR_BOOT_RUNTIME	6		/* boot service and runtime access, not kept: gone at power-off */

struct loaded_image {
	u32 revision;
	handle_t parent;
	struct system_table *system_table;
	handle_t device;
	u8 *file_path;			/* a device path */
};

struct file {
	u64 revision;
	status_t (EFIAPI *open)(struct file *self, struct file **out, const char16 *name, u64 mode, u64 attrs);
	status_t (EFIAPI *close)(struct file *self);
	void *delete_;
	status_t (EFIAPI *read)(struct file *self, uintn *size, void *buf);
	void *write;
	status_t (EFIAPI *get_position)(struct file *self, u64 *pos);
	status_t (EFIAPI *set_position)(struct file *self, u64 pos);
};

struct simple_fs {
	u64 revision;
	status_t (EFIAPI *open_volume)(struct simple_fs *self, struct file **root);
};

struct gop_mode_info { u32 version, width, height, pixel_format, masks[4], pixels_per_line; };
struct gop_mode { u32 max_mode, mode; struct gop_mode_info *info; uintn size_of_info; u64 fb_base; uintn fb_size; };
struct gop {
	void *query_mode, *set_mode;
	status_t (EFIAPI *blt)(struct gop *self, void *buf, u32 op, uintn sx, uintn sy, uintn dx, uintn dy,
			       uintn w, uintn h, uintn delta);
	struct gop_mode *mode;
};
#define BLT_BUFFER_TO_VIDEO	2

struct block_media {
	u32 media_id;
	u8 removable, present, logical_partition, read_only, write_caching;
	u32 block_size, io_align;
	u64 last_block;
};
struct block_io {
	u64 revision;
	struct block_media *media;
	void *reset;
	status_t (EFIAPI *read_blocks)(struct block_io *self, u32 media_id, u64 lba, uintn size, void *buf);
	status_t (EFIAPI *write_blocks)(struct block_io *self, u32 media_id, u64 lba, uintn size, void *buf);
	status_t (EFIAPI *flush_blocks)(struct block_io *self);
};

static const guid_t LOADED_IMAGE = { 0x5b1b31a1, 0x9562, 0x11d2, { 0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static const guid_t SIMPLE_FS = { 0x964e5b22, 0x6459, 0x11d2, { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static const guid_t DEVICE_PATH = { 0x09576e91, 0x6d3f, 0x11d2, { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static const guid_t GOP = { 0x9042a9de, 0x23dc, 0x4a38, { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a } };
static const guid_t BLOCK_IO = { 0x964e5b21, 0x6459, 0x11d2, { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
/* GemX's own variables: GemXBoot-8a3c51e2-4d6b-4f0e-9b27-31c6e45a70d8 (init/bootscreen.c reads it) */
static const guid_t GEMX_VARS = { 0x8a3c51e2, 0x4d6b, 0x4f0e, { 0x9b, 0x27, 0x31, 0xc6, 0xe4, 0x5a, 0x70, 0xd8 } };

#define LOADER_DATA	2
#define FILE_READ	1ULL

static struct boot_services *bs;
static struct system_table *st;

/* the compiler may call these */
void *memset(void *d, int c, uintn n)
{
	u8 *p = d;
	while (n--)
		*p++ = (u8)c;
	return d;
}

void *memcpy(void *d, const void *s, uintn n)
{
	u8 *p = d;
	const u8 *q = s;
	while (n--)
		*p++ = *q++;
	return d;
}

static void *alloc(uintn n)
{
	void *p = 0;
	return bs->allocate_pool(LOADER_DATA, n, &p) ? 0 : p;
}

static void say(const char16 *s)
{
	if (st->con_out)
		st->con_out->output_string(st->con_out, s);
}

/* ---- inflate (RFC 1951): canonical Huffman codes decoded a bit at a time ---- */

struct inflate {
	const u8 *in;
	uintn inlen, inpos;
	u32 bitbuf;
	int bitcnt;
	u8 *out;
	uintn outlen, outpos;
	int bad;
};

struct huffman {
	u16 count[16];			/* codes of each length */
	u16 symbol[288];		/* the symbols, ordered by their codes */
};

static u32 bits(struct inflate *s, int n)
{
	u32 v = s->bitbuf;

	while (s->bitcnt < n) {
		if (s->inpos >= s->inlen) {
			s->bad = 1;
			return 0;
		}
		v |= (u32)s->in[s->inpos++] << s->bitcnt;
		s->bitcnt += 8;
	}
	s->bitbuf = v >> n;
	s->bitcnt -= n;
	return v & ((1u << n) - 1);
}

static int decode(struct inflate *s, const struct huffman *h)
{
	int code = 0, first = 0, index = 0;

	for (int len = 1; len <= 15; len++) {
		code |= (int)bits(s, 1);
		int count = h->count[len];
		if (code - count < first)
			return h->symbol[index + (code - first)];
		index += count;
		first = (first + count) << 1;
		code <<= 1;
	}
	s->bad = 1;
	return -1;
}

/* the code from the symbols' lengths: 0, or -1 (over-subscribed) */
static int build(struct huffman *h, const u16 *length, int n)
{
	u16 offs[16];
	int left = 1;

	memset(h->count, 0, sizeof(h->count));
	for (int i = 0; i < n; i++)
		h->count[length[i]]++;
	for (int len = 1; len <= 15; len++) {
		left = (left << 1) - h->count[len];
		if (left < 0)
			return -1;
	}
	offs[1] = 0;
	for (int len = 1; len < 15; len++)
		offs[len + 1] = (u16)(offs[len] + h->count[len]);
	for (int i = 0; i < n; i++)
		if (length[i])
			h->symbol[offs[length[i]]++] = (u16)i;
	return 0;
}

static const u16 LBASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99,
			       115, 131, 163, 195, 227, 258 };
static const u8 LEXT[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const u16 DBASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025,
			       1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const u8 DEXT[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12,
			     13, 13 };

static int codes(struct inflate *s, const struct huffman *lc, const struct huffman *dc)
{
	for (;;) {
		int sym = decode(s, lc);
		if (s->bad)
			return -1;
		if (sym < 256) {
			if (s->outpos >= s->outlen)
				return -1;
			s->out[s->outpos++] = (u8)sym;
		} else if (sym == 256) {
			return 0;
		} else {
			sym -= 257;
			if (sym >= 29)
				return -1;
			uintn len = LBASE[sym] + bits(s, LEXT[sym]);
			int ds = decode(s, dc);
			if (s->bad || ds < 0 || ds >= 30)
				return -1;
			uintn dist = DBASE[ds] + bits(s, DEXT[ds]);
			if (s->bad || dist > s->outpos || len > s->outlen - s->outpos)
				return -1;
			for (; len; len--, s->outpos++)
				s->out[s->outpos] = s->out[s->outpos - dist];
		}
	}
}

static struct huffman lencode, distcode;

static int fixed(struct inflate *s)
{
	u16 l[288];
	int i = 0;

	for (; i < 144; i++)
		l[i] = 8;
	for (; i < 256; i++)
		l[i] = 9;
	for (; i < 280; i++)
		l[i] = 7;
	for (; i < 288; i++)
		l[i] = 8;
	build(&lencode, l, 288);
	for (i = 0; i < 30; i++)
		l[i] = 5;
	build(&distcode, l, 30);
	return codes(s, &lencode, &distcode);
}

static int dynamic(struct inflate *s)
{
	static const u8 order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
	u16 l[320];
	int nlen = (int)bits(s, 5) + 257, ndist = (int)bits(s, 5) + 1, ncode = (int)bits(s, 4) + 4;

	if (s->bad || nlen > 286 || ndist > 30)
		return -1;
	memset(l, 0, sizeof(l));
	for (int i = 0; i < ncode; i++)
		l[order[i]] = (u16)bits(s, 3);
	if (build(&lencode, l, 19) != 0)
		return -1;
	for (int i = 0; i < nlen + ndist;) {
		int sym = decode(s, &lencode);
		if (s->bad || sym < 0)
			return -1;
		if (sym < 16) {
			l[i++] = (u16)sym;
			continue;
		}
		u16 v = 0;
		int rep;
		if (sym == 16) {
			if (!i)
				return -1;
			v = l[i - 1];
			rep = 3 + (int)bits(s, 2);
		} else if (sym == 17) {
			rep = 3 + (int)bits(s, 3);
		} else {
			rep = 11 + (int)bits(s, 7);
		}
		if (i + rep > nlen + ndist)
			return -1;
		while (rep--)
			l[i++] = v;
	}
	if (build(&lencode, l, nlen) != 0 || build(&distcode, l + nlen, ndist) != 0)
		return -1;
	return codes(s, &lencode, &distcode);
}

/* a zlib stream into OUT: the bytes written, or 0 */
static uintn inflate(const u8 *in, uintn inlen, u8 *out, uintn outlen)
{
	struct inflate s = { in + 2, inlen - 2, 0, 0, 0, out, outlen, 0, 0 };
	int last;

	if (inlen < 6 || (in[0] & 0x0f) != 8 || ((in[0] << 8) | in[1]) % 31)
		return 0;
	do {
		last = (int)bits(&s, 1);
		int type = (int)bits(&s, 2);
		if (s.bad)
			return 0;
		if (type == 0) {		/* stored */
			s.bitbuf = 0;
			s.bitcnt = 0;
			if (s.inpos + 4 > s.inlen)
				return 0;
			uintn len = s.in[s.inpos] | s.in[s.inpos + 1] << 8;
			s.inpos += 4;
			if (s.inpos + len > s.inlen || len > s.outlen - s.outpos)
				return 0;
			memcpy(s.out + s.outpos, s.in + s.inpos, len);
			s.inpos += len;
			s.outpos += len;
		} else if (type == 1 ? fixed(&s) : type == 2 ? dynamic(&s) : -1) {
			return 0;
		}
	} while (!last);
	return s.outpos;
}

/* ---- files on the volume this program came from ---- */

static void *read_file(struct file *root, const char16 *path, uintn *size)
{
	struct file *f;
	u64 end = 0;
	void *buf;

	if (root->open(root, &f, path, FILE_READ, 0))
		return 0;
	if (f->set_position(f, ~0ULL) || f->get_position(f, &end) || f->set_position(f, 0) || !end ||
	    !(buf = alloc((uintn)end))) {
		f->close(f);
		return 0;
	}
	*size = (uintn)end;
	if (f->read(f, size, buf) || *size != end) {
		bs->free_pool(buf);
		buf = 0;
	}
	f->close(f);
	return buf;
}

static u32 shown_w, shown_h;		/* the screen the picture was drawn on; 0 when it was not */

/* the picture fitted into the screen, as bootscreen fits it */
static void picture(struct file *root)
{
	struct gop *g;
	uintn size;

	if (bs->locate_protocol(&GOP, 0, (void **)&g) || !g || !g->mode || !g->mode->info)
		return;
	u8 *img = read_file(root, u"\\EFI\\GEMX\\BOOT.IMG", &size);
	if (!img)
		return;
	static const u8 magic[8] = { 'G', 'X', 'B', 'O', 'O', 'T', '1', 0 };
	for (int i = 0; i < 8; i++)
		if (size < 16 || img[i] != magic[i])
			return;
	u32 iw = img[8] | img[9] << 8 | img[10] << 16 | (u32)img[11] << 24;
	u32 ih = img[12] | img[13] << 8 | img[14] << 16 | (u32)img[15] << 24;
	u32 w = g->mode->info->width, h = g->mode->info->height;
	if (!iw || !ih || iw > 8192 || ih > 8192 || !w || !h)
		return;
	u32 *px = alloc((uintn)iw * ih * 4), *scr = alloc((uintn)w * h * 4);
	if (!px || !scr || inflate(img + 16, size - 16, (u8 *)px, (uintn)iw * ih * 4) != (uintn)iw * ih * 4)
		return;
	u32 dw = w, dh = (u32)((u64)ih * w / iw);
	if (dh > h) {
		dh = h;
		dw = (u32)((u64)iw * h / ih);
	}
	u32 ox = (w - dw) / 2, oy = (h - dh) / 2;
	for (u32 y = 0; y < h; y++) {
		u32 *row = scr + (uintn)y * w;
		if (y < oy || y >= oy + dh) {
			memset(row, 0, (uintn)w * 4);
			continue;
		}
		const u32 *src = px + (uintn)((u64)(y - oy) * ih / dh) * iw;
		for (u32 x = 0; x < w; x++)
			row[x] = x < ox || x >= ox + dw ? 0 : src[(u64)(x - ox) * iw / dw];
	}
	if (g->blt(g, scr, BLT_BUFFER_TO_VIDEO, 0, 0, 0, 0, w, h, 0) == 0) {	/* (BLT pixels: B, G, R, 0) */
		shown_w = w;
		shown_h = h;
	}
	bs->free_pool(scr);
	bs->free_pool(px);
	bs->free_pool(img);
}

/* what it did, for the running system (bootscreen's console line; the gates read it): the volatile
 * variable GemXBoot, "picture WxH, kernel PATH" or "no picture, kernel PATH", in ASCII */
static void note(const char16 *kernel)
{
	char s[300];
	int n = 0;
	const char *a = shown_w ? "picture " : "no picture, kernel ";

	while (*a)
		s[n++] = *a++;
	if (shown_w) {
		u32 v[2] = { shown_w, shown_h };
		for (int k = 0; k < 2; k++) {
			char d[10];
			int m = 0;
			do
				d[m++] = (char)('0' + v[k] % 10);
			while ((v[k] /= 10) && m < 10);
			while (m)
				s[n++] = d[--m];
			s[n++] = k ? ',' : 'x';
		}
		for (a = " kernel "; *a; )
			s[n++] = *a++;
	}
	while (*kernel && n < (int)sizeof(s) - 1)
		s[n++] = (char)*kernel++;
	st->runtime_services->set_variable(u"GemXBoot", &GEMX_VARS, VAR_BOOT_RUNTIME, (uintn)n, s);
}

/* ---- the kernel ---- */

static int upper(int c)
{
	return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static int same(const char16 *a, const char *b)
{
	while (*a && *b && upper(*a) == upper(*b))
		a++, b++;
	return !*a && !*b;
}

/* this program's file (its device path's file nodes, joined): the kernel's path next to it */
static int kernel_path(const u8 *dp, char16 *out, int max)
{
	int n = 0, slash = -1;

	for (; dp && !(dp[0] == 0x7f && dp[1] == 0xff); dp += dp[2] | dp[3] << 8) {
		int len = dp[2] | dp[3] << 8;
		if (len < 4)
			return -1;
		if (dp[0] != 4 || dp[1] != 4)			/* a file path node */
			continue;
		for (int i = 4; i + 1 < len; i += 2) {
			char16 c = (char16)(dp[i] | dp[i + 1] << 8);
			if (!c)
				break;
			if (n + 1 >= max)
				return -1;
			if (c == '/')
				c = '\\';
			if (!(c == '\\' && n && out[n - 1] == '\\'))
				out[n++] = c;
		}
	}
	out[n] = 0;
	for (int i = 0; i < n; i++)
		if (out[i] == '\\')
			slash = i;
	const char16 *name = out + slash + 1;
	const char *k = same(name, "A.EFI") ? "KERNELA.EFI" : same(name, "B.EFI") ? "KERNELB.EFI" : "KERNEL.EFI";
	n = slash + 1;
	while (*k && n + 1 < max)
		out[n++] = (char16)*k++;
	out[n] = 0;
	return *k ? -1 : 0;
}

/* the volume on a CD (a media device path's CD-ROM node, El Torito's boot image), not a disk's partition */
static int on_cd(handle_t device)
{
	u8 *dp = 0;

	if (bs->handle_protocol(device, &DEVICE_PATH, (void **)&dp) || !dp)
		return 0;
	for (; !(dp[0] == 0x7f && dp[1] == 0xff); dp += dp[2] | dp[3] << 8) {
		if ((dp[2] | dp[3] << 8) < 4)
			return 0;
		if (dp[0] == 4 && dp[1] == 2)
			return 1;
	}
	return 0;
}

/* the device's path with the kernel's file node: the path LoadImage records for it */
static void *file_device_path(handle_t device, const char16 *path)
{
	u8 *dp = 0, *p;
	uintn dlen = 0, plen = 0;

	if (bs->handle_protocol(device, &DEVICE_PATH, (void **)&dp) || !dp)
		return 0;
	for (p = dp; !(p[0] == 0x7f && p[1] == 0xff); p += p[2] | p[3] << 8)
		;
	dlen = (uintn)(p - dp);
	while (path[plen])
		plen++;
	uintn node = 4 + (plen + 1) * 2;
	u8 *out = alloc(dlen + node + 4);
	if (!out)
		return 0;
	memcpy(out, dp, dlen);
	p = out + dlen;
	p[0] = 4;
	p[1] = 4;
	p[2] = (u8)node;
	p[3] = (u8)(node >> 8);
	memcpy(p + 4, path, (plen + 1) * 2);
	p += node;
	p[0] = 0x7f;
	p[1] = 0xff;
	p[2] = 4;
	p[3] = 0;
	return out;
}

/* ---- the boot block (X24d) ---- */

#define BLOCK_AT	(40 * 512)	/* its place on the disk, bytes (init/update.c's BIOS_BLOCK_LBA) */

/* the disk the volume is a partition of: its device path up to the partition's node, that path's Block IO */
static struct block_io *volume_disk(handle_t device)
{
	u8 *dp = 0, *p, *copy, *q;
	handle_t h;
	struct block_io *b = 0;

	if (bs->handle_protocol(device, &DEVICE_PATH, (void **)&dp) || !dp)
		return 0;
	for (p = dp; !(p[0] == 0x7f && p[1] == 0xff) && p[0] != 4; p += p[2] | p[3] << 8)
		if ((p[2] | p[3] << 8) < 4)
			return 0;
	if (p[0] != 4 || p[1] != 1)		/* a hard drive's partition */
		return 0;
	uintn len = (uintn)(p - dp);
	if (!(copy = q = alloc(len + 4)))
		return 0;
	memcpy(copy, dp, len);
	copy[len] = 0x7f, copy[len + 1] = 0xff, copy[len + 2] = 4, copy[len + 3] = 0;
	if (bs->locate_device_path(&BLOCK_IO, &q, &h) || !(q[0] == 0x7f && q[1] == 0xff) ||
	    bs->handle_protocol(h, &BLOCK_IO, (void **)&b) || !b || !b->media || b->media->logical_partition)
		b = 0;
	bs->free_pool(copy);
	return b;
}

/* the slot the block says to start: its slot once, taken off it before (not started if that cannot be written:
 * it would be tried again and again), else, through the removable path (fallback), its slot first; -1 none */
static int block_slot(handle_t device, int fallback)
{
	struct block_io *b = volume_disk(device);
	int slot = -1;

	if (!b)
		return -1;
	u32 bsz = b->media->block_size, al = b->media->io_align > 1 ? b->media->io_align : 1;
	if (bsz < 512 || bsz > 65536 || (bsz & (bsz - 1)))
		return -1;
	u64 lba = BLOCK_AT / bsz;
	uintn at = BLOCK_AT % bsz;
	u8 *raw = alloc(bsz + al), *buf;
	if (!raw)
		return -1;
	buf = (u8 *)(((uintn)raw + al - 1) / al * al);
	static const char magic[8] = { 'G', 'E', 'M', 'X', 'B', 'O', 'O', 'T' };
	int ok = !b->read_blocks(b, b->media->media_id, lba, bsz, buf) && buf[at + 8] == 1;
	for (int i = 0; ok && i < 8; i++)
		ok = buf[at + i] == (u8)magic[i];
	if (ok) {
		u8 first = buf[at + 9], next = buf[at + 10];
		if (next <= 1) {
			buf[at + 10] = 0xff;
			if (!b->write_blocks(b, b->media->media_id, lba, bsz, buf)) {
				if (b->flush_blocks)
					b->flush_blocks(b);
				slot = next;
			}
		}
		if (slot < 0 && fallback && first <= 1)
			slot = first;
	}
	bs->free_pool(raw);
	return slot;
}

status_t efi_main(handle_t image, struct system_table *systab)
{
	struct loaded_image *li;
	struct simple_fs *fs;
	struct file *root;
	char16 path[256];
	uintn size;
	handle_t kernel;

	st = systab;
	bs = systab->boot_services;
	if (bs->handle_protocol(image, &LOADED_IMAGE, (void **)&li) ||
	    bs->handle_protocol(li->device, &SIMPLE_FS, (void **)&fs) || fs->open_volume(fs, &root)) {
		say(u"GemX: this volume cannot be read\r\n");
		return E_LOAD_ERROR;
	}
	picture(root);
	if (kernel_path(li->file_path, path, 256) != 0) {
		say(u"GemX: no kernel path\r\n");
		return E_NOT_FOUND;
	}
	void *k = 0;
	int n = 0, cd = on_cd(li->device);
	while (path[n])
		n++;
	if (!cd) {				/* X24d: the disk's boot block */
		int named = n >= 11 && (same(path + n - 11, "KERNELA.EFI") || same(path + n - 11, "KERNELB.EFI"));
		int s = block_slot(li->device, !named);
		if (s >= 0) {
			char16 bp[] = u"\\EFI\\GEMX\\KERNELA.EFI";
			bp[16] = (char16)('A' + s);
			if ((k = read_file(root, bp, &size)))
				for (n = 0; (path[n] = bp[n]); n++)
					;
		}
	}
	if (!k && cd && n >= 10 && same(path + n - 10, "KERNEL.EFI") && n + 2 < 256) {
		path[n - 4] = 'C', path[n - 3] = 'D', path[n - 2] = '.', path[n - 1] = 'E';
		path[n] = 'F', path[n + 1] = 'I', path[n + 2] = 0;	/* KERNEL.EFI -> KERNELCD.EFI */
		k = read_file(root, path, &size);
		if (!k)
			path[n - 4] = '.', path[n - 3] = 'E', path[n - 2] = 'F', path[n - 1] = 'I', path[n] = 0;
	}
	if (!k)
		k = read_file(root, path, &size);
	root->close(root);
	if (!k) {
		say(u"GemX: the kernel is missing: ");
		say(path);
		say(u"\r\n");
		return E_NOT_FOUND;
	}
	status_t r = bs->load_image(0, image, file_device_path(li->device, path), k, size, &kernel);
	if (r) {
		say(u"GemX: the kernel was refused\r\n");
		return r;
	}
	bs->free_pool(k);
	note(path);
	return bs->start_image(kernel, 0, 0);
}
