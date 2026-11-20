/*	sysseal.h - the system's signatures: what INIT and the updater trust (the NetBSD edition's N11; GemX X8c)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	A signature is ECDSA P-256 over SHA-256, DER, as tools/p256.py makes it.
 *	The keys trusted for the system are the PUBLIC KEY PEMs (*.PEM) in
 *	/System/GEM/share/keys, on the read-only slot: GemX's; with the
 *	developer setting (/var/db/gem/DEVELOPER.INF, "own_keys = yes")
 *	also those in /var/db/gem/keys (Data, root's; GemX has no /usr/local): the user's own, so that a system
 *	the user built and signed can be installed and run (the plan's D14).
 */
#ifndef GEMX_SYSSEAL_H
#define GEMX_SYSSEAL_H

#include <stddef.h>

#define SEAL_SYSTEM_KEYS	"/System/GEM/share/keys"
#define SEAL_OWN_KEYS		"/var/db/gem/keys"
#define SEAL_DEVELOPER_INF	"/var/db/gem/DEVELOPER.INF"

#define SEAL_OK		0
#define SEAL_UNTRUSTED	1	/* signed by a key that is not trusted */
#define SEAL_BAD	2	/* the signature does not match the data */

/* the developer setting: DEVELOPER.INF's own_keys = yes */
int seal_own_keys(void);

/* data's signature: with signer (a key's DER, SubjectPublicKeyInfo), that key, which must be trusted;
 * without, any trusted key.  SEAL_OK and the key's file name in who (if who), or why not */
int seal_verify(const void *data, size_t len, const void *sig, size_t siglen,
    const void *signer, size_t signer_len, char *who, size_t wn);

/* a file and its signature file (FILE.sig): SEAL_OK, SEAL_BAD (also when either is not there) */
int seal_verify_file(const char *path, const char *sig_path, char *who, size_t wn);

/* a whole file into memory (NUL after it), its length into *len; NULL if not there or above max */
unsigned char *seal_slurp(const char *path, size_t max, size_t *len);

#endif
