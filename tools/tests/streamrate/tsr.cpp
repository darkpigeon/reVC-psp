// Host test of the stream rate conversion (sampman_psp.cpp: ringPut):
// output count, ringRoomFor never too small, tone kept, no clicks.
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <vector>
typedef int16_t int16; typedef uint32_t uint32; typedef int32_t int32; typedef uint64_t uint64;
static int OUT_RATE;
static uint32 ringFrames = 1 << 20;
#define STREAM_RING ringFrames
struct MixStream { uint32 sampleRate; int16 *ring; uint32 rsStep, rsPos; int32 rsAccL, rsAccR, rsN, rsPrevL, rsPrevR; };
#include "rate.inc"

int
main(void)
{
	int fails = 0;
	int rates[][2] = { {32000,16000}, {44100,16000}, {22050,16000}, {8000,16000}, {16000,16000}, {48000,44100}, {11025,44100} };
	for(auto &rr : rates){
		OUT_RATE = rr[1];
		std::vector<int16> ring(ringFrames*2);
		MixStream s = {};
		s.sampleRate = rr[0];
		s.ring = ring.data();
		resetResampler(&s);
		uint32 w = 0, n = 2 * rr[0];	// 2 s of a 440 Hz tone
		uint32 maxBurst = 0;
		for(uint32 i = 0; i < n; i += 1152){
			uint32 w0 = w;
			for(uint32 k = i; k < i + 1152 && k < n; k++){
				int16 v = (int16)(10000 * sin(2 * M_PI * 440 * k / rr[0]));
				ringPut(&s, w, v, (int16)-v);
			}
			uint32 got = w - w0;
			if(got > maxBurst) maxBurst = got;
			if(got > ringRoomFor(&s, 1152)){ printf("  ringRoomFor too small: %u > %u\n", got, ringRoomFor(&s, 1152)); fails++; }
		}
		double expect = 2.0 * rr[1];
		// tone check: correlate the output with 440 Hz at the output rate
		double re = 0, im = 0, pw = 0, jump = 0;
		for(uint32 i = 100; i < w - 100; i++){
			double v = ring[i*2];
			re += v * cos(2 * M_PI * 440 * i / rr[1]);
			im += v * sin(2 * M_PI * 440 * i / rr[1]);
			pw += v * v;
			if(ring[i*2+1] != -ring[i*2] && ring[i*2+1] != -ring[i*2] - 1 && ring[i*2+1] != -ring[i*2] + 1) jump++;
			double d = fabs((double)ring[i*2] - ring[(i-1)*2]);
			double lim = 10000 * 2 * M_PI * 440 / rr[1] * 1.2 + 50;
			if(d > lim) jump++;
		}
		double frac = (re*re + im*im) / (pw * (w - 200) / 2);
		bool ok = fabs(w - expect) <= 3 && frac > 0.97 && jump == 0;
		printf("%5d -> %5d Hz: %u frames out (want %.0f), most per 1152 in %u (room %u), tone %.3f, steps %g %s\n",
			rr[0], rr[1], w, expect, maxBurst, ringRoomFor(&s, 1152), frac, jump, ok ? "ok" : "FAIL");
		if(!ok) fails++;
	}
	printf(fails ? "FAILED\n" : "ok\n");
	return fails != 0;
}
