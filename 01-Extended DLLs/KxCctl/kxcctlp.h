#pragma once

#define COMCTL6_MANIFEST_ID		100

#ifndef RC_INVOKED
#include "buildcfg.h"
#include <KexComm.h>
#include <KexDll.h>
#include <CommCtrl.h>

EXTERN PKEX_PROCESS_DATA KexData;
EXTERN HMODULE CctlDllHandle;
#endif
