// Pre-rendered MPEG-1 cutscene video playback on the PSP.
//
// Uses Dominic Szablewski's pl_mpeg (video-only MPEG-1 decoder) with a small
// extension on plm_video_t:
//   - int skip_b_frames;   (offset 0) when set, B-frames (picture_type == 3)
//                          are skipped instead of decoded to catch up with audio
//   - int skipped_frame;   (offset 4) set to 1 when the last decode skipped a B-frame
//
// Decoded YUV420 planes are drawn directly by the PSP GE via pspDrawYUV().

#if defined(PSP) && defined(RW_PSP)

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include "common.h"
#include "psptune.h"

extern "C" {
#define PL_MPEG_IMPLEMENTATION
#define PLM_NO_STDIO
// Note: pl_mpeg.h with the PSP B-frame skip patch (int skip_b_frames; int skipped_frame;
// at the top of plm_video_t, and a 128 KB streaming buffer) is required to build.
#include "pl_mpeg.h"
}

static plm_video_t *vid;
static plm_buffer_t *vidBuf;
static FILE *vidFile;
static plm_frame_t *curFrame;

static int listFrames;
static int totalFrames;
static int decodedFrames;
static float vidFps;

static unsigned int statLate;
static unsigned int statSkippedB;
static unsigned int statDecodeUs;
static unsigned int statDecodeCount;

#define VID_BUF_SIZE	(128 * 1024)

static void
vidReadMore(plm_buffer_t *buf, int needBytes)
{
	if(!vidFile || !buf)
		return;
	size_t bytePos = buf->bit_index >> 3;
	if(buf->length - bytePos >= (size_t)needBytes)
		return;
	if(bytePos > 0){
		if(bytePos < buf->length){
			memmove(buf->bytes, buf->bytes + bytePos, buf->length - bytePos);
			buf->length -= bytePos;
		}else{
			buf->length = 0;
		}
		buf->bit_index &= 7;
	}
	size_t space = buf->capacity - buf->length;
	if(space > 0){
		size_t n = fread(buf->bytes + buf->length, 1, space, vidFile);
		buf->length += n;
		if(n == 0)
			buf->has_ended = 1;
	}
}

static int
vidCaseCmp(const char *a, const char *b)
{
	while(*a && *b){
		int ca = (unsigned char)*a++;
		int cb = (unsigned char)*b++;
		if(ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
		if(cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
		if(ca != cb) return ca - cb;
	}
	return (unsigned char)*a - (unsigned char)*b;
}

bool
pspVideoOpen(const char *name)
{
	if(vid){
		plm_video_destroy(vid);
		vid = NULL;
	}

	// Look up the cutscene's duration in 30 Hz frames in cutscenes/list.txt
	FILE *lf = fopen("cutscenes/list.txt", "r");
	if(!lf){
		listFrames = 0;
		return false;
	}
	listFrames = 0;
	char line[64], entry[32];
	int frames = 0;
	while(fgets(line, sizeof(line), lf)){
		if(sscanf(line, "%31s %d", entry, &frames) == 2 && vidCaseCmp(entry, name) == 0){
			listFrames = frames;
			break;
		}
	}
	fclose(lf);
	if(listFrames <= 0)
		return false;

	char path[64];
	snprintf(path, sizeof(path), "cutscenes/%s.m1v", name);
	vidFile = fopen(path, "rb");
	if(!vidFile)
		return false;

	vidBuf = (plm_buffer_t*)memalign(64, sizeof(plm_buffer_t));
	memset(vidBuf, 0, sizeof(plm_buffer_t));
	vidBuf->capacity = VID_BUF_SIZE;
	vidBuf->free_when_done = 1;
	vidBuf->bytes = (uint8_t*)memalign(64, VID_BUF_SIZE);
	vidBuf->discard_read_bytes = 1;

	// Pre-fill buffer with 112 KB before parsing MPEG-1 sequence header
	vidReadMore(vidBuf, VID_BUF_SIZE - 16384);

	vid = plm_video_create_with_buffer(vidBuf, 1);
	int w = plm_video_get_width(vid);
	int h = plm_video_get_height(vid);
	if(!plm_video_has_header(vid) || w > 512 || h > 256 || (w & 31) != 0 || (h & 15) != 0){
		debug("video %s: not an MPEG-1 stream the GE can draw\n", path);
		if(vid){
			plm_video_destroy(vid);
			vid = NULL;
		}
		vidBuf = NULL;
		if(vidFile){
			fclose(vidFile);
			vidFile = NULL;
		}
		return false;
	}

	double fps = plm_video_get_framerate(vid);
	vidFps = (float)fps;
	if(vidFps < 10.0f || vidFps > 60.0f)
		vidFps = 24.0f;
	totalFrames = (int)((float)listFrames * (vidFps * (1.0f / 30.0f)));
	curFrame = NULL;
	decodedFrames = 0;
	statLate = 0;
	statSkippedB = 0;
	statDecodeUs = 0;
	statDecodeCount = 0;
	vid->skip_b_frames = 0;

	debug("video %s: %dx%d %.0f fps, %d frames\n", path, w, h, (double)vidFps, totalFrames);
	return true;
}

void
pspVideoClose(void)
{
	if(vid){
		unsigned int avgUs = statDecodeCount ? (statDecodeUs / statDecodeCount) : 0;
		debug("video closed after %d of %d frames, %d late, %d B left out, decoding %d us a frame\n",
			decodedFrames, totalFrames, statLate, statSkippedB, avgUs);
		plm_video_destroy(vid);
		vid = NULL;
	}
	if(vidFile){
		fclose(vidFile);
		vidFile = NULL;
	}
	vidBuf = NULL;
	curFrame = NULL;
}

bool
pspVideoActive(void)
{
	return vid != NULL;
}

float
pspVideoDuration(void)
{
	return (float)listFrames * (1.0f / 30.0f);
}

void
pspVideoStep(float sec)
{
	if(!vid)
		return;
	int target = (int)(sec * vidFps);
	if(target >= totalFrames)
		target = totalFrames - 1;

	vidReadMore(vidBuf, 96 * 1024);

	vid->skip_b_frames = (decodedFrames < target - 1);
	if(decodedFrames > target)
		return;

	// Decode at most 2 frames per game tick to catch up smoothly without hitching
	for(int n = 0; n < 2; n++){
		unsigned int t0 = sceKernelGetSystemTimeLow();
		plm_frame_t *f = plm_video_decode(vid);
		unsigned int t1 = sceKernelGetSystemTimeLow();
		statDecodeUs += t1 - t0;
		statDecodeCount++;
		if(!f){
			if(decodedFrames <= target)
				statLate++;
			return;
		}
		if(vid->skipped_frame)
			statSkippedB++;
		curFrame = f;
		decodedFrames++;
		if(decodedFrames > target)
			return;
	}
	statLate++;
}

void
pspVideoDraw(void)
{
	if(!vid || !curFrame)
		return;
	// Letterboxed widescreen playback on the 480x272 PSP screen (y=22..230)
	pspDrawYUV(curFrame->y.data, curFrame->cb.data, curFrame->cr.data,
		curFrame->y.width, curFrame->y.height, 0, 22, 480, 208);
}

#endif
