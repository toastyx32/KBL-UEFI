// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * kbl-init - KBL initramfs shim (scaffold).
 *
 * Runs as PID 1 from the concatenated Android initramfs (rdinit=/kbl-init),
 * maps the selected KBL slot's images, then execs Android's /init.
 *
 * Nothing here touches storage yet: the scaffold logs and execs /init so it is
 * safe to boot while the mapping code is developed behind tests.
 */

#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <linux/loop.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define KBL_LOG(fmt, ...) \
  fprintf(stderr, "[kbl-init] " fmt "\n", ##__VA_ARGS__)

/*
 * Attach an image file to a free loop device.
 *
 * Returns the loop index (>= 0) or -1. The caller owns the returned device
 * until it detaches it (LOOP_CLR_FD) or execs the next init.
 */
static int
KblLoopAttach (
  const char  *ImagePath
  )
{
  int  Control;
  int  ImageFd;
  int  LoopFd;
  int  Index;
  char Node[64];

  Control = open ("/dev/loop-control", O_RDWR | O_CLOEXEC);
  if (Control < 0) {
    KBL_LOG ("no /dev/loop-control: %s", strerror (errno));
    return -1;
  }

  Index = ioctl (Control, LOOP_CTL_GET_FREE);
  close (Control);
  if (Index < 0) {
    KBL_LOG ("LOOP_CTL_GET_FREE failed: %s", strerror (errno));
    return -1;
  }

  snprintf (Node, sizeof (Node), "/dev/loop%d", Index);
  LoopFd = open (Node, O_RDWR | O_CLOEXEC);
  if (LoopFd < 0) {
    KBL_LOG ("open %s: %s", Node, strerror (errno));
    return -1;
  }

  ImageFd = open (ImagePath, O_RDONLY | O_CLOEXEC);
  if (ImageFd < 0) {
    KBL_LOG ("open %s: %s", ImagePath, strerror (errno));
    close (LoopFd);
    return -1;
  }

  if (ioctl (LoopFd, LOOP_SET_FD, ImageFd) < 0) {
    KBL_LOG ("LOOP_SET_FD %s: %s", ImagePath, strerror (errno));
    close (ImageFd);
    close (LoopFd);
    return -1;
  }

  close (ImageFd);
  close (LoopFd);
  KBL_LOG ("mapped %s -> %s", ImagePath, Node);
  return Index;
}

/*
 * TODO(kbl):
 *   - read the KBL slot id from the kernel command line (kbl.slot=<id>)
 *   - mount the KBL Store (ext4) read-only on /mnt/kbl
 *   - loop-attach OS/<slot>/super.img, DATA/<slot>/data.img, metadata, vbmeta
 *   - create /dev/block/by-name/{super,userdata,metadata,vbmeta} symlinks
 *   - patch/point fstab entries (encryption flags removed for v1)
 *   - load matching kernel modules from /lib/modules when loop/dm are modules
 *   - on failure: drop to a shell (or reboot to KBL Recovery), never a boot loop
 */
static void
KblMapSelectedSlot (
  void
  )
{
  KBL_LOG ("slot mapping not implemented in this scaffold");
}

int
main (
  int   Argc,
  char  *Argv[]
  )
{
  (void)Argc;

  if (getpid () != 1) {
    KBL_LOG ("must run as PID 1");
    return EXIT_FAILURE;
  }

  KBL_LOG ("KBL init shim scaffold");
  KblMapSelectedSlot ();

  /*
   * Hand over to Android's own init. argv[0] is preserved as /init so the
   * first-stage init behaves exactly as on a stock boot.
   */
  Argv[0] = (char *)"/init";
  execv ("/init", Argv);

  KBL_LOG ("exec /init failed: %s", strerror (errno));
  return EXIT_FAILURE;
}
