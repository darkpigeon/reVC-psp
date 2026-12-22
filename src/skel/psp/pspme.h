// The Media Engine, the PSP's second CPU (pspme.cpp)
#pragma once
#include "pspmeshared.h"

// Starts it with entry as the function it runs. PSPME_OK or an error; call
// it before any of Sony's codecs are loaded (it restarts the Media Engine).
int pspMeStart(void *entry);
// Runs the function there with param and waits (the calling thread sleeps).
// The memory it reads must be written back from the cache before.
int pspMeRun(void *param);
unsigned int pspMeCoreWord(void);	// for the log

// Sony's codecs and pspMeRun take turns: held around either
void pspMeLock(void);
void pspMeUnlock(void);
