#include "pkmn_reader.h"

#ifndef B4DS

#include <stddef.h>
#include <nds/input.h>
#include <nds/system.h>

#include "igm_text.h"
#include "inGameMenu.h"
#include "pkmn_names.h"

#define KEYS sharedAddr[5]

#define BOX_DATA_SIZE 0x80 // Blocks A to D
#define NICKNAME_LEN  10
#define PARTY_MAX     6
#define BOX_MONS      30
#define BOX_MON_SIZE  0x88 // Party data without the part that starts with the level

#define GAME_CODE(a, b, c, d) ((a) | (b) << 8 | (c) << 16 | (d) << 24)

typedef struct {
	u32 gameCode;
	u32 rngState;    // 32-bit LCG in Gen 4, pointer to a 64-bit LCG in Gen 5
	u32 base;        // Pointer to follow to the enemy party, see getEnemyParty()
	u32 saveControl; // Gen 5 only, pointer to follow to the save data
	u32 partyMenu;   // Function that identifies the party menu: init in Gen 4, run each frame in Gen 5
	u32 pc;          // Same for the PC in Gen 5, its overlay in Gen 4
	u32 party;       // Player's party, from the start of the save data
	u32 boxes;       // First Pokemon in the PC, from the start of the save data
	u32 currentBox;  // From the start of the save data
	s16 trainerId;   // From the party
	u16 partyCursor; // From the party menu's data
	u8 pcCursor;     // From the PC's work data, 0 if the cursor is in the PC's own data (DPPt)
	u8 battleOverlay; // Gen 4 only, 0 marks Gen 5
} GameOffsets;

#define DP(c) {GAME_CODE('A', c, 'A', 'E'), 0x021C4D48, 0x021C5A08, 0, 0x0206F3FD, 14, \
	0x2A4, 0xC318, 0xC314, -0x1C, 0xB25, 0, 11}
#define HGSS(c) {GAME_CODE('I', 'P', c, 'E'), 0x021D15A8, 0x021D4158, 0, 0x02078E31, 14, \
	0xA0, 0xF710, 0x21710, -0x1C, 0xC65, 0x2C, 12}
// The versions only differ in where everything is
#define BW(c, o) {GAME_CODE('I', 'R', c, 'O'), 0x020AA1A4 + (o), 0x021F6398 + (o), 0x02146168 + (o), 0x021B6D65 + (o), 0x021DC971 + (o), \
	0x18E00, 0x400, 0, 0x614, 0x2C, 0x70, 0}
#define B2W2(c, o) {GAME_CODE('I', 'R', c, 'O'), 0x0209DA6C + (o), 0x021DD87C + (o), 0x02140F60 + (o), 0x0219A315 + (o), 0x021BB805 + (o), \
	0x18E00, 0x400, 0, 0x614, 0x30, 0x78, 0}

// Gen 4 names are from the pret decompilations: sLCRNGState and sFieldSystem.
// These were checked in RAM dumps, except for Diamond, HeartGold and Black: the first two have
// the same addresses as their counterparts, and Black's are from comparing its code to White's
static const GameOffsets gameOffsets[] = {
	DP('D'), // Diamond (US)
	DP('P'), // Pearl (US)
	{GAME_CODE('C', 'P', 'U', 'E'), 0x021BFB14, 0x021C07DC, 0, 0x0207E0B9, 19,
		0xAC, 0xCF44, 0xCF40, -0x20, 0xB29, 0, 16}, // Platinum (US)
	HGSS('K'), // HeartGold (US)
	HGSS('G'), // SoulSilver (US)
	BW('B', 0),    // Black (US/EU)
	BW('A', 0x20), // White (US/EU)
	B2W2('E', 0),    // Black 2 (US/EU)
	B2W2('D', 0x40), // White 2 (US/EU)
};

// Kept between openings, the menu is saved to the page file when it closes
static struct {
	u32 gameCode; // 0 if there's no snapshot
	u64 rngState;
} snapshot;

