/* GemX (the NetBSD edition's) -- a bundle's signature checked: what APPINST and the Desktop share.  The bare-metal edition's
 * progs/appinst/appsign.c (C12) on NetBSD's OpenSSL (D9: libcrypto in place of mbedTLS; N9b).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * SIGN/ in a bundle, as tools/mkgbx.py makes it:
 *   MANIFEST       one line a file of the bundle (all but SIGN/'s own), sorted:
 *                  its SHA-256 in hex, two spaces, its path ('/' between names), LF
 *   MANIFEST.SIG   ECDSA P-256 over MANIFEST (SHA-256), DER
 *   SIGNER.PEM     the signer's public key, a PUBLIC KEY PEM
 * The bundle matches when the signature is MANIFEST's under SIGNER.PEM's key
 * and every file is in MANIFEST with its hash, and nothing listed is missing
 * (names compared without case, as GEMDOS does).  It is trusted when
 * SIGNER.PEM's key is one of the .PEM files in /System/GEM/share/keys (the
 * system's, on its read-only slot) or ~/.config/gemx/keys (the person's), compared as DER.
 */
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include "appinst.h"

#define PBUF        (PATH_MAX + 16)
#define MAX_MANIFEST (1024 * 1024)

#define SYSTEM_KEYS "/System/GEM/share/keys"
#define USER_KEYS   ".config/gemx/keys"          /* in HOME (N11b) */

struct entry {
    unsigned char hash[32];
    char         *path;
    int           seen;
};

struct check {
    struct entry *e;
    int           n;
    char         *why;
    size_t        wn;
};

/* a whole file into memory, NUL after it: its length into *len; NULL if not there or above max */
static unsigned char *slurp(const char *path, size_t max, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    unsigned char *buf = malloc(max + 1);
    size_t n = buf ? fread(buf, 1, max + 1, f) : 0;
    fclose(f);
    if (!buf || n > max) {
        free(buf);
        return NULL;
    }
    buf[n] = 0;
    *len = n;
    return buf;
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* MANIFEST's lines into c->e: 0, or -1 when one is not "HASH  PATH" */
static int parse_manifest(char *text, size_t len, struct check *c)
{
    int lines = 0;
    for (size_t k = 0; k < len; k++)
        lines += text[k] == '\n';
    if (!(c->e = calloc((size_t)lines + 1, sizeof(*c->e))))
        return -1;
    char *s = text, *end = text + len;
    while (s < end) {
        char *e = memchr(s, '\n', (size_t)(end - s));
        if (!e)
            return -1;                              /* every line ends with LF, as mkgbx.py writes */
        *e = 0;
        if (e - s < 67 || s[64] != ' ' || s[65] != ' ')
            return -1;
        struct entry *en = &c->e[c->n];
        for (int k = 0; k < 32; k++) {
            int hi = hexval(s[2 * k]), lo = hexval(s[2 * k + 1]);
            if (hi < 0 || lo < 0)
                return -1;
            en->hash[k] = (unsigned char)(hi << 4 | lo);
        }
        en->path = s + 66;
        c->n++;
        s = e + 1;
    }
    return 0;
}

/* a file's SHA-256 */
static int hash_file(const char *path, unsigned char out[32])
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    static unsigned char buf[16384];
    EVP_MD_CTX *sh = EVP_MD_CTX_new();
    int bad = !sh || !EVP_DigestInit_ex(sh, EVP_sha256(), NULL);
    size_t n;
    while (!bad && (n = fread(buf, 1, sizeof(buf), f)) > 0)
        bad = !EVP_DigestUpdate(sh, buf, n);
    bad |= ferror(f);
    fclose(f);
    unsigned int ol = 0;
    bad = bad || !EVP_DigestFinal_ex(sh, out, &ol) || ol != 32;
    EVP_MD_CTX_free(sh);
    return bad ? -1 : 0;
}

static int is_dir(const char *p)
{
    DIR *d = opendir(p);
    if (d)
        closedir(d);
    return d != NULL;
}

/* every file under dir (rel: its path in the bundle so far, '/' between names) against the manifest */
static int walk(const char *dir, const char *rel, struct check *c)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int rc = d ? AI_OK : AI_E_SIGN;
    while (rc == AI_OK && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (!rel[0] && !strcasecmp(e->d_name, "SIGN"))
            continue;                               /* the signature's own */
        char full[PBUF], r[PBUF];
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        snprintf(r, sizeof(r), "%s%s%s", rel, rel[0] ? "/" : "", e->d_name);
        if (is_dir(full)) {
            rc = walk(full, r, c);
            continue;
        }
        struct entry *en = NULL;
        for (int k = 0; k < c->n && !en; k++)
            if (!c->e[k].seen && !strcasecmp(c->e[k].path, r))
                en = &c->e[k];
        unsigned char h[32];
        if (!en || hash_file(full, h) || memcmp(h, en->hash, 32)) {
            snprintf(c->why, c->wn, "%s", r);
            rc = AI_E_SIGN;
            break;
        }
        en->seen = 1;
    }
    if (d)
        closedir(d);
    return rc;
}

