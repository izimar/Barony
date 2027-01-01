#pragma once

// A developer tool for level work. -floorreport=<floors> generates each named floor many times
// through the normal level change, appends what is on it to a file as one JSON object per line,
// and quits. It needs -quickstart. See scripts/Floor-Report.ps1.
namespace Overhaul {
namespace FloorReport {
// Takes -floorreport=1,2,3, -floorcount=16 and -floorout=<file>. Returns false for anything else.
bool argument(const char* text);
// Call once per frame.
void tick();
}
}
