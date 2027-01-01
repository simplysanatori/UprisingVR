// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// StreetPass: its help, its menu and the gems (40, 41, 50).
// The format is in layouts.h.

#include "uprising_vr/one_screen/menus/layouts.h"

namespace UprisingVr::Menus {

std::string_view StreetLayouts() {
    return R"(
# StreetPass's help: the slides smaller on the left, the lower screen's words and Next beside them.
page 40 streethelp
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part temple   200 240   200 240    1     c
part slides   200 120   105 116    0.52  0.3 clip=0,0,400,240
part words    160 90    303 98     0.62  0.7
part next     160 200   303 176    0.62  0.7 id=D85F87BF
mesh MenPresentHelpUp0000 NN_U0003 left     # the sun, the moon and the temple keep their shape
mesh MenPresentHelpUp0000 NN_U0004 right
mesh MenPresentHelpUp0000 NN_U0005 temple
mesh MenPresentHelpUp0000 * paper
mesh MenPresentHelpUp* * slides
mesh MenPresentHelpBt0000 * drop
mesh MenPresentHelpBt0001 * next
mesh MenPresentHelpBt0003 * words
words top 378 -4 404 18 drop
words top -100 -100 500 300 slides
words bottom -400 -400 400 400 words

# StreetPass: the top screen's words or your gem on the left, the three buttons and the bag right.
page 41 streetpass
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part info     200 105   134 108    0.66  0.3 onscreen
part hint     200 224   200 224    0.85  c middle
part make     180 35    334 68     0.5   0.8 id=49CD5916
part fusion   160 97    334 107    0.5   0.8 id=8219098C
part case     140 158   334 146    0.5   0.8 id=4AE8B611
part bag      275 194   334 26     0.45  0.8 clip=0,0,320,240   # no id: one tap picks here
part back     0 240     0 240      0.545 l
mesh MenPresentSeedUp0000 bg,ds1,line paper
mesh MenPresentSeedUp0000 ksua_L,kazari_L left
mesh MenPresentSeedUp0000 * right
mesh MenPresentSeedUp0666 help_88 paper
mesh MenPresentSeedUp0666 NN_U0602 left
mesh MenPresentSeedUp0666 Plt_* info
mesh MenPresentSeedUp0666 * right
mesh MenPresentSeedUp000* * info      # your gem and who you are, or its weapon (X)
mesh MenCmnBg0000 * drop
mesh MenPresentSeedBt0001 * case
mesh MenPresentSeedBt0002 * fusion
mesh MenPresentSeedBt0003 * make
mesh MenPresentSeedBt0004 * bag
mesh CmnBack0000 * back
mesh MenPresentTopUp0003 * info
words top 378 -4 404 18 drop
words top 0 202 400 244 hint
words top -10 186 140 210 left
words top 290 186 410 210 right
words top -100 -10 500 30 left       # the gem's name stays on the black
words top -100 30 500 186 info
words bottom 260 190 320 240 bag

# The gems. Bag and sundae stay with the grid as on the game's screen, a gem may be pulled onto them.
# The windows over them go with the grid too. The weapon and hearts questions weren't seen (no gem).
page 50 gems
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part info     200 105   108 98     0.52  0.3
part hint     200 224   200 224    0.85  c middle
part hearts   400 214   400 214    1     r
part grid     160 120   306 91     0.57  0.8 clip=0,0,320,240
part back     0 240     0 240      0.545 l
mesh MenPresentSeedUp0000 bg,ds1,line paper
mesh MenPresentSeedUp0000 ksua_L,kazari_L left
mesh MenPresentSeedUp0000 * right
mesh MenPresentSeedUp0666 help_88 paper
mesh MenPresentSeedUp0666 NN_U0602 left
mesh MenPresentSeedUp0666 Plt_* info
mesh MenPresentSeedUp0666 * right
mesh MenPreSdListUp0102 * hearts
mesh MenPreSdListUp* * info
mesh MenPresentSeedUp000* * info
mesh MenPreSdListBt0000 Plt_* drop
mesh MenPreSdListBt010* NN_B0111 drop
mesh MenPreSdListBt010* * grid        # the windows over the gems: the sundae's note (seen), its questions (not)
mesh MenPreSdListBt000* * grid
mesh MenPresentSeedBt9999 * back
mesh MenPresentTopUp0003 * info
words top 378 -4 404 18 drop
words top -10 186 140 208 left
words top 0 202 400 244 hint
words top 300 150 410 214 hearts
words top -100 -10 500 30 left       # the gem's name stays on the black
words top -100 30 500 186 info
words bottom -400 -400 400 400 grid
)";
}

} // namespace UprisingVr::Menus
