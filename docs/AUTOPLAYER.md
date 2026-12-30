# The stand-in: a scripted player for Verdant

**Asked for by the owner, December 29, 2026:** something simple and purely scripted, with no AI, that can play in their place. When it fails or can't go on, it stops and waits for them to start playing.

Nothing here is built yet.

## What it does

It plays Verdant from the start, in the order a new player would: Drowned Hall, Cistern, Dry Garden, Sluice, Windward, Bell Yard, Stonehenge. It walks, aims, jumps, mines, pours and builds with the same moves you have.

It is a list of steps. Each step has three parts:

| Part | Example |
| --- | --- |
| Do | Walk to the Dry Garden's gate |
| Done when | The gate is open |
| Give up after | 90 seconds |

## You always win

- **Touch any key, the mouse or T, and it lets go at once.** You are playing.
- It starts only when asked: say "Play for me" to Carl, or start the game with `-StandIn`.
- "Play for me" again picks up at the first step that isn't done. It reads that from your save, so it doesn't matter who did the earlier ones.

## When it fails

1. It tries the step once more from a safe spot.
2. If that fails too, it goes back to the nearest safe place, lets go, and waits. It does not guess.
3. One quiet line stays on the screen: "Your turn: the Sluice's second drain." Carl can say why when asked.
4. The game stays open until you play.

It writes each failure to `Saved/standin.jsonl`: the step, the place and the reason. That list shows where the game is too hard, or broken.

## No AI, not even Carl's

The Warden, the Husk and the Drift are built for two. The scripted test player lost to the Warden and the Husk when it fought them alone. So the stand-in also gives Carl's body its orders from the script, while Carl's mind rests. Carl's body already does the rest without AI: the next pool, the next root, jumping the wave. When you take over, his mind wakes.

It costs no tokens and leaves the graphics card to the game.

## What already exists

Every dungeon has a scripted test player that finishes it. They need two changes:

- **They cheat.** They teleport to the gate, and get their skills and a full pack for free. The stand-in has to walk there and gather.
- **They can't be interrupted,** and they quit the game when done.

Walking across open ground is the only really new part. It has no route-finding today, so it could get stuck on trees and lakes. That is where I expect the first failures.

## Order of work

1. Taking over and letting go, with one job: walk to the Drowned Hall and beat the Warden.
2. Gathering what the next gate needs.
3. The other dungeons, one at a time, each played three times in a row before the next.

Done means: from an empty save it reaches the end of Stonehenge, or stops and waits with a true reason, and never leaves you locked out.
