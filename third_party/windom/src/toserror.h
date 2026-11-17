/*
 * WinDom: a high level GEM library
 * Copyright (c) 1997-2006 windom authors (see AUTHORS file)
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307 USA
 *
 * $Source: /cvsroot/windom/windom/src/toserror.h,v $
 * Module : definition of TOS error (based on Atari Compendium)
 *
 * CVS info:
 *   $Author: bercegeay $
 *   $Date: 2006/01/03 13:52:35 $
 *   $Revision: 1.6 $
 */

#ifndef __TOSERROR
#define __TOSERROR

/* error codes unified for all libc 
 * (except sozobonx that already has included xdlibs/errno.h
 *  which is similar to this toserror.h)
 */

#ifndef __SOZOBONX__

#ifndef E_OK
#define E_OK	0		/* No error */
#endif

/* BIOS errors (-1 to -31) */ 

#ifndef ERROR
#define ERROR	-1		/* Generic error */
#endif
#ifndef EDRVNR
#define EDRVNR	-2		/* Drive not ready */
#endif
#ifndef EUNCMD
#define EUNCMD	-3		/* Unknown command */
#endif
#ifndef E_CRC
#define E_CRC	-4		/* CRC error */
#endif
#ifndef EBADRQ
#define EBADRQ	-5		/* Bad request */
#endif
#ifndef E_SEEK
#define E_SEEK	-6 		/* Seek error */
#endif
#ifndef EMEDIA
#define EMEDIA	-7 		/* Unknown media */
#endif
#ifndef ESECNF
#define ESECNF	-8		/* Sector not found */
#endif
#ifndef EPAPER
#define EPAPER	-9		/* Out of paper */
#endif
#ifndef EWRITF
#define EWRITF	-10 	/* Write fault */
#endif
#ifndef EREADF
#define EREADF	-11 	/* Read fault */
#endif
#ifndef EWRPRO
#define EWRPRO	-12 	/* Device is write protected */
#endif
#ifndef E_CHNG
#define E_CHNG	-14 	/* Media change detected */
#endif
#ifndef EUNDEV
#define EUNDEV	-15		/* Unknown device */
#endif
#ifndef EBADSF
#define EBADSF	-16		/* Bad sectors on format */
#endif
#ifndef EOTHER
#define EOTHER	-17		/* Insert other disk (request) */
#endif

/* GEMDOS errors (from -32) */
 
#ifndef EINVFN
#define EINVFN	-32		/* Invalid function */
#endif
#ifndef ENOSYS
#define ENOSYS	-32		/* Invalid function */
#endif
#ifndef EFILNF
#define EFILNF	-33		/* File not found */
#endif
#ifndef EPTHNF
#define EPTHNF	-34		/* Path not found */
#endif
#ifndef ENHNDL
#define ENHNDL	-35		/* No more handles */
#endif
#ifndef EACCDN
#define EACCDN	-36 	/* Acces denied */
#endif
#ifndef EIHNDL
#define EIHNDL	-37 	/* Invalid handle */
#endif
#ifndef ENSMEM
#define ENSMEM	-39		/* Insufficient memory */
#endif
#ifndef EIMBA
#define EIMBA	-40 	/* Invalid memory block address */
#endif
#ifndef EDRIVE
#define EDRIVE	-46		/* Invalid drive specification */
#endif
#ifndef ENSAME
#define ENSAME	-47		/* Cross device rename */
#endif
#ifndef ENMFIL
#define ENMFIL	-49		/* No more files */
#endif
#ifndef ELOCKED
#define ELOCKED -58		/* Record is already locked */
#endif
#ifndef ENSLOCK
#define ENSLOCK -59		/* Invalid lock removal request */
#endif
#ifndef ERANGE
#define ERANGE	-64		/* Range error */
#endif
#ifndef ENAMETOOLONG
#define ENAMETOOLONG	ERANGE
#endif
#ifndef EINTRN
#define EINTRN	-65		/* Internal error */
#endif
#ifndef EPLFMT
#define EPLFMT	-66		/* Invalid program load format */
#endif
#ifndef EGSBF
#define EGSBF	-67		/* Memory block growth failure */
#endif
#ifndef ELOOP
#define ELOOP 	-80 	/* Too many symbolic links */
#endif
#ifndef EMOUNT
#define EMOUNT	-200	/* Mount point crossed */
#endif

#else  /* __SOZOBONX__ */

/* constants needed by windom, but missing in xdlibs */
#ifndef ENOSYS
#define ENOSYS	-32		/* Invalid function */
#endif

#endif /* __SOZOBONX__ */

#endif