static u32 getGameCode(void) {
	// The shared address is in the same page as the header, for both header locations.
	// Don't use the copy at 0x027FF000, the bootloader sets the game code there to ADAJ
	return *(vu32*)(((u32)sharedAddr & ~0xFFF) + 0xE00 + 0xC);
}

static const GameOffsets *getGameOffsets(void) {
	const u32 gameCode = getGameCode();
	for (int i = 0; i < sizeof(gameOffsets) / sizeof(gameOffsets[0]); i++) {
		if (gameOffsets[i].gameCode == gameCode)
			return &gameOffsets[i];
	}
	return NULL;
}

bool pkmnSupported(void) {
	return getGameOffsets() != NULL;
}

static bool inGameRam(u32 addr, u32 size) {
	// Games with their header at the end of the 16MB can use more than 4MB in DSi mode
	const u32 end = (u32)sharedAddr >= 0x02800000 ? 0x02F00000 : 0x02400000;
	return !(addr & 3) && addr >= 0x02000000 && addr <= end - size;
}

// Reads 0 if the address is invalid, so following a stale pointer can't crash
static u32 read32(u32 addr) {
	return inGameRam(addr, 4) ? *(vu32*)addr : 0;
}

// The application running on top of the field in Gen 4, 0 if there is none
static u32 getApp(const GameOffsets *game) {
	// FieldSystem -> FieldProcessManager -> child application
	const u32 procMan = read32(read32(game->base));
	const u32 app = inGameRam(procMan, 8) ? read32(procMan + 4) : 0;
	return inGameRam(app, 0x28) ? app : 0;
}

// Returns 0 if there's no battle
static u32 getEnemyParty(const GameOffsets *game) {
	if (game->battleOverlay) {
		const u32 app = getApp(game);
		if (!app || read32(app + 0xC) != game->battleOverlay)
			return 0;
		const u32 setup = read32(app + 0x18); // BattleSetup
		return inGameRam(setup, 0x14) ? read32(setup + 8) : 0; // Party of battler 1
	}

	// Two pointers next to each other: the battle's main module and its party
	// container, which starts with a pointer back to the main module
	const u32 module = read32(game->base);
	const u32 container = read32(game->base + 4);
	if (!module || !inGameRam(container, 0x7C) || read32(container) != module)
		return 0;
	return read32(container + 0x78); // Party of client 1
}

// Returns 0 if it isn't loaded yet
static u32 getSaveData(const GameOffsets *game) {
	if (game->battleOverlay) {
		const u32 fieldSystem = read32(game->base);
		return inGameRam(fieldSystem, 0x10) ? read32(fieldSystem + 0xC) : 0;
	}
	// Save control -> backup system -> save data, these aren't always at the same address
	const u32 saveControl = read32(game->saveControl);
	const u32 backup = inGameRam(saveControl, 0x14) ? read32(saveControl + 0x10) : 0;
	return inGameRam(backup, 0x38) ? read32(backup + 0x34) : 0;
}

// Returns the amount of Pokemon, 0 if it isn't a party
static u32 getPartyCount(u32 party, u32 monSize) {
	const u32 count = inGameRam(party, 8 + monSize * PARTY_MAX) ? read32(party + 4) : 0;
	return count <= PARTY_MAX && count <= read32(party) ? count : 0;
}

typedef enum {
	VIEW_ENEMY,
	VIEW_PARTY,
	VIEW_BOX,
	VIEW_COUNT
} View;

typedef struct {
	u32 first; // Address of the first box, 0 if the boxes aren't available
	u32 size;  // Of a box
	int count;
	int number; // From 0
} Boxes;

