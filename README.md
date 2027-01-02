# Orcen

A third-person stealth and melee demo set in an abbey courtyard. Play a soldier of the lord's household guard armed with a knife. In the default encounter, defeat six guards and the priest who keeps them alive.

In the planned campaign, the church challenges the lord's decision to let his advisor search its grounds using magic. The advisor sends you to investigate. You work mostly alone, occasionally crossing paths with an old comrade. The [story outline](STORYLINE.md) contains full spoilers.

## Play

Run `./play.sh` from the project directory on Linux. The demo uses the Unreal Engine 5.9 editor in game mode. If Unreal is installed somewhere other than `~/Applications/UE_5.9.0`, set `UE_ROOT` to the installation directory.

The launcher opens the latest verified checkpoint. On a fresh checkout it builds and tests the game first. Shader compilation can take several minutes. For a windowed game, run `./play.sh -windowed -ResX=1600 -ResY=900`.

**[Try the hills variant](Docs/Playtesting.md#hills).** Run `./play.sh --hills` to test patrols, chases and searches over uneven terrain. Run `./play.sh` to play the abbey.

**[Try a quiet opening](Docs/Playtesting.md#opening-ambush).** Crouch and sprint up the central aisle behind the sentry. When **Silent kill** appears, release sprint and attack. Stay low, sprint back past your starting point and hide behind the center of the shrine on the left. The patrol calls for nearby help when it reaches the body. Other patrols can pass through the search without joining unless they find evidence or hear a fresh alert.

**[Hide in the chest](Docs/Playtesting.md#hiding-place).** Look left from the central aisle, between the first stone tomb and the pillar. Approach the brass latch and press **Y** or **E** to climb in or out. A guard who recognizes you climbing in can still hit you inside.

**[Explore the low routes](Docs/Playtesting.md#crouch-cover).** Hide under a desk or crouch through a stone passage. Guards weigh slower crouch movement against going around. You can swing inside or take down an unaware guard from behind.

**[Try the chapel stairs](Docs/Playtesting.md#gallery).** Facing the chapel from spawn, look for the green spiral on the right and the blue stairs with a square landing on the left. Crouch-sprint behind a stair rail or vault it into the courtyard.

**[Stop the church bell](Docs/Playtesting.md#church-bell).** Watch the rope in front of the red chapel doors. A guard or priest who personally recognizes you within 16 m of the bell calls out and runs for it before engaging. Guards following someone else’s report keep pursuing the lead. Stop anyone marked **TO BELL** before they finish the pull. One ring alerts the whole map. Guards join the pursuit and head to the bell unless they already have a lead. Enemies recognize you 50% faster for the rest of the encounter. Idle civilians move to new posts. Guards take their new routes as each finishes pursuing or searching.

**[Lose the search party](Docs/Playtesting.md#search).** Guards coordinate through shouts. Draw them apart to break contact and they’ll follow their own leads. When they meet again, they wait for a periodic call and a short reaction pause before comparing what they’ve checked. A guard who spots you still shouts immediately. The first guard at your last reported position leads the sweep. Searchers look farther in the direction they think you went and adjust their routes as they see new ground. The [long sight cone](Docs/Playtesting.md#detection) extends 24 m and covers 5° to either side. A spot visible only at long range or in peripheral vision takes longer to check. The priest keeps watch while trailing the leader.

**[Ambush from the ladder](Docs/Playtesting.md#ladder).** Climb quietly to the highest grip. If an unaware opponent has their back to you within reach, use **RB** or **Left mouse** when **Silent kill** or **Ambush** appears. You stay on the ladder through the attack.

**[Try a witnessed takedown](Docs/Playtesting.md#bystanders).** Drop behind the caster near the chapel or climb the west ladder behind Sentry II. Watch the witness or collaborator react when they see the kill. Break contact and return quietly if you want to try another rear approach.

**[Test the suspicious collaborator](Docs/Playtesting.md#bystanders).** Climb the straight red stairs on the right. The orange collaborator watching the upper landing can recognize you on sight alone. With debug overlays on, watch the gold bar in the upper right as you approach the first step. Break sight before it fills or they’ll shout and seek a guard if nobody answers. Even after a guard answers, they’ll turn to follow you as long as they can see you.

**[Chase a fleeing bystander](Docs/Playtesting.md#bystanders).** A witness or either collaborator you hit faces their escape route and keeps running while they can see or hear you. After four quiet seconds they stop and turn to check where they last noticed you. They run at 5.4 m/s while fresh. Like other enemies, they spend stamina above your walking speed and slow down when exhausted. Sprint to catch them, or save some stamina for when they tire.

**[In a fight](Docs/Playtesting.md#combat)**, watch the orange windup bar. Roll past the blow and strike during the blue recovery, or parry from the front and attack to counter. Sprint into a knife swing to carry a little speed through the windup before planting your feet. The swing spends stamina at the sprint rate through recovery, even if you release sprint. A nonlethal hit won’t stop an incoming swing.

## Controls

| Action | Xbox controller | Keyboard and mouse |
| --- | --- | --- |
| Move / look | Left / right stick | WASD / mouse |
| Toggle crouch | X | Left Ctrl or C |
| Sprint while standing or crouched | Hold B while moving | Hold Left Shift |
| Enter or leave a hiding place | Y | E |
| Climb, grab a ladder or vault | A | Space |
| Move on a ladder | Left stick up or down | W or S |
| Hold a rung | Center the left stick | Release W and S |
| Strike or ambush from a ladder | RB, aim with left stick up or down | Left mouse, aim with W or S |
| Knife strike, counter or takedown | RB | Left mouse |
| Parry one blow | Tap or hold LB | Tap or hold right mouse |
| Roll | Tap B | Left Alt or Mouse 4 |
| Restart encounter | A after defeat or victory | F5 |
| Open debug menu or resume | Menu (Start) | F2 |
| Hide or restore debug overlays during play | — | F3 |
| Save the last 15 seconds | Menu → Save last 15s | F8 |

Look freely around the player while climbing, holding a rung, or getting on or off a ladder. When a wall leaves little room to look back, the [camera](Docs/CameraPlan.md) moves closer and fades your character and knife if they block the view.

Standing sprints carry farther than walking. At default settings, enemies hear a sprint at 5.4 m and a walk at 4 m. Both crouched speeds stay silent.

Both triggers, both stick buttons, View and D-pad Up are unassigned during play. If you use a controller, F2, F3, F5 and F8 keep the prompts in controller mode.

## Playtest and develop

- Explore combat, the upper gallery, stealth and guard behavior in the [playtesting guide](Docs/Playtesting.md). Read [gameplay decisions](GAMEPLAY_DECISIONS.md) for the design tradeoffs behind them.
- [Tune a fight](Docs/Development.md#tune-a-fight) with Menu or F2. Press F3 to hide or restore debug overlays.
- [Save a combat example](Docs/Development.md#save-a-combat-example) with F8. Enable **Video buffer** before the fight if you want a clip alongside the gameplay log. Only the three newest captures are kept.
- [Build and test](Docs/Development.md#develop) with `./play.sh --checkpoint`. You can keep playing the previous checkpoint until the new one passes. Use `./play.sh --live` to try the current compiled workspace directly.
- [Customize the encounter](Docs/Development.md#customize-the-encounter) or [watch scripted encounters](Docs/Development.md#watch-scripted-encounters).
