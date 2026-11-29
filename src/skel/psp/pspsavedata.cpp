// Save games in ms0:/PSP/SAVEDATA/REVC00001SLOTn using direct filesystem I/O
// (no sceUtilitySavedata utility dialogs or 320 KB save buffer allocations).
//
// The game itself keeps reading and writing userfiles/GTAVCsfN.b; this file
// mirrors those into ms0:/PSP/SAVEDATA/REVC00001SLOTn/DATA.BIN along with a
// standard PARAM.SFO and ICON0.PNG so saves show up in the XMB and can be
// copied or deleted there:
//  - at startup, each slot is restored from SAVEDATA into userfiles
//    (a slot deleted in the XMB disappears from the game too)
//  - after the game saves a slot it is stored into SAVEDATA
//  - deleting a slot in the game removes the slot directory from SAVEDATA
// Existing userfiles saves are moved into SAVEDATA the first time.

#if defined PSP && defined RW_PSP && !defined N3DS

#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pspicon0.h"

extern void pspLog(const char *str);
void pspSaveDetail(char *out, int size);	// psp.cpp

#define SAVE_GAMENAME	"REVC00001"
#define SAVE_FILENAME	"DATA.BIN"
#define NUM_SLOTS	8
#define MAX_SAVE_SIZE	(320*1024)
#define MIGRATED_MARK	"userfiles/savedata.txt"

static void
logf(const char *fmt, int a, int b)
{
	char buf[128];
	snprintf(buf, sizeof(buf), fmt, a, b);
	pspLog(buf);
}

static void
localName(char *out, int slot)	// slot 0..7
{
	sprintf(out, "userfiles/GTAVCsf%d.b", slot+1);
}

static void
saveDir(char *out, int slot)	// slot 0..7
{
	sprintf(out, "ms0:/PSP/SAVEDATA/" SAVE_GAMENAME "SLOT%d", slot+1);
}

static bool
fileExists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

static int
copyFile(const char *src, const char *dst)
{
	FILE *in = fopen(src, "rb");
	if(in == NULL)
		return -1;
	FILE *out = fopen(dst, "wb");
	if(out == NULL){
		fclose(in);
		return -1;
	}
	static unsigned char buf[16384];
	int total = 0;
	size_t n;
	while((n = fread(buf, 1, sizeof(buf), in)) > 0){
		if(fwrite(buf, 1, n, out) != n){
			fclose(in);
			fclose(out);
			remove(dst);
			return -1;
		}
		total += (int)n;
	}
	fclose(in);
	if(fclose(out) != 0){
		remove(dst);
		return -1;
	}
	return total;
}

// save title from the save file: a UTF-16 name at offset 4
static void
saveTitle(char *out, int outSize, const unsigned char *data, int size, int slot)
{
	char name[25];
	int n = 0;
	for(int i = 0; i < 24 && 4 + i*2 + 1 < size; i++){
		unsigned c = data[4 + i*2] | data[4 + i*2 + 1]<<8;
		if(c == 0)
			break;
		name[n++] = (c >= 32 && c < 127) ? (char)c : '?';
	}
	name[n] = '\0';
	if(slot < 0)
		snprintf(out, outSize, "%s", n > 0 ? name : "Vice City");
	else if(n > 0)
		snprintf(out, outSize, "Slot %d - %s", slot+1, name);
	else
		snprintf(out, outSize, "Slot %d", slot+1);
}

static void
writeU16(unsigned char *p, unsigned int v)
{
	p[0] = v & 0xFF;
	p[1] = (v >> 8) & 0xFF;
}

static void
writeU32(unsigned char *p, unsigned int v)
{
	p[0] = v & 0xFF;
	p[1] = (v >> 8) & 0xFF;
	p[2] = (v >> 16) & 0xFF;
	p[3] = (v >> 24) & 0xFF;
}

struct SfoEntry
{
	const char *key;
	int fmt;
	const char *str;
	unsigned int val;
	int len;
	int max;
};

#define SFO_TOTAL_SIZE	4912	// 0x1330

