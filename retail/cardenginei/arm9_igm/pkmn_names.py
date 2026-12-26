#!/usr/bin/env python3
# Generates source/pkmn_names.h, run it from this folder after changing a name.
# The names are packed as there's little space left in the in-game menu.

import re

# In order of ID
LISTS = {
"natureNames": """
Hardy, Lonely, Brave, Adamant, Naughty, Bold, Docile, Relaxed, Impish, Lax, Timid, Hasty, Serious,
Jolly, Naive, Modest, Mild, Quiet, Bashful, Rash, Calm, Gentle, Sassy, Careful, Quirky
""",

# By the Hidden Power formula's result
"hpTypeNames": """
Fighting, Flying, Poison, Ground, Rock, Bug, Ghost, Steel, Fire, Water, Grass, Electric, Psychic,
Ice, Dragon, Dark
""",

"abilityNames": """
-, Stench, Drizzle, Speed Boost, Battle Armor, Sturdy, Damp, Limber, Sand Veil, Static, Volt Absorb,
Water Absorb, Oblivious, Cloud Nine, Compoundeyes, Insomnia, Color Change, Immunity, Flash Fire,
Shield Dust, Own Tempo, Suction Cups, Intimidate, Shadow Tag, Rough Skin, Wonder Guard, Levitate,
Effect Spore, Synchronize, Clear Body, Natural Cure, Lightningrod, Serene Grace, Swift Swim,
Chlorophyll, Illuminate, Trace, Huge Power, Poison Point, Inner Focus, Magma Armor, Water Veil,
Magnet Pull, Soundproof, Rain Dish, Sand Stream, Pressure, Thick Fat, Early Bird, Flame Body, Run
Away, Keen Eye, Hyper Cutter, Pickup, Truant, Hustle, Cute Charm, Plus, Minus, Forecast, Sticky
Hold, Shed Skin, Guts, Marvel Scale, Liquid Ooze, Overgrow, Blaze, Torrent, Swarm, Rock Head,
Drought, Arena Trap, Vital Spirit, White Smoke, Pure Power, Shell Armor, Air Lock, Tangled Feet,
Motor Drive, Rivalry, Steadfast, Snow Cloak, Gluttony, Anger Point, Unburden, Heatproof, Simple, Dry
Skin, Download, Iron Fist, Poison Heal, Adaptability, Skill Link, Hydration, Solar Power, Quick
Feet, Normalize, Sniper, Magic Guard, No Guard, Stall, Technician, Leaf Guard, Klutz, Mold Breaker,
Super Luck, Aftermath, Anticipation, Forewarn, Unaware, Tinted Lens, Filter, Slow Start, Scrappy,
Storm Drain, Ice Body, Solid Rock, Snow Warning, Honey Gather, Frisk, Reckless, Multitype, Flower
Gift, Bad Dreams, Pickpocket, Sheer Force, Contrary, Unnerve, Defiant, Defeatist, Cursed Body,
Healer, Friend Guard, Weak Armor, Heavy Metal, Light Metal, Multiscale, Toxic Boost, Flare Boost,
Harvest, Telepathy, Moody, Overcoat, Poison Touch, Regenerator, Big Pecks, Sand Rush, Wonder Skin,
Analytic, Illusion, Imposter, Infiltrator, Mummy, Moxie, Justified, Rattled, Magic Bounce, Sap
Sipper, Prankster, Sand Force, Iron Barbs, Zen Mode, Victory Star, Turboblaze, Teravolt
""",
}

