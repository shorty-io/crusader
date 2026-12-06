#include "debug.h"
#include "module.h"
#include "asset_loader.h"
#include <string.h>

#include <proto/exec.h>

#define TRACKER_ID(a, b, c, d) (((a) << 0x18) | ((b) << 0x10) | ((c) << 0x8) | (d))


Module moduleOpen(STRPTR dir_path, STRPTR file_name) {
	Module mod;
	strcpy(mod.file_path, dir_path);
	strcpy(mod.file_path + strlen(mod.file_path), file_name);
	mod.nonchip = NULL;
	mod.nonchip_size = 0;
	mod.samples = NULL;
	mod.samples_size = 0;
	return mod;
}

void moduleClose(Module *mod) {
	strcpy(mod->file_path, "");

	if (mod->samples) {
		FreeMem(mod->samples, mod->samples_size);
		mod->samples = NULL;
	}

	if (mod->nonchip) {
		FreeMem(mod->nonchip, mod->nonchip_size);
		mod->nonchip = NULL;
	}
}

BOOL moduleIsOpen(Module *mod) {
	return (mod->file_path[0] ? TRUE : FALSE);
}

Status moduleLoadHeader(Module *mod) {
	UBYTE *packedBuf = NULL;
	ULONG packedSize = 0;
	LONG packedStatus = loadPackedFileIfCompressed((const char *)mod->file_path, &packedBuf, &packedSize);
	if (packedStatus < 0) {
		dprintf("Unable to open '%s'!\n", mod->file_path);
		return StatusInvalidMod;
	}
	if (packedStatus > 0) {
		if (packedSize < sizeof(ModuleHeader)) {
			freeCompressedAsset(packedBuf, packedSize);
			return StatusInvalidMod;
		}
		CopyMem(packedBuf, &mod->header, sizeof(ModuleHeader));
		switch (mod->header.tracker_id) {
		case TRACKER_ID('M', '.', 'K', '.'):
		case TRACKER_ID('M', '!', 'K', '!'):
		case TRACKER_ID('F', 'L', 'T', '4'):
			break;
		default:
			freeCompressedAsset(packedBuf, packedSize);
			return StatusInvalidMod;
		}

		mod->num_patterns = 1;
		if (mod->header.pat_tbl_size > kSongMaxLen) {
			freeCompressedAsset(packedBuf, packedSize);
			return StatusInvalidMod;
		}
		for (UWORD i = 0; i < kSongMaxLen; ++i) {
			mod->num_patterns = MAX(mod->num_patterns, 1 + mod->header.pat_tbl[i]);
		}
		if (mod->num_patterns > kNumPatternsMax) {
			freeCompressedAsset(packedBuf, packedSize);
			return StatusInvalidMod;
		}

		mod->nonchip_size = sizeof(ModuleHeader) + (mod->num_patterns * sizeof(Pattern));
		if (mod->nonchip_size > packedSize) {
			freeCompressedAsset(packedBuf, packedSize);
			return StatusInvalidMod;
		}
		mod->nonchip = (ModuleNonChip *)AllocMem(mod->nonchip_size, 0);
		if (mod->nonchip == NULL) {
			freeCompressedAsset(packedBuf, packedSize);
			return StatusOutOfMemory;
		}
		CopyMem(packedBuf, mod->nonchip, mod->nonchip_size);

		mod->samples_size = 0;
		for (UWORD i = 0; i < kNumSamplesMax; ++i) {
			mod->samples_size += 2 * mod->header.sample_info[i].length_w;
		}
		if (mod->samples_size > 0) {
			ULONG maxChipAvail = AvailMem(MEMF_CHIP | MEMF_LARGEST);
			if (mod->samples_size > maxChipAvail) {
				freeCompressedAsset(packedBuf, packedSize);
				return StatusOutOfMemory;
			}
			mod->samples = AllocMem(mod->samples_size, MEMF_CHIP);
			if (mod->samples == NULL) {
				freeCompressedAsset(packedBuf, packedSize);
				return StatusOutOfMemory;
			}
			ULONG availableBytes = (packedSize > mod->nonchip_size) ? (packedSize - mod->nonchip_size) : 0;
			ULONG sizeToRead = (availableBytes > mod->samples_size) ? mod->samples_size : availableBytes;
			if (sizeToRead > 0) {
				CopyMem(packedBuf + mod->nonchip_size, mod->samples, sizeToRead);
			}
			if (sizeToRead < mod->samples_size) {
				memset((UBYTE *)mod->samples + sizeToRead, '\0', mod->samples_size - sizeToRead);
			}
		}

		freeCompressedAsset(packedBuf, packedSize);
		return StatusOK;
	}

	Status status = StatusOK;
	BPTR file = Open(mod->file_path, MODE_OLDFILE);
	if(!file) {
		dprintf("Unable to open '%s'!\n", mod->file_path);
		return StatusInvalidMod;
	}

	Seek(file, 0, OFFSET_END);
	LONG file_size = Seek(file, 0, OFFSET_BEGINNING);
	if(file_size <= 0) {
		Close(file);
		return StatusInvalidMod;
	}

	status = readHeader(file, file_size, mod);

	if (file) {
		Close(file);
	}

	return status;
}