static bool
writeParamSfo(const char *path, const char *dirName, const char *savedataTitle, const char *detail)
{
	SfoEntry entries[8];
	memset(entries, 0, sizeof(entries));

	entries[0].key = "CATEGORY";
	entries[0].fmt = 0x0204;
	entries[0].str = "MS";
	entries[0].len = 3;
	entries[0].max = 4;

	entries[1].key = "PARENTAL_LEVEL";
	entries[1].fmt = 0x0404;
	entries[1].val = 1;
	entries[1].len = 4;
	entries[1].max = 4;

	entries[2].key = "SAVEDATA_DETAIL";
	entries[2].fmt = 0x0204;
	entries[2].str = detail;
	entries[2].len = (int)strlen(detail) + 1;
	entries[2].max = 1024;

	entries[3].key = "SAVEDATA_DIRECTORY";
	entries[3].fmt = 0x0204;
	entries[3].str = dirName;
	entries[3].len = (int)strlen(dirName) + 1;
	entries[3].max = 64;

	entries[4].key = "SAVEDATA_FILE_LIST";
	entries[4].fmt = 0x0004;
	entries[4].len = 3168;
	entries[4].max = 3168;

	entries[5].key = "SAVEDATA_PARAMS";
	entries[5].fmt = 0x0004;
	entries[5].len = 128;
	entries[5].max = 128;

	entries[6].key = "SAVEDATA_TITLE";
	entries[6].fmt = 0x0204;
	entries[6].str = savedataTitle;
	entries[6].len = (int)strlen(savedataTitle) + 1;
	entries[6].max = 128;

	entries[7].key = "TITLE";
	entries[7].fmt = 0x0204;
	entries[7].str = "GTA: Vice City";
	entries[7].len = 15;
	entries[7].max = 128;

	static unsigned char sfo[SFO_TOTAL_SIZE];
	memset(sfo, 0, sizeof(sfo));

	// Header: "\0PSF", version 0x0101, key table @ 0x94 (148), data table @ 0x108 (264), 8 entries
	sfo[0] = 0x00;
	sfo[1] = 'P';
	sfo[2] = 'S';
	sfo[3] = 'F';
	writeU16(sfo + 4, 0x0101);
	writeU32(sfo + 8, 148);
	writeU32(sfo + 12, 264);
	writeU32(sfo + 16, 8);

	unsigned int keyOff = 0;
	unsigned int dataOff = 0;
	for(int i = 0; i < 8; i++){
		unsigned char *idx = sfo + 20 + i*16;
		writeU16(idx + 0, keyOff);
		writeU16(idx + 2, entries[i].fmt);
		writeU32(idx + 4, entries[i].len);
		writeU32(idx + 8, entries[i].max);
		writeU32(idx + 12, dataOff);

		strcpy((char*)(sfo + 148 + keyOff), entries[i].key);
		keyOff += (unsigned int)strlen(entries[i].key) + 1;

		if(entries[i].fmt == 0x0404){
			writeU32(sfo + 264 + dataOff, entries[i].val);
		}else if(entries[i].fmt == 0x0204 && entries[i].str){
			memcpy(sfo + 264 + dataOff, entries[i].str, entries[i].len - 1);
		}
		dataOff += entries[i].max;
	}

	FILE *f = fopen(path, "wb");
	if(f == NULL)
		return false;
	size_t written = fwrite(sfo, 1, sizeof(sfo), f);
	bool ok = fclose(f) == 0 && written == sizeof(sfo);
	return ok;
}

