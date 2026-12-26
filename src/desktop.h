#pragma once

// Keep the UI choice at the build boundary. Both front ends use the same
// excerpt records, search, PDF worker and model client.
#ifdef EXCERPT_USE_SDK
#include <tsukihana/windows.h>
namespace ExcerptUi = tsukihana::windows;
#else
#include "qt/runtime.h"
#include "qt/widgets.h"
#endif
