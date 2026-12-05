// Host test for the sound effects ADPCM (sampman_psp.cpp, sfx_adpcm):
// encode test signals, decode them block by block and one sample at a time,
// check both agree and report the signal to noise ratio.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <vector>
typedef int16_t int16; typedef uint8_t uint8; typedef uint32_t uint32; typedef int32_t int32;
template<class T> static T Min(T a, T b) { return a < b ? a : b; }
struct MixChannel { const int16 *data; uint32 length; int32 blkNo; int16 dec[128+1]; };
#include "codec.inc"

static double
test(const char *name, const std::vector<int16> &pcm)
{
	uint32 n = pcm.size();
	std::vector<uint8> enc(sfxaBytes(n));
	int idx = sfxaStartIndex(pcm.data(), n);
	for(uint32 i = 0; i < n; i += SFXA_BLOCK)
		sfxaEncodeBlock(&pcm[i], Min(n - i, (uint32)SFXA_BLOCK), &enc[i / SFXA_BLOCK * SFXA_BYTES], idx);
	// the converter's SFX.ADP (sfxaEncodeSample) must be the same bytes
	std::vector<uint8> whole(sfxaBytes(n));
	sfxaEncodeSample(pcm.data(), n, whole.data());
	int bad0 = whole != enc;
	std::vector<int16> dec(n + SFXA_BLOCK);
	for(uint32 b = 0; b * SFXA_BLOCK < n; b++)
		sfxaDecodeBlock(&enc[b * SFXA_BYTES], &dec[b * SFXA_BLOCK]);
	int bad = bad0 ? 1000000 : 0;
	for(uint32 i = 0; i < n; i += 37)
		if(sfxaPeek(enc.data(), i) != dec[i]) bad++;
	// the mixer's way: block by block through a channel, with the sample after
	MixChannel c;
	c.data = (const int16*)enc.data();
	c.length = n;
	c.blkNo = -1;
	for(uint32 i = 0; i < n; i++){
		if((int32)(i / SFXA_BLOCK) != c.blkNo)
			sfxaLoadBlock(&c, i / SFXA_BLOCK);
		if(c.dec[i % SFXA_BLOCK] != dec[i]) bad++;
		if(i + 1 < n && c.dec[i % SFXA_BLOCK + 1] != dec[i + 1]) bad++;
	}
	double sig = 0, err = 0;
	for(uint32 i = 0; i < n; i++){
		sig += (double)pcm[i] * pcm[i];
		double d = (double)pcm[i] - dec[i];
		err += d * d;
	}
	double snr = err > 0 ? 10 * log10(sig / err) : 999;
	printf("%-28s %7u samples %7u -> %6u bytes (%.2fx)  SNR %5.1f dB  mismatches %d\n",
		name, n, n * 2, (unsigned)enc.size(), n * 2.0 / enc.size(), snr, bad);
	return bad ? -1 : snr;
}

int
main(void)
{
	std::vector<int16> v;
	int fails = 0;
	auto check = [&](const char *name, double minSnr){ double s = test(name, v); if(s < minSnr){ printf("  FAIL (want %.0f dB)\n", minSnr); fails++; } };
	v.clear(); for(int i = 0; i < 22050; i++) v.push_back((int16)(12000 * sin(i * 2 * M_PI * 440 / 22050))); check("sine 440 Hz", 25);
	v.clear(); for(int i = 0; i < 22050; i++) v.push_back((int16)(20000 * sin(i * 2 * M_PI * 3000 / 22050))); check("sine 3 kHz", 15);
	v.clear(); srand(1); { double y = 0; for(int i = 0; i < 30000; i++){ y = y * 0.95 + (rand() % 4000 - 2000); v.push_back((int16)Min(32767.0, fmax(-32768.0, y))); } } check("engine-like noise", 10);
	v.clear(); for(int i = 0; i < 20000; i++){ double env = exp(-i / 3000.0); v.push_back((int16)(30000 * env * sin(i * 0.05 + 0.002 * i * i / 100))); } check("decaying chirp (gunshot)", 15);
	v.clear(); for(int i = 0; i < 5; i++) v.push_back(1000 * i); check("5 samples", 15);
	v.clear(); srand(2); for(int i = 0; i < 4000; i++){ double env = exp(-i / 800.0); v.push_back((int16)(28000 * env * ((rand() % 2000) / 1000.0 - 1))); } check("loud from the start (shot)", 10);
	v.clear(); for(int i = 0; i < 129; i++) v.push_back(i & 1 ? 32767 : -32768); check("full scale square, 129", -100);
	v.clear(); for(int i = 0; i < 1000; i++) v.push_back(0); check("silence", 0);
	printf(fails ? "FAILED\n" : "ok\n");
	return fails != 0;
}
