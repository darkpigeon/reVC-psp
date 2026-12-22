// The Media Engine, the PSP's second CPU (pspme.cpp)
#pragma once
#include "pspmeshared.h"

// Starts it with entry as the function it runs. PSPME_OK or an error; call
// it before any of Sony's codecs are loaded (it restarts the Media Engine).
int pspMeStart(void *entry);
// Runs the function there with param and waits (the calling thread sleeps).
// The memory it reads must be written back from the cache before.
// slot: the kind of job, 0 sound, 1 bones, 2 poses, 3 shadows, 4 water.
int pspMeRun(void *param, int slot);
unsigned int pspMeCoreWord(void);	// for the log
unsigned int pspMeLastUs(void);	// the last job, from asking for it to seeing it done
extern volatile unsigned int pspMeRestarts;	// times it was started again (after sleep mode)

// Sony's codecs and pspMeRun take turns: held around either
void pspMeLock(void);
void pspMeUnlock(void);

// Characters' bones (me_bones, pspbones.cpp). Start: once the Media Engine
// runs. Submit: the frame is open, everyone has their pose. End: the scene
// is drawn; nothing reads the skeletons afterwards.
void pspBonesStart(void);
void pspBonesSubmit(void);
void pspBonesEnd(void);
void pspBonesLog(char *line, int size);	// for the "PROF" lines, "" when it's off
void pspSceneStart(void);	// shadows and water (me_shadows, me_water, pspscene.cpp)
void pspPosesStart(void);	// characters' poses (me_poses, pspposes.cpp)
