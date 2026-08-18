# Local 8-ball rules

Kilix Billiards uses a concise WPA-style local ruleset designed for quick
hot-seat games.

1. Player 1 breaks. A legal break must contact the rack and then pocket a ball
   or drive enough balls to cushions. An illegal break passes play with ball in
   hand.
2. The table begins open. The first legal shot that pockets only solids or only
   stripes assigns that group to the shooter; the opponent receives the other
   group.
3. On an open table, any object ball except the 8-ball may be contacted first.
   After groups are assigned, the cue ball must contact the shooter's group
   first. After first contact, a ball must reach a cushion or be pocketed.
4. A legal pocket keeps the shooter's turn. Otherwise play passes to the other
   player.
5. Scratching, making no legal first contact, contacting the wrong group first,
   or failing to reach a cushion or pocket is a foul. The opponent receives
   ball in hand anywhere on the table.
6. After clearing their group, a player may shoot the 8-ball. The intended
   pocket must be called. Pocketing the 8-ball in that pocket wins.
7. Pocketing the 8-ball early, scratching while pocketing it, or sending it to
   a pocket other than the called pocket loses the rack.

The game journal resolves simultaneous physics events in stable order so the
same rack seed and shot commands produce the same ruling on supported builds.
