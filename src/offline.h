#pragma once
#include "patch.h"

/* Makes the network functions answer "no network" at once. Can be called again:
   only the libraries loaded since the last call are patched. "done" remembers
   them and starts at 0. PATCH_LATER: some libraries are not loaded yet. */
patch_result_t offline_mode(pid_t pid, uint32_t *done);