// Finds what's selected in the PC, counted like the games do: the party comes after the box.
// selected is what was last picked or tapped, the cursor is only on a Pokemon while no menu is open
static View getPcSelection(u32 selected, bool cursorShown, u32 index, u32 firstButton, u32 partyButton, int *slot) {
	if (cursorShown || selected >= BOX_MONS + PARTY_MAX) { // Not using touch
		// The screen layouts differ, tell what the cursor is on from where the buttons are
		if (firstButton == 0x351E4F38) { // Party without the box
			if (index < PARTY_MAX)
				selected = BOX_MONS + index;
		} else if (firstButton == 0x230C3F28) { // Top left of the box
			if (index < BOX_MONS || (index < BOX_MONS + PARTY_MAX && partyButton == 0xCDB64F38)) // Party next to the box
				selected = index;
		}
	}

	if (selected >= BOX_MONS + PARTY_MAX)
		return VIEW_BOX;
	if (selected >= BOX_MONS) {
		*slot = selected - BOX_MONS;
		return VIEW_PARTY;
	}
	*slot = selected;
	return VIEW_BOX;
}

// Returns the data of the menu that runs this function each frame, 0 if it isn't open
static u32 getTaskData(const GameOffsets *game, u32 function) {
	// The list of these functions is allocated together with the RNG state,
	// neither are at the same address in DS and DSi mode
	const u32 tasks = read32(read32(game->rngState) + 0x20);
	u32 task = read32(tasks + 0x10);
	for (int i = 0; i < 16 && task != tasks + 8 && inGameRam(task, 0x1C); i++) {
		if (read32(task + 0x14) == function) {
			const u32 data = read32(task + 0x10);
			return inGameRam(data, 0x34) ? data : 0;
		}
		task = read32(task + 8);
	}
	return 0;
}

static u8 read8(u32 addr) {
	return read32(addr & ~3) >> ((addr & 3) * 8);
}

// Finds the PC boxes and the Pokemon that's selected in the game's party menu or PC
static View getSelection(const GameOffsets *game, u32 saveData, Boxes *boxes, int *slot) {
	const bool dppt = !game->pcCursor;
	*slot = 0;
	boxes->first = 0;
	boxes->count = game->battleOverlay ? 18 : 24;
	boxes->size = dppt ? BOX_MONS * BOX_MON_SIZE : 0x1000;
	boxes->number = 0;
	if (!inGameRam(saveData, 0x21800)) // All games' boxes end before this
		return VIEW_PARTY;
	boxes->first = saveData + game->boxes;
	int number = read8(saveData + game->currentBox); // The box that was last open
	if (number < boxes->count)
		boxes->number = number;

	u32 partyMenu = 0, pc = 0; // Their data, if they're open
	if (game->battleOverlay) {
		const u32 app = getApp(game);
		const u32 data = app ? read32(app + 0x1C) : 0;
		if (inGameRam(data, 0xCA8)) {
			if (read32(app) == game->partyMenu)
				partyMenu = data;
			else if (read32(app + 0xC) == game->pc)
				pc = data;
		}
	} else {
		partyMenu = getTaskData(game, game->partyMenu);
		pc = getTaskData(game, game->pc);
	}

	if (partyMenu) {
		const u8 index = read8(partyMenu + game->partyCursor);
		if (index < PARTY_MAX) // Otherwise it's on a button
			*slot = index;
		return VIEW_PARTY;
	}
	if (!pc)
		return VIEW_PARTY;

	if (dppt) {
		// BoxApplication: PCBoxes, Party, BoxCursor
		if (read32(pc) != saveData + game->currentBox)
			return VIEW_PARTY;
		const bool inParty = read8(pc + 0xC) == 1; // cursorLocation
		const u8 index = read8(pc + (inParty ? 0x10 : 0xF)); // posInParty, posInBox
		if (index < (inParty ? PARTY_MAX : BOX_MONS))
			*slot = index;
		return inParty ? VIEW_PARTY : VIEW_BOX;
	}

	// HGSS and Gen 5 have the same kind of PC, with its data in different places
	const bool gen5 = !game->battleOverlay;
	number = read8(pc + (gen5 ? 0x14 : 0x1F));
	if (number < boxes->count)
		boxes->number = number;
	const u8 selected = read8(pc + (gen5 ? 0x16 : 0x21));
	const u32 work = read32(pc + (gen5 ? 0x2C : 0x34));
	const u32 cursor = inGameRam(work, 0x7C) ? read32(work + game->pcCursor) : 0;
	if (!inGameRam(cursor, 0x20))
		return getPcSelection(selected, false, 0, 0, 0, slot);
	const u32 buttons = read32(cursor) + (gen5 ? 8 : 0);
	return getPcSelection(selected, read32(cursor + (gen5 ? 4 : 8)), read8(cursor + 0xD), // nextInput
		read32(buttons), read32(buttons + BOX_MONS * (gen5 ? 12 : 4)), slot);
}

