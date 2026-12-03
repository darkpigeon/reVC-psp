// Changes to the game's main.scm for the PSP, made in place without moving
// any code (same size, so saves made before still load).
//
// Each change looks for the exact bytes of the PC main.scm it was written
// for. When a main.scm doesn't have them (another release, a mod), that
// change is skipped and the reason is reported; the file is never changed
// blindly.
#pragma once

#include <stdint.h>
#include <string>
#include <vector>

namespace scmpatch {

enum Result {
	APPLIED,
	ALREADY,	// the file has this change already
	NOT_FOUND,	// not the main.scm this change was made for
};

// Malibu club: 16 dancers instead of 25
Result fewerDancers(std::vector<uint8_t> &scm, std::string &note);
// Riot (lawyer4): 16 rioters instead of 21
Result fewerRioters(std::vector<uint8_t> &scm, std::string &note);

}
