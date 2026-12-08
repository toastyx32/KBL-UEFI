// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * libkblflash - redirect block-device accesses to KBL slot images.
 *
 * Some recovery install scripts write directly to raw block devices:
 *
 *   dd if=system.img of=/dev/block/by-name/super
 *   package_extract_file("boot.img", "/dev/block/by-name/boot")
 *
 * In a KBL split system those partitions must never be touched. This
 * LD_PRELOAD interposer redirects opens of configured paths (matched by
 * suffix, e.g. "by-name/super") to files inside the KBL Store, and fakes the
 * block ioctls (BLKGETSIZE64, BLKGETSIZE, BLKSSZGET) for the redirected
 * regular file.
 *
 * Config (KBLFLASH_CONFIG), one mapping per line, '#' comments:
 *
 *   by-name/super=/mnt/kbl/OS/lineage-21/super.img
 *   by-name/boot=/mnt/kbl/OS/lineage-21/boot.img
 *
 * Default is fail-closed: if a mapping matches but the target image is
 * missing, the open fails instead of falling back to the stock partition.
 * Set KBLFLASH_FALLBACK=1 to allow the fallback (debug only).
 *
 * This is a second line of defence. The primary mechanism is the device-node
 * bind mount in init/kbl-recovery-init.sh, which also covers statically linked
 * binaries that LD_PRELOAD cannot hook.
 */

#define _GNU_SOURCE

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <unistd.h>

#define KBL_MAX_MAPS   32
#define KBL_MAX_KEY    192
#define KBL_MAX_TARGET 512

typedef struct {
  char    Key[KBL_MAX_KEY];
  char    Target[KBL_MAX_TARGET];
} KBL_MAP;

static KBL_MAP  mMap[KBL_MAX_MAPS];
static size_t   mMapCount;
static int      mFallback;
static int      mLoaded;

/* Raw syscalls: config loading must not recurse through the hooks. */
static int
RawOpen (
  const char  *Path,
  int         Flags,
  mode_t      Mode
  )
{
  return (int)syscall (SYS_openat, AT_FDCWD, Path, Flags, Mode);
}

static int
RawAccess (
  const char  *Path
  )
{
  return (int)syscall (SYS_faccessat, AT_FDCWD, Path, F_OK, 0);
}

static void
KblLoadConfig (
  void
  )
{
  const char  *Path;
  const char  *Fallback;
  char        Buffer[4096];
  int         Fd;
  ssize_t     Got;
  char        *Line;
  char        *Next;

  if (mLoaded) {
    return;
  }
  mLoaded = 1;

  Fallback  = getenv ("KBLFLASH_FALLBACK");
  mFallback = (Fallback != NULL && Fallback[0] != '0') ? 1 : 0;

  Path = getenv ("KBLFLASH_CONFIG");
  if (Path == NULL) {
    return;
  }

  Fd = RawOpen (Path, O_RDONLY, 0);
  if (Fd < 0) {
    return;
  }
  Got = read (Fd, Buffer, sizeof (Buffer) - 1);
  close (Fd);
  if (Got <= 0) {
    return;
  }
  Buffer[Got] = '\0';

  Line = Buffer;
  while (Line != NULL && *Line != '\0') {
    char  *Equals;

    Next = Line + strcspn (Line, "\n");
    if (*Next == '\n') {
      *Next++ = '\0';
    } else {
      Next = NULL;
    }
    while (*Line == ' ' || *Line == '\t') {
      Line++;
    }
    if (*Line == '\0' || *Line == '#') {
      Line = Next;
      continue;
    }
    Equals = strchr (Line, '=');
    if (Equals != NULL && mMapCount < KBL_MAX_MAPS) {
      *Equals = '\0';
      if (strlen (Line) < KBL_MAX_KEY && strlen (Equals + 1) < KBL_MAX_TARGET) {
        strcpy (mMap[mMapCount].Key, Line);
        strcpy (mMap[mMapCount].Target, Equals + 1);
        mMapCount++;
      }
    }
    Line = Next;
  }
}

/*
 * Match a path against the mappings.
 * Returns 1 and fills Target, 0 for no match, -1 to fail the open.
 */
static int
KblResolve (
  const char  *Path,
  char        *Target,
  size_t      TargetSize
  )
{
  size_t  Index;
  size_t  PathLen;

  KblLoadConfig ();
  if (Path == NULL) {
    return 0;
  }
  PathLen = strlen (Path);

  for (Index = 0; Index < mMapCount; Index++) {
    size_t  KeyLen;

    KeyLen = strlen (mMap[Index].Key);
    if (KeyLen == 0 || PathLen < KeyLen) {
      continue;
    }
    if (strcmp (Path + PathLen - KeyLen, mMap[Index].Key) != 0) {
      continue;
    }
    if (PathLen != KeyLen && Path[PathLen - KeyLen - 1] != '/') {
      continue;
    }

    if (RawAccess (mMap[Index].Target) != 0) {
      if (!mFallback) {
        dprintf (2, "[kblflash] %s -> %s: target missing, refusing to fall back\n", Path, mMap[Index].Target);
        errno = ENOENT;
        return -1;
      }
      dprintf (2, "[kblflash] %s -> %s: target missing, falling back\n", Path, mMap[Index].Target);
      return 0;
    }

    snprintf (Target, TargetSize, "%s", mMap[Index].Target);
    dprintf (2, "[kblflash] redirect %s -> %s\n", Path, Target);
    return 1;
  }

  return 0;
}