static void printStr(int x, int y, const char *str) {
	print(x, y, (const unsigned char *)str, FONT_LIGHT_BLUE, false);
}

static void printLabel(int y, const char *str) {
	print(1, y, (const unsigned char *)str, FONT_WHITE, false);
}

// Without leading zeros, returns the x position after the number
static int printNum(int x, int y, u32 val) {
	int digits = 1;
	for (u32 i = val; i >= 10; i /= 10)
		digits++;
	printDec(x, y, val, digits, FONT_LIGHT_BLUE, false);
	return x + digits;
}

// Prints an entry of a list from pkmn_names.h, returns the x position after it
static int printName(int x, int y, const u8 *names, int index) {
	bool upper = true;
	for (int bit = 0; index >= 0; bit += 5) {
		const int c = ((names[bit / 8] | names[bit / 8 + 1] << 8) >> (bit % 8)) & 31;
		if (c == 0) {
			index--;
		} else if (index == 0) {
			printChar(x++, y, c > 26 ? " -.'"[c - 27] : (upper ? 'A' : 'a') + c - 1, FONT_LIGHT_BLUE, false);
			upper = c == 27 || c == 28;
		}
	}
	return x;
}

static unsigned char toAscii(u16 c, bool gen5) {
	if (gen5) // Unicode
		return c >= ' ' && c <= '~' ? c : '?';

	if (c >= 0x121 && c <= 0x12A) return '0' + c - 0x121;
	if (c >= 0x12B && c <= 0x144) return 'A' + c - 0x12B;
	if (c >= 0x145 && c <= 0x15E) return 'a' + c - 0x145;
	switch (c) {
		case 0x1AE: return '.';
		case 0x1B3: return '\'';
		case 0x1BE: return '-';
		case 0x1DE: return ' ';
	}
	return '?';
}

typedef struct {
	u32 pid;
	u32 otId;
	u32 ivs; // HP, Attack, Defense, Speed, Sp. Atk, Sp. Def, 5 bits each from bit 0
	u8 evs[6]; // In the same order as the IVs
	u16 species;
	u16 item;
	u8 ability;
	bool hiddenAbility;
	u8 gender; // 0: male, 1: female, 2: none
	u8 level;
	u8 nature;
	u8 friendship; // Egg cycles left for eggs
	bool egg;
	unsigned char name[NICKNAME_LEN + 1];
} PkmnInfo;

// The next key for the encryption of Pokemon data
static u16 nextKey(u32 *seed) {
	*seed = *seed * 0x41C64E6D + 0x6073;
	return *seed >> 16;
}

static u16 read16(u32 addr) {
	return read32(addr & ~3) >> ((addr & 2) * 8);
}