# With the ID before each name
LISTED = {
# Species that can be in eggs, as eggs are all named "Egg"
("eggSpecies", 21): """
1 Bulbasaur, 4 Charmander, 7 Squirtle, 10 Caterpie, 13 Weedle, 16 Pidgey, 19 Rattata, 21 Spearow, 23
Ekans, 25 Pikachu, 27 Sandshrew, 29 Nidoran F, 32 Nidoran M, 35 Clefairy, 37 Vulpix, 39 Jigglypuff,
41 Zubat, 43 Oddish, 46 Paras, 48 Venonat, 50 Diglett, 52 Meowth, 54 Psyduck, 56 Mankey, 58
Growlithe, 60 Poliwag, 63 Abra, 66 Machop, 69 Bellsprout, 72 Tentacool, 74 Geodude, 77 Ponyta, 79
Slowpoke, 81 Magnemite, 83 Farfetch'd, 84 Doduo, 86 Seel, 88 Grimer, 90 Shellder, 92 Gastly, 95
Onix, 96 Drowzee, 98 Krabby, 100 Voltorb, 102 Exeggcute, 104 Cubone, 106 Hitmonlee, 107 Hitmonchan,
108 Lickitung, 109 Koffing, 111 Rhyhorn, 113 Chansey, 114 Tangela, 115 Kangaskhan, 116 Horsea, 118
Goldeen, 120 Staryu, 122 Mr. Mime, 123 Scyther, 124 Jynx, 125 Electabuzz, 126 Magmar, 127 Pinsir,
128 Tauros, 129 Magikarp, 131 Lapras, 132 Ditto, 133 Eevee, 137 Porygon, 138 Omanyte, 140 Kabuto,
142 Aerodactyl, 143 Snorlax, 147 Dratini, 152 Chikorita, 155 Cyndaquil, 158 Totodile, 161 Sentret,
163 Hoothoot, 165 Ledyba, 167 Spinarak, 170 Chinchou, 172 Pichu, 173 Cleffa, 174 Igglybuff, 175
Togepi, 176 Togetic, 177 Natu, 179 Mareep, 183 Marill, 185 Sudowoodo, 187 Hoppip, 190 Aipom, 191
Sunkern, 193 Yanma, 194 Wooper, 198 Murkrow, 200 Misdreavus, 201 Unown, 202 Wobbuffet, 203
Girafarig, 204 Pineco, 206 Dunsparce, 207 Gligar, 209 Snubbull, 211 Qwilfish, 213 Shuckle, 214
Heracross, 215 Sneasel, 216 Teddiursa, 218 Slugma, 220 Swinub, 222 Corsola, 223 Remoraid, 225
Delibird, 226 Mantine, 227 Skarmory, 228 Houndour, 231 Phanpy, 234 Stantler, 235 Smeargle, 236
Tyrogue, 237 Hitmontop, 238 Smoochum, 239 Elekid, 240 Magby, 241 Miltank, 246 Larvitar, 252 Treecko,
255 Torchic, 258 Mudkip, 261 Poochyena, 263 Zigzagoon, 265 Wurmple, 270 Lotad, 273 Seedot, 276
Taillow, 278 Wingull, 280 Ralts, 283 Surskit, 285 Shroomish, 287 Slakoth, 290 Nincada, 293 Whismur,
296 Makuhita, 298 Azurill, 299 Nosepass, 300 Skitty, 302 Sableye, 303 Mawile, 304 Aron, 307
Meditite, 309 Electrike, 311 Plusle, 312 Minun, 313 Volbeat, 314 Illumise, 315 Roselia, 316 Gulpin,
318 Carvanha, 320 Wailmer, 322 Numel, 324 Torkoal, 325 Spoink, 327 Spinda, 328 Trapinch, 331 Cacnea,
333 Swablu, 335 Zangoose, 336 Seviper, 337 Lunatone, 338 Solrock, 339 Barboach, 341 Corphish, 343
Baltoy, 345 Lileep, 347 Anorith, 349 Feebas, 351 Castform, 352 Kecleon, 353 Shuppet, 355 Duskull,
357 Tropius, 358 Chimecho, 359 Absol, 360 Wynaut, 361 Snorunt, 363 Spheal, 366 Clamperl, 369
Relicanth, 370 Luvdisc, 371 Bagon, 374 Beldum, 387 Turtwig, 390 Chimchar, 393 Piplup, 396 Starly,
399 Bidoof, 401 Kricketot, 403 Shinx, 406 Budew, 408 Cranidos, 410 Shieldon, 412 Burmy, 415 Combee,
417 Pachirisu, 418 Buizel, 420 Cherubi, 422 Shellos, 425 Drifloon, 427 Buneary, 431 Glameow, 433
Chingling, 434 Stunky, 436 Bronzor, 438 Bonsly, 439 Mime Jr., 440 Happiny, 441 Chatot, 442
Spiritomb, 443 Gible, 446 Munchlax, 447 Riolu, 448 Lucario, 449 Hippopotas, 451 Skorupi, 453
Croagunk, 455 Carnivine, 456 Finneon, 458 Mantyke, 459 Snover, 479 Rotom, 489 Phione, 490 Manaphy,
495 Snivy, 498 Tepig, 501 Oshawott, 504 Patrat, 506 Lillipup, 509 Purrloin, 511 Pansage, 513
Pansear, 515 Panpour, 517 Munna, 519 Pidove, 522 Blitzle, 524 Roggenrola, 527 Woobat, 529 Drilbur,
531 Audino, 532 Timburr, 535 Tympole, 538 Throh, 539 Sawk, 540 Sewaddle, 543 Venipede, 546 Cottonee,
548 Petilil, 550 Basculin, 551 Sandile, 554 Darumaka, 556 Maractus, 557 Dwebble, 559 Scraggy, 561
Sigilyph, 562 Yamask, 564 Tirtouga, 566 Archen, 568 Trubbish, 570 Zorua, 572 Minccino, 574 Gothita,
577 Solosis, 580 Ducklett, 582 Vanillite, 585 Deerling, 587 Emolga, 588 Karrablast, 590 Foongus, 592
Frillish, 594 Alomomola, 595 Joltik, 597 Ferroseed, 599 Klink, 602 Tynamo, 605 Elgyem, 607 Litwick,
610 Axew, 613 Cubchoo, 615 Cryogonal, 616 Shelmet, 618 Stunfisk, 619 Mienfoo, 621 Druddigon, 622
Golett, 624 Pawniard, 626 Bouffalant, 627 Rufflet, 629 Vullaby, 631 Heatmor, 632 Durant, 633 Deino,
636 Larvesta
""",

# Items that wild Pokemon can hold
("heldItems", 19): """
33 Moomoo Milk, 43 Berry Juice, 44 Sacred Ash, 80 Sun Stone, 81 Moon Stone, 86 Tiny Mushroom, 87 Big
Mushroom, 88 Pearl, 89 Big Pearl, 90 Stardust, 91 Star Piece, 92 Nugget, 93 Heart Scale, 94 Honey,
106 Rare Bone, 110 Oval Stone, 149 Cheri Berry, 150 Chesto Berry, 151 Pecha Berry, 152 Rawst Berry,
153 Aspear Berry, 154 Leppa Berry, 155 Oran Berry, 156 Persim Berry, 157 Lum Berry, 158 Sitrus
Berry, 184 Occa Berry, 185 Passho Berry, 186 Wacan Berry, 187 Rindo Berry, 188 Yache Berry, 189
Chople Berry, 190 Kebia Berry, 191 Shuca Berry, 192 Coba Berry, 193 Payapa Berry, 194 Tanga Berry,
195 Charti Berry, 196 Kasib Berry, 197 Haban Berry, 198 Colbur Berry, 199 Babiri Berry, 200 Chilan
Berry, 217 Quick Claw, 219 Mental Herb, 221 King's Rock, 222 Silver Powder, 226 Deep Sea Tooth, 227
Deep Sea Scale, 228 Smoke Ball, 229 Everstone, 231 Lucky Egg, 233 Metal Coat, 234 Leftovers, 235
Dragon Scale, 236 Light Ball, 237 Soft Sand, 238 Hard Stone, 239 Miracle Seed, 241 Black Belt, 243
Mystic Water, 244 Sharp Beak, 245 Poison Barb, 246 Never-Melt Ice, 247 Spell Tag, 248 Twisted Spoon,
250 Dragon Fang, 256 Lucky Punch, 257 Metal Powder, 258 Thick Club, 259 Stick, 265 Wide Lens, 268
Expert Belt, 269 Light Clay, 272 Toxic Orb, 273 Flame Orb, 274 Quick Powder, 277 Metronome, 279
Lagging Tail, 281 Black Sludge, 286 Grip Claw, 288 Sticky Barb, 295 Shed Shell, 296 Big Root, 322
Electirizer, 323 Magmarizer, 541 Air Balloon, 545 Absorb Bulb, 580 Balm Mushroom, 581 Big Nugget,
583 Comet Shard
""",
}

