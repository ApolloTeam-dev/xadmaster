#include "rar.hpp"

#ifndef XAD_CLIENT // xad: it only asks about existing files.
#include "uicommon.cpp"
#endif

#ifdef SILENT
#include "uisilent.cpp"
#else




#include "uiconsole.cpp"

#endif