// Returns false if the checksum is wrong
static bool readPkmn(u32 mon, bool gen5, bool inBox, PkmnInfo *info) {
	static u16 data[BOX_DATA_SIZE / 2];

	const u32 pid = read32(mon);
	const u32 flags = read32(mon + 4); // Bit 0: party data is decrypted, bit 1: box data is, upper half: checksum
	const u16 checksum = flags >> 16;

	u32 seed = checksum;
	u16 sum = 0;
	for (int i = 0; i < BOX_DATA_SIZE / 2; i++) {
		const u16 key = nextKey(&seed);
		data[i] = read16(mon + 8 + i * 2) ^ ((flags & BIT(1)) ? 0 : key);
		sum += data[i];
	}
	if (sum != checksum)
		return false;

	// The blocks are stored in the PID's permutation of ABCD, in alphabetical order
	const u16 *blocks[4];
	u8 left[4] = {0, 1, 2, 3};
	int order = ((pid >> 13) & 0x1F) % 24;
	for (int i = 0, perms = 6; i < 4; i++) {
		const int pick = order / perms;
		order %= perms;
		blocks[left[pick]] = data + i * 0x10;
		for (int j = pick; j < 3; j++)
			left[j] = left[j + 1];
		if (i < 3)
			perms /= 3 - i;
	}
	const u16 *a = blocks[0], *b = blocks[1], *c = blocks[2];

	info->pid = pid;
	info->species = a[0];
	info->item = a[1];
	info->otId = a[2] | (u32)a[3] << 16;
	info->ability = a[6] >> 8;
	info->hiddenAbility = gen5 && (b[13] & BIT(0));
	info->friendship = a[6];
	info->egg = b[9] & BIT(14);
	for (int i = 0; i < 6; i++)
		info->evs[i] = a[8 + i / 2] >> (i % 2 * 8);
	info->ivs = b[8] | (u32)b[9] << 16;
	info->gender = (b[12] >> 1) & 3;
	info->nature = gen5 ? b[12] >> 8 : pid % 25;

	int len = 0;
	while (len < NICKNAME_LEN && c[len] != 0xFFFF) {
		info->name[len] = toAscii(c[len], gen5);
		len++;
	}
	info->name[len] = 0;

	info->level = 0;
	if (!inBox) {
		// Party data has the PID as its seed, the level is in the third halfword
		seed = pid;
		u16 key = 0;
		for (int i = 0; i < 3; i++)
			key = nextKey(&seed);
		info->level = read16(mon + 8 + BOX_DATA_SIZE + 4) ^ ((flags & BIT(0)) ? 0 : key);
	}

	return info->nature < 25;
}

// Prints from a list that only has the IDs with their bit set, returns false if it's not one of them
static bool printListedName(int x, int y, const u8 *names, const u32 *listed, int words, u32 id) {
	if (id >= words * 32 || !((listed[id / 32] >> (id % 32)) & 1))
		return false;
	int index = 0;
	for (u32 i = 0; i < id; i++)
		index += (listed[i / 32] >> (i % 32)) & 1;
	printName(x, y, names, index);
	return true;
}

static void drawPkmn(const PkmnInfo *info, u32 trainerId, bool owned) {
	if (info->egg) {
		printLabel(4, "Egg:");
		printListedName(6, 4, eggSpeciesNames, eggSpecies, 21, info->species);
		printStr(17, 4, "No.");
		printNum(20, 4, info->species);
		printLabel(17, "Steps Left");
		printStr(14, 17, "About");
		printNum(20, 17, info->friendship * 255);
	} else {
		print(1, 4, info->name, FONT_LIGHT_BLUE, false);
		printStr(13, 4, "No.");
		printNum(16, 4, info->species);
		if (info->level) {
			printStr(21, 4, "Lv.");
			printNum(24, 4, info->level);
		}
		printLabel(10, "Held Item");
		if (!info->item) {
			printStr(14, 10, "None");
		} else if (!printListedName(14, 10, heldItemsNames, heldItems, 19, info->item)) {
			printStr(14, 10, "No.");
			printNum(17, 10, info->item);
		}
		if (owned) {
			printLabel(17, "Friendship");
			printNum(14, 17, info->friendship);
		}
	}

	printLabel(6, "Gender");
	printStr(14, 6, info->gender == 0 ? "Male" : (info->gender == 1 ? "Female" : "None"));
	printLabel(7, "Nature");
	printName(14, 7, natureNames, info->nature);
	printLabel(8, "Ability");
	const int abilityEnd = info->ability < ABILITY_COUNT ? printName(14, 8, abilityNames, info->ability)
		: printNum(14, 8, info->ability);
	if (info->hiddenAbility)
		printStr(abilityEnd + 1, 8, "(H)");

	// Eggs get the ID of who hatches them
	const u32 otId = info->egg ? trainerId : info->otId;
	const bool shiny = ((otId >> 16) ^ (otId & 0xFFFF) ^ (info->pid >> 16) ^ (info->pid & 0xFFFF)) < 8;
	printLabel(9, "Shiny");
	print(14, 9, (const unsigned char *)(shiny ? "Yes" : "No"), shiny ? FONT_LIME : FONT_LIGHT_BLUE, false);

	// Shown in the summary screen's order, with Speed last
	static const u8 statOrder[6] = {0, 1, 2, 4, 5, 3};
	const bool showEvs = owned && !info->egg; // Eggs don't have any
	printLabel(11, "     HP  Atk Def SpA SpD Spe");
	printLabel(12, "IVs");
	if (showEvs)
		printLabel(13, "EVs");
	u32 typeBits = 0, powerBits = 0;
	for (int i = 0; i < 6; i++) {
		printNum(6 + i * 4, 12, (info->ivs >> (statOrder[i] * 5)) & 31);
		if (showEvs)
			printNum(6 + i * 4, 13, info->evs[statOrder[i]]);
		const u32 iv = info->ivs >> (i * 5);
		typeBits |= (iv & 1) << i;
		powerBits |= ((iv >> 1) & 1) << i;
	}

	printLabel(14, "Hidden Power");
	printName(14, 14, hpTypeNames, typeBits * 15 / 63);
	printNum(23, 14, powerBits * 40 / 63 + 30);

	printLabel(16, "PID");
	printHex(14, 16, info->pid, 4, FONT_LIGHT_BLUE, false);
}

