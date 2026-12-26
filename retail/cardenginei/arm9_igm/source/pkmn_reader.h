#ifndef PKMN_READER_H
#define PKMN_READER_H

#include <nds/ndstypes.h>

#ifndef B4DS

// Whether the running game is one we have RAM offsets for
bool pkmnSupported(void);

// Shows the info page, returns when B is pressed. Never writes to game RAM
void pkmnInfo(void);

#endif

#endif // PKMN_READER_H
