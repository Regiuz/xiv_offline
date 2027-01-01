// Syntax-only probe for the same compiler environment inherited by Ninja.
#if !defined(_M_X64)
#error XIVHW Offline requires the x64 compiler. Open an x64 Native Tools Command Prompt.
#endif

#include <math.h>
#include <stdlib.h>
#include <vector>
#include <windows.h>
