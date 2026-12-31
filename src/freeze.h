#pragma once
#include "patch.h"

/* Corrects the loop that freezes the game. */
patch_result_t freeze_fix(pid_t pid);
