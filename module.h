#ifndef _MODULE_H
#define _MODULE_H
#include <stdlib.h>
#include <exec/types.h>
#include <proto/dos.h>

#define kModTitleMaxLen 20
#define kSampleNameMaxLen 22
#define kNumPatternsMax 100
#define kNumSamplesMax 31
#define kSongMaxLen 0x80
#define kDivsPerPattern 0x40

typedef enum {
  StatusError       = 0, // Must be zero, unifies !(status) handling with FALSE, NULL
  StatusOK          = (1 << 0),
  StatusOutOfMemory = (1 << 1),
  StatusInvalidPath = (1 << 2),
  StatusInvalidMod  = (1 << 3),
  StatusQuit        = (1 << 4),
  StatusPlay        = (1 << 5),
} Status;

typedef struct {
  UBYTE title[kModTitleMaxLen];

  struct {
    UBYTE name[kSampleNameMaxLen];
    UWORD length_w;
    UBYTE finetune;
    UBYTE volume;
    UWORD loop_start_w;
    UWORD loop_length_w;
  } sample_info[kNumSamplesMax];

  UBYTE pat_tbl_size;
  UBYTE unused;
  UBYTE pat_tbl[kSongMaxLen];
  ULONG tracker_id;
} ModuleHeader;

typedef struct {
  ULONG sample_hi:4;
  ULONG parameter:12;
  ULONG sample_lo:4;
  ULONG effect:12;
} PatternCommand;

typedef struct {
  PatternCommand commands[4];
} PatternDivision;

typedef struct {
  PatternDivision divisions[kDivsPerPattern];
} Pattern;

typedef struct {
  ModuleHeader header;
  Pattern patterns[];
} ModuleNonChip;

typedef struct {
	UBYTE file_path[0x100];
	ModuleHeader header;
	ModuleNonChip* nonchip;
	UWORD num_patterns;
	ULONG nonchip_size;
	APTR samples;
	ULONG samples_size;
} Module;

#define MAX(X, Y) ((X) > (Y) ? (X) : (Y))

Module moduleOpen(STRPTR dir_path, STRPTR file_name);
void moduleClose(Module *mod);
BOOL moduleIsOpen(Module *mod);
Status moduleLoadHeader(Module *mod);  // StatusError, StatusInvalidMod
Status moduleLoadAll(Module *mod);     // StatusError, StatusInvalidMod, StatusOutOfMemory
Status readHeader(BPTR file, LONG file_size, Module *mod);
Status readNonchip(BPTR file, LONG file_size, Module *mod);
Status readSamples(BPTR file, LONG file_size, Module *mod);

#endif
