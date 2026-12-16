/* libudev.h - the part of libudev's interface lsusb uses, for gemx-udev-ids.c (X28g)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_LIBUDEV_H
#define GEMX_LIBUDEV_H

struct udev;
struct udev_hwdb;
struct udev_list_entry;

struct udev *udev_new(void);
struct udev *udev_unref(struct udev *udev);
struct udev_hwdb *udev_hwdb_new(struct udev *udev);
struct udev_hwdb *udev_hwdb_unref(struct udev_hwdb *hwdb);
struct udev_list_entry *udev_hwdb_get_properties_list_entry(struct udev_hwdb *hwdb, const char *modalias,
							    unsigned flags);
struct udev_list_entry *udev_list_entry_get_next(struct udev_list_entry *entry);
const char *udev_list_entry_get_name(struct udev_list_entry *entry);
const char *udev_list_entry_get_value(struct udev_list_entry *entry);

#define udev_list_entry_foreach(entry, first) \
	for (entry = (first); entry; entry = udev_list_entry_get_next(entry))

#endif
