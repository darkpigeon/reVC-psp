// What the changes do, in the script's source (UndefinifiedMiami, branch
// psp-fewer-dancers: main/interiors.sc and main/lawyer4.sc):
//
// Malibu (interiors.sc, populate_malibu): WHILE counter_dancers < 26 creates
// 25 dancers ($1041-$1065) one per frame; it becomes < 17. On leaving, the
// DELETE_CHARs of dancers 17-25 (never created now) are jumped over.
//
// Riot (lawyer4.sc): rioters 17-21 ($2193-$2197) aren't created. Their
// handles are set to -1 (no one: the game's IS_CHAR_DEAD says dead and
// nothing else touches anyone), and dead_rioter17-21 ($2241-$2245) to 1, as
// if their deaths had been counted already: otherwise the loop that counts
// the rioters the player killed would count all 5 at once and start the
// riot (3 kills start it).
#include "scmpatch.h"

#include <string.h>

namespace scmpatch {

namespace {

typedef std::vector<uint8_t> Bytes;

void put16(Bytes &b, uint16_t v) { b.push_back(v & 0xFF); b.push_back(v >> 8); }
void put32(Bytes &b, int32_t v) { for(int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (i*8))); }
int32_t get32(const Bytes &b, size_t at) { int32_t v; memcpy(&v, &b[at], 4); return v; }

// $var (a global, 4 bytes each)
Bytes gvar(int var) { Bytes b; b.push_back(0x02); put16(b, (uint16_t)(var*4)); return b; }
// 009B delete_char $var
Bytes deleteChar(int var) { Bytes b; put16(b, 0x009B); Bytes v = gvar(var); b.insert(b.end(), v.begin(), v.end()); return b; }
// 0004 $var = value (int8)
Bytes setVar(int var, int8_t value) { Bytes b; put16(b, 0x0004); Bytes v = gvar(var); b.insert(b.end(), v.begin(), v.end()); b.push_back(0x04); b.push_back((uint8_t)value); return b; }
// 0002 goto (a label: a file offset in the main part, minus the offset inside its mission in a mission)
Bytes jump(int32_t label) { Bytes b; put16(b, 0x0002); b.push_back(0x01); put32(b, label); return b; }

std::vector<size_t> findAll(const Bytes &hay, const Bytes &needle, size_t from = 0, size_t to = (size_t)-1)
{
	std::vector<size_t> at;
	if(to > hay.size()) to = hay.size();
	if(needle.empty() || to < needle.size()) return at;
	for(size_t i = from; i + needle.size() <= to; i++)
		if(memcmp(&hay[i], needle.data(), needle.size()) == 0)
			at.push_back(i);
	return at;
}

bool matches(const Bytes &hay, size_t at, const Bytes &needle)
{
	return at + needle.size() <= hay.size() && memcmp(&hay[at], needle.data(), needle.size()) == 0;
}

// The script's layout: the main part, then the missions (each one's jumps
// are relative to its start). Header: segments chained by 0002 goto.
struct Layout {
	bool ok = false;
	uint32_t mainSize = 0;
	std::vector<uint32_t> missions;
	// the start of the mission holding offset, or 0 for the main part
	bool missionOf(size_t offset, uint32_t &start, uint32_t &end) const {
		if(offset < mainSize){ start = end = 0; return true; }
		for(size_t i = 0; i < missions.size(); i++){
			uint32_t e = i+1 < missions.size() ? missions[i+1] : 0xFFFFFFFF;
			if(missions[i] <= offset && offset < e){ start = missions[i]; end = e; return true; }
		}
		return false;
	}
};

Layout readLayout(const Bytes &s)
{
	Layout l;
	auto seg = [&](size_t at, size_t &next) {
		if(at + 8 > s.size() || s[at] != 0x02 || s[at+1] != 0x00 || s[at+2] != 0x01)
			return false;
		int32_t n = get32(s, at+3);
		if(n <= (int32_t)at || (size_t)n >= s.size())
			return false;
		next = (size_t)n;
		return true;
	};
	size_t s2, s3, s4;
	if(!seg(0, s2) || !seg(s2, s3) || !seg(s3, s4))
		return l;
	// segment 3: goto, id byte, main size, largest mission, mission count, (pad), offsets
	size_t p = s3 + 8;
	if(p + 10 > s.size())
		return l;
	memcpy(&l.mainSize, &s[p], 4);
	uint16_t n;
	memcpy(&n, &s[p+8], 2);
	p += 12;
	if(p + n*4 > s.size())
		return l;
	for(int i = 0; i < n; i++){
		uint32_t o;
		memcpy(&o, &s[p + i*4], 4);
		l.missions.push_back(o);
	}
	l.ok = l.mainSize > 0 && l.mainSize <= s.size();
	return l;
}

}

