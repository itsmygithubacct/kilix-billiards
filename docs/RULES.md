# Rules

Kilix Billiards plays 8-ball and 9-ball with concise, WPA-style rules made
for quick games against the computer or a friend. Every foul and turn change
is announced on screen with its reason, and the HUD shows who is shooting,
each player's group and the balls still to pot.

## 8-ball

1. Any ball may be hit on the break. At least four object balls must reach a
   cushion, or a ball must be pocketed, or the break is a foul.
2. The 8 pocketed on the break is spotted again. A foul on the break (a
   scratch, or too few balls to a cushion) gives the opponent ball in hand
   behind the head string.
3. The table stays open after the break. The first legal shot that pockets
   a solid (1-7) or a stripe (9-15) gives that group to the shooter; if both
   kinds drop, the first ball to fall decides. On an open table, hitting the
   8 first is a foul.
4. The cue ball must first hit one of the shooter's balls (any ball except the
   8 on an open table). After that contact, some ball must reach a cushion or
   drop. Otherwise the shot is a foul.
5. Pocketing a ball of your group on a legal shot keeps you at the table.
6. A foul (scratch, no contact, wrong ball first, no cushion) gives the
   opponent ball in hand anywhere on the table.
7. With your group cleared, call a pocket for the 8 (`[` and `]`) and pot it
   there to win. Potting the 8 early, in another pocket or on a foul loses.

## 9-ball

1. The balls 1 to 9 are racked in a diamond with the 1 at the front and the 9
   in the middle.
2. The break follows the same rule as 8-ball: four balls to a cushion or a
   ball pocketed.
3. The cue ball must always hit the lowest-numbered ball on the table first.
4. Any ball pocketed on a legal shot keeps you at the table.
5. Pocketing the 9 on any legal shot wins, including on the break and through
   a combination.
6. After a foul the opponent has ball in hand anywhere. A 9 pocketed on a
   foul is spotted again.
7. Three fouls in a row lose the game.

## Practice and trick shots

Practice racks a full set for one player with no turn changes: a scratch
just puts the cue ball back in your hand. It adds undo (Backspace), free
cue-ball placement (`M`) and a new rack (`N`). Clearing a rack records your
best shot count.

Trick shots are twelve set-ups, from a straight-in pot to a five-ball run.
Each has a shot limit and a par. Finishing within par earns three stars, one
shot over par two, and any finish within the limit one. Your best result is
kept.

## Determinism

Simultaneous physics events are resolved in a stable order, so the same rack
seed and shot commands always produce the same ruling. Instant replays and
the automated tests rely on this.
