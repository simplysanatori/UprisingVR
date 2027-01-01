// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Together's way to a room:
// far away or near, friends or anyone, the game, the lists (27, 28, 29, 55).
// The format is in layouts.h.

#include "uprising_vr/one_screen/menus/layouts.h"

namespace UprisingVr::Menus {

std::string_view RoomLayouts() {
    return R"(
# With friends or with anyone. The two of the picture stay on the right, above the hint.
page 27 who
part paper    0 0       0 0        1     w tiles
part figures  264 208   296 208    0.8   c clip=0,0,400,208
part hint     200 224   200 224    0.85  c middle
part friend   82 94     55 148     0.55  l id=C188000B
part anyone   236 136   142 148    0.55  l id=4F1A033E
part back     0 240     0 240      0.545 l
mesh MenOnlineTopUp0000 * paper
mesh MenOnlineTopUp8888 * paper
mesh MenOnlineWifiUp* * figures
mesh MenOnlineTopUp0004 * figures
mesh MenCmnBg0000 * drop
mesh MenOnlineWifiBt0001 * friend
mesh MenOnlineWifiBt0002 * anyone
mesh CmnBack0000 * back
words top 378 -4 404 18 drop
words top 0 -4 22 18 drop
words top 0 200 400 244 hint
words bottom -400 -400 400 400 drop     # the ring where the game was tapped

# The game, and who can join: a chosen game slides aside for its two buttons, so those are at its
# place as well. The number window is for a room of friends far away.
page 28 game
part paper    0 0       0 0        1     w tiles
part title    0 0       0 14       1     w   # where the page before has it
part pic      200 128   276 120    0.5   c clip=0,56,400,206
part picback  200 131   276 112    0.8   c clip=0,56,400,206
part hint     200 224   200 224    0.85  c middle
part light    160 60    88 105     0.55  l id=FC632AE8
part lightone 160 60    88 105     0.55  l id=C5F7E203
part lighttwo 160 60    88 105     0.55  l id=FD412382
part free     161 178   88 176     0.55  l id=2C33F228
part freeone  161 178   88 176     0.55  l id=7A0E8667
part freetwo  161 178   88 176     0.55  l id=DFDA9A20
part count    160 120   200 120    0.72  c clip=20,22,300,218   # its box's words, which page 122 doesn't get
part back     0 240     0 240      0.545 l
mesh MenOnlineTopUp0000 * paper
mesh MenOnlineTopUp8888 * paper
mesh MenOnlineSelgmUp8888 @0,@1,@3,@5 title
mesh MenOnlineSelgmUp8888 * paper
mesh MenOnlineSelgmUp0000 * pic
mesh MenOnlineTopUp0004 * picback
mesh MenCmnBg0000 * drop
mesh MenOnlineSelgmBt0002 * light
mesh MenOnlineSelgmBt0003 * free
mesh MenOnlineSelgmBt0004 * lightone
mesh MenOnlineSelgmBt0005 * lighttwo
mesh MenOnlineSelgmBt0006 * freeone
mesh MenOnlineSelgmBt0007 * freetwo
mesh CmnBack0000 * back
words top 378 -4 404 18 drop
words top 0 -4 22 18 drop
words top 0 200 400 244 hint
words bottom 0 8 320 232 count

# The friends' rooms. All of the lower screen is one part here and in 55: a question comes over it,
# without a model, and nothing tells its text from the list's.
page 29 friends
part stage    0 0       0 0        1     w
part panel    320 0     400 0      0.865 r cut clip=18,0,323,239.5   # the list's paper, from the top edge to the help line
part game     36 -5     7 6        0.57  l onscreen      # the chosen room's rules, one under the other
part where    184 -5    7 20       0.57  l onscreen
part who      35 16     7 34       0.57  l onscreen
part time     264 16    7 48       0.57  l onscreen
part room     200 200   70 194     0.33  l onscreen clip=-8,30,408,212
part hint     200 224   200 224    0.85  c middle
part head     320 0     400 0      0.76  r cut clip=-11,-8,324,30
part list     320 0     396 26.5   0.79  r clip=-6,28,320,197 cut   # four rows: the game's footer is over the fifth, and it can't be tapped
part radio    296 240   270 19     0.42  r      # in the head, between its title and the number
part back     0 240     0 240      0.545 l
mesh MenOnlineListUp0000 * stage
mesh MenOnlineListUp0003 infoBase drop
mesh MenOnlineListUp0003 helpBase stage
mesh MenOnlineListUp0003 info0 game
mesh MenOnlineListUp0003 info1 where
mesh MenOnlineListUp0003 info3 who
mesh MenOnlineListUp0003 info2 time
mesh MenOnlineListUp* * room
mesh MenOnlineListBt0000 back_00 panel
mesh MenOnlineListBt0000 back_01 drop     # the footer, over the fifth row
mesh MenOnlineListBt0000 * head
mesh MenOnlineListBt0003 * radio
mesh MenOnlineListBt* * list
mesh MenCmnScbar * list
mesh MenCmnBg0000 * drop
mesh CmnBack0000 * back
words top 183 100 206 121 drop whole    # the game's sign up here that it asks below
words top 378 -4 404 18 drop
words top 0 -4 22 18 drop
words top 0 202 400 244 hint
words top 34 -8 184 26 game
words top 184 -8 400 26 where
words top 34 18 262 48 who
words top 262 18 400 48 time
words top -60 48 460 210 room
words bottom 160 0 320 22 head
words bottom 29 207 291 225 list whole    # a question's lower edge
words bottom 13 207 31 225 list whole
words bottom 289 207 307 225 list whole
words bottom 24 198 330 280 drop          # the next row, under the game's own footer
words bottom -400 -400 400 17 drop        # the row before it, under the list's head
words bottom -400 -400 165 24 drop
words bottom -400 -400 400 400 list

# The rooms nearby.
page 55 nearby
part stage    0 0       0 0        1     w
part panel    320 0     400 0      0.865 r cut clip=18,0,323,239.5   # the list's paper, from the top edge to the help line
part game     36 -5     7 6        0.57  l onscreen      # the chosen room's rules, one under the other
part where    184 -5    7 20       0.57  l onscreen
part who      35 16     7 34       0.57  l onscreen
part time     264 16    7 48       0.57  l onscreen
part room     200 200   70 194     0.33  l onscreen clip=-8,30,408,212
part hint     200 224   200 224    0.85  c middle
part head     320 0     400 0      0.76  r cut clip=-11,-8,324,30
part list     320 0     396 26.5   0.79  r clip=-6,28,320,197 cut   # four rows: the game's footer is over the fifth, and it can't be tapped
part radio    296 240   270 19     0.42  r      # in the head, between its title and the number
part back     0 240     0 240      0.545 l
mesh MenOnlineListUp0000 * stage
mesh MenOnlineListUp0003 infoBase drop
mesh MenOnlineListUp0003 helpBase stage
mesh MenOnlineListUp0003 info0 game
mesh MenOnlineListUp0003 info1 where
mesh MenOnlineListUp0003 info3 who
mesh MenOnlineListUp0003 info2 time
mesh MenOnlineListUp* * room
mesh MenOnlineListBt0000 back_00 panel
mesh MenOnlineListBt0000 back_01 drop     # the footer, over the fifth row
mesh MenOnlineListBt0000 * head
mesh MenOnlineListBt0003 * radio
mesh MenOnlineListBt* * list
mesh MenOnlineLocalBt* * list
mesh MenCmnScbar * list
mesh MenCmnBg0000 * drop
mesh CmnBack0000 * back
words top 183 100 206 121 drop whole    # the game's sign up here that it asks below
words top 378 -4 404 18 drop
words top 0 -4 22 18 drop
words top 0 202 400 244 hint
words top 34 -8 184 26 game
words top 184 -8 400 26 where
words top 34 18 262 48 who
words top 262 18 400 48 time
words top -60 48 460 210 room
words bottom 160 0 320 22 head
words bottom 29 207 291 225 list whole    # a question's lower edge
words bottom 13 207 31 225 list whole
words bottom 289 207 307 225 list whole
words bottom 24 198 330 280 drop          # the next row, under the game's own footer
words bottom -400 -400 400 17 drop        # the row before it, under the list's head
words bottom -400 -400 165 24 drop
words bottom -400 -400 400 400 list
)";
}

} // namespace UprisingVr::Menus