Result
fewerDancers(std::vector<uint8_t> &scm, std::string &note)
{
	const int counter = 1090, firstKept = 1041, firstGone = 1057, after = 1066;
	const uint8_t original = 26, wanted = 17;
	Layout layout = readLayout(scm);
	if(!layout.ok){
		note = "not a GTA Vice City main.scm (unknown layout)";
		return NOT_FOUND;
	}
	// 001A (number > $counter), then goto_if_false
	Bytes loopHead; put16(loopHead, 0x001A); loopHead.push_back(0x04);
	Bytes loopTail = gvar(counter); put16(loopTail, 0x004D);
	size_t loopAt = (size_t)-1;
	int found = 0;
	for(size_t at : findAll(scm, loopHead)){
		size_t v = at + loopHead.size();
		if(v + 1 + loopTail.size() <= scm.size() && (scm[v] == original || scm[v] == wanted) && matches(scm, v+1, loopTail)){
			loopAt = v;
			found++;
		}
	}
	// the cleanup: delete_char of all of them in a row
	Bytes deletes;
	for(int v = firstKept; v <= after; v++){ Bytes d = deleteChar(v); deletes.insert(deletes.end(), d.begin(), d.end()); }
	size_t gone = (size_t)(firstGone - firstKept) * 5, afterAt = (size_t)(after - firstKept) * 5;
	std::vector<size_t> del = findAll(scm, Bytes(deletes.begin(), deletes.begin() + gone));
	size_t delAt = (size_t)-1;
	bool delPatched = false;
	for(size_t at : del){
		if(matches(scm, at, deletes)){ delAt = at; break; }
		// already: a goto in place of dancer 17's delete, aimed at dancer 26's
		if(at + afterAt + 5 <= scm.size() && scm[at+gone] == 0x02 && scm[at+gone+1] == 0x00 &&
		   matches(scm, at+afterAt, deleteChar(after))){ delAt = at; delPatched = true; break; }
	}
	if(found != 1 || delAt == (size_t)-1){
		note = "the Malibu's dancer code isn't the one this change was made for (PC main.scm)";
		return NOT_FOUND;
	}
	if(scm[loopAt] == wanted && delPatched){
		note = "16 dancers already";
		return ALREADY;
	}
	uint32_t mStart, mEnd;
	size_t jumpAt = delAt + gone, target = delAt + afterAt;
	if(!layout.missionOf(jumpAt, mStart, mEnd)){
		note = "couldn't place the Malibu's code in the script";
		return NOT_FOUND;
	}
	scm[loopAt] = wanted;
	if(!delPatched){
		Bytes j = jump(mStart ? -(int32_t)(target - mStart) : (int32_t)target);
		// 3 delete_chars (15 bytes) become the jump (7) and 8 bytes never run
		size_t span = 3*5;
		memset(&scm[jumpAt], 0, span);
		memcpy(&scm[jumpAt], j.data(), j.size());
	}
	note = "Malibu club: 16 dancers instead of 25";
	return APPLIED;
}

Result
fewerRioters(std::vector<uint8_t> &scm, std::string &note)
{
	const int firstGone = 2193, numGone = 5, firstDeadFlag = 2241;
	const size_t blockSize = 55, regionSize = blockSize * numGone;	// 5 create_char blocks
	Layout layout = readLayout(scm);
	if(!layout.ok){
		note = "not a GTA Vice City main.scm (unknown layout)";
		return NOT_FOUND;
	}
	// rioter17: create_char pedtype 4 #SPECIAL04 at 291.0 -320.0 10.9
	Bytes head; put16(head, 0x009A); head.push_back(0x04); head.push_back(0x04); head.push_back(0x04);
	Bytes coords = { 0x06, 0x00, 0x80, 0x91, 0x43, 0x06, 0x00, 0x00, 0xA0, 0xC3 };
	Bytes patched = setVar(firstGone, -1);
	size_t at = (size_t)-1;
	bool already = false;
	int found = 0;
	for(size_t a : findAll(scm, coords)){
		if(a < head.size() + 1) continue;
		size_t start = a - head.size() - 1;	// (the model byte)
		if(!matches(scm, start, head)) continue;
		// each block: create_char ... $rioterN (at +21), then 4 more commands on it
		bool ok = start + regionSize + 4 <= scm.size();
		for(int i = 0; ok && i < numGone; i++){
			Bytes var = gvar(firstGone + i);
			ok = matches(scm, start + i*blockSize, head) && matches(scm, start + i*blockSize + 21, var);
		}
		// followed by the first security guard (pedtype 5)
		Bytes guard; put16(guard, 0x009A); guard.push_back(0x04); guard.push_back(0x05);
		ok = ok && matches(scm, start + regionSize, guard);
		if(ok){ at = start; found++; }
	}
	if(found == 0){
		// already patched? the region starts with $2193 = -1
		for(size_t a : findAll(scm, patched)){
			Bytes guard; put16(guard, 0x009A); guard.push_back(0x04); guard.push_back(0x05);
			if(matches(scm, a + regionSize, guard)){ at = a; already = true; found++; }
		}
	}
	if(found != 1){
		note = "the Riot mission's code isn't the one this change was made for (PC main.scm)";
		return NOT_FOUND;
	}
	if(already){
		note = "16 rioters already";
		return ALREADY;
	}
	uint32_t mStart, mEnd;
	if(!layout.missionOf(at, mStart, mEnd) || mStart == 0){
		note = "couldn't place the Riot mission in the script";
		return NOT_FOUND;
	}
	// the mission sets dead_rioter17-21 to 0 at its start: check they're those
	for(int i = 0; i < numGone; i++)
		if(findAll(scm, setVar(firstDeadFlag + i, 0), mStart, at).empty()){
			note = "the Riot mission's counters aren't the ones this change was made for";
			return NOT_FOUND;
		}
	Bytes code;
	for(int i = 0; i < numGone; i++){ Bytes b = setVar(firstGone + i, -1); code.insert(code.end(), b.begin(), b.end()); }
	for(int i = 0; i < numGone; i++){ Bytes b = setVar(firstDeadFlag + i, 1); code.insert(code.end(), b.begin(), b.end()); }
	Bytes j = jump(-(int32_t)(at + regionSize - mStart));
	code.insert(code.end(), j.begin(), j.end());
	memset(&scm[at], 0, regionSize);
	memcpy(&scm[at], code.data(), code.size());
	note = "Riot: 16 rioters instead of 21";
	return APPLIED;
}

}