static void
storeSlotFromFile(int slot, const char *srcPath)
{
	FILE *f = fopen(srcPath, "rb");
	if(f == NULL)
		return;
	unsigned char hdr[68];
	int hdrLen = (int)fread(hdr, 1, sizeof(hdr), f);
	fclose(f);

	char dir[64], path[96];
	saveDir(dir, slot);
	mkdir("ms0:/PSP", 0777);
	mkdir("ms0:/PSP/SAVEDATA", 0777);
	mkdir(dir, 0777);

	sprintf(path, "%s/" SAVE_FILENAME, dir);
	int bytes = copyFile(srcPath, path);
	if(bytes <= 0){
		logf("savedata: slot %d could not be written%.0d\n", slot+1, 0);
		return;
	}

	char name[64], title[64], detail[512];
	saveTitle(name, sizeof(name), hdr, hdrLen, -1);
	saveTitle(title, sizeof(title), hdr, hdrLen, slot);
	pspSaveDetail(detail, sizeof(detail));

	sprintf(path, "%s/PARAM.SFO", dir);
	if(!writeParamSfo(path, dir + 18, title, detail)){
		logf("savedata: slot %d has no PARAM.SFO%.0d\n", slot+1, 0);
		return;
	}

	sprintf(path, "%s/ICON0.PNG", dir);
	FILE *ic = fopen(path, "wb");
	if(ic){
		fwrite(pspSaveIcon0, 1, sizeof(pspSaveIcon0), ic);
		fclose(ic);
	}

	logf("savedata: slot %d stored (%d bytes)\n", slot+1, bytes);
}

// Legacy async & utility dialog savedata API kept as stubs (saves write directly to files)
int pspSaveDialogAuto;
int pspSaveDialogSave(const char *) { return -1; }
int pspSaveDialogLoad(void) { return -1; }
bool pspSaveMemBegin(void) { return false; }
bool pspSaveMemWrite(const void *, unsigned int) { return false; }
void pspSaveMemDiscard(void) {}
bool pspSavedataStoreAsync(int) { return false; }
int pspSavedataPump(void) { return 0; }

// called after the game wrote userfiles/GTAVCsfN.b (slot 0..7)
void
pspSavedataStore(int slot)
{
	if(slot < 0 || slot >= NUM_SLOTS)
		return;
	char path[64];
	localName(path, slot);
	storeSlotFromFile(slot, path);
}

// called after the game deleted a slot
void
pspSavedataDelete(int slot)
{
	if(slot < 0 || slot >= NUM_SLOTS)
		return;
	char dir[64], path[96];
	saveDir(dir, slot);
	static const char *const files[3] = { SAVE_FILENAME, "PARAM.SFO", "ICON0.PNG" };
	for(int i = 0; i < 3; i++){
		sprintf(path, "%s/%s", dir, files[i]);
		remove(path);
	}
	int r = rmdir(dir);
	logf("savedata: delete slot %d result %d\n", slot+1, r);
}

// startup: SAVEDATA -> userfiles (plus one-time PC save import)
void
pspSavedataSync(void)
{
	mkdir("userfiles", 0777);
	bool migrated = fileExists(MIGRATED_MARK);

	// PC saves: GTAVCsfN.b copied from the PC into the "pc_saves" folder
	// next to EBOOT.PBP go into slot N (replacing what's there), then the
	// file is renamed to GTAVCsfN.b.imported so it's done only once
	for(int slot = 0; slot < NUM_SLOTS; slot++){
		char in[64], local[64], done[80];
		sprintf(in, "pc_saves/GTAVCsf%d.b", slot+1);
		if(!fileExists(in))
			continue;
		localName(local, slot);
		int size = copyFile(in, local);
		if(size < 1024 || size >= MAX_SAVE_SIZE){
			logf("savedata: pc_saves slot %d has a strange size (%d bytes), skipped\n", slot+1, size);
			continue;
		}
		storeSlotFromFile(slot, local);
		logf("savedata: PC save imported into slot %d (%d bytes)\n", slot+1, size);
		sprintf(done, "%s.imported", in);
		remove(done);
		rename(in, done);
	}

	for(int slot = 0; slot < NUM_SLOTS; slot++){
		char local[64], dir[64], bin[96];
		localName(local, slot);
		saveDir(dir, slot);
		sprintf(bin, "%s/" SAVE_FILENAME, dir);
		if(fileExists(bin)){
			int bytes = copyFile(bin, local);
			logf("savedata: slot %d loaded (%d bytes)\n", slot+1, bytes);
		}else if(fileExists(local)){
			if(migrated){
				// deleted in the XMB
				remove(local);
				logf("savedata: slot %d gone, removed local copy%.0d\n", slot+1, 0);
			}else{
				// first run with savedata support: move the old save over
				storeSlotFromFile(slot, local);
			}
		}
	}

	FILE *f = fopen(MIGRATED_MARK, "w");
	if(f){
		fputs("saves are kept in PSP/SAVEDATA/" SAVE_GAMENAME "SLOTn\n", f);
		fclose(f);
	}
}

