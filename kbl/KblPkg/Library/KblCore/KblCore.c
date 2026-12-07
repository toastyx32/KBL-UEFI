/** @file
  KBL core model - version and store format constants.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/KblCore.h>
#include <Library/DebugLib.h>

STATIC CONST CHAR8  mKblVersion[]        = "0.1.0-scaffold";
STATIC CONST UINT32 mKblStoreFormatVersion = 0;

CONST CHAR8 *
KblGetVersionString (
  VOID
  )
{
  return mKblVersion;
}

UINT32
KblGetStoreFormatVersion (
  VOID
  )
{
  return mKblStoreFormatVersion;
}
