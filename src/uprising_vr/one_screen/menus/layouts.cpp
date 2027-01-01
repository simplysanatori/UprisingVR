// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>
#include "uprising_vr/one_screen/menus/layouts.h"

namespace UprisingVr::Menus {

namespace KM = VideoCore::KiuMenu;

namespace {

// Which parts a menu has, their boxes and most of their places are UprisingHack's
// (https://github.com/patricksmill/UprisingHack, MIT).
constexpr std::string_view kLayouts = R"(
page 0 title
part title    33 4      16 34      0.76  0 rest
part legal    0 240     3 238      0.8   0 still
part notice   0 0       40 0       1     c still
mesh MenDemoBt0000 * drop               # the sky behind it
mesh MenDemoBt0010 copywhite legal
mesh MenDemoBt0010 * title
mesh MenDemoBt0020 * notice             # slides in from below, for a file that is written
mesh MenDemoBt0021 * notice
words top 378 -4 404 18 drop            # the console's battery

page 2 delete                           # the question: the books are gone
without MenSelfileBt0000
need MenCmnWindowBt0000
part board    195 10    195 3      0.74  c still
part face     195 10    195 3      0.74  c still clip=291,27,324,60 clip=235,10,293.2,100 clip=271.2,60.8,331.2,110 round=16.5 cut   # the Mii's square as round as its sign; the wing beside it
part paper    0 0       -9 -4      1.06  v still
part ground   0 0       0 0        1     w still
part left     0 0       0 0        1     l still
part right    400 0     400 0      1     r still
part window   160 120   200 120    0.9   c
part back     0 240     0 240      0.545 l
mesh MenSelFileUp0001 RotObj0000 drop
mesh MenSelFileUp0001 Bg0007,NN_U0009,NN_U0010,FileNum* board
mesh MenSelFileUp0001 MiiDynamic* face
mesh MenSelFileUp0001 NN_U0000,NN_U0001,NN_U0002,NN_U0004 paper
mesh MenSelFileUp0001 NN_U0003 ground
mesh MenSelFileUp0001 NN_U0005 left
mesh MenSelFileUp0001 NN_U0006,NN_U0007* right
mesh MenSelfileBt0003 * back
mesh MenSelfileBt* * drop
mesh MenDemoBt0000 * drop
words top 378 -4 404 18 drop
words top 0 0 400 200 board
words bottom 60 192 184 240 drop        # the console's HOME
words bottom -400 -400 400 400 window

page 2 files
part board    195 10    195 3      0.74  c
part face     195 10    195 3      0.74  c clip=291,27,324,60 clip=235,10,293.2,100 clip=271.2,60.8,331.2,110 round=16.5 cut   # the Mii's square as round as its sign; the wing beside it
part one      55 154    127 228    0.7   c id=A70D5C65   # the three at one offset: a long name's
part two      160 154   200 228    0.7   c id=A70D5C64   # letters reach past their book's words box
part three    265 154   274 228    0.7   c id=A70D5C67
part names    160 154   200 228    0.7   c still          # a press on one is on its book
part how      338 240   400 240    0.5   r id=8D79D12E
part back     0 240     0 240      0.545 l
part red      -20 -15   -20 -15    1.1   w # with L held
part delete   160 197   200 127    0.62  w stretch=3.6
part chord    160 198   200 127    0.62  c    # between the plate and the books, not over them
part paper    0 0       -9 -4      1.06  v
part ground   0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
mesh MenSelFileUp0001 RotObj0000 drop   # from the board to the book, on the other screen
mesh MenSelfileBt0000 RotObj* drop
mesh MenSelfileBt0001 RotObj* drop
mesh MenSelfileBt0002 RotObj* drop
mesh MenSelFileUp0001 Bg0007,NN_U0009,NN_U0010,FileNum* board
mesh MenSelFileUp0001 MiiDynamic* face
mesh MenSelFileUp0001 NN_U0000,NN_U0001,NN_U0002,NN_U0004 paper
mesh MenSelFileUp0001 NN_U0003 ground
mesh MenSelFileUp0001 NN_U0005 left
mesh MenSelFileUp0001 NN_U0006,NN_U0007* right
mesh MenSelfileBt0000 * one
mesh MenSelfileBt0001 * two
mesh MenSelfileBt0002 * three
mesh MenSelfileBt0004 PN_B0009 drop     # the console's HOME
mesh MenSelfileBt0004 * how
mesh MenSelfileBt0003 * back
mesh MenSelfileBt0100 BBG red
mesh MenSelfileBt0100 * delete
mesh MenDemoBt0000 * drop
words top 378 -4 404 18 drop
words top 0 0 400 200 board
words bottom 20 176 320 210 chord
words bottom 60 192 184 240 drop
words bottom 0 40 320 180 names          # any length, the books share an offset

page 3 hub
part moveout  131 153   200 221.5  0.545 c id=79BCE02D
part practice 0 200     85.5 221.5 0.545 c id=94CE5E14
part altar    196 183   263 221.5  0.545 c id=38C8C232
part hunt     320 0     400 3.6    0.545 r id=ED263933 press=290,20    # on the word, as gear
floats part hunt 330 0 398 3.6 0.545 r id=ED263933 press=290,20 clip=150,-20,320,76 round=20 cut # its shadow ends there
part gear     320 240   400 240    0.545 r id=71966FCC press=290,222   # on the word: the middle doesn't pick
floats part gear 340 250 366 235.4 0.52 r id=71966FCC press=290,222
part back     0 240     0 240      0.545 l
part idols    95 228    35.5 233   0.545 l id=4F73A4C0
part bag      300 138   0 3.6      0.42  l
part hint     200 240   200 240    0.5   c middle edge
mesh MenSgHomeBt0002 * moveout
mesh MenSgHomeBt0001 * practice
mesh MenSgHomeBt0003 * altar
mesh MenSgHomeBt0004 * hunt
mesh MenSgHomeBt0005 * gear
mesh MenSgHomeBt9999 * back
mesh MenSgHomeBt0006 * idols
mesh MenSgHomeBt0000 * drop             # the ground behind them
mesh MenCmnUpHeart0000 capbase drop     # the hint's bar
mesh MenCmnUpHeart0000 * bag
need MenSgHomeBt0002
words top 300 138 400 214 bag
words top 0 202 400 244 hint
words top 340 0 400 24 drop

page 4 main
part title    138 76    113 30    0.53  0.12
part pic      271 54    316 112   1.75  0.85
part arrow    196 169   322 118   1.5   0.85
part small    200 146   322 112   1.15  0.85
part solo     0 0       12 52     0.63  0.12 id=2E49363F
part together 0 0       12 52     0.63  0.12 id=E2DCC735
part vault    0 0       12 52     0.63  0.12 id=E250C577
part street   0 0       12 52     0.63  0.12 id=5407F273
part options  0 0       12 52     0.63  0.12 id=D929D345
part back     0 240     0 240     0.545 l
part book     320 240   400 240   0.5   r id=FD90A21D
part ar       320 240   400 240   0.5   r id=4A7AE3E3
part hint     200 224   200 224    0.78  c middle=50
part ground   0 0       0 0       1     w row=0.6353
part left     0 0       0 0       1     l
part right    400 0     400 0     1     r
mesh MenTopBt0001 * solo
mesh MenTopBt0002 * together
mesh MenTopBt0003 * vault
mesh MenTopBt0004 * street
mesh MenTopBt0005 * options
mesh MenTopBt0006 * back
mesh MenTopBt0000 * book
mesh MenTopBt0007 * ar
mesh MenTopBtBg0000 * drop
mesh MenTopUp0010 NN_U0008 title
mesh MenTopUp0010 NN_U0001 ground
mesh MenTopUp0000 NN_U0007 title
mesh MenTopUp0000 NN_U0009 pic
mesh MenTopUp0000 NN_U0006,NN_U0000*,PN_U0000* left
mesh MenTopUp0001 NN_U0007 title
mesh MenTopUp0001 NN_U0300,NN_U0000_3 pic
mesh MenTopUp0001 NN_U0000*,PN_U0000* left
mesh MenTopUp0002 NN_U0007 title
mesh MenTopUp0002 NN_U1005 pic
mesh MenTopUp0002 NN_U0000*,PN_U0000*,NN_U0004*,NN_U0006 left
mesh MenTopUp0003 NN_U0000 title
mesh MenTopUp0003 NN_U0107,NN_U00063 pic
mesh MenTopUp0003 NN_U0000_*,PN_U0000* left
mesh MenTopUp0004 NN_U0007 title
mesh MenTopUp0004 NN_U00058,NN_U00059,NN_U00060,NN_U0009 pic
mesh MenTopUp0004 NN_U0000*,PN_U0000* left
mesh MenTopUp0000 * right
mesh MenTopUp0001 * right
mesh MenTopUp0002 * right
mesh MenTopUp0003 * right
mesh MenTopUp0004 * right
mesh MenTopUp0005 NN_U0000 title
mesh MenTopUp0005 NN_U0001 small
mesh MenTopUp0005 NN_U0003,PN_U0003,NN_U0005 left
mesh MenTopUp0005 * right
mesh MenTopUp0006 NN_U0006 title
mesh MenTopUp0006 NN_U0001 arrow
mesh MenTopUp0006 * right
mesh MenTopUp0007 NN_U0000 title
mesh MenTopUp0007 NN_U0020,NN_U0001,NN_U00064 small
mesh MenTopUp0007 NN_U0002,PN_U0002 left
mesh MenTopUp0007 * right
words top 378 -4 404 18 drop
words top 0 202 400 244 hint

page 1 chapters
part cards    155 0     200 175    0.45  c apart=1 lines=13,92
part laurels  107 0     178.4 175  0.45  c apart=1 lines=13,92 each=12
part back     0 240     0 240      0.545 l
part slider   162 225   190 232    0.6   c fine
part gear     320 215   341 235    0.62  r      # the X too, left of a long word
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part head     0 0       0 0        1     c
part picture  57 70     14 101     0.6   c             # half on the paper's grey, the score on the rest of it
part score    193 171   291 116    0.52  c    # no larger: the picture and the grey's edge, in all languages
part mark     14 31     251 86     0.6   c    # cleared: over the score
mesh MenStageselectBt0004 * laurels
mesh MenStageselectBt0003 * cards
mesh MenStageselectBt0000 ML_* cards
mesh MenStageselectBt0000 * drop
mesh MenStageselectBt0001 * drop
mesh MenStageselectBt0002 * slider
mesh MenStageselectBt9999 * back
mesh MenStageselectUp0000 NL_U0000 paper
mesh MenStageselectUp0000 PN_U0001 left
mesh MenStageselectUp0000 PN_U0000 right
mesh MenStageselectUp0000 PN_U0002 picture
mesh MenStageselectUp0001 * mark
words top 378 -4 404 18 drop
words top 0 20 400 66 head
words top 0 165 400 240 score
words bottom 100 190 320 220 gear

page 5 cauldron
part frame    0 33      -52 30     0.72  w stretch=1.75
part dusk     0 270     -52 261    0.72  w stretch=1.75   # the game's shade, along the lower edge
part art      200 33    200 33.5   1.125 v     # the whole picture: its sides showed black at 0.0 and 9.0
part bag      200 33    200 30     0.8   c
part plate    40 246    26 170     0.5   0.15
part bar      0 0       26 170     0.5   0.15 clip=-5,0,325,240 fine
part stakes   320 0     400 30     0.7   r
part pot      160 10    208 90     0.55  c
part go       164 240   260 240    0.65  c     # right of the knob at 9.0; the game's edge cuts it, so on ours
part hint     200 8     200 7      0.85  c middle
part back     16 221.5  14.7 228.5 0.73  l       # its arrow is a smaller mesh: as large as the others'
mesh MenBetheartUp0003 * leave
mesh MenBetheartUp0000 NN_U0000 bag
mesh MenBetheartUp0000 polySurface47 plate
mesh MenBetheartUp0000 polySurface45 dusk
mesh MenBetheartUp0000 polySurface51 frame
mesh MenBetheartUp0000 * art
mesh MenBetheartUp* * bag
mesh MenBetHeartBt0010 * drop
mesh MenBetHeartBt0002 cursor,ber,base,num bar
mesh MenBetHeartBt0005 * bar
mesh MenBetHeartBt0004 HNKD stakes
mesh MenBetHeartBt0000 * go
mesh MenBetHeartBt9999 * back
mesh MenBetHeartBt* * pot
words top 378 -4 404 18 drop
words top 0 0 400 30 hint

page 100 pause battle
part resume   0 55      0 55       0.8   l tiles
part retreat  320 55    400 55     0.8   r tiles
floats part resume -20 55 2 55 0.8 l tiles beyond=20 ends # the plates are whole on their sheet
floats part retreat 340 55 398 55 0.8 r tiles beyond=20 ends
part strip    160 119   200 165    0.8   c clip=36,125,284,143 # light, behind the plate
part options  160 119   200 165    0.8   c tiles    # over the lines of who is talking, as the loot
part optext   160 119   200 166.8  0.8   c      # its word lies high in the plate
part loot     0 175     16 177     0.8   l edge clip=0,150,80,191.5
part away     320 240   400 230    0.7   r tiles
part awaytext 320 240   400 228.95 0.7   r tiles   # clear of it
part foot     320 205.8 400 230    0.7   r tiles stretch=1.21 flip clip=224,204,320,205.8 ends # its lower edge: the upper one again
floats part away 320 240 376.3 230 0.7 r tiles ends
floats part awaytext 320 240 376.3 228.95 0.7 r tiles ends
floats part foot 320 205.8 390.5 230 0.7 r tiles stretch=1.423 flip clip=224,204,320,205.8 ends
floats part awayend 224 240 376.3 230 0.7 r tiles stretch=-1 ends # its left end again
part listband 160 47    200 44     0.9   c still clip=36,53,284,71 again=27,4 # in the plates alone
part row1     160 62     200 57.5   0.9   c id=2 tiles
part row2     160 89     200 81.8   0.9   c id=3 tiles
part row3     160 116    200 106.1  0.9   c id=4 tiles
part row4     160 143    200 130.4  0.9   c id=5 tiles
part text1    160 62     200 59.5   0.9   c id=2
part text2    160 89     200 83.8   0.9   c id=3
part text3    160 116    200 108.1  0.9   c id=4
part text4    160 143    200 132.4  0.9   c id=5
part back     0 240     0 240      0.545 l pale
part hint     200 240   200 239    0.83  c middle edge   # German's are 400 wide: clear of Back
last
words top -1 184 401 241 drop whole
words top -1 190 401 245 hint
words bottom 65 51 284 71 text1
words bottom 65 78 284 98 text2
words bottom 65 105 284 125 text3
words bottom 65 132 284 152 text4
words bottom 65 123 284 143 optext
words bottom 25 46 295 78 row1
words bottom 25 73 295 105 row2
words bottom 25 100 295 132 row3
words bottom 25 127 295 159 row4
words bottom 25 118 295 150 options
words bottom -1 54 149 112 resume
words bottom 171 54 321 112 retreat
words bottom 2 156 76 194 loot
floats words bottom 192 203 225 241 awayend also
words bottom 223 203 321 241 foot also
words bottom 221 208 319 242 awaytext
words bottom 192 203 321 242 away
words bottom 1 196 50 239 back
words bottom -1 118 321 150 strip whole
words bottom -1 46 321 159 listband whole

# The Practice Range's: Resume in the middle, no Retreat, but the range's own arrow out.
# The game counts along the lower edge.
page 107 practicepause battle
part out      0 41      2 202      0.8   l pale
part resume   160 83    200 86     0.8   c tiles
part strip    160 119   200 152    0.8   c clip=36,125,284,143 # light, behind the plate
part options  160 119   200 152    0.8   c tiles
part optext   160 119   200 153.8  0.8   c      # its word lies high in the plate
part away     320 240   400 146    0.7   r tiles
part awaytext 320 240   400 144.95 0.7   r tiles   # clear of it
part foot     320 205.8 400 146    0.7   r tiles stretch=1.21 flip clip=224,204,320,205.8 ends # its lower edge: the upper one again
floats part away 320 240 376.3 146 0.7 r tiles ends
floats part awaytext 320 240 376.3 144.95 0.7 r tiles ends
floats part foot 320 205.8 390.5 146 0.7 r tiles stretch=1.423 flip clip=224,204,320,205.8 ends
floats part awayend 224 240 376.3 146 0.7 r tiles stretch=-1 ends # its left end again
part listband 160 47    200 44     0.9   c still clip=36,53,284,71 again=27,4 # in the plates alone
part row1     160 62     200 57.5   0.9   c id=2 tiles
part row2     160 89     200 81.8   0.9   c id=3 tiles
part row3     160 116    200 106.1  0.9   c id=4 tiles
part row4     160 143    200 130.4  0.9   c id=5 tiles
part text1    160 62     200 59.5   0.9   c id=2
part text2    160 89     200 83.8   0.9   c id=3
part text3    160 116    200 108.1  0.9   c id=4
part text4    160 143    200 132.4  0.9   c id=5
part back     0 240     0 240      0.545 l pale
part hint     200 0     200 0      1     c middle edge
part downed   0 0       0 0        1     l still   # the range's counts, as while he plays
part metres   400 0     400 0      1     r still
last
words top -1 184 401 241 drop whole
words top -1 190 401 220 hint           # a line of it: the range's counts are higher
words top -1 201 401 231.5 hint
words top -1 212 401 242.9 hint
words top 1 199 105 243 downed
words top 190 199 401 243 metres
unless back out
words bottom 0 -1 49.5 42.5 out
words bottom 65 51 284 71 text1
words bottom 65 78 284 98 text2
words bottom 65 105 284 125 text3
words bottom 65 132 284 152 text4
words bottom 65 123 284 143 optext
words bottom 25 46 295 78 row1
words bottom 25 73 295 105 row2
words bottom 25 100 295 132 row3
words bottom 25 127 295 159 row4
words bottom 25 118 295 150 options
words bottom 70 40 250 118 resume
floats words bottom 192 203 225 241 awayend also
words bottom 223 203 321 241 foot also
words bottom 221 208 319 242 awaytext
words bottom 192 203 321 242 away
words bottom 1 196 50 239 back
words bottom -1 118 321 150 strip whole
words bottom -1 46 321 159 listband whole

page 102 ask battle
part window   160 120   200 114    0.9   c clip=20,22,300,218 round=6
last
words bottom -1 -1 321 241 drop asks window

# A box of the game's with nothing else up. The sign it has up there says to look below.
page 115 box
part window   160 120   200 120    1.1   c clip=14,13.5,306,226.5 round=9
words top 183 100 206 121 drop whole
words bottom -1 -1 321 241 drop asks window

# What is behind the pause's Options: over the battle, without the paper the game has below.
# More Controls
page 109 pausemore battle
part band     160 103   200 98     0.9   c still clip=36,40,284,58 again=27,5
part rows     160 103   200 98     0.9   c tiles
part text     160 103   200 100    0.9   c      # the words lie high in the plates
part back     0 240     0 240      0.545 l pale
part hint     200 240   200 239    0.83  c middle edge
last
words bottom 176 146 278 168 rows
words bottom 65 38 176 58 text
words bottom 65 65 176 85 text
words bottom 65 92 176 112 text
words bottom 65 119 176 139 text
words bottom 65 146 176 166 text
words bottom 24 32 296 174 rows
words bottom -1 33 321 173 band whole
words bottom 0 195 51 240 back
words top -1 184 401 241 drop whole
words top -1 190 401 245 hint

# Reticle/Camera, land and air, which has a row more: the reticle, Pit and the hint stay clear.
page 108 adjust battle
part sliders  160 0     200 14     0.72  c fine tiles
part bars     160 0     200 14     0.72  c fine tiles edge   # and the arrows: white, on any sky
part speed    160 0     200 14     0.72  c edge
part stop     160 0     200 14     0.72  c edge=light
part field    42 66     8 88       0.55  l edge=light fine
part invert   0 240     3 237      0.6   l tiles
part ok       320 240   400 240    0.8   r tiles
floats part ok 320 240 381.2 237.2 0.8 r tiles clip=215,187.2,327,241 ends
floats part okend 239 240 381.2 237.2 0.8 r tiles stretch=-1 clip=215,187.2,240,241 ends # its left end again
floats part okfoot 320 187.2 381.2 238.5 0.8 r tiles flip clip=215,187.2,327,192 ends # and its upper edge below
floats part okfoot2 239 187.2 381.2 238.5 0.8 r tiles stretch=-1 flip clip=215,187.2,240,192 ends
part note     320 163   398 172    0.8   r clip=280,163.6,317.4,190
part hint     200 0     200 0      1     c middle edge
last
words bottom -1 14 321 30 speed
words bottom -1 37 321 57 stop
words bottom -1 -1 15 91 drop whole
words bottom 13 -1 307 91 drop whole
words bottom 305 -1 321 91 drop whole
words bottom -1 -1 321 65 drop whole
words bottom -1 63 321 80 drop whole
words bottom -1 78 321 241 drop whole
words bottom -1 183 199 241 drop whole
words bottom 197 183 228 241 drop whole
words bottom 226 183 321 241 drop whole
words bottom -1 183 321 241 drop whole
words bottom 41 81 279 189 field
words bottom 50 68 270 91 field
words bottom -1 1 321 26 bars
words bottom -7 -7 327 80 sliders
words bottom 288 160 322 186 note
floats words bottom 217 184 240 241 okend also
floats words bottom 217 184 240 241 okfoot2 also
floats words bottom 215 182 327 243 okfoot also
words bottom 215 182 327 243 ok
words bottom -3 168 226 243 invert
words top -1 184 401 241 drop whole
words top -1 190 401 245 hint

# Volume
page 110 pausevolume battle
part band     160 108   200 100    0.82  c still clip=36,42,285,64 clip=134,64,285,73 again=51,3
part rows     160 108   200 100    0.82  c clip=22,20,306,186 fine tiles
part back     16 218    0 240      0.545 l pale
part hint     200 240   200 239    0.83  c middle edge
last
words bottom 124 180 280 193 drop       # Lower, Higher
words bottom 17 26 302 218 band whole
words bottom 15 176 65 219 back
words bottom 18 25 304 184 rows
words top -1 184 401 241 drop whole
words top -1 190 401 245 hint

# Control Configuration, the first two steps
page 111 pauseconfig battle
part cards    160 217   200 240    0.8   c tiles    # the hands end at the picture's edge
part title    160 2     200 8      0.8   c edge=light
part back     0 240     0 240      0.8   l
part hint     200 215   200 58     0.9   c middle edge
last
words bottom -1 -1 321 45 drop whole
words bottom -1 43 321 109 drop whole
words bottom -1 107 321 217 drop whole
words bottom -1 215 321 241 drop whole
words bottom -2 -4 325 44 title
words bottom -3 38 324 217 cards
words bottom -2 214 30 242 back
words top -1 184 401 241 drop whole
words top -1 190 401 245 hint

# Its last step, what each button does.
page 116 pausebuttons battle
part map      160 2     200 8      0.8   c tiles
part tags     160 2     200 8      0.8  c edge clip=1,6.5,319,27.5 round=5   # L and R run out of the game's screen
part move     160 2     200 8      0.8   c edge=light
part ok       320 240   400 205    0.75  r tiles
part okfoot   278 218.6 400.75 205 0.75  r tiles stretch=1.672 flip clip=214,212,278,218.6 ends # their lower edges:
floats part ok 321 240 392.7 205 0.75 r tiles ends
floats part okfoot 246 218.6 355.25 205 0.75 r tiles stretch=1.782 flip clip=214,212,246,218.6 ends
floats part okfoot2 246 218.6 355.25 205 0.75 r tiles stretch=-1.782 flip clip=214,212,246,218.6 ends
floats part okend 221 240 392.7 205 0.925 r tiles stretch=-0.811 clip=214,206,222,240 ends # and its left side again, as high as the right
part reset    28 240    4 204      0.75  l
part resetfoot 28 221.2 4 204 0.75 l flip clip=28,219,126,221.2 ends # the upper ones again
part back     0 240     0 240      0.8   l
part hint     200 240   200 239    0.83  c middle edge
last
words bottom -1 -1 321 34 drop whole    # its paper, in stripes
words bottom -1 32 321 36 drop whole
words bottom -1 34 321 69 drop whole
words bottom -1 67 321 102 drop whole
words bottom -1 100 321 123 drop whole
words bottom -1 121 321 156 drop whole
words bottom -1 154 321 189 drop whole
words bottom -1 187 321 222 drop whole
words bottom -1 220 321 241 drop whole
words bottom -1 215 321 241 drop whole
floats words bottom 213 205 322 242 okend also
words bottom 213 205 322 242 okfoot also
floats words bottom 213 205 322 242 okfoot2 also
words bottom 213 205 322 242 ok
words bottom 27 218 127 242 resetfoot also
words bottom 27 218 127 242 reset
words bottom -1 215 29 241 back
words bottom 31 184 150 205 move
words bottom -1 5 28 29 tags
words bottom 292 5 321 29 tags
words bottom -5 1 325 211 map
words top -1 184 401 241 drop whole
words top -1 190 401 245 hint

page 101 away battle
part away     320 240   400 240    0.7   r
floats part away 320 240 376.3 236 0.7 r tiles ends
floats part awaytext 320 240 376.3 234.95 0.7 r tiles ends
floats part foot 320 205.8 390.5 236 0.7 r tiles stretch=1.423 flip clip=224,204,320,205.8 ends
floats part awayend 224 240 376.3 236 0.7 r tiles stretch=-1 ends
floats words bottom 192 203 225 241 awayend also
floats words bottom 223 203 321 241 foot also
floats words bottom 221 208 319 242 awaytext
words bottom 192 203 321 242 away

# Angel's Aim's pause has these with the page's parts: PAUSED, the score.
page 120 floating battle
part paused   0 0       0 0        1     l
part score    400 0     398 2      1     r
part lace     400 0     398 2      1     r clip=312,0,400,80 round=6 ends   # a corner's, whole
words top -20 -8 210 46 paused
words top 311 -1 401 49 lace whole
words top 280 -8 420 52 score

# And the Practice Range's what the game counts.
page 121 floatingcounts battle
part counts   200 240   200 240    1     c
words top -20 170 420 250 counts

# Angel's Aim, the Practice Range and Try It! while he plays: the arrow out, as large as its panel.
page 114 practiceout battle
part out      24.5 20.5 200 120    4.6   c
words bottom 0 -1 49.5 42.5 out

page 51 finished
part paper    0 0       0 0        1     w
part title    200 0     200 4      0.95  c
part card     85 50     10 56      0.82  0.25
part pot      0 0       204 54     0.61  0.75 onscreen
part again    13 137    214 146    0.66  0.75 id=1 onscreen
part menu     13 137    214 146    0.66  0.75 id=2 onscreen
part equip    13 137    214 146    0.66  0.75 id=3 onscreen
part cursor   13 137    214 146    0.66  0.75 still onscreen
part heart    0 0       204 54     0.61  0.75 still onscreen
mesh MenContinueUp0000 * paper
mesh MenContinueUp0001 yarare* title
mesh MenContinueUp0001 * card
mesh MenContinueBt0005 * drop
mesh MenContinueBt0001 pPlane1 drop
mesh MenContinueBt0001 * pot
mesh MenContinueBt0004 continue1 again
mesh MenContinueBt0004 menu menu
mesh MenContinueBt0004 equip equip
mesh MenContinueBt0004 * cursor
mesh PtcCmnMenuKama* * pot
mesh MenContinueBt0002 * heart            # the hearts you lose
words top 378 -4 404 18 drop
words top 80 60 330 230 card
words bottom 0 0 320 80 pot

page 11 altar
part room     0 0       0 0        1     w
part light    0 0       0 0        1     c
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part bar      0 0       0 0        1     w
part hint     200 224   200 224    0.78  c middle=84
part redeem   -4 -19    10 8       0.56  l id=1B80430F
part fuse     162 41    68 74      0.56  l id=C59BD435
part convert  9 97      126 140    0.56  l id=E43D88E9
part gear     320 240   402 222    0.46  r id=71966FCC press=245,219   # the word's point
part gearname 245 218   366 226    0.72  r id=71966FCC
part back     0 240     0 240      0.545 l
part picredeem 237 100   290 122    0.8   0.8 onscreen
part picfuse  193 109   290 122    0.55  0.8 onscreen
part picconvert 163 113 290 122    0.6   0.8 onscreen
part picgear  205 122   290 122    0.6   0.8 onscreen
part picback  200 113   290 122    0.7   0.8 onscreen
mesh MenAlterBt0001 * redeem
mesh MenAlterBt0002 * fuse
mesh MenAlterBt0003 * convert
mesh MenAlterBt0004 NN_B0002 gearname
mesh MenAlterBt0004 * gear
mesh MenAlterBt9999 * back
mesh MenAlterBt0000 * drop
mesh MenAlterUp0000 NN_U0100 room
mesh MenAlterUp0000 NN_U0022 bar
mesh MenAlterUp0000 NN_U0024,NN_U0025 light
mesh MenAlterUp0000 NN_U0018,NN_U0023 left
mesh MenAlterUp0000 NN_U0019,NN_U0020,NN_U0021 right
mesh MenAlterUp0001 NN_U0000 right
mesh MenAlterUp0001 * picredeem
mesh MenAlterUp0002 NN_U001 right
mesh MenAlterUp0002 * picfuse
mesh MenAlterUp0003 NN_U0000 right
mesh MenAlterUp0003 * picconvert
mesh MenAlterUp0004 NN_U0000 right
mesh MenAlterUp0004 * picgear
mesh MenAlterUp0005 * picback
words top 378 -4 404 18 drop
words top 0 202 400 244 hint

page 43 weapons
part paper    0 0       0 0        1     w tiles
part list     320 0     396 30     0.62  0.6 clip=-20,30.5,320,196
part cursor   320 0     396 30     0.62  0.6 clip=-20,27,320,196
part row      1 2       200.1 36.5 0.578 0.6
part plate    1 2       200.1 36.5 0.578 0.6 clip=1,2,141,19.5 round=8.75 cut
part head     320 0     396 30     0.62  0.6 onscreen
part back     0 240     0 240      0.545 l
part stats    0 22      0 24       0.8   0.4 onscreen
part extras   182 25    34 144     0.58  0.4 onscreen
part weapon   108 156   105 113    0.48  0.4 onscreen
part kind     301 205   176 138    0.38  0.4 onscreen
part name     150 12    100 12     1     0.4 onscreen
part named    200 34    118 11     1     0.4   # with Try It! up: the stats are away, it is in the middle
part picback  200 127   105 113   0.5    0.4
part veil     0 0       0 0        1.25  w still
part ask      160 120   200 120    0.9   c clip=20,22,300,218 round=6
part making   0 0       0 0        1     c
part glow     0 0       0 0        1     c
unless making list,cursor,row,plate,head,back
unless stats named
mesh MenEquipUp0500 black_bg,hikari paper      # a gem is made in the dark: it alone
mesh MenEquipUp0500 wa1,hikari2 glow
mesh MenEquipUp0500 * making
mesh MenEquipUp0100 * paper
mesh MenEquipUp0121 NN_U0007,NN_U0005 extras
mesh MenEquipUp0121 NN_U0003 stats
mesh MenEquipUp0121 NN_U0002,NN_U0001 weapon
mesh MenEquipUp0121 NN_U0000 kind
mesh MenEquipBt0100 * drop
mesh MenEquipBt0101 * drop
mesh MenEquipBt0123 NN_B0005 plate
mesh MenEquipBt0120 * list
mesh MenEquipBt0124 * list
mesh MenEquipBt0125 cursor cursor
mesh MenEquipBt0125 * list
mesh MenEquipBt9999 * back
mesh MenEquipBt0121 * row
mesh MenEquipBt0123 * row
mesh MenEquipBt* * head
mesh MenEquipUp0003 * picback
words bottom -1 -1 321 241 veil asks ask    # a question of the game: its dim, then all of it
words top 378 -4 404 18 drop
words top 40 22 378 48 named
words top 80 0 330 24 name
words top 150 22 330 48 name          # and comes back
words top 0 26 150 92 stats
words top 200 48 400 160 extras
words bottom 5 0 160 22 row               # "Equipped", as long as German's
words bottom 160 0 300 22 row
words bottom -400 -400 400 205 list
words bottom -400 -400 400 400 head

page 12 buying
part paper    0 0       0 0        1     w tiles
part list     320 0     396 30     0.62  0.6 clip=-20,30.5,320,196
part cursor   320 0     396 30     0.62  0.6 clip=-20,27,320,196
part row      1 2       200.1 36.5 0.578 0.6
part plate    1 2       200.1 36.5 0.578 0.6 clip=1,2,141,19.5 round=8.75 cut
part head     320 0     396 30     0.62  0.6
part back     0 240     0 240      0.545 l
part stats    232 22    -12 24     0.72  0.4 onscreen
part card     0 22      303 24     0.72  w stretch=-1   # the card mirrored: its end by the words, the rest off the left
part extras   188 74    22 131     0.55  0.4 onscreen
part weapon   108 107   97 106     0.43  0.4 onscreen
part kind     292 217   150 128    0.48  0.4 onscreen
part sale     0 285     200 240.5  0.5   0.4
part hearts   400 240   400 240    0.75  r
part name     158 12    100 12     1     0.4 onscreen
part icon     200 137   100 110    0.8   0.4 onscreen
part asked    200 224   100 12     1     0.4
mesh MenAlterbuyUp0100 * paper
mesh MenAlterbuyUp0101 NN_U0101 paper
mesh MenAlterbuyUp0101 NN_U0007,NN_U0008 extras
mesh MenAlterbuyUp0101 NN_U0009 card
mesh MenAlterbuyUp0101 NN_U0001,NN_U0004 weapon
mesh MenAlterbuyUp0101 NN_U0000 kind
mesh MenAlterbuyUp0103 * sale
mesh MenAlterbuyUp0102 * hearts
mesh MenAlterbuyUp0104 * icon
mesh MenAlterbuyBt0100 * drop
mesh MenAlterbuyBt0101 * drop
mesh MenAlterbuyBt0123 NN_B0000 plate
mesh MenAlterbuyBt0120 * list
mesh MenAlterbuyBt0125 cursor cursor
mesh MenAlterbuyBt0125 * list
mesh MenAlterbuyBt9999 * back
mesh MenAlterbuyBt0121 * row
mesh MenAlterbuyBt0123 * row
mesh MenAlterbuyBt* * head
words top 378 -4 404 18 drop
words top 80 0 330 24 name
words top 120 210 280 236 asked       # while it asks
words top 20 170 130 240 sale
words top 300 194 400 240 hearts
words top 225 24 400 94 stats
words top 225 94 400 210 extras
words bottom 5 0 160 22 row               # "Equipped", as long as German's
words bottom -400 -400 400 200 list
words bottom -400 -400 400 400 head

page 26 fuse
# The two cards and, beside them, the new weapon over the grid. A wider picture grows the cards' bars.
part paper    0 0       0 0        0.95  w stretch=1.053 clip=-100,-30,610,212 cut   # the A and B cards are its own bands; under it the foot
part corner   400 0     400 0      1     r
part shine    321 112   273 40     0.3   0.7 onscreen
part cards    0 0       0 0        0.95  0.06 onscreen
part bars     0 0       4 0        0.95  w onscreen
part pics     0 0       7 0        0.95  0.1    # A's and B's weapons
part stats    0 0       7 0        0.95  0.1    # and their stars, on the same left line
part skills   0 0       7.5 1.5    0.95  0.27    # the words in the bars
part result   321 113   273 40     0.39  0.7    # the new weapon, whole
part values   256 4     304 18     0.77  0.7
part kind     22 227    313 68     0.5   0.7 clip=5,214.5,39,240 round=6 cut   # the kind's sign
part help     200 227   200 221    0.62  c middle    # the new weapon's name, or why there is none
part name     245 227   217 221    0.62  0.5    # the new weapon's, with "AxB ->" before it
part axb      105 227   200 221    0.62  0.5
part seen     325 30    2 2        0.001 0      # out of sight: the game has a new weapon's values
part pot      404 222   397 221    0.5   0.5 onscreen
part board    320 216   399 195    0.48  0.7 clip=85,0,320,216 clip=71,0,87,24 clip=0,58,92,216 clip=0,43,33,70 round=6 cut   # without the black corner
part ask      320 216   394 209    0.56  0.7 clip=-5,0,325,240   # "equipped": whole, not cut with the board
part askw     320 216   394 209    0.56  0.7                   # its words, with the box
part order    307 238   399 89     0.52  0.7
part back     20 222    4 220.5    0.92  l
# While they fuse the cards are gone: the two meet in the middle, and the new one appears there.
part spin     200 120   200 101    0.85  0.5
part grown    200 120   200 101    0.8   0.5 clip=-500,-500,900,245 cut   # not onto the foot
part flash    200 120   200 101    0.8   0.5 clip=-500,-500,900,245 cut
else pics spin
else result grown
else shine flash
with bars pics,result,shine,values,board,order
with seen axb,name
before axb name 105
with values kind                   # none for a pair that can't be fused
with ask askw
mesh MenAltermixUp0000 NN_U0000 paper
mesh MenAltermixUp0000 NN_U0008 kind             # of its box and glow only the sign
mesh MenAltermixUp0000 cir*,light* shine
mesh MenAltermixUp0000 NN_U01 corner
mesh MenAltermixUp0000 NN_U0001,NN_U0002 result
mesh MenAltermixUp0000 MN_U0*,NN_U0009 bars
mesh MenAltermixUp0000 NN_U0003,NN_U0005,NN_U0006,NN_U0007,Seed* pics
mesh MenAltermixUp0000 * cards
mesh MenAltermixUp0102 * pot             # gems cost hearts
mesh MenAltermixUp* * result
mesh MenAltermixBt0002 NN_B0005 back
mesh MenAltermixBt0003 * back
mesh MenAltermixBt0009 * order
mesh MenAltermix* * board
mesh MenCmnWindow* * ask
words top 378 -4 404 18 drop
words top 250 0 400 60 seen also
words top 250 0 400 60 values
words top 250 0 400 60 drop
words top 336 186 406 222 pot
words top 40 214 106 240 axb
words top 106 214 400 240 name
words top 40 214 400 240 help
words top 0 -4 256 22 cards                # the two names
words top 0 102 256 127 cards
words top 105 16 260 106 skills
words top 105 122 260 214 skills
words top 0 22 112 102 stats
words top 0 127 112 214 stats
words bottom 130 214 310 242 order
words bottom 130 214 310 242 drop
words bottom -5 0 325 212 askw
words bottom -400 -400 400 400 board
words bottom -400 -400 400 400 drop

page 37 converting
part paper    0 0       0 0        1     w tiles
part left     -20 249   31 238     0.55  l      # the chalice on the band beside Back, whole
part middle   0 247     0 239      1     c      # its plate whole above the lower edge
part right    400 0     400 0      1     r
part list     320 0     396 30     0.62  0.6 clip=-20,30.5,320,196
part cursor   320 0     396 30     0.62  0.6 clip=-20,27,320,196
part row      1 2       200.1 36.5 0.578 0.6
part plate    1 2       200.1 36.5 0.578 0.6 clip=1,2,141,19.5 round=8.75 cut
part head     320 0     396 30     0.62  0.6 clip=-5,-5,325,240   # its spare buttons wait off the screen
part listhead 1 2       200.1 36.5 0.578 0.6   # the plates' words, placed as the plates (`row`)
part back     0 240     0 240      0.545 l
part prices   320 0     396 31.9   0.62  0.6 clip=-20,27,320,196   # the numbers, on the names' line
part stats    0 22      0 24       0.66  0.4 onscreen
part extras   186 18    32 120     0.54  0.4 onscreen
part weapon   110 155   100 100.5  0.42  0.4 onscreen
part kind     280 174   176 116    0.42  0.4 onscreen
part name     158 12    100 12     1     0.4 onscreen
part convert  216 220   255 187    0.52  0.6
part icon     200 93    100 100    1     0.4 onscreen
part picback  200 131   100 100   0.5    0.4
mesh MenAltersoldUp0100 * paper
mesh MenAltersoldUp0101 NN_U0009,NN_U0004 extras
mesh MenAltersoldUp0101 NN_U0003 stats
mesh MenAltersoldUp0101 NN_U0002,NN_U0001 weapon
mesh MenAltersoldUp0101 NN_U0000 kind
mesh MenAltersoldUp0104 NN_U0000,red paper
mesh MenAltersoldUp0104 HeartmakerM left
mesh MenAltersoldUp0104 * middle
mesh MenAltersoldUp0103 * right
mesh MenAltersoldUp0106 * icon
mesh MenAltersoldBt0100 * drop
mesh MenAltersoldBt0101 * drop
mesh MenAltersoldBt0123 NN_B0000 plate
mesh MenAltersoldBt0120 * list
mesh MenAltersoldBt0124 * list
mesh MenAltersoldBt0125 cursor cursor
mesh MenAltersoldBt0125 * list
mesh MenAltersoldBt9999 bg drop
mesh MenAltersoldBt9999 * back
mesh MenAltersoldBt0133 * convert
mesh MenAltersoldBt0121 * row
mesh MenAltersoldBt0123 * row
mesh MenAltersoldBt* * head
mesh MenAltersoldUp0105 * picback
words top 378 -4 404 18 drop
words top 80 0 330 24 name
words top 0 26 160 92 stats
words top 200 40 400 160 extras
words top 100 195 260 240 middle
words top 300 195 400 240 right
words bottom 70 -12 100 10 drop           # "Lv." over the plates
words bottom 5 -12 280 24 listhead
words bottom 5 0 160 22 row               # "Equipped", as long as German's
words bottom 160 0 300 22 row
words bottom 40 91.9 320 110.2 list      # "You have no weapons": two lines, or one or three
words bottom 40 109.9 320 128.2 list
words bottom 40 82.9 320 101.2 list
words bottom 40 100.9 320 119.2 list
words bottom 40 118.9 320 137.2 list
words bottom 232 -400 320 180 prices
words bottom -400 -400 400 180 list
words bottom 80 192 345 250 convert
words bottom -400 -400 400 400 head

page 14 gear
part paper    0 0       0 0        1     w tiles
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part art      150 150   196 89     0.6   c
part weapons  0 0       2 122      0.6   l id=A754BFE8
part powers   360 240   398 232    0.6   r id=CE77C7CF
part back     0 240     0 240      0.545 l
mesh MenEquipUp0000 NN_U0000,NN_U0001,NN_U0014,NN_U0016,NN_U0017 paper
mesh MenEquipUp0000 NN_U0002,NN_U0003,NN_U0027 left
mesh MenEquipUp0000 * right
mesh MenEquipUp0001 NN_U0000,NN_U0001 right
mesh MenEquipUp* * art
mesh MenEquipBt0000 * drop
mesh MenEquipBt0002 * powers
mesh MenEquipBt0001 * weapons
mesh MenEquipBt9999 * back
words top 378 -4 404 18 drop
words top 0 0 330 26 left
words bottom 0 0 320 150 weapons
words bottom 0 150 320 240 powers

page 42 categories
part paper    0 0       0 0        1     w tiles
part pictures 0 45      0 10       1     c
part label    0 45      0 10       1     l
part name     200 214   200 160    1     c edge
part head     0 0       0 0        1     l
part all      63 12     30 181     0.56  c id=1
part blade    186 12    30 203     0.56  c id=2
part staff    63 45     103 181    0.56  c id=3
part claws    186 45    103 203    0.56  c id=4
part bow      63 78     176 181    0.56  c id=5
part palm     186 78    176 203    0.56  c id=6
part club     63 111    249 181    0.56  c id=7
part cannon   186 111   249 203    0.56  c id=8
part orbitars 63 144    322 181    0.56  c id=9
part arm      186 144   322 203    0.56  c id=10
part back     0 240     0 240      0.545 l
mesh MenEquipUp0100 nn_b0001 drop
mesh MenEquipUp0100 * paper
mesh MenEquipUp0101 NN_U0000 label
mesh MenEquipUp0101 * pictures
mesh MenEquipBt* polySurface* drop
mesh MenEquipBt0100 * drop
mesh MenEquipBt0101 * drop
mesh MenEquipBt0102 * all
mesh MenEquipBt0103 * blade
mesh MenEquipBt0104 * staff
mesh MenEquipBt0105 * claws
mesh MenEquipBt0106 * bow
mesh MenEquipBt0107 * palm
mesh MenEquipBt0108 * club
mesh MenEquipBt0109 * cannon
mesh MenEquipBt0110 * orbitars
mesh MenEquipBt0111 * arm
mesh MenEquipBt9999 * back
mesh MenEquipUp0003 * pictures
words top 378 -4 404 18 drop
words top 0 0 400 26 head
words top 0 130 140 180 label
words top 0 205 400 240 name

page 10 practice
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part air      277 0     396 92     0.46  r id=E50FA312
part land     320 104   396 144    0.46  r id=ADD1FD65
part gear     296 180   396 198    0.44  r id=71966FCC
part back     0 240     0 240      0.545 l
mesh MenTrymissionUp0000 NN_U0000 paper
mesh MenTrymissionUp* * left
mesh MenTrymissionBt0000 * drop
mesh MenTrymissionBt0001 * air
mesh MenTrymissionBt0002 * land
mesh MenTrymissionBt0003 * gear
mesh MenTrymissionBt9999 * back
words top 378 -4 404 18 drop
words top 0 0 400 240 left

# With no power picked the set slides over the top screen's description of one, and away again; the
# game goes on drawing what is under it. The parts are in the other page's order, a press goes on
# from one to the other.
page 18 powerset
need MenEquipUp0201
part paper    0 0       0 0        1     w tiles
part title    30 0      30 0       1     0.3
part shape    42 39     8 44       0.58  0.3
part about    41 171    9 126      0.52  0.3
part board    320 0     398 38     0.66  0.7
part list     320 0     398 38     0.66  0.7 clip=0,26,320,196
part back     22 221.5  14.7 228.5 0.78  l   # its arrow is a smaller mesh: as large as the others'
part panel    0 0       0 0        1     l clip=0,0,0.1,0.1 # not seen: is the set's sheet up?
part set      0 23      4 46       0.54  0.3
part rows     0 23      4 46       0.54  0.3
part name     159 207   110 182    0.8   0.3
with panel rows,name   # an empty set has no cards, but its name and nothing of a power
unless panel title,shape,about
mesh MenEquipUp0200 * paper
mesh MenEquipUp0201 NN_U0000 panel
mesh MenEquipUp0201 * set
mesh MenEquipUp0202 * drop
mesh MenEquipUp0210 Wbase drop
mesh MenEquipUp0210 * shape
mesh MenEquipUp0211 * about
mesh MenEquipBt0200 * drop
mesh MenEquipBt0212 piecebg04 drop
mesh MenEquipBt9999 bg drop
mesh MenEquipBt9999 * back
mesh MenEquipBt0211 * list
mesh MenEquipBt* * board
words top 378 -4 404 18 drop
words top 0 192 400 222 name   # "~Sélection de dons 2~" is wide
words top 0 20 400 186 rows
words top 0 0 400 26 title
words top 0 26 400 165 shape
words top 0 165 400 244 about
words top -600 0 500 300 drop
words bottom 30 0 140 26 board
words bottom 140 0 320 26 board   # the sort, whole in every language
words bottom -400 -400 400 205 list
words bottom -400 -400 400 400 board

page 18 powers
part paper    0 0       0 0        1     w tiles
part title    30 0      30 0       1     0.3
part shape    42 39     8 44       0.58  0.3
part about    41 171    9 126      0.52  0.3
part board    320 0     398 38     0.66  0.7
part list     320 0     398 38     0.66  0.7 clip=0,26,320,196
part back     22 221.5  14.7 228.5 0.78  l   # its arrow is a smaller mesh: as large as the others'
mesh MenEquipUp0200 * paper
mesh MenEquipUp0202 * drop
mesh MenEquipUp0210 Wbase drop
mesh MenEquipUp0210 * shape
mesh MenEquipUp0211 * about
mesh MenEquipBt0200 * drop
mesh MenEquipBt0212 piecebg04 drop
mesh MenEquipBt9999 bg drop
mesh MenEquipBt9999 * back
mesh MenEquipBt0211 * list
mesh MenEquipBt* * board
words top 378 -4 404 18 drop
words top 0 0 400 26 title
words top 0 26 400 165 shape
words top 0 165 400 244 about
words bottom 30 0 140 26 board
words bottom 140 0 320 26 board   # the sort, whole in every language
words bottom -400 -400 400 205 list
words bottom -400 -400 400 400 board

page 17 options
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  200 120   300 112    0.74  0.75 clip=0,0,400,240
part hint     200 224   200 224    0.85  c middle
part controls 78 6      6 74       0.55  l id=6C7DCDF1
part volume   17 90     6 120      0.55  l id=53977FC2
part other    113 161   6 164      0.55  l id=FB57B10C
part back     0 240     0 240      0.545 l
mesh MenOptionTopUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionTopUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionTopUp0000 NN_U0006 right
mesh MenOptionTopUp0000 NN_U0006* left
mesh MenOptionTopUp0000 * right
mesh MenOptionTopBt0000 * drop
mesh MenOptionTopBt0001 * controls
mesh MenOptionTopBt0002 * volume
mesh MenOptionTopBt0003 * other
mesh MenOptionTopBt9999 * back
top * * picture
words top 378 -4 404 18 drop
words top 0 183 400 244 hint

page 19 controls
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  200 120   300 112    0.74  0.75 clip=36,0,400,240  # the ghost passes behind More Controls' rows
part hint     200 224   200 224    0.85  c middle
part config   1 14      2 76       0.6   l id=DE4F96DF
part reticle  1 14      2 76       0.6   l id=56866028
part more     1 14      2 76       0.6   l id=FB565F88
part auto     1 14      2 76       0.6   l
part guide    1 14      2 76       0.6   l
part try      1 14      2 76       0.6   l id=49B8FADA
part asis     1 14      2 76       0.6   l
part lead     1 14      2 76       0.6   l
part back     0 240     0 240      0.545 l
mesh MenOptionControlUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionControlUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionControlUp0000 NN_U0006 right
mesh MenOptionControlUp0000 NN_U0006* left
mesh MenOptionControlUp0000 * right
mesh MenOptionControlBt0000 * drop
mesh MenOptionControlBt0001 * config
mesh MenOptionControlBt0002 * reticle
mesh MenOptionControlBt9999 * back
# A part with an id takes one button: a touch on it goes to its middle (notes/tools/ids.py). The
# rows have none: their ON and OFF are tapped where they are.
mesh MenOptionControlBt0003 * auto
mesh MenOptionControlBt0004 * guide
mesh MenOptionControlBt0005 * try
mesh MenOptionControlBt0007 * asis
mesh MenOptionControlBt0008 * lead
mesh MenOptionControlBt* * more
top * * picture
words top 378 -4 404 18 drop
words top 0 183 400 244 hint

page 21 volume
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  200 120   300 112    0.74  0.75 clip=0,0,400,240
part hint     200 224   200 224    0.85  c middle
part sliders  0 0       0 74       0.56  l fine
part gallery  106 192   62 180     0.56  l id=1C05D789
part back     0 240     0 240      0.545 l
mesh MenOptionSoundUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionSoundUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionSoundUp0000 NN_U0006 right
mesh MenOptionSoundUp0000 NN_U0006* left
mesh MenOptionSoundUp0000 * right
mesh MenOptionSoundBt0000 * drop
mesh MenOptionSoundBt9999 * back
mesh MenOptionSoundBt0005 * gallery
mesh MenOptionSoundBt* * sliders
top * * picture
words top 378 -4 404 18 drop
words top 0 183 400 244 hint
words bottom 0 0 320 190 sliders

page 22 other
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  200 120   300 112    0.74  0.75 clip=0,0,400,240
part hint     200 224   200 224    0.85  c middle
part profile  1 0       2 76       0.6   l id=49C14849
part subtitles 1 0       2 76       0.6   l id=F28BAA60
part spotpass 1 0       2 76       0.6   l
part ask      160 120   200 116    0.85  c clip=-5,0,325,240
part back     0 240     0 240      0.545 l
mesh MenOptionTopUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionTopUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionTopUp0000 NN_U0006 right
mesh MenOptionTopUp0000 NN_U0006* left
mesh MenOptionTopUp0000 * right
mesh MenOptionOtherBt0000 * drop
mesh MenOptionOtherBt0001 * profile
mesh MenOptionOtherBt0002 * subtitles
mesh MenOptionOtherBt0004 * spotpass
mesh MenOptionOtherBt0003 * spotpass
mesh MenOptionOtherBt9999 * back
top * * picture
words top 378 -4 404 18 drop
words top 0 183 400 244 hint
words bottom -400 -400 400 400 ask

page 25 reticle
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  200 120   300 112    0.74  0.75 clip=0,0,400,240
part hint     200 224   200 224    0.85  c middle
part air      8 25      4 82       0.6   l id=E84BA0DD
part land     156 25    100 82     0.6   l id=21E46FF0
part back     0 240     0 240      0.545 l
mesh MenOptionCtlTpnUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionCtlTpnUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionCtlTpnUp0000 NN_U0006 right
mesh MenOptionCtlTpnUp0000 NN_U0006* left
mesh MenOptionCtlTpnUp0000 * right
mesh MenOptionTopBt0000 * drop
mesh MenOptionCtlTpenBt0001 * air
mesh MenOptionCtlTpenBt0002 * land
mesh MenOptionCtlTpenBt9999 * back
top * * picture
words top 378 -4 404 18 drop
words top 0 183 400 244 hint

# Control Configuration's last step, what each button does.
page 20 buttons
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part panel    400 44    394 70     0.45  r cut clip=3,45,397,180 round=6
part hint     200 224   200 224    0.85  c middle
part map      0 0       10 70      0.62  l tiles cut clip=-6,-4,326,213
part move     0 0       10 70      0.62  l edge=light
part tags     0 0       10 70      0.62  l edge cut clip=0,5,320,29 round=6   # they run out of the game's screen
part keys     320 240   394 192    0.55  r tiles cut clip=27,218.5,217,240.5
part ok       320 240   394 192    0.55  r tiles cut clip=216,200,326,241
part back     0 240     2 238      0.93  l
need MenOptionCtlBtnBt0002
mesh MenOptionCtlBtnUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionCtlBtnUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionCtlBtnUp0000 NN_U0006 right
mesh MenOptionCtlBtnUp0000 NN_U0006* left
mesh MenOptionCtlBtnUp0000 * right
mesh MenOptionCtlBtnUp0001 NN_*,Circl,Alw panel
mesh MenOptionCtlBtnBt0001 BL_B0002 ok
mesh MenOptionCtlBtnBt0001 cursor02 ok
mesh MenOptionCtlBtnBt0001 * keys
mesh MenOptionCtlBtnBt0000 BULR tags
mesh MenOptionCtlBtnBt* NN_B0000 drop
mesh MenOptionCtlBtnBt9999 * back
mesh MenOptionCtlBtnBt* * map
words top 378 -4 404 18 drop
words top 0 183 400 244 hint
words top 0 38 400 190 panel
words bottom 213 205 400 242 ok
words bottom 28 212 400 242 keys
words bottom 31 184 150 205 move
words bottom -1 5 28 29 tags
words bottom 292 5 321 29 tags
words bottom -400 -400 900 400 map

# Its first two, how to move and how to aim.
page 20 config
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  200 120   300 112    0.74  0.75 clip=0,0,400,240
part hint     200 224   200 224    0.85  c middle
part steps    0 5       6 74       0.64  l clip=0,0,320,213
part back     0 240     2 238      0.93  l
mesh MenOptionCtlBtnUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionCtlBtnUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionCtlBtnUp0000 NN_U0006 right
mesh MenOptionCtlBtnUp0000 NN_U0006* left
mesh MenOptionCtlBtnUp0000 * right
mesh MenOptionCtlBtnUp0001 NN_*,Circl,Alw drop
mesh MenOptionCtlBtnBt* NN_B0000 drop
mesh MenOptionCtlBtnBt9999 * back
mesh MenOptionCtlBtnBt* * steps
top * * picture
words top 378 -4 404 18 drop
words top 0 183 400 244 hint   # two lines start higher
words bottom -400 -400 900 400 steps

page 23 subtitles
part text     156 14    200 196    0.75  c still edge
part keys     12 234    8 234      0.75  l still edge=light
part sample   200 208   200 203    0.75  c still edge
part upper    90 102    117 160    0.52  c id=2
part lower    90 173    205 160    0.52  c id=3
part off      250 137   283 160    0.52  c id=1
mesh MenOptionOtherCaptionBt0000 * drop
mesh MenOptionOtherCaptionBt0001 * upper
mesh MenOptionOtherCaptionBt0002 * lower
mesh MenOptionOtherCaptionBt0003 * off
words top 378 -4 404 18 drop
words top 0 190 400 240 sample      # Upper's sample line, where Lower's is
words bottom 0 0 320 60 text
words bottom 0 205 320 240 keys

page 16 vault
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  145 128   251 92     0.72  0.6
part picoffer 246 120   309 126    0.63  0.6 onscreen
part hint     200 211   200 213    0.85  c middle
part idols    24 99     33 195     0.5   c id=E1D05CA4
part music    165 99    101 195    0.5   c id=A9FA648
part portrait 4 182     172 195    0.5   c id=ABC93BCF
part offering 111 182   228 195    0.5   c id=4E786EA
part toss     217 182   283 195    0.5   c id=84D28812
part records  111 235   337 195    0.36  c id=9EC09AD0
part back     0 240     0 240      0.545 l
part ar       320 240   400 240    0.545 r id=BEA7E6CA
mesh MenCollectionTopUp0000 back_00 paper
mesh MenCollectionTopUp0005 * paper
mesh MenCollectionTopUp0000 R* right
mesh MenCollectionTopUp0000 * left
mesh MenCollectionTopUp0008 * picoffer
mesh MenCollectionTopUp* * picture
mesh MenCmnBg0000 * drop
mesh CmnBack0000 * back
mesh MenCollectionTopBt0001 * idols
mesh MenCollectionTopBt0002 * music
mesh MenCollectionTopBt0003 * records
mesh MenCollectionTopBt0005 * portrait
mesh MenCollectionTopBt0006 * offering
mesh MenCollectionTopBt0007 * toss
mesh MenCollectionTopBt0009 * ar
words top 378 -4 404 18 drop
words top 0 190 400 235 hint

page 36 records
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     424 0      1     r   # farther out, the table's bar stands beside it
part title    0 0       16 18      0.55  l
part picture  237 130   92 126     0.62  0.3 onscreen
part hint     200 211   200 214    0.85  c middle
part ground   320 0     369 32     0.66  0.7 still cut clip=0,6,324,207 round=5  # black, with the bar's colours
part rows     320 0     369 32     0.66  0.7 clip=5,6,325,207
part bar      320 0     369 32     0.66  0.7
part back     11 240    1.6 240    0.844 l         # smaller here
mesh MenCollectionTopUp0000 back_00 paper
mesh MenCollectionTopUp0005 @3 paper
mesh MenCollectionTopUp0005 * title
mesh MenCollectionTopUp0000 R* right
mesh MenCollectionTopUp0000 * left
mesh MenCollectionTopUp* * picture
mesh MenColRecordBt0000 * ground
mesh MenColRecordBt0001 NN_B0001 ground
mesh MenColRecordBt0005 * drop
mesh MenColRecordBt0003 * rows
mesh MenColRecordBt0004 * rows
mesh MenColRecordBt* * bar
mesh CmnBack0000 * back
words top 378 -4 404 18 drop
words top 0 190 400 235 hint
words bottom -400 -400 400 400 rows

page 38 music
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part title    0 0       22 18      0.6   l
part right    400 0     400 0      1     r
part picture  197 208   172 206    0.7   0.45
part ground   0 0       0 0        1     w
part track    200 215   207 215    0.85  c
part rows     300 0     394 24     0.64  0.8 clip=40,4,310,233
part back     4 240     1.6 240    0.69  l
mesh MenCollectionTopUp0000 back_00 paper
mesh MenCollectionTopUp0000 R* right
mesh MenCollectionTopUp0000 * left
mesh MenColSdtstMusicUp0001 * picture
mesh MenColSdtstMusicUp0002 @4,@5,@6,@8,@9 title
mesh MenColSdtstMusicUp0002 * ground
mesh MenColSdtstMusicBt0100 * drop
mesh MenColSdtstMusicBt0105 * drop
mesh MenColViewerBt9999 * back
mesh MenColSdtstMusicBt* * rows
mesh MenCmnScbar * rows
words top 378 -4 404 18 drop
words top 0 190 400 240 track
words bottom -400 -400 400 400 rows

page 47 portrait
part frame    0 0       0 0        1     w
part board    200 0     200 0      0.8   c
part text     11 14     42 190     0.75  c still edge=light   # right of Back
part done     281 194   380 232    0.44  c
part back     0 240     0 240      0.545 l
mesh MenColPazUp0000 NN_U1101 frame
mesh MenColPazUp0000 * board
mesh MenCmnBg0000 * drop
mesh MenColPazBt0001 pPlane1 drop
mesh MenColPazBt0001 * done
mesh CmnBack0000 * back
words top 378 -4 404 18 drop
words bottom 0 0 320 60 text

page 46 idols
part paper    0 0       0 0        1     w under
part panel    320 230   394 222    0.44  r
part keys     25 18     36 236     0.55  l still
part back     4 240     1.6 240    0.69  l
part ar       320 240   400 240    0.545 r id=CD94A52B
mesh MenColViewerUp0000 * paper
mesh MenColViewerBt0000 bg drop
mesh MenColViewerBt0000 sousa_base drop
mesh MenColViewerBt0000 sousa keys
mesh MenColViewerBt0000 * panel
mesh MenColViewerBt0002 * ar
mesh MenColViewerBt9999 * back
words top 378 -4 404 18 drop
words bottom 0 20 320 232 panel

page 48 offering
part light    0 0       0 0        1     v
part goddess  200 40    200 24     0.8   c
part total    200 215   200 217    0.9   c
part board    160 60    200 70     0.62  c clip=-20,-20,340,260
part offer    160 60    200 70     0.62  c clip=-20,-20,340,260 id=48543A94
part back     0 240     0 240      0.545 l
mesh MenColGifUp0000 * light
mesh MenColGifUp0001 * light
mesh BosPalu00 * goddess
mesh MenColGifUp0002 * total
mesh MenCmnBg0000 * drop
mesh CmnBack0000 * back
mesh MenColGifBt0004 * offer
mesh MenColGifBt* * board
words top 378 -4 404 18 drop
words top 100 190 300 240 total
words bottom -400 -400 400 400 board

page 44 toss
need MenColVisionBt0001
part sky      0 0       0 0        1     w under
part left     0 0       0 0        1     l under
part right    400 0     400 0      1     r under
part hint     194 194   224 20     0.72  c edge
part count    0 0       4 0        0.75  l
part bowl     160 240   200 240    0.74  c
part back     0 240     0 240      0.545 l
part ask      160 120   200 116    0.85  c clip=-5,0,325,240
mesh MenColVisionUp0000 sky* sky
mesh MenColVisionUp0000 NN_B0008,NN_B0009,NN_B0006,NN_B0011,pigm1 right
mesh MenColVisionUp0000 polySurface1,NN_B0010,NN_B0005,NN_B0012,pigm left
mesh MenColVisionUp0000 * leave
mesh MenColVisionUp0003 * drop          # a picture of what the D-pad is on, Back turns red itself
mesh MenColVisionBt0005 NN_B0006,BL_B0000,BL_B0001,coin count
mesh MenColVisionBt0005 NN_B0007 bowl
mesh MenColVisionBt0005 * drop
mesh MenColVisionBt0006 * bowl
mesh MenColVisionBt0002 * bowl
mesh MenColVisionBt0000 * bowl
mesh MenColVisionBt0001 * bowl
mesh MenColVisionBt0003 * bowl
mesh CmnBack0000 * back
mesh MenColVisionBt9999 * back
mesh MenColVisionBt0007 * count
words top 378 -4 404 18 drop
words top 0 160 400 230 hint
words bottom -200 0 320 80 count
words bottom -400 -400 400 400 ask

page 44 won
part sky      0 0       0 0        1     w under
part left     0 0       0 0        1     l under
part right    400 0     400 0      1     r under
part hint     194 194   224 20     0.72  c edge
part count    0 0       4 0        0.75  l
part bowl     320 240   396 238    0.36  r
part back     0 240     0 240      0.545 l
part ask      160 120   200 116    0.85  c clip=-5,0,325,240
mesh MenColVisionUp0000 sky* sky
mesh MenColVisionUp0000 NN_B0008,NN_B0009,NN_B0006,NN_B0011,pigm1 right
mesh MenColVisionUp0000 polySurface1,NN_B0010,NN_B0005,NN_B0012,pigm left
mesh MenColVisionUp0000 * leave
mesh MenColVisionBt0005 NN_B0006,BL_B0000,BL_B0001,coin count
mesh MenColVisionBt0005 NN_B0007 bowl
mesh MenColVisionBt0005 * drop
mesh MenColVisionBt0006 * bowl
mesh MenColVisionBt0002 * bowl
mesh MenColVisionBt0000 * bowl
mesh MenColVisionBt0001 * bowl
mesh MenColVisionBt0003 * bowl
mesh CmnBack0000 * back
mesh MenColVisionBt9999 * back
mesh MenColVisionBt0007 * count
words top 378 -4 404 18 drop
words top 0 160 400 230 hint
words bottom -200 0 320 80 count
words bottom -400 -400 400 400 ask

page 13 hunt
part ground   0 0       0 0        1     w under
part head     400 0     400 0      1     r
part text     142 45    4 3        0.55  l
part bar      200 206   200 220    0.9   w stretch=1.1111
part label    0 206     0 220      0.9   l
part board    294 0     376 30     0.72  0.7
part feathers 320 0     398 34     0.72  0.7
part count    320 240   392 207    0.72  0.7
part back     0 241     1.6 240    0.8   l
part ask      160 120   200 116    0.85  c clip=-5,0,325,240
mesh MenStockroomUp0000 * ground
mesh MenStockroomUp0002 * text
mesh MenStockroomUp0001 NN_U0000 head
mesh MenStockroomUp0001 * bar
mesh MenStockroomBt0000 NN_B0000,NN_B0001 drop
mesh MenStockroomBt0000 * board
mesh MenStockroomBt0003 * board
mesh MenStockroomBt0021 * board
mesh MenStockroomBt0004 * board
mesh MenStockroomBt0001 * count
mesh MenStockroomBt0002 * feathers
mesh MenStockroomBt0010 * feathers
mesh MenStockroomBt9999 * back
words top 378 -4 404 18 drop
words top 120 0 400 32 head
words top 0 190 140 224 label
words top 140 190 400 224 label
words top 130 40 400 184 text
words bottom -400 -400 400 400 ask

page 15 together
part paper    0 0       0 0        1     w tiles
part figures  260 115   288 113    0.82  c
part figgear  173 175   258 130    0.75  l clip=43,0,700,300 onscreen
part stats     400 0      394 12     0.5   r
part hint     200 224   200 224    0.85  c middle
part far      3 28      6 97       0.6   l id=44DE270A
part near     29 104    20 150     0.6   l id=48B0D8AA
part gear     317 239   396 212    0.55  r id=71966FCC
part show     316 6     394 6      0.92  r cut clip=154.5,7,314.3,23.4 round=4
part showtext 316 6     394 7.4    0.92  r clip=175,0,314,30
part back     0 240     0 240      0.545 l
part picback  200 131   285 105   0.9    c
part veil     0 0       0 0        1.25  w still
part ask      160 120   200 118    0.85  c
mesh MenOnlineTopUp0000 * paper
mesh MenOnlineTopUp8888 * paper
mesh MenOnlineTopUp0001 * figures
mesh MenOnlineTopUp0002 * figures
mesh MenOnlineTopUp0003 * figgear
mesh MenOnlineTopUp999* * stats
mesh MenCmnBg0000 * drop
mesh MenOnlineTopBt0001 * far
mesh MenOnlineTopBt0002 * near
mesh MenOnlineTopBt0003 * gear
mesh MenOnlineTopBt0004 * show
mesh CmnBack0000 * back
mesh MenOnlineTopUp0004 * picback
words top 378 -4 404 18 drop
words top 0 183 400 244 hint
words bottom 180 0 320 28 showtext
# A message ("The match has ended."): as in 28, the veil, the nine of the paper, what is on it. Its
# sign up here lies behind the paper.
words top -1 -1 401 241 drop whole
words top 60 -300 400 200 stats
words bottom -1 -1 321 241 veil whole
words bottom 13 15 31 33 ask whole
words bottom 29 15 291 33 ask whole
words bottom 289 15 307 33 ask whole
words bottom 13 31 31 209 ask whole
words bottom 29 31 291 209 ask whole
words bottom 289 31 307 209 ask whole
words bottom 13 207 31 225 ask whole
words bottom 29 207 291 225 ask whole
words bottom 289 207 307 225 ask whole
words bottom 14 26 306 224 ask

page 54 arcards                       # with no camera (pages.cpp): the lower screen alone, whole
part panel   160 0     200 0     1    c clip=0,0,320,240 cut onscreen
part back    0 240     0 240     0.545 l
mesh CmnBack0000 * back
mesh MenCmnBg0000 * panel
mesh MenCollectionArBt0007 * panel
mesh MenCollectionArBt0008 * panel
mesh MenCollectionArBt0009 * panel
words bottom 0 0 320 240 panel
words top -999 -999 999 999 drop      # the camera's black, and the console's battery

page 39 profile
part paper    0 0       0 0        1     w
part left     0 0       0 0        1     l
part right    400 0     400 0      1     r
part picture  200 120   84 128     0.55  0.2
part hint     200 224   200 224    0.85  c middle
part card     160 98    256 118    0.76  c
part back     0 240     0 240      0.545 l
mesh MenOptionTopUp0000 NN_U1000,NN_U0001,NN_U0002,NN_U0005 paper
mesh MenOptionTopUp0000 PN_U0003*,PN_U0004,PN_U0005,NN_U0003,NN_U0004,NN_U0009,NN_U0005* left
mesh MenOptionTopUp0000 NN_U0006 right
mesh MenOptionTopUp0000 NN_U0006* left
mesh MenOptionTopUp0000 * right
mesh MenOptionNameUp0001 NN_* drop          # the Mii beside the book, the card has it
mesh MenOptionNameUp* * picture
mesh MenOptionNameBt0000 * drop
mesh MenOptionNameBt0001 * card
mesh MenOptionNameBt9999 * back
words top 378 -4 404 18 drop
words top 0 183 400 244 hint
words bottom 0 40 320 180 card
)";

bool Fits(std::string_view pattern, std::string_view name) {
    if (pattern.ends_with('*')) {
        return name.starts_with(pattern.substr(0, pattern.size() - 1));
    }
    return pattern == name;
}

std::vector<std::string> Split(std::string_view s, char at) {
    std::vector<std::string> out;
    std::istringstream in{std::string{s}};
    for (std::string part; std::getline(in, part, at);) {
        out.push_back(part);
    }
    return out;
}

bool Number(const std::string& s, float& v) {
    char* end = nullptr;
    v = std::strtof(s.c_str(), &end);
    return !s.empty() && *end == 0;
}

} // namespace

