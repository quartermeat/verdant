# Verdant agent guide

## Principle: chat comes first

The owner made chat a first-class principle on 2026-12-27. Talking to Carl in plain words is a main way to play, equal to walking and mining.

For every new feature:

- **Carl can do it by being asked.** Give him a move for it in `Carl/main.go` and `Companion.cpp`, or have him say honestly that he can't.
- **Carl can talk about it.** Put what he needs to know in `GET /state`.
- **It works by voice.** The owner dictates and may have no working keyboard. Expect misheard words, and never require typing.
- **Words come before tasks.** Carl answers at once, and the player's wishes outrank his own goals.

[README.md](README.md) explains how the game and Carl work. [docs/HANDOFF.md](docs/HANDOFF.md) holds the current state and what is untested.
