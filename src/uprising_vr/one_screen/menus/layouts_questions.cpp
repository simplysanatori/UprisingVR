// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Every page's questions and messages: the box alone, in the middle of the picture, over a dark
// layer (kiu_menu.h Part::asks). The format is in layouts.h.

#include "uprising_vr/one_screen/menus/layouts.h"

namespace UprisingVr::Menus {

std::string_view QuestionLayouts() {
    return R"(
page 122 questions
part dialog   160 120   200 120    0.72  c asks solid centred wider=14 clip=19,21,301,219 round=11   # the game's 2D box: paper in a black square
part window   160 120   200 120    0.72  c asks clip=0,0,320,240   # as a model: a light edge beside the screen
part sign     160 120   209 126    0.72  c asks still  # its "!", off the corner's ornament
part fuse     233 110   200 84     1     c asks        # Fuse, Cancel: one under the other
part cancel   171 185   200 160    1     c asks
part fused    159 120   200 120    1     c asks        # Equip? No, Yes, once it's fused
part try      231 46    200 50     0.9   c asks        # Try It!, Equip It!, Back
part equip    207 120   200 117    0.9   c asks
part back     184 200   200 189    0.9   c asks
part choice   160 120   200 120    0.9   c asks
part buy      161 115   200 120    1     c asks=0.1    # a line of text, No, Yes
part sell     161 124   200 120    1     c asks=0.1 nolines   # and what he gets for it
part note     160 120   200 120    0.72  c asks solid even=57,54,263,186   # Offering's: a light painted in its middle
part pick     159 112   200 120    1     c asks clip=28,37,290,187.5   # a list's kinds; its tip pointed at All
part again    246 41    42 132     0.39  0.3 asks=0.5     # Again, OK, Quit: under the set they're about
part ok       238 119   98 132     0.39  0.3 asks=0.5
part quit     226 198   154 132    0.39  0.3 asks=0.5
part count    160 120   200 120    0.72  c id=E13AA578 asks   # a room's players: arrows, OK
part unknown  160 120   200 120    0.72  c asks
mesh MenCmnWindowBt0000 mark01 sign
mesh MenCmnWindowBt0000 * window
mesh MenAltermixBt0010 base,pPlane2,pPlane4,A,B,Kakeru drop    # its dim, which leaves a row and a column
mesh MenAltermixBt0010 NN_B0001,cursor8 fuse
mesh MenAltermixBt001* NN_B00003,cursor3,NN_B00005,cursor5,base2 fused   # a name of its own: its words aren't Fuse's
mesh MenAltermixBt0010 * cancel
mesh MenEquipBt0130 NN_B0000,cursor8 try
mesh MenEquipBt0130 NN_B0003,cursor7 back
mesh MenEquipBt0130 * equip
mesh MenAlterbuyBt0130 * buy
mesh MenAltersoldBt0130 * sell
mesh MenEquipBt0220 base00,base01 drop  # its dim, which leaves the set
mesh MenEquipBt0220 NN_B1000,cursor10 again
mesh MenEquipBt0220 NN_B1002,cursor12 quit
mesh MenEquipBt0220 * ok
mesh MenEquipBt0221 * choice
mesh MenColGifBt0005 * note
mesh MenOnlineSelgmBt0008 * count
mesh MenEquipBt0131 * pick
mesh MenAlterbuyBt0131 * pick
mesh MenAltersoldBt0131 * pick
# What is written on each.
words bottom -1 -1 321 148 fuse
words bottom -1 148 321 241 cancel
words bottom -1 -1 321 79 try
words bottom -1 79 321 160 equip
words bottom -1 160 321 241 back
words bottom -1 -1 321 76 again
words bottom -1 76 321 162 ok
words bottom -1 162 321 241 quit
)";
}

} // namespace UprisingVr::Menus