KM::Place PageLayout::Part::In(float wide) const {
    const float more = KM::kTopWide * (wide - 1.0f);
    const float tall = flip ? -1.0f : 1.0f;
    const float across = apart > 0.0f ? apart : scale * (anchor ? 1.0f : stretch);
    KM::Place p{scale, {to.x - from.x * across, to.y - from.y * scale * tall}, stretch, tall};
    switch (anchor) {
    case 'w':
        p.at.x *= wide;
        p.stretch = wide * stretch;
        break;
    case 'v':
        p.scale *= wide;
        p.at = {p.at.x * wide, 0.5f * KM::kHigh + (p.at.y - 0.5f * KM::kHigh) * wide};
        break;
    default:
        p.at.x += side * more;
        break;
    }
    return p;
}

std::shared_ptr<const KM::Table> PageLayout::For(const FrameXr::Kiu::Scene::Models& models,
                                                 float wide, std::string* missing,
                                                 const Asking& asking) const {
    auto table = std::make_shared<KM::Table>();
    table->wide = wide;
    table->menu = menu;
    table->battle = battle;
    table->last = last;
    const auto add = [&](const Part& p) {
        table->parts.push_back({.place = p.In(wide),
                                .id = p.id,
                                .press = p.press,
                                .clip = p.clip,
                                .more = p.more,
                                .round = p.round,
                                .cut = p.cut,
                                .onscreen = p.onscreen,
                                .tiles = p.tiles,
                                .row = p.row,
                                .under = p.under,
                                .edge = p.edge,
                                .light = p.light,
                                .middle = p.middle ? p.In(wide).To(p.from).x : -1.0f,
                                .room = p.room,
                                .beyond = p.beyond,
                                .ends = p.ends,
                                .pale = p.pale,
                                .rest = p.rest,
                                .fine = p.fine,
                                .each = p.each,
                                .apart = p.apart,
                                .lines_from = p.lines_from,
                                .lines = p.lines,
                                .asks = p.asks,
                                .leaves = p.leaves,
                                .solid = p.solid,
                                .wider = p.wider,
                                .centred = p.centred,
                                .no_lines = p.no_lines,
                                .even = p.even,
                                .with = p.with,
                                .unless = p.unless,
                                .also = p.also,
                                .other = p.other,
                                .before = p.before,
                                .right = p.right});
    };
    std::ranges::for_each(parts, add);
    const int first = static_cast<int>(parts.size()); // of the questions'
    const auto question = [&](std::string_view name) {
        const auto it = std::ranges::find(asking.page->parts, name, &Part::name);
        return first + static_cast<int>(it - asking.page->parts.begin());
    };
    if (asking.page) {
        std::ranges::for_each(asking.page->parts, add);
        table->unknown = asking.anything ? question("unknown") : KM::kLeave;
        std::map<std::string, int> families; // by their model
        for (const Mesh& m : asking.page->meshes) {
            if (m.part >= 0) {
                table->parts[first + m.part].family =
                    families.try_emplace(m.model, m.part).first->second;
            }
        }
        for (Words w : asking.page->words) {
            w.at.part += first;
            table->asked.push_back(w.at);
        }
    }
    const auto bottom = [&](int part) {
        if (part >= 0) {
            table->parts[part].bottom = true;
            table->parts[part].touch =
                !(part < first ? parts[part] : asking.page->parts[part - first]).still;
        }
    };
    const auto drawn = [&](const std::string& name) {
        return std::ranges::any_of(
            models, [&](const auto& m) { return Fits(name, m.name) && !m.meshes.empty(); });
    };
    if (!std::ranges::all_of(needs, drawn) || std::ranges::any_of(without, drawn)) {
        return nullptr;
    }
    for (const auto& model : models) {
        for (const auto& mesh : model.meshes) {
            const auto fits = [&](const Mesh& l) {
                return (model.top || !l.top) && Fits(l.model, model.name) &&
                       std::ranges::any_of(l.nodes,
                                           [&](const auto& n) { return Fits(n, mesh.node); });
            };
            if (asking.page && !model.top) {
                const auto& all = asking.page->meshes;
                if (const auto it = std::ranges::find_if(all, fits); it != all.end()) {
                    const int part = it->part >= 0 ? first + it->part : it->part;
                    table->bottom.meshes.push_back({mesh.vertices, part});
                    bottom(part);
                    continue;
                }
            }
            const auto line = std::ranges::find_if(meshes, fits);
            if (line == meshes.end() && !model.top && table->unknown != KM::kLeave) {
                table->bottom.meshes.push_back({mesh.vertices, table->unknown});
                bottom(table->unknown);
                continue;
            }
            if (line == meshes.end() && !model.top) {
                if (missing) {
                    *missing = model.name + " " + mesh.node;
                }
                return nullptr;
            }
            const int part = line != meshes.end() ? line->part : KM::kLeave;
            (model.top ? table->top : table->bottom).meshes.push_back({mesh.vertices, part});
            if (!model.top) {
                bottom(part);
            }
        }
    }
    const bool has_dim =
        std::ranges::any_of(words, [](const Words& w) { return w.at.asks != KM::kLeave; });
    if (asking.page && asking.dialog && !has_dim) {
        table->bottom.words.push_back({.from = {-1, -1, KM::kBottomWide + 1, KM::kHigh + 1},
                                       .part = KM::kDrop,
                                       .whole = true,
                                       .asks = question("dialog")});
        bottom(question("dialog"));
    }
    for (const Words& w : words) {
        KM::Words at = w.at;
        if (asking.page && at.asks != KM::kLeave) {
            at.part = KM::kDrop;
            at.asks = question("dialog");
        }
        (w.top ? table->top : table->bottom).words.push_back(at);
        if (!w.top) {
            bottom(at.part);
            bottom(at.asks);
        }
    }
    table->top.Sort();
    table->bottom.Sort();
    return table;
}