static u64 readRngState(const GameOffsets *game) {
	if (game->battleOverlay)
		return read32(game->rngState);
	const u32 state = read32(game->rngState);
	return read32(state) | (u64)read32(state + 4) << 32;
}

// How many times the RNG has to advance to get from one state to another.
// An LCG's lowest n bits repeat every 2^n advances, so this can go bit by bit
static u64 getAdvances(u64 from, u64 to, bool gen5) {
	u64 mul = gen5 ? 0x5D588B656C078965 : 0x41C64E6D;
	u64 add = gen5 ? 0x269EC3 : 0x6073;
	const u64 mask = gen5 ? ~0ull : 0xFFFFFFFF;

	u64 advances = 0;
	for (u64 bit = 1; bit & mask; bit <<= 1) {
		if ((from ^ to) & bit) {
			from = from * mul + add;
			advances |= bit;
		}
		add *= mul + 1;
		mul *= mul;
	}
	return advances;
}

static void printRngState(int y, u64 state, bool gen5) {
	if (gen5) {
		printHex(14, y, state >> 32, 4, FONT_LIGHT_BLUE, false);
		printHex(22, y, state, 4, FONT_LIGHT_BLUE, false);
	} else {
		printHex(14, y, state, 4, FONT_LIGHT_BLUE, false);
	}
}

typedef struct {
	const GameOffsets *game;
	u32 parties[VIEW_BOX];
	int counts[VIEW_COUNT];
	Boxes boxes;
	View view;
	int slot;
} Page;

