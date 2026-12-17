#ifndef ROLLER_AMIGA_EDITION_H
#define ROLLER_AMIGA_EDITION_H

// Keep the track selector, menus, diagnostics and decoded GO sample in sync.
#ifdef WHIPLASH_DEMO
enum { FIRST_TRACK = 5, LAST_TRACK = 5, MODE_COUNT = 1, START_SAMPLE_BYTES = 19601 };
#define TRACK_PROMPT "Demo: select track 5"
#define TRACK_MASK 0x10UL
#define RACE_LABEL "DEMO TRACK 5"
#else
enum { FIRST_TRACK = 1, LAST_TRACK = 24, MODE_COUNT = 5, START_SAMPLE_BYTES = 29118 };
#define TRACK_PROMPT "Select track 1-24"
#define TRACK_MASK 0xffffffUL
#define RACE_LABEL "SINGLE RACE"
#endif

#endif