namespace {
/// `floating`: with the `floats` lines, and `out` is only the pages that have one.
std::vector<PageLayout> ReadPages(std::string_view text, std::vector<std::string>* wrong,
                                  bool floating) {
    std::vector<PageLayout> out;
    std::vector<bool> floats;
    int number = 0;
    for (std::string line : Split(text, '\n')) {
        ++number;
        const std::string whole = line;
        line = line.substr(0, line.find('#'));
        std::istringstream in{line};
        std::vector<std::string> w;
        for (std::string word; in >> word;) {
            w.push_back(word);
        }
        if (w.empty()) {
            continue;
        }
        const bool only_floats = w[0] == "floats";
        if (only_floats) {
            if (!floating) {
                continue;
            }
            w.erase(w.begin());
            if (w.empty() || out.empty() || (w[0] != "part" && w[0] != "words")) {
                if (wrong) {
                    wrong->push_back(std::to_string(number) + ": " + whole);
                }
                continue;
            }
            floats.back() = true;
        }
        const auto part = [&](const std::string& name) {
            if (name == "drop" || name == "leave") {
                return name == "drop" ? KM::kDrop : KM::kLeave;
            }
            const auto& parts = out.back().parts;
            const auto it = std::ranges::find(parts, name, &PageLayout::Part::name);
            return it != parts.end() ? static_cast<int>(it - parts.begin()) : KM::kDrop - 1;
        };
        const bool read = [&] {
            float v = 0;
            if (w[0] == "page" && w.size() >= 2 && Number(w[1], v)) {
                out.push_back({.menu = static_cast<int>(v),
                               .title = w.size() > 2 ? w[2] : "",
                               .battle = w.back() == "battle"});
                floats.push_back(false);
                return true;
            }
            if (out.empty()) {
                return false;
            }
            PageLayout& page = out.back();
            if (w[0] == "part" && w.size() >= 8) {
                PageLayout::Part p{.name = w[1]};
                if (w[7] == "w" || w[7] == "v") {
                    p.anchor = w[7][0];
                } else if (w[7] == "l" || w[7] == "c" || w[7] == "r") {
                    p.side = w[7] == "l" ? 0.0f : w[7] == "c" ? 0.5f : 1.0f;
                } else if (!Number(w[7], p.side)) {
                    return false;
                }
                if (!Number(w[2], p.from.x) || !Number(w[3], p.from.y) || !Number(w[4], p.to.x) ||
                    !Number(w[5], p.to.y) || !Number(w[6], p.scale) || p.scale <= 0.0f) {
                    return false;
                }
                for (std::size_t i = 8; i < w.size(); ++i) {
                    if (w[i] == "still") {
                        p.still = true;
                    } else if (w[i].starts_with("stretch=")) {
                        if (!Number(w[i].substr(8), p.stretch)) {
                            return false;
                        }
                    } else if (w[i] == "flip") {
                        p.flip = true;
                    } else if (w[i] == "ends") {
                        p.ends = true;
                    } else if (w[i] == "middle") {
                        p.middle = true;
                    } else if (w[i].starts_with("middle=")) {
                        p.middle = true;
                        if (!Number(w[i].substr(7), p.room)) {
                            return false;
                        }
                    } else if (w[i].starts_with("beyond=")) {
                        if (!Number(w[i].substr(7), p.beyond)) {
                            return false;
                        }
                    } else if (w[i] == "edge" || w[i] == "edge=light") {
                        p.edge = true;
                        p.light = w[i] != "edge";
                    } else if (w[i] == "pale") {
                        p.pale = true;
                    } else if (w[i].starts_with("again=")) { // the clips again, so far down each
                        const auto c = Split(std::string_view{w[i]}.substr(6), ',');
                        float down = 0.0f, count = 0.0f;
                        if (c.size() != 2 || !Number(c[0], down) || !Number(c[1], count)) {
                            return false;
                        }
                        auto all = p.more;
                        all.insert(all.begin(), p.clip);
                        for (int n = 1; n < static_cast<int>(count); ++n) {
                            for (KM::Box b : all) {
                                b.y0 += down * static_cast<float>(n);
                                b.y1 += down * static_cast<float>(n);
                                p.more.push_back(b);
                            }
                        }
                    } else if (w[i] == "under") {
                        p.under = true;
                    } else if (w[i] == "onscreen") {
                        p.onscreen = true;
                    } else if (w[i] == "tiles") {
                        p.tiles = true;
                    } else if (w[i].starts_with("row=")) {
                        if (!Number(w[i].substr(4), p.row)) {
                            return false;
                        }
                    } else if (w[i] == "cut") {
                        p.cut = true;
                    } else if (w[i] == "rest") {
                        p.rest = true;
                    } else if (w[i] == "fine") {
                        p.fine = true;
                    } else if (w[i] == "solid") {
                        p.solid = true;
                    } else if (w[i] == "centred") {
                        p.centred = true;
                    } else if (w[i] == "nolines") {
                        p.no_lines = true;
                    } else if (w[i].starts_with("wider=")) {
                        if (!Number(w[i].substr(6), p.wider)) {
                            return false;
                        }
                    } else if (w[i].starts_with("even=")) {
                        const auto c = Split(std::string_view{w[i]}.substr(5), ',');
                        if (c.size() != 4 || !Number(c[0], p.even.x0) || !Number(c[1], p.even.y0) ||
                            !Number(c[2], p.even.x1) || !Number(c[3], p.even.y1)) {
                            return false;
                        }
                    } else if (w[i] == "asks") {
                        p.asks = true;
                    } else if (w[i].starts_with("asks=")) {
                        p.asks = true;
                        if (!Number(w[i].substr(5), p.leaves)) {
                            return false;
                        }
                    } else if (w[i].starts_with("round=")) {
                        if (!Number(w[i].substr(6), p.round)) {
                            return false;
                        }
                    } else if (w[i].starts_with("each=")) {
                        p.each = 3 * (std::atoi(w[i].c_str() + 5) / 3);
                    } else if (w[i].starts_with("apart=")) {
                        if (!Number(w[i].substr(6), p.apart)) {
                            return false;
                        }
                    } else if (w[i].starts_with("lines=")) {
                        const auto c = Split(std::string_view{w[i]}.substr(6), ',');
                        if (c.size() != 2 || !Number(c[0], p.lines_from) ||
                            !Number(c[1], p.lines)) {
                            return false;
                        }
                    } else if (w[i].starts_with("press=")) {
                        const auto c = Split(std::string_view{w[i]}.substr(6), ',');
                        if (c.size() != 2 || !Number(c[0], p.press.x) || !Number(c[1], p.press.y)) {
                            return false;
                        }
                    } else if (w[i].starts_with("id=")) {
                        p.id = static_cast<uint32_t>(std::strtoul(w[i].c_str() + 3, nullptr, 16));
                    } else if (w[i].starts_with("clip=")) {
                        const auto c = Split(std::string_view{w[i]}.substr(5), ',');
                        KM::Box& b = p.clip.x1 > p.clip.x0 ? p.more.emplace_back() : p.clip;
                        if (c.size() != 4 || !Number(c[0], b.x0) || !Number(c[1], b.y0) ||
                            !Number(c[2], b.x1) || !Number(c[3], b.y1)) {
                            return false;
                        }
                    } else {
                        return false;
                    }
                }
                const auto same = std::ranges::find(page.parts, p.name, &PageLayout::Part::name);
                if (only_floats && same != page.parts.end()) {
                    *same = std::move(p);
                } else {
                    page.parts.push_back(std::move(p));
                }
                return true;
            }
            if ((w[0] == "mesh" || w[0] == "top") && w.size() == 4 && part(w[3]) >= KM::kDrop) {
                page.meshes.push_back({w[1], Split(w[2], ','), part(w[3]), w[0] == "top"});
                return true;
            }
            const bool asks = w.size() == 9 && w[7] == "asks" && part(w[8]) >= 0;
            const bool also = !w.empty() && w.back() == "also";
            if (also) {
                w.pop_back();
            }
            if (w[0] == "words" && (w.size() == 7 || (w.size() == 8 && w[7] == "whole") || asks) &&
                part(w[6]) >= KM::kDrop && (w[1] == "top" || w[1] == "bottom")) {
                PageLayout::Words t{.top = w[1] == "top"};
                t.at.part = part(w[6]);
                t.at.whole = w.size() > 7;
                t.at.asks = asks ? part(w[8]) : KM::kLeave;
                t.at.also = also;
                page.words.push_back(t);
                KM::Box& b = page.words.back().at.from;
                return Number(w[2], b.x0) && Number(w[3], b.y0) && Number(w[4], b.x1) &&
                       Number(w[5], b.y1);
            }
            if ((w[0] == "with" || w[0] == "unless") && w.size() == 3 && part(w[1]) >= 0) {
                for (const std::string& name : Split(w[2], ',')) {
                    const int one = part(name);
                    if (one < 0) {
                        return false;
                    }
                    auto& p = page.parts[one];
                    int& field = w[0] == "with"           ? p.with
                                 : p.unless == KM::kLeave ? p.unless
                                                          : p.also;
                    field = part(w[1]);
                }
                return true;
            }
            if (w[0] == "else" && w.size() == 3 && part(w[1]) >= 0 && part(w[2]) >= 0) {
                page.parts[part(w[1])].other = part(w[2]);
                return true;
            }
            if (w[0] == "before" && w.size() == 4 && part(w[1]) >= 0 && part(w[2]) >= 0) {
                page.parts[part(w[1])].before = part(w[2]);
                return Number(w[3], page.parts[part(w[1])].right);
            }
            if (w[0] == "last" && w.size() == 1) {
                page.last = true;
                return true;
            }
            if (w[0] == "need" && w.size() == 2) {
                page.needs.push_back(w[1]);
                return true;
            }
            if (w[0] == "without" && w.size() == 2) {
                page.without.push_back(w[1]);
                return true;
            }
            return false;
        }();
        if (!read && wrong) {
            wrong->push_back(std::to_string(number) + ": " + whole);
        }
    }
    for (std::size_t i = 0; floating && i < out.size(); ++i) {
        out[i].floats = floats[i] ? std::make_shared<PageLayout>(out[i]) : nullptr;
    }
    return out;
}
} // namespace

std::vector<PageLayout> ReadLayouts(std::string_view text, std::vector<std::string>* wrong) {
    std::vector<std::string> theirs;
    auto out = ReadPages(text, wrong, false);
    const auto all = ReadPages(text, &theirs, true);
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i].floats = all[i].floats;
    }
    for (std::string& line : theirs) {
        if (wrong && std::ranges::find(*wrong, line) == wrong->end()) {
            wrong->push_back(std::move(line));
        }
    }
    return out;
}

std::string_view OwnLayouts() {
    static const std::string all = [] {
        std::string text{kLayouts};
        for (const auto more : {RoomLayouts(), MatchLayouts(), StreetLayouts(), ListLayouts(),
                                ResultLayouts(), QuestionLayouts()}) {
            text += more;
        }
        return text;
    }();
    return all;
}

} // namespace UprisingVr::Menus
