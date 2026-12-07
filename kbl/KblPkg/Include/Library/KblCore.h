/** @file
  KBL core model - public interface.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_CORE_H_
#define KBL_CORE_H_

#include <Uefi.h>

/**
  Return the KBL version string, e.g. "0.1.0-scaffold".

  @return  Pointer to a static NUL-terminated ASCII string.
**/
CONST CHAR8 *
KblGetVersionString (
  VOID
  );

/**
  Return the KBL Store format version this build understands.

  @return  Store format version (0 = draft).
**/
UINT32
KblGetStoreFormatVersion (
  VOID
  );

#endif // KBL_CORE_H_
