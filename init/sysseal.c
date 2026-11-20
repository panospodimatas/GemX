/*	sysseal.c - the system's signatures: what INIT and the updater trust (the NetBSD edition's N11; GemX X8c)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	On OpenSSL (libcrypto), as the Desktop's appsign.c checks a
 *	bundle's signature (N9b); see sysseal.h.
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

#include "sysseal.h"

unsigned char *
seal_slurp(const char *path, size_t max, size_t *len)
{
	FILE *f = fopen(path, "rb");
	unsigned char *buf;
	size_t n;

	if (f == NULL)
		return NULL;
	buf = malloc(max + 1);
	n = buf ? fread(buf, 1, max + 1, f) : 0;
	fclose(f);
	if (buf == NULL || n > max) {
		free(buf);
		return NULL;
	}
	buf[n] = 0;
	*len = n;
	return buf;
}

int
seal_own_keys(void)
{
	char line[256];
	FILE *f = fopen(SEAL_DEVELOPER_INF, "r");
	int on = 0;

	if (f == NULL)
		return 0;
	while (fgets(line, sizeof(line), f) != NULL) {
		char *k = line, *v, *e;
		while (*k == ' ' || *k == '\t')
			k++;
		if (*k == '#' || *k == ';' || (v = strchr(k, '=')) == NULL)
			continue;
		for (e = v; e > k && (e[-1] == ' ' || e[-1] == '\t'); e--)
			;
		*e = 0;
		for (v++; *v == ' ' || *v == '\t'; v++)
			;
		v[strcspn(v, " \t\r\n")] = 0;
		if (strcasecmp(k, "own_keys") == 0)
			on = strcasecmp(v, "yes") == 0 || strcasecmp(v, "on") == 0 || strcmp(v, "1") == 0;
	}
	fclose(f);
	return on;
}

/* a PUBLIC KEY PEM's key: NULL if it is not one */
static EVP_PKEY *
pem_key(const unsigned char *pem, size_t len)
{
	BIO *b = BIO_new_mem_buf(pem, (int)len);
	EVP_PKEY *k = b ? PEM_read_bio_PUBKEY(b, NULL, NULL, NULL) : NULL;

	BIO_free(b);
	return k;
}

/* a key's DER into der: its length, or 0 */
static size_t
key_der(EVP_PKEY *k, unsigned char *der, size_t n)
{
	int l = k ? i2d_PUBKEY(k, NULL) : 0;
	unsigned char *o = der;

	if (l <= 0 || (size_t)l > n)
		return 0;
	return i2d_PUBKEY(k, &o) == l ? (size_t)l : 0;
}

static int
check(EVP_PKEY *k, const void *data, size_t len, const void *sig, size_t siglen)
{
	EVP_MD_CTX *vc = EVP_MD_CTX_new();
	int ok = k != NULL && vc != NULL && EVP_PKEY_base_id(k) == EVP_PKEY_EC &&
	    EVP_DigestVerifyInit(vc, NULL, EVP_sha256(), NULL, k) == 1 &&
	    EVP_DigestVerify(vc, sig, siglen, data, len) == 1;

	EVP_MD_CTX_free(vc);
	return ok;
}

/* the trusted keys in a folder, each tried: SEAL_OK when one is the signer (or, without one, verifies) */
static int
in_folder(const char *dir, const void *data, size_t len, const void *sig, size_t siglen,
    const void *signer, size_t signer_len, int *known, char *who, size_t wn)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int rc = SEAL_UNTRUSTED;

	while (d != NULL && rc != SEAL_OK && (e = readdir(d)) != NULL) {
		size_t l = strlen(e->d_name), tl, kl;
		char p[PATH_MAX];
		unsigned char *t, kd[512];
		EVP_PKEY *k;

		if (l < 4 || strcasecmp(e->d_name + l - 4, ".PEM") != 0)
			continue;
		snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
		if ((t = seal_slurp(p, 16384, &tl)) == NULL)
			continue;
		k = pem_key(t, tl);
		kl = key_der(k, kd, sizeof(kd));
		if (kl != 0 && (signer == NULL || (kl == signer_len && memcmp(kd, signer, kl) == 0))) {
			if (signer != NULL)
				*known = 1;
			if (check(k, data, len, sig, siglen)) {
				rc = SEAL_OK;
				if (who != NULL)
					snprintf(who, wn, "%s", p);
			}
		}
		EVP_PKEY_free(k);
		free(t);
	}
	if (d != NULL)
		closedir(d);
	return rc;
}

int
seal_verify(const void *data, size_t len, const void *sig, size_t siglen,
    const void *signer, size_t signer_len, char *who, size_t wn)
{
	int known = 0;

	if (who != NULL && wn > 0)
		who[0] = 0;
	if (in_folder(SEAL_SYSTEM_KEYS, data, len, sig, siglen, signer, signer_len, &known, who, wn) == SEAL_OK)
		return SEAL_OK;
	if (seal_own_keys() &&
	    in_folder(SEAL_OWN_KEYS, data, len, sig, siglen, signer, signer_len, &known, who, wn) == SEAL_OK)
		return SEAL_OK;
	/* a named signer that is trusted but does not verify: the data was changed; else not trusted */
	if (signer != NULL)
		return known ? SEAL_BAD : SEAL_UNTRUSTED;
	return SEAL_BAD;
}

int
seal_verify_file(const char *path, const char *sig_path, char *who, size_t wn)
{
	size_t len, siglen;
	unsigned char *data = seal_slurp(path, 64 * 1024 * 1024, &len);
	unsigned char *sig = seal_slurp(sig_path, 512, &siglen);
	int rc = SEAL_BAD;

	if (data != NULL && sig != NULL)
		rc = seal_verify(data, len, sig, siglen, NULL, 0, who, wn);
	free(data);
	free(sig);
	return rc;
}