Status readHeader(BPTR file, LONG file_size, Module *mod) {
	Status status = StatusOK;

	if(file_size < sizeof(ModuleHeader)) {
		dprintf("File too small to be a mod file!\n");
		status =  StatusInvalidMod;
	} else {
		Seek(file, 0, OFFSET_BEGINNING);
		if(Read(file, &mod->header, sizeof(ModuleHeader)) == sizeof(ModuleHeader)) {
			switch (mod->header.tracker_id) {
			case TRACKER_ID('M', '.', 'K', '.'):
			case TRACKER_ID('M', '!', 'K', '!'):
			case TRACKER_ID('F', 'L', 'T', '4'):
				break;
			default:
				dprintf("Unsupported module format!\n");
				status = StatusInvalidMod;
				break;
			}
		} else {
			dprintf("Invalid module header size!\n");
			status = StatusInvalidMod;
		}
	}
	return status;
}

Status moduleLoadAll(Module *mod) {
	if (mod->nonchip && (mod->samples || mod->samples_size == 0)) {
		return StatusOK;
	}

	Status status = StatusOK;

	BPTR file = Open(mod->file_path, MODE_OLDFILE);
	if(!file) {
		dprintf("Unable to open '%s'!\n", mod->file_path);
		return StatusInvalidMod;
	}

	Seek(file, 0, OFFSET_END);
	LONG file_size = Seek(file, 0, OFFSET_BEGINNING);
	if(file_size <= 0) {
		dprintf("Unable to seek from END to BEGINNING\n");
		return StatusInvalidMod;
	}

	if (!mod->nonchip) {
		status = readNonchip(file, file_size, mod);
	}

	if (!mod->samples && status == StatusOK) {
		status = readSamples(file, file_size, mod);
	}

	if(file) {
		Close(file);
	}

	return status;
}

Status readNonchip(BPTR file, LONG file_size, Module *mod) {
	Status status = StatusOK;

	// Calculate the number of patterns by examining the song table.
	mod->num_patterns = 1;
	if(mod->header.pat_tbl_size > kSongMaxLen) {
		dprintf("pat_tbl_size > kSongMaxLen!\n");
		return StatusInvalidMod;
	}

	for (UWORD i = 0; i < kSongMaxLen; ++i) {
		mod->num_patterns = MAX(mod->num_patterns, 1 + mod->header.pat_tbl[i]);
	}

	if(mod->num_patterns > kNumPatternsMax) {
		dprintf("num_patterns > kNumPatternsMax!\n");
		return StatusInvalidMod;
	}

	// Load the module header and pattern data into contiguous memory.
	mod->nonchip_size = sizeof(ModuleHeader) + (mod->num_patterns * sizeof(Pattern));
	mod->nonchip = (ModuleNonChip*) AllocMem(mod->nonchip_size, 0);
	if(mod->nonchip == NULL) {
		dprintf("Not enough fast/any memory for %d bytes!\n", mod->nonchip_size);
		return StatusOutOfMemory;
	}

	Seek(file, 0, OFFSET_BEGINNING);
	LONG bytesRead = Read(file, mod->nonchip, mod->nonchip_size);
	if(bytesRead != mod->nonchip_size) {
		dprintf("Unable to read %d bytes from mod!\n", mod->nonchip_size);
		return StatusInvalidMod;
	}

	return status;
}

Status readSamples(BPTR file, LONG file_size, Module *mod) {
	Status status = StatusOK;

	// Calculate the total sample data size.
	mod->samples_size = 0;

	for (UWORD i = 0; i < kNumSamplesMax; ++i) {
		mod->samples_size += 2 * mod->header.sample_info[i].length_w;
	}

	// Load sample data into chip memory.
	if (mod->samples_size == 0) {
		return StatusOK;
	}

	/* Safety check: ensure requested module samples fit within available contiguous Chip RAM */
	ULONG maxChipAvail = AvailMem(MEMF_CHIP | MEMF_LARGEST);
	if (mod->samples_size > maxChipAvail) {
		dprintf("Not enough contiguous chip memory (%d bytes requested, %ld available)!\n",
		       mod->samples_size, maxChipAvail);
		return StatusOutOfMemory;
	}

	mod->samples = AllocMem(mod->samples_size, MEMF_CHIP);
	if(mod->samples == NULL) {
		dprintf("Not enough chip memory for %d bytes!\n", mod->samples_size);
		return StatusOutOfMemory;
	}

	ULONG availableBytes = (file_size > mod->nonchip_size) ? (file_size - mod->nonchip_size) : 0;
	ULONG sizeToRead = (availableBytes > mod->samples_size) ? mod->samples_size : availableBytes;

	Seek(file, mod->nonchip_size, OFFSET_BEGINNING);
	LONG bytesRead = Read(file, mod->samples, sizeToRead);
	if(bytesRead != sizeToRead) {
		dprintf("Unable to read %d bytes from mod!\n", sizeToRead);
		return StatusInvalidMod;
	}

	// File size may be slightly truncated in some mods.
	if (sizeToRead < mod->samples_size) {
		memset((UBYTE *)mod->samples + sizeToRead, '\0', mod->samples_size - sizeToRead);
	}

	cleanup: return status;
}
