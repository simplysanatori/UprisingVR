// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The How to Play list, Dialogue and Menu, name and birthday, the list of idols (8, 24, 45, 46).
// The format is in layouts.h.

#include "uprising_vr/one_screen/menus/layouts.h"

namespace UprisingVr::Menus {

std::string_view ListLayouts() {
    return R"(
# The films' list: the picture of the film smaller on the left, the list with View All on the right.
# Back is at the top of the game's screen here, it goes where it is on the other pages.
page 8 howto
part paper    0 0       0 0        1     w
part title    200 43    101 72     0.48  0.3
part film     200 171   101 138    0.47  0.3 clip=0,0,400,240
part list     320 0     398 40     0.62  0.7 clip=0,0,320,230.4
part band     0 36      0 240      0.65  w stretch=3 still clip=-60,-8,430,36   # its black alone
part back     0 40      3 238      0.65  l
mesh MenHowtoplayUp0000 bse paper
mesh MenHowtoplayUp0000 NN_U0001 title
mesh MenHowtoplayUp0000 * film
mesh MenHowtoplayBt0000 * drop
mesh MenHowtoplayBt0002 NN_B0003 band   # the black band behind Back and View All, at the bottom here
mesh MenHowtoplayBt9999 NN_B0002 drop
mesh MenHowtoplayBt9999 * back
mesh MenHowtoplayBt* * list
mesh MenCmnScbar * list
words top 378 -4 404 18 drop
words top -100 -100 500 300 title
words bottom -400 -400 400 400 list

page 24 dialogue
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  200 120   297 116    0.4   0.75 onscreen
part hint     200 224   200 224    0.85  c middle
part talk     1 0       2 76       0.6   l
part skin     1 0       2 76       0.6   l
part back     0 240     0 240      0.545 l
mesh MenOptionTopUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionTopUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionTopUp0000 NN_U0006 right
mesh MenOptionTopUp0000 NN_U0006* left
mesh MenOptionTopUp0000 * right
mesh MenOptionOtherExtraBt0000 * drop
mesh MenOptionOtherExtraBt0001 * talk
mesh MenOptionOtherExtraBt0002 * skin
mesh MenOptionOtherExtraBt9999 * back
top * * picture
words top 378 -4 404 18 drop
words top 0 183 400 244 hint

# Make changes?, and the two messages before the name.
page 45 changes
part paper    0 0       -9 -4      1.06  v
part ground   0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part board    195 10    195 3      0.72  c
part hint     200 224   200 226    0.85  c middle
part yes      187 55    140 178    0.44  c   # no id: one tap picks here
part no       134 163   260 178    0.44  c
part window   160 120   200 120    0.85  c clip=14,16,306,224 round=6
part back     0 240     0 240      0.545 l
mesh MenSelFileUp0001 Bg0007,NN_U0009,NN_U0010,NN_B0004,FileNum*,MiiDynamic* board
mesh MenSelFileUp0002 * board
mesh MenSelFileUp0001 NN_U0000,NN_U0001,NN_U0002,NN_U0004 paper
mesh MenSelFileUp0001 NN_U0003 ground
mesh MenSelFileUp0001 NN_U0005 left
mesh MenSelFileUp0001 NN_U0006,NN_U0007* right
mesh MenSelnameBt0000 * drop
mesh MenSelnameBt0001 polySurface* drop   # the ornament down the side
mesh MenSelnameBt0001 * yes
mesh MenSelnameBt0002 * no
mesh MenSelnameBt9999 * back
words top 378 -4 404 18 drop
words top 0 183 400 244 hint
words top 0 0 400 200 board
words bottom -400 -400 400 400 window

# The birthday picker after the name: the game's own date window over the name board. Its arrows
# and buttons are painted on its ground (BG); the arrow and button meshes wait off it.
page 45 birthday
need MenSelnameBt0003
part paper    0 0       -9 -4      1.06  v
part ground   0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part board    195 10    195 3      0.72  c
part hint     200 224   200 226    0.85  c middle
part picker   160 120   200 104    0.8   c clip=0,0,320,240 round=10
mesh MenSelFileUp0001 Bg0007,NN_U0009,NN_U0010,NN_B0004,FileNum*,MiiDynamic* board
mesh MenSelFileUp0002 * board
mesh MenSelFileUp0001 NN_U0000,NN_U0001,NN_U0002,NN_U0004 paper
mesh MenSelFileUp0001 NN_U0003 ground
mesh MenSelFileUp0001 NN_U0005 left
mesh MenSelFileUp0001 NN_U0006,NN_U0007* right
words top 378 -4 404 18 drop
words top 0 183 400 244 hint
words top 0 0 400 200 board
mesh MenSelnameBt0000 * drop
mesh MenSelnameBt0003 Fade drop
mesh MenSelnameBt0003 * picker
words bottom -400 -400 400 400 picker

# The list of idols, beside the idol. The text panel of the one idol (46 idols) is parked then.
page 46 idollist
need MenColViewlistBt0003
part paper    0 0       0 0        1     w under
part list     320 0     396 24     0.55   r cut clip=0,3,320,202   # eight whole rows
part count    160 219   307 150    0.85  r still edge=light
part back     0 240     0 240      0.545 l
part ar       320 240   400 240    0.545 r id=CD94A52B
mesh MenColViewerUp0000 * paper
mesh MenColViewerBt0000 * drop
mesh MenColViewlistBt0000 * drop
mesh MenColViewlistBt0005 * drop        # what hides the rows beyond, over all of the lower screen
mesh MenColViewlistBt* * list
mesh MenCmnScbar * list
mesh MenColViewerBt0002 * ar
mesh MenColViewerBt9999 * back
words top 378 -4 404 18 drop
words bottom 140 212 180 226.5 count   # lower than a row's letters
words bottom -400 -400 400 400 list
)";
}

} // namespace UprisingVr::Menus