CHARS = "\0abcdefghijklmnopqrstuvwxyz -.'"


def split(text):
	return " ".join(text.split()).split(", ")


def pack(names):
	bits = count = 0
	for name in names:
		# Only the letters that start a word are uppercase, so the case isn't stored
		assert re.sub(r"(^|[ -])([a-z])", lambda m: m[0].upper(), name.lower()) == name, name
		for c in name.lower() + "\0":
			bits |= CHARS.index(c) << (count * 5)
			count += 1
	return bits.to_bytes(count * 5 // 8 + 2, "little") # The reader needs an extra byte


def array(kind, name, values, digits, per_line):
	lines = [values[i:i + per_line] for i in range(0, len(values), per_line)]
	rows = "".join("\t" + " ".join(f"0x{v:0{digits}X}," for v in line) + "\n" for line in lines)
	return f"static const {kind} {name}[] = {{\n{rows}}};\n\n"


out = """// Generated by pkmn_names.py, don't edit
#ifndef PKMN_NAMES_H
#define PKMN_NAMES_H

#include <nds/ndstypes.h>

// 5 bits for each character: 0 ends a name, then a to z, space, dash, period, apostrophe

"""
for name, text in LISTS.items():
	names = split(text)
	if name == "abilityNames":
		out += f"#define ABILITY_COUNT {len(names)}\n"
	out += array("u8", name, pack(names), 2, 20)
for (name, words), text in LISTED.items():
	entries = [entry.split(" ", 1) for entry in split(text)]
	listed = [0] * words
	for number, _ in entries:
		listed[int(number) // 32] |= 1 << (int(number) % 32)
	out += "// A bit for each ID that has a name\n" + array("u32", name, listed, 8, 7)
	out += array("u8", name + "Names", pack([entry[1] for entry in entries]), 2, 20)
with open("source/pkmn_names.h", "w") as f:
	f.write(out + "#endif // PKMN_NAMES_H\n")
