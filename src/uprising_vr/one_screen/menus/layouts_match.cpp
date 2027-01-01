// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Together's room: rules, gear and the players (31, 32, 33).
// The format is in layouts.h.

#include "uprising_vr/one_screen/menus/layouts.h"

namespace UprisingVr::Menus {

std::string_view MatchLayouts() {
    return R"(
# the match's pause, and START in the practice arena before it, which has Back but no Resume
page 104 roompause battle
part resume   160 83    200 86     0.8   c tiles
part options  160 134   200 134    0.8   c tiles
part optext   160 134   200 135.8  0.8   c          # its word lies high in the plate
part retreat  320 0     400 57     0.8   r tiles   # under the rules
part row1     160 76    200 71.5   0.9   c id=2 tiles
part row2     160 103   200 95.8   0.9   c id=3 tiles
part row3     160 130   200 120.1  0.9   c id=4 tiles
part text1    160 76    200 73.5   0.9   c id=2
part text2    160 103   200 97.8   0.9   c id=3
part text3    160 130   200 122.1  0.9   c id=4
part listband 160 61    200 58     0.9   c still clip=36,67,284,85 again=27,3 # in the plates alone
part back     0 240     0 240      0.545 l pale
part hint     200 240   200 216    0.83  c middle edge   # above a match's gauges
part downed   0 240     44 238   0.8   l still   # the arena's counts, clear of the way back
part metres   400 240   396 238  0.8   r still
part gauge    200 228   200 229    1.08  c still   # the teams' lives, where they are in play
unless hint gauge
words top -1 184 401 241 drop whole
words top 154 206 201 240 gauge whole
words top 199 206 246 240 gauge whole
words top 168 205 196 235 gauge whole
words top 204 205 232 235 gauge whole
words top 40 221 360 235 gauge
words top 154 206 201 240 drop whole  # not beside a hint
words top 199 206 246 240 drop whole
words top 168 205 196 235 drop whole
words top 204 205 232 235 drop whole
words top 40 221 360 235 drop
words top -1 190 401 220 hint           # a line of it: the arena's counts are higher
words top -1 201 401 231.5 hint
words top -1 212 401 242.9 hint
words top 1 199 105 243 downed
words top 232 199 401 243 metres
# What is left of the clock, the players (three rows a side, or two) and the powers under it.
words bottom 84 4 236 42 drop
words bottom 85 60 104 156 drop
words bottom 216 60 235 156 drop
words bottom 98 90 124 160 drop
words bottom 196 90 222 160 drop
words bottom 19 130 100 141 drop
words bottom 220 130 301 141 drop
words bottom 27 60 99 88 drop whole
words bottom 27 94 99 122 drop whole
words bottom 27 128 99 156 drop whole
words bottom 221 60 293 88 drop whole
words bottom 221 94 293 122 drop whole
words bottom 221 128 293 156 drop whole
words bottom 27 67 99 95 drop whole
words bottom 27 104 99 132 drop whole
words bottom 221 67 293 95 drop whole
words bottom 221 104 293 132 drop whole
words bottom 9 201 45 237 drop whole
words bottom 35 222 51 240 drop whole
words bottom 94 75 140 121 drop         # the arena's Waiting, and the end of its Options above
words bottom 130 -4 224 31 drop
words bottom 65 65 284 85 text1
words bottom 65 92 284 112 text2
words bottom 65 119 284 139 text3
words bottom 65 123 284 143 optext
words bottom 24 59 296 93 row1          # Options'
words bottom 24 86 296 120 row2
words bottom 70 40 250 118 resume
words bottom 24 118 296 141.5 row3      # the last one's words end above those of the pause's Options
words bottom 20 117 300 152 options
words bottom 24 113 296 147 row3
words bottom 180 -30 345 44 retreat
words bottom 1 196 50 239 back
words bottom -1 60 321 146 listband whole  # the pale band behind Options' rows, the pause's stays away

# Reticle/Camera and Control Configuration, under the arena's rules and a player's name, and
# over the arena's clock.
page 112 roomadjust battle
part sliders  160 0     200 50     0.72  c fine tiles
part bars     160 0     200 50     0.72  c fine tiles edge
part speed    160 0     200 50     0.72  c edge
part stop     160 0     200 50     0.72  c edge=light
part field    42 66     6 98       0.5   l edge=light fine
part invert   0 240     3 180      0.6   l tiles
part ok       320 240   400 192    0.8   r tiles
floats part ok 320 240 381.2 189.2 0.8 r tiles clip=215,187.2,327,241 ends
floats part okend 239 240 381.2 189.2 0.8 r tiles stretch=-1 clip=215,187.2,240,241 ends # its left end again
floats part okfoot 320 187.2 381.2 190.5 0.8 r tiles flip clip=215,187.2,327,192 ends # and its upper edge below
floats part okfoot2 239 187.2 381.2 190.5 0.8 r tiles stretch=-1 flip clip=215,187.2,240,192 ends
part note     320 163   398 124    0.8   r clip=280,163.6,317.4,190
part hint     200 240   200 216    0.83  c middle edge   # above a match's gauges
part gauge    200 228   200 229    1.08  c still   # the teams' lives, where they are in play
unless hint gauge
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
words top 154 206 201 240 gauge whole
words top 199 206 246 240 gauge whole
words top 168 205 196 235 gauge whole
words top 204 205 232 235 gauge whole
words top 40 221 360 235 gauge
words top 154 206 201 240 drop whole  # not beside a hint
words top 199 206 246 240 drop whole
words top 168 205 196 235 drop whole
words top 204 205 232 235 drop whole
words top 40 221 360 235 drop
words top -1 190 401 245 hint

page 113 roomconfig battle
part cards    160 217   200 240    0.68  c tiles    # the hands end at the picture's edge
part title    160 2     200 48     0.68  c edge=light
part back     0 240     0 240      0.8   l
part hint     200 215   200 96     0.8   c middle edge
part gauge    200 228   200 229    1.08  c still   # the teams' lives, where they are in play
unless hint gauge
last
words bottom -1 -1 321 45 drop whole
words bottom -1 43 321 109 drop whole
words bottom -1 107 321 217 drop whole
words bottom -1 215 321 241 drop whole
words bottom -2 -4 325 44 title
words bottom -3 38 324 217 cards
words bottom -2 214 30 242 back
words top -1 184 401 241 drop whole
words top 154 206 201 240 gauge whole
words top 199 206 246 240 gauge whole
words top 168 205 196 235 gauge whole
words top 204 205 232 235 gauge whole
words top 40 221 360 235 gauge
words top 154 206 201 240 drop whole  # not beside a hint
words top 199 206 246 240 drop whole
words top 168 205 196 235 drop whole
words top 204 205 232 235 drop whole
words top 40 221 360 235 drop
words top -1 190 401 245 hint

page 117 roombuttons battle
part map      160 2     200 48     0.68  c tiles
part tags     160 2     200 48     0.68  c edge clip=1,6.5,319,27.5 round=5   # L and R run out of the game's screen
part move     160 2     200 48     0.68  c edge=light
part ok       320 240   400 205    0.75  r tiles
part okfoot   278 218.6 400.75 205 0.75  r tiles stretch=1.672 flip clip=214,212,278,218.6 ends # their lower edges:
floats part ok 321 240 392.7 205 0.75 r tiles ends
floats part okfoot 246 218.6 355.25 205 0.75 r tiles stretch=1.782 flip clip=214,212,246,218.6 ends
floats part okfoot2 246 218.6 355.25 205 0.75 r tiles stretch=-1.782 flip clip=214,212,246,218.6 ends
floats part okend 221 240 392.7 205 0.925 r tiles stretch=-0.811 clip=214,206,222,240 ends # and its left side again, as high as the right
part reset    28 240    60 205     0.75  l
part resetfoot 28 221.2 60 205 0.75 l flip clip=28,219,126,221.2 ends # the upper ones again
part back     0 240     0 240      0.8   l
part hint     200 240   200 239    0.83  c middle edge
part gauge    200 228   200 229    1.08  c still   # the teams' lives, where they are in play
unless hint gauge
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
words top 154 206 201 240 gauge whole
words top 199 206 246 240 gauge whole
words top 168 205 196 235 gauge whole
words top 204 205 232 235 gauge whole
words top 40 221 360 235 gauge
words top 154 206 201 240 drop whole  # not beside a hint
words top 199 206 246 240 drop whole
words top 168 205 196 235 drop whole
words top 204 205 232 235 drop whole
words top 40 221 360 235 drop
words top -1 190 401 245 hint

# its end: how many hearts, under the winners' film
page 105 over battle
part card     320 0     396 26     0.5   r clip=0,0,320,178 round=6
words bottom -1 -1 321 241 drop whole
words bottom -9 -9 329 249 card

# The rules. The picture is the stage's and goes with any other row.
page 31 rules
part paper    0 0       0 0        1     w tiles
part pic      200 147   96 150     0.52  0.25 clip=0,30,400,222
part clock    0 212     0 212      0.8   l
part hint     200 224   200 224    0.85  c middle
part rows     308 0     387 15     0.6   r
part ok       227 212   300 172    0.6   0.85
part back     0 240     0 240      0.545 l
mesh MenOnlineTopUp0000 * paper
mesh MenOnlineTopUp8888 * paper
mesh MenOnlineSelrlUp* * pic
mesh MenOnlineTopUp0004 * pic
mesh CmnOnTimer0000 * clock
mesh MenOnlineSelrlBt0000 * drop
mesh MenOnlineSelrlBt0008 * ok
mesh MenOnlineSelrlBt* * rows
mesh MenCmnScbar * rows
mesh MenCmnBg0000 * drop
mesh CmnBack0000 * back
words top 378 -4 404 18 drop
words top 0 -4 22 18 drop
words top -12 174 90 218 clock
words top 0 202 400 244 hint
words top 40 80 360 210 pic
words bottom -400 -400 400 186 rows
words bottom -400 -400 400 400 drop

# Who is in the room.
page 33 players
part stage    0 0       0 0        1     w
part info     200 0     100 4      0.55  l clip=0,-8,400,60
part room     200 200   98 192     0.45  l clip=-8,30,408,212
part clock    0 212     0 212      0.8   l
part hint     200 224   200 224    0.85  c middle
part table    320 0     396 36     0.61  r clip=0,0,320,203 round=6
part team     320 240   400 207.4  0.6   r cut clip=0,150,320,240   # its lower end on the hint's edge
part hand     320 240   400 207.4  0.6   r cut clip=0,150,320,240
part back     0 240     0 240      0.545 l
mesh MenOnlineListUp0000 * stage
mesh MenOnlineListUp0003 infoBase drop
mesh MenOnlineListUp0003 helpBase stage
mesh MenOnlineListUp0003 * info
mesh MenOnlineListUp* * room
mesh MenOnlineSeleq02Bt0000 * drop
mesh MenOnlineSeleq02Bt0001 * table
mesh MenOnlineSeleq02Bt0002 * team
mesh MenOnlineSeleq02Bt0003 * hand
mesh MenCmnBg0000 * drop
mesh CmnBack0000 base back
mesh CmnBack0000 * drop
words top 378 -4 404 18 drop
words top 0 -4 22 18 drop
words top -12 174 90 218 clock
words top 0 202 400 244 hint
words top 34 -6 400 48 info
words top -60 48 460 210 room
words bottom -400 -400 400 203 table

# The room, with your set: the tabs and the rules on top, the set as a card on the left, the sets to
# pull on the right. An opened set is a card as high as the screen, with Weapons and Powers.
page 32 room
part ground   0 0       0 0        1     w
part band     0 44      0 33       1     w
part info     200 0     234 2      0.55  c clip=0,-8,400,60
part card     3 44      5 47       0.55  l
part powers   83 178    4.8 124.5  0.703 l                    # as wide as the card above
part clock    0 212     0 212      0.8   l
part hint     200 224   200 224    0.85  c middle
part exit     0 0       0 0        0.6   l id=4A286938
part players  0 0       0 0        0.6   l id=71E9F80C
part rule     0 0       0 0        0.6   l id=4A225014
part team     320 0     400 0      0.6   r id=5F680B92
part hand     0 0       0 0        0.6   l id=4D56D6D1
part sets     160 120   309 105    0.48  0.8 clip=-24,-8,344,238 round=4   # the row whole, as far as the game has it
part go       208 207   309 174    0.64  0.8 id=BF10EE70 clip=0,160,320,240
part auto     40 202    113 174    0.6   l clip=0,150,90,240   # no id: one tap changes the set
part weapon   160 120   309 105    0.48  0.8 id=FBED85C8 clip=0,0,320,240
part miracle  160 120   309 105    0.48  0.8 id=87053524 clip=0,0,320,240
part back     0 240     0 240      0.545 l
part veil     0 0       0 0        1.25  w still
part ask      160 120   200 118    0.85  c clip=14,16,306,224 round=8
mesh MenOnlineSeleq01Up0000 back ground
mesh MenOnlineSeleq01Up0000 mrcl* powers
mesh MenOnlineSeleq01Up0000 * card
mesh MenOnlineSeleq01Up0001 infoBase band
mesh MenOnlineSeleq01Up0001 helpBase ground
mesh MenOnlineSeleq01Up0001 * info
mesh MenOnlineSeleq01Bt0000 * drop
mesh MenOnlineSeleq01Bt0001 * go
mesh MenOnlineSeleq01Bt0002 * sets
mesh MenOnlineSeleq01Bt0003 * auto
mesh MenOnlineSeleq01Bt0005 * players
mesh MenOnlineSeleq01Bt0006 * hand
mesh MenOnlineSeleq01Bt0007 * rule
mesh MenOnlineSeleq01Bt0009 * exit
mesh MenOnlineSeleq01Bt0010 * team
mesh MenOnlineSeleq01Bt0011 * weapon
mesh MenOnlineSeleq01Bt0012 * miracle
mesh MenCmnBg0000 * drop
mesh CmnBack0000 base back              # only over an opened set
mesh CmnBack0000 * drop
words top 183 100 206 121 drop whole    # the game's sign up here that it asks below
words top 378 -4 404 18 drop
words top 0 -4 22 18 drop
words top -12 174 90 218 clock
words top 0 202 400 244 hint
words top 34 -6 400 44 info
words top 83 176 392 216 powers
words top 0 28 400 216 card             # before a room (Together's Gear) it's higher up
with band clock                         # and has a number where the clock's are
# A question or a message has no model, only loose pictures: its veil, the nine of its paper, the
# two buttons (the selected one is larger) and the text, which never ends where a set's label does.
words top -1 -1 401 241 drop whole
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
words bottom 14 145 306 197 ask
words bottom 14 72 306 98 ask
words bottom 90 196 330 240 go
words bottom -40 -8 360 176 sets
words bottom -400 -400 400 400 drop     # the ring where the game was tapped
)";
}

} // namespace UprisingVr::Menus
