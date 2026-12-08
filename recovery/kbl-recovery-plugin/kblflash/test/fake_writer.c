// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Test helper: pretends to be a recovery install script writing to a raw
 * block device. Prints the size reported by BLKGETSIZE64, then writes the
 * payload.
 */

#define _GNU_SOURCE

#include <fcntl.h>
#include <linux/fs.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

int
main (
  int   Argc,
  char  *Argv[]
  )
{
  int                 Fd;
  unsigned long long  Size;
  ssize_t             Written;

  if (Argc != 3) {
    fprintf (stderr, "usage: %s TARGET PAYLOAD\n", Argv[0]);
    return 64;
  }

  Fd = open (Argv[1], O_RDWR);
  if (Fd < 0) {
    perror ("open");
    return 2;
  }

  Size = 0;
  if (ioctl (Fd, BLKGETSIZE64, &Size) == 0) {
    printf ("size=%llu\n", Size);
  } else {
    perror ("ioctl(BLKGETSIZE64)");
  }

  Written = write (Fd, Argv[2], strlen (Argv[2]));
  if (Written < 0) {
    perror ("write");
    close (Fd);
    return 3;
  }
  fsync (Fd);
  close (Fd);
  printf ("wrote %zd bytes to %s\n", Written, Argv[1]);
  return 0;
}