/* a PUBLIC KEY PEM's key, as OpenSSL reads it: NULL if it is not one */
static EVP_PKEY *pem_key(const unsigned char *pem, size_t len)
{
    BIO *b = BIO_new_mem_buf(pem, (int)len);
    EVP_PKEY *k = b ? PEM_read_bio_PUBKEY(b, NULL, NULL, NULL) : NULL;
    BIO_free(b);
    return k;
}

/* a key's DER (SubjectPublicKeyInfo) into der: its length, or 0 */
static size_t key_der(EVP_PKEY *k, unsigned char *der, size_t n)
{
    int l = k ? i2d_PUBKEY(k, NULL) : 0;
    unsigned char *o = der;
    if (l <= 0 || (size_t)l > n)
        return 0;
    return i2d_PUBKEY(k, &o) == l ? (size_t)l : 0;
}

/* signer (der, len) is one of the trusted keys in folder dir */
static int trusted_in(const char *dir, const unsigned char *der, size_t len)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int found = 0;
    while (d && !found && (e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l < 4 || strcasecmp(e->d_name + l - 4, ".PEM"))
            continue;
        char p[PBUF];
        snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        size_t tl;
        unsigned char *t = slurp(p, 16384, &tl), kd[512];
        if (t) {
            EVP_PKEY *k = pem_key(t, tl);
            size_t kl = key_der(k, kd, sizeof(kd));
            found = kl && kl == len && !memcmp(kd, der, len);
            EVP_PKEY_free(k);
            free(t);
        }
    }
    if (d)
        closedir(d);
    return found;
}

static int trusted(const unsigned char *der, size_t len)
{
    char user[PBUF];
    const char *home = getenv("HOME");
    snprintf(user, sizeof(user), "%s/%s", home && home[0] ? home : "", USER_KEYS);
    return trusted_in(SYSTEM_KEYS, der, len) || (home && home[0] && trusted_in(user, der, len));
}

int ai_verify(const char *dir, char *why, size_t wn)
{
    char sign[PBUF], p[PBUF + 32];
    static char none[1];
    struct check c = { NULL, 0, why ? why : none, why ? wn : 1 };
    unsigned char *man = NULL, *sig = NULL, *pem = NULL, h[32], der[512];
    size_t ml = 0, sl = 0, pl = 0, dl;
    int rc = AI_E_SIGN;
    c.why[0] = 0;
    snprintf(sign, sizeof(sign), "%s/SIGN", dir);
    if (!is_dir(sign))
        return AI_UNSIGNED;
    snprintf(c.why, c.wn, "SIGN");
    snprintf(p, sizeof(p), "%s/MANIFEST", sign);
    man = slurp(p, MAX_MANIFEST, &ml);
    snprintf(p, sizeof(p), "%s/MANIFEST.SIG", sign);
    sig = slurp(p, 256, &sl);
    snprintf(p, sizeof(p), "%s/SIGNER.PEM", sign);
    pem = slurp(p, 16384, &pl);
    if (!man || !sig || !pem)
        goto out;
    /* the signature, MANIFEST's under SIGNER.PEM's key: ECDSA over its SHA-256 */
    EVP_PKEY *pk = pem_key(pem, pl);
    EVP_MD_CTX *vc = EVP_MD_CTX_new();
    int ok = pk && vc && EVP_PKEY_base_id(pk) == EVP_PKEY_EC &&
             EVP_DigestVerifyInit(vc, NULL, EVP_sha256(), NULL, pk) == 1 &&
             EVP_DigestVerify(vc, sig, sl, man, ml) == 1;
    EVP_MD_CTX_free(vc);
    dl = key_der(pk, der, sizeof(der));
    EVP_PKEY_free(pk);
    (void)h;
    if (!ok)
        goto out;
    /* every file, as MANIFEST lists it */
    snprintf(c.why, c.wn, "SIGN/MANIFEST");
    if (parse_manifest((char *)man, ml, &c)) {
        rc = c.e ? AI_E_SIGN : AI_E_MEM;
        goto out;
    }
    c.why[0] = 0;
    if ((rc = walk(dir, "", &c)) != AI_OK)
        goto out;
    for (int k = 0; k < c.n; k++)
        if (!c.e[k].seen) {
            snprintf(c.why, c.wn, "%s (missing)", c.e[k].path);
            rc = AI_E_SIGN;
            goto out;
        }
    rc = dl && trusted(der, dl) ? AI_OK : AI_UNTRUSTED;
out:
    free(c.e);
    free(man);
    free(sig);
    free(pem);
    return rc;
}
