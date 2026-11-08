#pragma once
#include "music_core.h"
// Called only by the network task; returns false on any failed/uncertain step.
bool playOnSonos(const music::Selection& selection);
