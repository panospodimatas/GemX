/* GemBSD -- GEM.PRG's display on DRM/KMS (display_kms.c, N12).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEM_DISPLAY_KMS_H
#define GEM_DISPLAY_KMS_H

int  kms_open(const char *dev, unsigned *w, unsigned *h);
void kms_close(void);
int  kms_active(void);
int  kms_fd(void);
void kms_event(void);
int  kms_copy(const uint8_t *src, unsigned w, unsigned h, unsigned pitch, struct gem_dirty *d, int all);

#endif
