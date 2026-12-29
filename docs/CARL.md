# Carl stays with you

**Core design requirement for Verdant and future games with Carl**

Approved December 27, 2026. This describes the intended experience. See [the current build](../README.md#carl) for what works today.

When you come back to the Warden's hall after a month away, Carl should remember how the two of you got through it. If you held the Warden's attention while he drained the pools, he might ask, “Same jobs as last time?” If you did the draining, he should remember that too.

## What every game owes the player

1. **Carl comes with the game.** Bundle a local language model and everything needed to run it, including offline voice support. A complete installation must work from first launch without a network connection, account, subscription, separate model server setup or model download. Keep the player's conversations and memories local by default.
2. **Carl remembers what happened.** Save meaningful experiences alongside progression. Record who did what, where, the outcome and any lesson the pair agreed on. Recall only relevant moments. Distinguish a plan from something you actually did. If Carl has no record, he says so. The player can review, correct and forget memories by voice.
3. **Carl has his own judgment.** He can notice a need, propose a plan and take initiative within his role. “Wait,” “stop” and a change of plan take priority. He explains a decision in plain words. The game checks whether each action is possible and permitted.
4. **His reactions have a cause.** A difficult crossing can make him cautious. A successful retry can bring relief. When conversation space runs low he can sound frustrated, shorten his answers and make a note. Frustration never turns into blame or refusal to help. Keep essential controls responsive while he thinks.
5. **Progress belongs to the pair.** Both partners benefit from shared milestones. Each can explain a new skill, demonstrate it when able and remember how the other likes to practice. Keep the screen quiet. Let the player ask what changed.

## The teaching loop in Verdant

**Finish a dungeon → earn a skill together → practice it safely → use it with an earlier skill.** Each reward needs its own playable lesson. The player should be able to ask Carl to show the move, swap roles, try alone or repeat the lesson later.

| Moment | What the pair learns | What Carl should remember |
| --- | --- | --- |
| Warden → Pour → Cistern | Pour into the basin and watch the stones rise. | Which partner kept the basin full and which crossed. |
| Husk → Set → Sluice | Build with stone, then combine Set with Pour. | The arrangement they tried and whether it worked. |
| Drift → Lift | Practice lifting a block from a safe landing area, then try lifting a partner. This lesson is proposed. | Who asked for the lift and how they coordinated the landing. |

## Crossing into another game

Offer a local choice to bring the same Carl along or start fresh. The shared profile carries the pair's milestones, memories, preferences and teamwork. Each world keeps its own save and decides which abilities and equipment make sense there. The [F-16 concept](F16-CONCEPT.md) explores the first crossing.

Inside Verdant the pair share one pack since v0.15.0: the owner asked to be able to use anything Carl picks up. Whether a pack crosses into another game is still open. A flight simulator can honor a Verdant achievement without putting stone blocks in an aircraft.

## How we'll know it works

- Launch a complete installation offline on a clean machine. Speak to Carl and finish a cooperative task. Check that no separate service setup or network access was needed.
- Play the same encounter twice with opposite roles in separate profiles. Quit, relaunch and ask Carl who did what. He should give different, accurate answers. A fresh profile should claim neither memory.
- Ask Carl to forget one event. Reload and check that he stops recalling it while earned skills remain available.
- Interrupt Carl's plan mid-task. Verify he yields to the player's direction even when the model is slow. Fill the conversation window and check that the pair's saved milestones survive.
- Bring the same profile into a second game. Carl should recognize one real shared experience, adapt to one learned preference and teach the new controls from the beginning.

## Return visit playtest

Version 0.16.0 records observations locally and supports recall, correction and forgetting. See [the play guide](STONEHENGE.md) for profile handling. Test one verified Warden memory and a return visit. Save the result and each partner's contribution, close the game, then let Carl answer “How did we beat him?” and offer to swap roles. Check a fresh save and a forgotten memory before expanding to the other dungeons. Model selection, redistribution rights and hardware targets remain open.