#endif

#ifdef N3DS
// 3DS: saves stay plain files in userfiles/ (on the SD card), nothing to copy.
// PC saves (GTAVCsfN.b) put into the "pc_saves" folder go into slot N once.
#include <stdio.h>
#include <sys/stat.h>
extern void pspLog(const char *str);
void pspSetLastSlot(int slot);
void pspSavedataStore(int slot) { pspSetLastSlot(slot); }	// the game starts with it next time
void pspSavedataDelete(int slot) {}
bool pspSaveMemWrite(const void *data, unsigned int size) { return false; }
void
pspSavedataSync(void)
{
	mkdir("userfiles", 0777);
	for(int slot = 0; slot < 8; slot++){
		char in[64], out[64], done[80];
		sprintf(in, "pc_saves/GTAVCsf%d.b", slot+1);
		sprintf(out, "userfiles/GTAVCsf%d.b", slot+1);
		FILE *f = fopen(in, "rb");
		if(f == NULL)
			continue;
		FILE *o = fopen(out, "wb");
		if(o){
			char buf[4096];
			size_t n;
			while((n = fread(buf, 1, sizeof(buf), f)) > 0)
				fwrite(buf, 1, n, o);
			fclose(o);
		}
		fclose(f);
		if(o){
			sprintf(done, "%s.imported", in);
			remove(done);
			rename(in, done);
			char b[80];
			snprintf(b, sizeof(b), "savedata: PC save imported into slot %d\n", slot+1);
			pspLog(b);
		}
	}
}
#endif

// the save to start with (both PSP and 3DS)
#if defined PSP
#ifdef N3DS
#define NUM_SLOTS	8
static void
logf(const char *fmt, int a, int b)
{
	char buf[128];
	snprintf(buf, sizeof(buf), fmt, a, b);
	pspLog(buf);
}
static void
localName(char *out, int slot)	// slot 0..7
{
	sprintf(out, "userfiles/GTAVCsf%d.b", slot+1);
}
#endif
// "Resume game": the slot with the newest save (the date the game wrote into
// it: the SYSTEMTIME after the name), -1 when there's none
int
pspNewestSaveSlot(void)
{
	int best = -1;
	unsigned long long bestKey = 0;
	for(int slot = 0; slot < NUM_SLOTS - 1; slot++){	// (slot 8 was the autosave)
		char path[64];
		localName(path, slot);
		FILE *f = fopen(path, "rb");
		if(f == NULL)
			continue;
		unsigned char h[68];
		int n = (int)fread(h, 1, sizeof(h), f);
		fseek(f, 0, SEEK_END);
		long size = ftell(f);
		fclose(f);
		if(n < 68 || size < 1024)
			continue;
		#define W(o) ((unsigned)(h[o] | h[(o)+1]<<8))
		// year month (dayofweek) day hour minute second ms
		unsigned long long key = ((unsigned long long)W(52) << 40) | ((unsigned long long)W(54) << 32) |
			((unsigned long long)W(58) << 24) | (W(60) << 16) | (W(62) << 8) | W(64);
		#undef W
		if(best < 0 || key >= bestKey){
			best = slot;
			bestKey = key;
		}
	}
	logf("savedata: newest save is slot %d%.0d\n", best+1, 0);
	return best;
}

// the slot last saved into or loaded from (the game starts with it)
#define LAST_SLOT_FILE "userfiles/lastslot.txt"
void
pspSetLastSlot(int slot)
{
	FILE *f = fopen(LAST_SLOT_FILE, "w");
	if(f){
		fprintf(f, "%d\n", slot + 1);
		fclose(f);
	}
}

int
pspGetLastSlot(void)
{
	int n = 0;
	FILE *f = fopen(LAST_SLOT_FILE, "r");
	if(f){
		if(fscanf(f, "%d", &n) != 1)
			n = 0;
		fclose(f);
	}
	return n >= 1 && n <= NUM_SLOTS - 1 ? n - 1 : -1;	// (slot 8 was the autosave)
}
#endif
