// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// After a battle and between its parts: the rewards, Boss Battle's two ends, Continue, Midstage
// Loading (30, 34, 53, 56 to 58, 103).
// The format is in layouts.h.

#include "uprising_vr/one_screen/menus/layouts.h"

namespace UprisingVr::Menus {

std::string_view ResultLayouts() {
    return R"(
# the rewards one by one, and after a match its result: the game parks what isn't up beside the
# screen, so everything has a line
page 34 rewards
part paper    0 0       0 0        1     w under
part picture  200 120   112 104    0.8   0.35
part name     200 208   200 32     0.9   c    # the winner's, under a gift's bar
part seal     64 150    50 188     0.62  0.2   # clear of a weapon
part row      200 0     200 0      1     w stretch=1
part mark     0 0       0 0        1     l
part points   400 0     400 0      1     r
part status   200 126   102 121    0.5   0.3
part card     160 0     296 61     0.58  0.7 clip=-6,-3,326,240
part convert  82 220    249 204    0.72  0.7 id=6C64D46B
part take     238 220   342 204    0.72  0.7 id=4F1465EF
part exit     82 220    249 204    0.68  0.7 id=3B8915AB
part again    238 220   342 204    0.68  0.7 id=09A02701
part hint     200 240   200 240    0.5   c middle edge
part veil     0 0       0 0        1.25  w still   # the question's dim
part ask      160 120   200 120    0.9   c clip=14,16,306,224 round=8   # the host's "This will close the room"
part askwords 160 120   200 120    0.9   c
unless take hint   # a prize has none
with ask askwords
mesh MenOnlineRsltteUp0001 * paper
mesh MenOnlineRsltteUp0002 * paper
mesh MenOnlineRsltteUp0003 * picture
mesh MenOnlineRsltteUp0005 * picture
mesh MenOnlineRsltteUp0006 * name
mesh MenOnlineRsltteUp0007 * seal
mesh MenOnlineRsltteUp0008 base* row
mesh MenOnlineRsltteUp0008 wing* mark
mesh MenOnlineRsltteUp0008 NN* mark
mesh MenOnlineRsltteUp0008 * points
mesh MenOnlineRsltteUp0009 * status
mesh MenOnlineRsltteUp0010 * drop
mesh MenOnlineRsltteBt0000 * drop
mesh MenOnlineRsltteBt0001 * take
mesh MenOnlineRsltteBt0004 * exit
mesh MenOnlineRsltteBt0005 * again
mesh MenOnlineRsltteBt0014 base15,fukuro,heart card
mesh MenOnlineRsltteBt0014 * convert
mesh MenOnlineRsltteBt* * card
mesh MenOnlineRsltteUp0011 * picture
words top 378 -4 404 18 drop
words top 183 100 206 121 drop whole    # its "!": the top screen is drawn under the paper, as in a room
words top 0 -4 22 18 drop
words top 140 4 400 46 points
words top 40 4 160 46 mark
words top 0 46 400 199 status
words top 0 195 400 224 name
words top 0 202 400 244 hint
words top 0 195 400 400 name   # a prize's name goes out and comes in below its place, with its bar
words bottom -1 -1 321 241 veil asks askwords   # what comes after it is the question's alone
words bottom 13 15 31 33     ask whole   # the question's paper, nine pieces, as in a room
words bottom 29 15 291 33    ask whole
words bottom 289 15 307 33   ask whole
words bottom 13 31 31 209    ask whole
words bottom 29 31 291 209   ask whole
words bottom 289 31 307 209  ask whole
words bottom 13 207 31 225   ask whole
words bottom 29 207 291 225  ask whole
words bottom 289 207 307 225 ask whole
words bottom -20 -20 340 260 askwords
words bottom -20 -20 340 260 card
words bottom -9999 -9999 9999 9999 card

page 30 bossover
part ground   0 0       0 0        1     w under
part title    200 70    200 36     1     c
part strip    400 162   400 100    1     r
part words    166 187   200 190    0.95  c
mesh BBoverUp0000 NN_U0000,NN_U0003 ground
mesh BBoverUp0000 Over title
mesh BBoverUp0000 * strip
mesh BBoverBt0000 * drop
words top 378 -4 404 18 drop
words bottom -400 -400 400 400 words

# won, three pictures
page 56 bossclear
part ground   0 0       0 0        1     w under
part banner   160 150   200 184    0.8   c
mesh BBclearUp0000 * ground
mesh BBclearBt0000 NN_U0003 banner
mesh BBclearBt0000 * drop
words top 378 -4 404 18 drop
words bottom -400 -400 400 400 banner

page 57 bossclear2
part ground   0 0       0 0        1     w under
part banner   160 150   200 184    0.8   c
mesh BBclearUp0000 * ground
mesh BBclearBt0000 NN_U0003 banner
mesh BBclearBt0000 * drop
words top 378 -4 404 18 drop
words bottom -400 -400 400 400 banner

page 58 bossclear3
part ground   0 0       0 0        1     w under
part banner   160 150   200 184    0.8   c
mesh BBclearUp0000 * ground
mesh BBclearBt0000 NN_U0003 banner
mesh BBclearBt0000 * drop
words top 378 -4 404 18 drop
words bottom -400 -400 400 400 banner

# Midstage Loading: the game's own top screen, with the progress of the lower one over the tip
page 103 midstage
part head     8 24      30 34      0.9   c
part lines    8 162     8 108      0.8   c
words top 378 -4 404 18 drop
words top 0 -4 22 18 drop               # in a room
words bottom 0 0 320 60 head
words bottom -400 -400 400 400 lines

# 2.5 s of Pit getting up, the pot flares up below and nothing can be pressed
page 53 continue
mesh MenContinueBt* * drop
mesh PtcCmnMenuKama* * drop
words top 378 -4 404 18 drop
words bottom -400 -400 400 400 drop
)";
}

} // namespace UprisingVr::Menus