static void drawPkmnInfo(const Page *page) {
	const GameOffsets *game = page->game;
	const bool gen5 = !game->battleOverlay;
	clearScreen(false);

	printLabel(0, "PKMN Info");
	for (int i = 0; i < 4; i++)
		printChar(27 + i, 0, game->gameCode >> (i * 8), FONT_LIGHT_BLUE, false);

	const u64 rngState = readRngState(game);
	printLabel(2, "PRNG Seed");
	printRngState(2, rngState, gen5);

	if (snapshot.gameCode == game->gameCode) {
		printLabel(20, "Snapshot");
		printRngState(20, snapshot.rngState, gen5);
		printLabel(21, "Advances");
		const u64 advances = getAdvances(snapshot.rngState, rngState, gen5);
		if (advances < 100000000)
			printNum(14, 21, advances);
		else // Can't be reached by playing
			printStr(14, 21, "Seed was reset");
	}
	print(1, 23, (const unsigned char *)"Y: Seed snapshot  SELECT: View", FONT_LIGHT_GRAY, false);

	const int count = page->counts[page->view];
	if (count == 0) {
		print(1, 4, (const unsigned char *)(page->view == VIEW_ENEMY ? "No Active Battle" : "No Party"), FONT_LIGHT_GRAY, false);
		return;
	}

	const bool inBox = page->view == VIEW_BOX;
	const u32 mon = inBox ? page->boxes.first + page->boxes.number * page->boxes.size + page->slot * BOX_MON_SIZE
		: page->parties[page->view] + 8 + page->slot * (gen5 ? 0xDC : 0xEC);
	PkmnInfo info;
	const bool valid = readPkmn(mon, gen5, inBox, &info);
	if (inBox && ((read32(mon) == 0 && read32(mon + 4) == 0) || (valid && info.species == 0)))
		print(1, 4, (const unsigned char *)"Empty Slot", FONT_LIGHT_GRAY, false);
	else if (valid && info.species)
		drawPkmn(&info, read32(page->parties[VIEW_PARTY] + game->trainerId), page->view != VIEW_ENEMY);
	else
		print(1, 4, (const unsigned char *)"Invalid Data", FONT_RED, false);

	if (inBox) {
		printLabel(18, "Box       Slot       < >");
		printNum(5, 18, page->boxes.number + 1);
		print(1, 19, (const unsigned char *)"Up/Down: Change box", FONT_LIGHT_GRAY, false);
	} else {
		printLabel(18, page->view == VIEW_ENEMY ? "Enemy" : "Party");
		printStr(22, 18, "< >");
	}
	const int x = printNum(inBox ? 16 : 7, 18, page->slot + 1);
	printStr(x, 18, "/");
	printNum(x + 1, 18, count);
}

void pkmnInfo(void) {
	Page page;
	page.game = getGameOffsets();
	if (!page.game)
		return;

	(*changeMpu)();

	// The game is paused, so none of this can change while the page is open
	const u32 monSize = page.game->battleOverlay ? 0xEC : 0xDC;
	page.parties[VIEW_ENEMY] = getEnemyParty(page.game);
	const u32 saveData = getSaveData(page.game);
	page.parties[VIEW_PARTY] = saveData ? saveData + page.game->party : 0;
	page.view = getSelection(page.game, saveData, &page.boxes, &page.slot);
	for (int i = 0; i < VIEW_BOX; i++)
		page.counts[i] = getPartyCount(page.parties[i], monSize);
	page.counts[VIEW_BOX] = page.boxes.first ? BOX_MONS : 0;
	if (page.counts[VIEW_ENEMY])
		page.view = VIEW_ENEMY;
	if (page.slot >= page.counts[page.view])
		page.slot = 0;

	while (1) {
		drawPkmnInfo(&page);
		waitKeys(KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT | KEY_Y | KEY_SELECT | KEY_B);

		if (KEYS & KEY_B) {
			break;
		} else if (KEYS & KEY_Y) {
			snapshot.gameCode = page.game->gameCode;
			snapshot.rngState = readRngState(page.game);
		} else if (KEYS & KEY_SELECT) {
			const View oldView = page.view;
			do { // Skip the views without any Pokemon
				page.view = (page.view + 1) % VIEW_COUNT;
			} while (page.view != oldView && !page.counts[page.view]);
			if (page.view != oldView)
				page.slot = 0;
		} else if (KEYS & (KEY_UP | KEY_DOWN)) {
			if (page.view == VIEW_BOX)
				page.boxes.number = (page.boxes.number + ((KEYS & KEY_DOWN) ? 1 : page.boxes.count - 1)) % page.boxes.count;
		} else if (KEYS & KEY_LEFT) {
			if (page.slot > 0)
				page.slot--;
		} else if (KEYS & KEY_RIGHT) {
			if (page.slot < page.counts[page.view] - 1)
				page.slot++;
		}
	}

	// Wait for release, so that the main menu doesn't also see B and exit
	do {
		while (REG_VCOUNT != 191) mySwiDelay(100);
		while (REG_VCOUNT == 191) mySwiDelay(100);
	} while (KEYS & KEY_B);

	(*revertMpu)();
}

#endif