#define KBL_RESOLVE_OR_FAIL(Path, Buf, FallbackCall)             \
  do {                                                          \
    int  _r = KblResolve ((Path), (Buf), sizeof (Buf));          \
    if (_r < 0) {                                               \
      return -1;                                                \
    }                                                           \
    if (_r > 0) {                                               \
      (Path) = (Buf);                                           \
    }                                                           \
    return FallbackCall;                                        \
  } while (0)

int
open (
  const char  *Path,
  int         Flags,
  ...
  )
{
  static int (*RealOpen) (const char *, int, ...);
  char   Resolved[KBL_MAX_TARGET];
  mode_t Mode;

  if (RealOpen == NULL) {
    RealOpen = dlsym (RTLD_NEXT, "open");
  }

  Mode = 0;
  if ((Flags & O_CREAT) != 0) {
    va_list  Args;

    va_start (Args, Flags);
    Mode = (mode_t)va_arg (Args, int);
    va_end (Args);
  }

  KBL_RESOLVE_OR_FAIL (Path, Resolved, RealOpen (Path, Flags, Mode));
}

int
openat (
  int         DirFd,
  const char  *Path,
  int         Flags,
  ...
  )
{
  static int (*RealOpenat) (int, const char *, int, ...);
  char   Resolved[KBL_MAX_TARGET];
  mode_t Mode;

  if (RealOpenat == NULL) {
    RealOpenat = dlsym (RTLD_NEXT, "openat");
  }

  Mode = 0;
  if ((Flags & O_CREAT) != 0) {
    va_list  Args;

    va_start (Args, Flags);
    Mode = (mode_t)va_arg (Args, int);
    va_end (Args);
  }

  KBL_RESOLVE_OR_FAIL (Path, Resolved, RealOpenat (DirFd, Path, Flags, Mode));
}

FILE *
fopen (
  const char  *Path,
  const char  *Mode
  )
{
  static FILE *(*RealFopen) (const char *, const char *);
  char  Resolved[KBL_MAX_TARGET];
  int   Result;

  if (RealFopen == NULL) {
    RealFopen = dlsym (RTLD_NEXT, "fopen");
  }
  Result = KblResolve (Path, Resolved, sizeof (Resolved));
  if (Result < 0) {
    return NULL;
  }
  if (Result > 0) {
    Path = Resolved;
  }
  return RealFopen (Path, Mode);
}

int
stat (
  const char   *Path,
  struct stat  *Buf
  )
{
  static int (*RealStat) (const char *, struct stat *);
  char  Resolved[KBL_MAX_TARGET];

  if (RealStat == NULL) {
    RealStat = dlsym (RTLD_NEXT, "stat");
  }
  KBL_RESOLVE_OR_FAIL (Path, Resolved, RealStat (Path, Buf));
}

int
access (
  const char  *Path,
  int         Mode
  )
{
  static int (*RealAccess) (const char *, int);
  char  Resolved[KBL_MAX_TARGET];

  if (RealAccess == NULL) {
    RealAccess = dlsym (RTLD_NEXT, "access");
  }
  KBL_RESOLVE_OR_FAIL (Path, Resolved, RealAccess (Path, Mode));
}

#if defined (__BIONIC__)
#define KBL_IOCTL_REQUEST  int
__attribute__ ((overloadable))
#else
#define KBL_IOCTL_REQUEST  unsigned long
#endif
int
ioctl (
  int                Fd,
  KBL_IOCTL_REQUEST  Request,
  ...
  )
{
  static int (*RealIoctl) (int, KBL_IOCTL_REQUEST, ...);
  struct stat  St;
  void         *Arg;
  va_list      Args;
  unsigned long Req;

  if (RealIoctl == NULL) {
    RealIoctl = dlsym (RTLD_NEXT, "ioctl");
  }

  va_start (Args, Request);
  Arg = va_arg (Args, void *);
  va_end (Args);

  // Bionic declares the request as int; compare as a 32-bit unsigned value.
  Req = (unsigned long)(unsigned int)Request;

  // Only fake block ioctls for redirected regular files; real block devices
  // pass through untouched.
  if ((Req == BLKGETSIZE64 || Req == BLKGETSIZE || Req == BLKSSZGET) &&
      fstat (Fd, &St) == 0 && S_ISREG (St.st_mode))
  {
    switch (Req) {
      case BLKGETSIZE64:
        *(uint64_t *)Arg = (uint64_t)St.st_size;
        return 0;
      case BLKGETSIZE:
        *(unsigned long *)Arg = (unsigned long)(St.st_size / 512);
        return 0;
      case BLKSSZGET:
        *(int *)Arg = 512;
        return 0;
      default:
        break;
    }
  }

  return RealIoctl (Fd, Request, Arg);
}
