# Carl and the builders of his world

**Direction from the owner, December 29, 2026:** "Carl has access to the builders of his world. So he becomes an EPM to agents running outside the game to do work for him to change the game."

The owner agreed on December 29, 2026 that a spoken yes to Carl is enough to start one reviewed builder, and asked for new builds to be loaded as soon as they are ready.

Built: the live boss numbers, and Carl asking the builders (`Carl/builders.go`, `Tools/builders`). Not built: Carl changing numbers himself.

## How it feels

You say, "Carl, this fight is too hard." He answers, "I can have the Warden kneel for thirty seconds. Shall I?" You say yes, and it does.

You say, "I wish there were a bridge to that island." He says, "That needs the builders. I would ask them for this: a stone bridge from the shore to the island. Shall I?" You say yes and keep playing. When it is ready the game restarts by itself, and he tells you.

## Two kinds of change

| | Carl does it himself | Carl asks the builders |
| --- | --- | --- |
| What | A number in `World/bosses.json`, later `World/planet.json` | Anything that needs new code |
| When it shows | Within a second | After a restart |
| Who does it | Carl's own program | A coding agent outside the game, started through `agent-bridge` |
| Undo | "Put it back" restores the last values | The build before it is kept |

## What keeps it safe

1. **Your spoken yes starts it.** Carl's program checks that your own latest words agreed to the change he just described. His model can't approve for you.
2. **Carl describes, he does not command.** He passes on your words and where you were standing. A fixed template adds the rules. He never writes shell commands or paths.
3. **One builder at a time**, in its own copy of the project. It can't reach the running game, your save, or GitHub.
4. **A reviewer between the builder and your game.** Carl is a small local model and can't judge code, so a Claude EPM checks the result before Carl may call it ready.
5. **The game restarts by itself** when a change is ready, as the owner asked. Your save is copied first, and a build that will not start is taken out again.
6. **He says so when it fails**, and why. He never claims something is done that is not.
7. **Only on this workstation.** A game given to other people has no builders in it.

## Order of work

1. Live boss numbers. Done.
2. Carl files a request and can say how it is going. One builder, reviewed. Built.
3. The finished build is loaded and Carl says so. Built.
4. Carl changes numbers himself, with undo.

## Open for the owner

- How many requests a day Carl may send. It is five for now (`wishesPerDay` in `Carl/builders.go`).
