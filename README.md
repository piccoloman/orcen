# Orcen

A resistance knife fighter enters an abbey courtyard. Take down six guards and the priest who keeps them alive.

## Play

From the game directory, run `./play.sh`. This Linux development demo uses the local Unreal Engine 5.9 editor in game mode. The first launch may take several minutes to compile shaders. For a windowed game use `./play.sh -windowed -ResX=1600 -ResY=900`.

**First move** — Press X to crouch. Push the left stick toward the sentry and hold B to sprint up the central aisle. When **Silent kill** appears, release B and press RB.

**Leave the body behind** — Stay crouched. As soon as the takedown ends, move back toward the west gate and hold B to sprint again. For cover, run past your starting spot and turn behind the shrine on the left side of the aisle. Stop behind its center to keep your head out of view. The nearby acolyte can see past the stone pier about 8.3 seconds into the encounter. A quick opening kill gives you roughly 4.5 seconds of movement before the acolyte spots the body. The patrol checks the body first if you stay hidden. If they see you, they give chase.

In combat, watch for the orange attack bar, roll past the blow and strike during the blue recovery bar. A precisely timed frontal parry opens a stronger counter.

| Action | Xbox controller | Keyboard and mouse |
| --- | --- | --- |
| Move / look | Left / right stick | WASD / mouse |
| Toggle crouch | X | Left Ctrl or C |
| Sprint while standing or crouched | Hold B while moving | Hold Left Shift |
| Climb, grab a ladder or vault | A | Space |
| Move on a ladder | Left stick up or down | W or S |
| Hold a rung | Center the left stick | Release W and S |
| Strike from a ladder | RB, aim with left stick up or down | Left mouse, aim with W or S |
| Knife strike, counter or takedown | RB | Left mouse |
| Parry one blow | Tap or hold LB | Tap or hold right mouse |
| Roll | Tap B | Left Alt or Mouse 4 |
| Restart encounter | A after defeat or victory | F5 |
| Pause for combat tuning or resume | Menu (Start) | F2 |
| Hide or restore debug overlays during play | — | F3 |
| Save the last 15 seconds | Menu → Save last 15s | F8 |

Y, both triggers, both stick buttons, View and D-pad Up are unassigned during play. If you use a controller, F2, F3, F5 and F8 keep the prompts in controller mode.

**Choose your attack** — RB or left mouse handles all knife attacks. A **Counter** after a parry takes priority. Otherwise, if you’re close behind an unaware guard and facing their back, **Silent kill** or **Ambush** appears. Press attack once to commit to the takedown. With no combat prompt, you make a normal knife swing.

**You can trade blows.** From the start of windup through the strike, both you and the guards keep swinging through nonlethal hits. This also applies to counters, ladder strikes and the caster’s spell. You still take damage. A killing blow stops the attack, and a successful parry stops a melee strike. During recovery, a hit can stagger you and clear a queued swing.

You can take down a guard while standing if you get close enough unnoticed. Crouching silences your footsteps. A takedown deals 100 damage by default against any enemy. **Silent kill** means the hit will finish them quietly, though others can still see you or find the body. **Ambush** shows how much HP the target will lose. A survivor recognizes you and can call for help.

**A failed takedown reveals you only to the intended victim.** Taking damage can still interrupt the approach or break the grab. If the guard escapes within reach and has a clear view, they spot you. Other guards still need to see you themselves or hear an alert through the usual call system.

If the prompt disappears just before you attack, you still swing. For 0.25 seconds of real time after the prompt disappears, a swing also reveals you to that guard if you’re still aiming at them within knife reach and have a clear path.

**Climb onto the choir platform** — Walk a couple of steps forward from the starting gate, then turn right toward the red runner. Walk up to the stone edge and press A or Space when **Climb** appears. The near tier is 75 cm high. The upper landing is 120 cm high. You need room to stand at the top. Climbing brings you out of crouch and leaves you vulnerable until you finish.

If you are just short of a ledge or a silent kill, the prompt can now appear up to 75 cm earlier. Press the action once. **Step up** or **Closing in** means the fighter is covering the last few steps. The same help works at ladders and railings. A blocked path, taking damage or a guard turning to face you can stop the attempt.

Climb also works on low cover. Guards can take the stairs to the choir and climb onto a tomb beside you. A knife can still catch you on the lower tier. The upper landing is above a guard's reach from the aisle.

### Try the upper gallery

The balcony runs all the way around the courtyard, 4.2 m above the ground. The two long staircases connect it to the side passages. You can walk up or down either one.

- **Use the brass ladder** — Step diagonally backward and left from the starting position. The two amber lights mark the opening from above. Press A or Space at either end when **Grab Ladder** appears.
- **Take the long route** — Starting from the gate, head to the right wall and look for the red carpet and gold arrows near the middle of the court. Take the red stairs toward the chapel. Follow the runner around either end of the gallery and descend the blue stairs on the opposite side.
- **Vault the rail** — Move toward a straight section facing the courtyard and press A or Space when **Vault Rail** appears. You need a clear path and room to land. Crouch before vaulting to drop quietly and land crouched. Guards can still see you during the drop.

**Get behind the caster** — Follow the red runner up the stairs and around to the chapel’s red double doors. Line up with the seam between the doors, turn your back to them and look down the center aisle toward the starting gate. Crouch and vault the rail. Release movement during the drop. You’ll land facing the caster’s back.

If the caster is still guarding the aisle, walk straight ahead in a crouch for about two meters. Press RB or left mouse when **Silent kill** appears. Move away from the body and watch the heavy on his return patrol. As he approaches the chapel end of his route, he can see the fallen caster and start a search.

**Stop halfway** — After grabbing the ladder, push the left stick up or hold W to climb. Pull the stick down or hold S to descend. Release to hold your place on the rungs, then resume or reverse direction. These directions stay the same when you turn the camera. Keep moving through either end to step off. Once you start pulling over the lip, you finish the movement automatically. The ladder display shows your position along the route from the courtyard (0%) to the gallery (100%), including getting on and off.

**Fight on the ladder** — You can grab the ladder when the way to your first grip is clear, even if someone blocks the far end. The number of climbers depends on the space they leave between them. **Entry blocked** means you lack room to mount. You can still fight from the floor if a guard is within reach.

On the rungs, press RB or left mouse to strike the nearest opponent in reach. Hold up or down as you attack to choose a side. Look for **Strike up** or **Strike down**. Each blow targets one opponent. If you’re **Blocked**, fight through or reverse direction.

**Watch the guard at the top.** A guard within 2.25 m horizontally of the rungs can look down the entire ladder. Facing, cover and detection time still matter. A guard who saw you descend can come to the opening and spot you again. If you’re out of reach from the gallery, a guard can climb down to meet you, even if you occupy the first grip. Both of you can strike where you meet. Landing a hit gives you away to that guard even from behind.

Guards can attack from the rungs or either landing. Move out of reach before the orange bar fills, or be ready to take the hit even if you strike first. Between attacks, a melee hit briefly stuns a climber and the caster’s bolt can knock a lone climber off.

Guards can follow one another up or down as soon as the entry rungs are clear. A pursuer at a busy ladder stays near the opening and can join the climb when there’s room.

**Watch both staircases.** Before starting a crossing, guards compare travel times again as you move or they round a corner. They account for detours around cover on both floors, turns, slowing near the entrance and the crossing itself. Faster guards can favor the stairs, where the length and slope set the pace. A clear climb on the courtyard ladder takes about 3.25 seconds at full input, including getting on and off. A taller ladder adds time on the rungs.

**Defend the upper landing.** When another guard or the priest is climbing behind a guard, the lead guard tries to clear the opening before fighting you on the gallery. Block the opening and the guard can climb over the rail on either side. You can still hit them during the move. If you block every exit, or one ordinary knife hit would kill the guard (**20 HP or less** by default), expect a swing from the rungs instead.

The priest can use an empty ladder or follow a protector as soon as there’s room on the rungs. The priest never attacks and pauses healing while climbing. If you block the exit, the priest can reverse, finish the retreat and reconsider the crossing as soon as they step off.

**Watch for healing from below.** If you hold the ladder or defend its opening, the priest looks for a safe spot outside knife reach to support a guard. The priest can heal a climber or a guard overhead through the opening while staying on the ground. Draw the guard behind the solid rail or beyond healing range to break the link. When the priest needs to change floors, they compare available routes again as the fight moves.

**Watch the courtyard from the ladder.** The caster can fire up at you on the rungs or the gallery from as far as 14.5 m at default settings. The bolt needs a clear path to your body or head. Standing behind the rail can leave your head exposed. Step back from the edge or crouch on the gallery to duck a high shot. On the ladder, change height to get out of the line of fire.

After stepping off, release the movement control or change direction to walk. This keeps a held climb input from carrying you straight over the edge.

**Sneak onto the gallery.** Guards farther back on the upper floor can spot you as soon as your head rises above the deck, just past halfway up the ladder. Keep your head below the edge while they pass. Ducking back below it breaks their view, but they remember where they saw you. Guards at the opening can still look down the ladder. Guards in the courtyard or on the rungs can see you as usual.

**Climb silently.** Press X, C or Left Ctrl before grabbing the ladder or while on the rungs. **Silent climb** above the health bar means you make no noise moving up or down and step off crouched. Your speed and head height stay the same. Holding still or pushing against a blocked rung is silent in either stance.

During a normal climb, guards within 6 m can hear the rungs, including from the other floor. A guard can check the landing you’re heading toward and change course if they hear you reverse. Stepping off makes one ordinary footstep at that landing, even if you stop there. Footsteps within 2.5 m of a landing can also redirect a guard checking the wrong end. The guard investigates alone. Your last confirmed location and the shared search deadline stay the same.

For a quiet ambush, crouch and stop around 40% to watch for Sentry II. He passes the ladder about nine seconds into an undisturbed encounter. Resume climbing as he reaches the opening to pull up behind him. Press RB or left mouse at the **Silent kill** prompt.

**Adjust the camera** — Press Menu (Start) or F2, then RB or E twice to open **Stamina / camera**. Up on the stick or mouse looks up by default. Toggle **Invert controller Y** or **Invert mouse Y** independently. Use X in the menu to save settings and Y to load them on later launches.

**Vertical sensitivity** starts at 0.65× the overall look sensitivity. Lower it to slow vertical movement without changing horizontal speed. The default limits allow 15° up and 40° down from level. Adjust each in 5° steps. Above about 22° up, the ground can push the camera closer to the fighter at the default camera distance.

**Tap to roll, hold to sprint** — Release B before 150 ms to roll. Hold B for 150 ms or longer while moving to sprint, even while crouched. Release B to stop sprinting without rolling. The threshold uses real time, even in slow motion. On the keyboard, hold Left Shift to sprint and press Left Alt to roll.

**Parrying, rolling and sprinting share stamina.** You start with 100 points. A parry costs 10 as it begins, even if it misses. Holding beyond the initial window costs another 30 per second. A roll costs 25. Sprinting in either stance spends 20 per second. A rejected press spends nothing.

Stamina recovery pauses during rolls, active parries and the 0.30-second recovery after a missed parry. Walking, standing still and attacking restore 25 per second. Once recovery resumes, an empty bar takes 0.4 seconds to refill enough for a parry or one second for a roll.

The vertical notch on the stamina bar marks the cost of one roll. It turns amber when you have too little stamina. Trying to parry or roll without enough stamina briefly shows **NEED 10 TO PARRY** or **NEED 25 TO ROLL** at default settings. Recover enough stamina and press again. If you empty the bar, the small mark beneath it shows when sprinting unlocks again, at 25% by default.

**Time the roll** — In a standard 450 ms roll, hits still deal full damage for the first 50 ms. From 50 to 360 ms, you avoid all melee and bolt damage. Protection then fades evenly over the last 90 ms. A heavy swing that normally deals 36 damage deals 18 at 405 ms. A partial hit can still interrupt your roll.

The roll label shows the percentage of incoming damage you would take. At **0% damage** the progress bar is teal. It shifts toward gold as protection fades.

**Sprint out of a swing** — As the orange windup bar fills, move away from the attacker or across their path. Hold B or Left Shift to sprint. Once the guard lunges, they keep that heading. Turn back during the blue recovery bar to punish a miss. Sprinting gives you no invulnerability. You can still take damage if you start late, run into cover or stay within the weapon’s arc. Walking backward and crouch-sprinting are slower. Roll or parry if you have no room to run.

**Tap or hold to parry.** Face the attacker and press LB or right mouse. A tap gives you the full 0.18-second window. For a slower swing, keep holding until the blow lands. After 0.18 seconds, **Parry held** appears above your health with the stamina drain rate. A full bar lasts 3.18 seconds at default settings. If you release during the extension or run out of stamina, you drop your guard and recover for 0.30 seconds.

**Steer the blade.** Push the left stick or use WASD toward the blow to turn up to 30° in total across the tap and hold. Moving the camera alone leaves your stance unchanged. You can parry frontal melee strikes, including the heavy’s swing. The caster’s bolt bypasses a parry.

**One press stops one blow.** A successful parry ends your guard immediately, even if you keep holding the button. Release and press again to parry a second blow. Two successful parries within 0.60 seconds start a 0.60-second cooldown. An amber **PARRY** countdown appears above your health bar. Only parrying is on cooldown. You can still roll, attack or press RB or left mouse to counter the last guard you parried.

**Aim the next cut** — Each knife swing hits at most one opponent. Move the left stick or use WASD during recovery or windup to turn toward another guard. With movement released, turning the camera also steers the next cut. Your facing holds during blade contact. Aim at the center of the guard you want to hit. At similar angles the nearer guard takes priority. A counter can only hit the guard you parried.

The sentry guards the aisle. The acolyte patrols the left side and normally swings twice. Try ducking around a stone corner after the first swing. If the stone blocks the step needed for a second hit, the acolyte recovers, then moves around the obstacle. The heavy on the right starts with 140 HP. A rear ambush leaves him with 40 HP.

**Dodge the caster.** The caster near the doors aims ahead of you and fires a straight bolt that bypasses parries. **CASTER / INCOMING** warns you during the windup, even when the caster is offscreen. Aim locks 0.30 seconds before release. A high shot can pass over you if you’re already low when it arrives. Crouch too early and the caster can aim lower before the lock. Change direction late or duck behind stone.

**Watch the line of fire.** The caster checks for allies between you and the casting hand, even on stairs or a ladder. If a guard blocks the shot, the caster can aim at another exposed part of you or sidestep on safe ground. If an ally steps in during the final tell, the caster can hold the shot. Once released, a bolt flies straight. Dodge it and it can hit someone behind you. A guard crossing its path takes the full **Caster damage** setting (25 by default), which can be lethal. Guards can still see you through one another, and their melee attacks can’t hurt allies.

**Find the priest.** Look for green armor and a gold halo. The priest carries no weapon and calls for guards on spotting you. Guards within earshot hear that call immediately. If nobody answers, **RALLYING** means the priest is running for help.

**Cut off the priest.** The priest can keep pace with your walk. Sprint upright to gain 2.7 m per second in a straight chase. Get right behind the priest before swinging, since you stop moving as the knife winds up. Three ordinary hits defeat the priest at default settings. Close the gap again between swings.

In combat, the priest keeps the strongest available guard between them and your last known position. Sprint around the guard and aim your cut at the priest.

An unanswered call rules out posts within earshot for one patrol round trip, including the pauses at both ends. For a stationary guard the wait is one **Search duration**, normally 18 seconds. A later rally can revisit a post once that time passes. The priest checks each post at most once per rally. A guard arriving nearby can still answer a new call immediately.

The other end of a patrol remains worth checking until a call goes unanswered there too. Once the priest sees a guard’s body, they permanently drop both posts and clear that guard’s unanswered calls. Another guard assigned to the same spot keeps their own post. The priest takes the quickest route to a remaining post, accounting for cover, stairs and the ladder. When no posts remain, the priest returns home.

During a search, the priest walks behind the leader along their route and runs to close a gap. When the leader stops to look around, the priest settles behind them and stays put through the scan.

**Break the healing link.** A mint beam runs from the priest’s hand to one injured guard. Look for **HEALING** over the priest and a green health bar with a plus sign over the patient. The priest restores 5 HP per second within 6 m, even while moving. Draw the guard around a stone pier or beyond healing range to break the link. Even outside combat, the priest can spot a wounded ally within 10 m and move closer to help.

**Acolyte II** patrols the blue gallery overlooking the left flank. **Sentry II** walks the west gallery past the ladder. They share the combat tuning of the other acolyte and sentry. The gallery floor blocks sight and melee attacks between levels. Guards can hear nearby calls between floors and follow you up or down either staircase or the brass ladder.

### Break line of sight

Crouched movement stays silent even at a sprint. Guards can still see you. Use the four tombs, six prayer desks and two baptismal fonts to conceal your approach. Keep your head below the edge. Guards check your upper chest and the top of your head as you duck or stand. You rise slightly while sneaking, so a desk that hides you at rest may expose your head when you move. The six shrines, four reliquaries, confessionals and piers can hide you even when standing. Circle around them to flank a patrol. The center aisle stays open for duels.

By default, guards watch a 135-degree cone for 14.5 m. Slip behind a pursuing guard and they lose sight of you, even if they recognize you. A guard who spots you can alert nearby allies within 16 m. The guard also calls out to allies entering that range during an attack’s windup, strike or recovery.

**Mind your footsteps.** In the open, guards hear walking and running within 4 m and rolling or climbing within 6 m by default. Solid cover halves those ranges to 2 m and 3 m. Stepping off the ladder counts as a footstep. Other fighters don’t muffle movement, and shouts carry the same distance through walls. Crouch or stand still to stay quiet. During pursuit or a search, a guard can turn toward the sound while continuing along their route. The guard still needs a clear view to confirm your position and tell allies where you went. If your knife staggers a melee guard, they can turn toward the point you struck from as they recoil.

**CALLING** marks a guard reporting your position. **RESPONDING** marks a guard taking 0.30 seconds to turn and listen. After losing you, a guard follows their own last sighting for at least 0.45 seconds. Further reports from nearby witnesses arrive at least 1.25 seconds apart, once your reported position has changed by a meter or more. You can change direction while a listener reacts. A fresh sighting by that listener takes priority.

**Watch who leads the chase.** The first guard to spot you or answer the priest leads. If that guard loses sight of you, a guard who sees you takes over. As long as the leader keeps you in sight, another witness joining the chase leaves the lead unchanged.

Changing leaders alone gives distant guards no new information. A guard out of earshot can keep heading toward an older sighting and search there alone. This can happen even to the original leader. An isolated guard can rejoin the chase by seeing you or hearing a new call.

**Long detours are allowed.** Before the sweep starts, each guard checks whether their remaining route to the report is getting shorter. A guard who makes no progress for 24 seconds gives up that approach and heads back. The others keep going. If the stalled guard was leading, another member can take over.

Each guard needs a clear view to recognize you for the first time. The gold bar under the guard’s health shows progress. Break line of sight before it fills to reset that guard’s progress. Crouching doubles the time you have.

| Guard state | Standing | Crouched | Only the top of your head visible |
| --- | ---: | ---: | ---: |
| On patrol | 0.50 s | 1.00 s | 1.50 s |
| Searching | 0.25 s | 0.50 s | 0.75 s |

**A glimpse can change a searcher’s route.** If a searching guard sees you for at least 0.06 seconds straight and loses sight before recognizing you, that guard heads toward the last place you were visible. On a ladder, they check the landing you were moving toward. They spend up to 3 seconds approaching, look around for 0.6 seconds, then resume the search if time remains. You can slip away behind cover. The guard’s recognition bar resets, and the glimpse stays private. The party keeps its original report and deadline. The priest stays with the search leader.

**Witnesses recognize you immediately.** If a guard or the priest can see both you and your victim when you land a killing blow, they skip the recognition delay. This includes silent kills, counters and ladder strikes. The witness calls for help as usual. Hearing the call, finding the body later or seeing a guard killed by the caster’s bolt gives no one instant recognition.

A guard below can catch a glimpse of your head above the railing while you stand or move along the gallery. The same partial view is possible behind low cover. A head-only glimpse takes three times the standing detection time. Crouch or step back from the rail to hide behind stone. A guard who can see your whole upper body uses the usual detection times.

Once a guard recognizes you, that guard spots you immediately on the next clear sighting, even after returning to patrol. An ally’s call can direct a guard to your position, but each guard must recognize you personally. Restarting the encounter clears everyone’s memory.

Once everyone loses sight of you, the leader heads for the last confirmed position. The shared timer starts when the leader arrives and defaults to 18 seconds. The leader looks around, then follows your last visible direction of travel. Other guards fan out to check ground that nobody has seen yet. The priest stays with the leader without taking a sector or increasing the search radius. Try changing direction once you’re behind cover.

The search radius equals the solo distance times the square root of the number of guards who have joined the sweep. The examples below use the default roster. Larger parties keep scaling by the same rule. It measures distance in three dimensions from the report. Guards can check both floors and the stairs. Searching the courtyard leaves the gallery directly overhead unchecked until a guard can see it.

After checking their initial assignments, guards favor unchecked ground that other searchers aren’t already heading to inspect. They weigh how much new ground they could see against the time to get there and look around. They can return upstairs if the trip fits the shared timer. A spot only counts as checked once a guard actually sees it. A brief glimpse of you can still draw a guard back to a place they’ve already checked.

| Guards searching | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Default radius | 10 m | 14.1 m | 17.3 m | 20 m | 22.4 m | 24.5 m |

To start a sweep, the leader must reach the reported spot within 30 cm. Helpers join once they have a clear path and come within 2.2 m of the spot or the active leader. Until then they neither enlarge the search area nor pass along calls. Once the sweep starts, the clock keeps running while helpers travel. A guard who personally spots you can still call for help immediately upon recognition.

When a helper joins the sweep, the radius adjusts and helpers pause together for about 0.4 seconds to turn toward new routes. The leader keeps going. One helper heads opposite the leader’s search direction. Two take directions 120° to either side. A group of six splits into 60° sectors. Walls and cover affect the paths they actually take. Late arrivals share the existing coverage and remaining time. If the leader falls, another member takes over.

**Break the chain of calls.** If a searcher spots you, only guards who see you or hear a call join the chase. A guard already sweeping an area can repeat the sighting once after reacting, even if they were investigating something else. Each call reaches up to 16 m by default. The report carries the position and direction the witness saw, so changing course after you break sight can fool the next listener. A guard on patrol can respond to a call but can’t immediately pass it on.

Guards who never hear the news keep searching their original area on the same deadline. If their leader leaves to pursue you, a remaining guard takes over. After you escape the new chase, its leader heads for the new report and starts a separate sweep on arrival.

**Watch who finds the body.** A patrol guard approaches a fallen ally before calling for help. The priest calls immediately and checks guard posts if nobody answers. A responding guard leads the investigation at the spot where the priest saw the body. The call gives away the body’s location only. If the priest spots you on the way, the guards pursue you first.

During a search, each new body the party discovers or hears about adds one third of **Search duration** to the shared timer. At the default settings, 5 seconds left becomes 11. The guards keep their search area, assignments and coverage. A body reported during pursuit adds those seconds when the sweep begins. Guards share what they’ve found, so seeing the same body again adds no more time and won’t start a second search.

The leader assigns sectors across the whole group, weighing distance, facing and each helper’s previous direction. When helpers turn toward new sectors, they can trade destinations if that saves both guards a trip past each other on the stairs. Guards who still need to pass take opposite sides of the flight.

On patrol, footsteps alone can trigger a shorter solo check of up to four seconds within 3.4 m of the sound.

| Marker | Guard behavior |
| --- | --- |
| ? | Suspicious or approaching a sound or fallen guard. A gold bar shows partial detection. |
| ?? | Moving between search points or stopping to scan the area. |
| ! | Alerted to your last known position. |
| !! | Has direct contact with you. |

**Ambush a searching guard** — Break line of sight, then circle behind a guard marked **?** or **??**. Face their back and press RB or left mouse when **Silent kill** appears. Even a guard who recognized you earlier can be surprised while searching if they haven’t noticed your approach. A fast-moving guard can outrun the short step, so close the gap first or wait for them to stop and scan.

Guards marked **!**, **!!** or **Responding** are still chasing or reacting to a fresh call. A new sighting or call can interrupt your approach. If you evade a survivor and slip behind them again, you can repeat the takedown. At 100 HP or less the default hit kills, but the priest can heal a guard above that threshold.

## Save a combat example

Press **F8** just after an interesting exchange to save the last 15 seconds. On a controller, press **Menu (Start)**, select **Save last 15s** on the Session page and press **A**. The capture clock keeps running while paused, so save promptly.

**Orcen keeps the three newest captures** across checkpoints and `--live`. Each successful save removes older recordings from [Saved/Captures](Saved/Captures/). A gameplay log and its matching video count as one recording. Copy both files elsewhere to keep a favorite.

Saving writes a time-stamped `.jsonl` file in the project's [Saved/Captures](Saved/Captures/) folder. It includes gameplay actions, sampled movement and camera direction, fighter states, stamina, combat events, encounter restarts and tuning values. During a search it records the group and leader, whether a body started the search, each guard’s assignment and destination, inspection and scanning state, coverage and time left. Timestamps are in real seconds leading up to zero at the instant of capture. The session header’s `window_s` gives the capture duration limit.

To follow a chase, look for `search_leader` when leadership changes, `search_isolated` when a guard splits off to check an older report, and `report_unreachable` when a guard abandons a stalled approach. During a sweep, `search_coordinate` marks helpers turning toward new sectors and `search_reacquired` marks a fresh sighting.

For camera troubleshooting, gameplay frames include `mouse_y` and `right_stick_y` before inversion. Positive values point up. The `look` pair gives yaw and pitch in degrees.

New captures use version 3. The player has `id` 0. Enemies get consecutive IDs in spawn order, starting at 1. In the default encounter the priest is ID 7. Event actors, targets, calls and leaders use these IDs. Look up names in the session header’s `ids` array. Scripts that assign sparse IDs can also produce an `additional_ids` map keyed by ID. The `kind` field identifies the shared combat archetype. During a sweep, each guard’s `search_radius_cm` gives its effective radius.

Priest frames record `healing_target` and `priest_protector` as fighter IDs, with -1 for none. Check `seeking_guards` and the world position `priest_goal` to follow the priest’s movement. The `heal_start` and `heal_end` events identify the priest in `actor` and patient in `other`. The `amount` in `heal_end` gives total HP restored during that spell.

For `kill_witnessed`, `actor` is the witness who saw the player land the killing blow and `other` is the victim. The witness remembers the death immediately. A guard or priest who first sees the body later records `body_seen` with the same ID conventions. For a priest’s body report, `guard_call` records the priest in `source`, the listener in `recipient`, the victim in `body_id` and the observed location in `reported_pos`.

A party can already know about a death from another guard’s report. Only a new discovery for the party triggers `search_extended` during a pursuit or sweep. The event records the `party_id` and the extra seconds in `amount`. With `during_sweep` set to 1, `search_seconds_left` includes the extra time. With it set to 0, the extra time applies at the start of the sweep.

For first sightings, `detection_progress` runs from 0 to 1. `has_identified` records whether the guard recognizes you, while `personal_contact` records current contact. Each `guard_call` records its `party_id`, `body_search` flag and caller-to-recipient `distance` in cm. Check `source_in_sweep` and `source_has_contact` to distinguish search recruitment from a direct alert.

The `search_glimpse` event records the investigating guard in `actor` and the seconds of uninterrupted sight in `amount`. During the detour, that guard’s `search_destination` shows the temporary goal while `last_known` keeps the confirmed report.

To check movement around cover, compare a guard’s `steering` direction with its measured velocity `vel`. Frames with movement input include the next `route_point` in world coordinates. This can differ from the final `search_destination` while the guard rounds an obstacle. A `search_trade` event identifies two guards who exchanged assignments. Its `amount` estimates their combined travel savings in centimeters.

For ledges, check `can_climb`, `climbing`, `climb_target` and `airborne`. The `traversal_prompt` field distinguishes `climb`, `ladder_up`, `ladder_down`, `vault` and `none`. A successful ledge climb produces a `climb` event followed by `climb_complete`. The `amount` gives the height climbed in centimeters.

B presses and releases record `roll_sprint`. Check `sprinting` for actual movement and `roll_spent` or `roll_denied` for the result of a roll attempt. Left Shift records `sprint`, and Left Alt or Mouse 4 records `roll`. The `left_trigger` and `right_trigger` fields record raw trigger positions for input troubleshooting.

Player and guard frames include `on_ladder`. While it is 1, `ladder_progress` runs from 0 at the bottom to 1 at the top. Positive `ladder_input` means ascending, negative means descending and zero means holding. This includes the automatic movements to get on and off. A `ladder_blocked` value of 1 means an obstacle stopped the climber. The player's `crouched` flag shows whether they'll step off crouched.

When a player frame catches audible movement, `ladder_sound` is 1 going up, -1 going down or 0 for the step off. A patrol guard who starts a solo check records `investigate_sound`. For a guard detouring from pursuit or search, `ladder_heard` gives the landing height in `amount` and `checking_ladder_sound` stays at 1 during the check. Compare `search_destination` with `last_known` to see where they’re going and what their party knows.

During a ladder strike, `ladder_attack_direction` is 1 for up or -1 for down, and `ladder_attack_progress` runs from 0 to 1. The `ladder_attack` event identifies the target in `other`. Check `ladder_hit` or `ladder_miss` for the outcome. A `ladder_stagger` event marks a parried strike or a stun between attacks.

RB and left mouse both record `attack`. Player frames identify the available targets in `counter` and `stealth` using guard IDs, with -1 for none. A `takedown` event marks knife impact during a grab and records HP removed in `amount`. A `takedown_failed` event means the attack exposed you to the intended victim. It identifies the attacker in `actor` and the victim in `other`. A nonlethal ambush produces both events. The guard’s `wounded` flag records that they survived a takedown.

A `parry` event records a successful deflection. Player frames show seconds remaining for a second quick parry in `parry_chain_left` and time until parrying becomes available again in `parry_cooldown_left`. The `parry_cooldown` event marks the start of the cooldown. Pressing parry during that time records `parry_denied` with the remaining seconds in `amount`.

Every parry that starts records `parry_spent` with the initial cost in `amount`. If stamina is too low, `parry_exhausted` records the stamina available at the time of the press. Player frames include the effective `parry_cost`, the `parry_affordable` flag and the brief `parry_exhausted` warning.

During the extension, `parry_held` is 1 and `parry_drain` shows stamina spent per second. The `parry_hold` event records the rate in `amount`. When the extended parry ends, `parry_release` records the extra stamina spent, including when a successful deflection ends the hold.

During a short step, `approach` identifies a climb or takedown and `approach_target` gives its destination. A `knife_contact` event records the attacker's facing, the selected guard in `other` and that guard's position in `target_pos`. Check `hit` for the damage dealt.

For caster shots, `bolt_fired` records the caster in `actor` and the intended target in `other`. In `bolt_hit`, `actor` is the fighter who took damage, `other` is the caster and `hp` is the victim’s remaining health. A guard ID in `actor` means friendly fire. A bolt that hits stone produces `bolt_blocked`. A cast canceled at release because an ally blocked the shot produces `bolt_withheld`.

For spoken reports, compare `reported_pos` and `party_id` in the speaker’s `chase_call` and the listener’s `chase_update`. A `chase_relay` marks a searcher repeating a report. Its `actor` is the guard passing it on, `other` is the previous speaker, and `amount` is the original sighting’s serial number. Follow that number across relays to trace a single report. Guard frames include `calling`, `listening` and `report_source` while a call is active.

For roll timing, `roll_spent` records how much stamina a roll used and `roll_denied` records how much was required when you tried to roll with too little stamina. Player frames include the effective `roll_cost`, the `roll_affordable` flag and the brief `roll_denied` warning. Player frames and events during rolls include `roll_damage_fraction`. A value of 0 means full protection and 1 means full damage. The `amount` in `hit` and `bolt_hit` events reflects the scaled damage.

For a matching silent `.avi` clip, switch on **Video buffer** in Session before the fight. It starts off at each launch. Only footage buffered while it is on can be saved. The game samples its viewport, including the HUD, at up to 8 frames per second and up to 800 pixels on the longer side. Video history is limited to 15 seconds or 96 MiB of compressed frames, whichever fills first. Both files share a filename stem. The launcher uses the same captures folder across checkpoints. Files stay local until you choose to share them.

## Tune a fight

Press Menu (Start) or F2 to pause the encounter and open tuning. Use LB/RB or Q/E to switch pages. Move through rows with up/down and change values with left/right. A or Enter selects a button or toggles a switch. You can also click the page and value arrows. Press Menu or F2 again to resume play. B and Escape also close tuning.

- **Session** controls simulation speed, invincibility, AI, hitbox and vision overlays. It also offers a fresh encounter and a reset to default tuning.
- **Movement and roll** controls health, walking and crouching speeds, both sprint speeds, roll timing, stamina cost, climb height and duration. **Climb height** sets the maximum ledge height from 50 to 180 cm. **Climb duration** sets the time for a full climb. Lower ledges take slightly less time. Set **Roll stamina cost** from 0 to 500. The preview shows how many rolls you get from full stamina. A cost above capacity uses the full bar. Set it to zero for free rolls during testing.
- **Stamina and camera** controls stamina capacity, drain, regeneration, the threshold for sprinting again and camera setup.
- **Knife / parry** controls damage, reach, attack timing, impact camera kick and defensive windows. **Parry turn** sets how far movement input can turn you during one parry. Set it to zero to hold your facing. **Parry cooldown** sets how long you must wait after two successful parries within 0.60 seconds. **Parry cost** sets the initial stamina cost from 0 to 500, capped at your stamina capacity. **Parry drain** sets the cost of holding from 1 to 120 stamina per second once the **Parry window** ends.
- **Stealth and awareness** controls takedown reach, duration and damage, sight, hearing and alarm radius. **Takedown damage** ranges from 1 to 500 HP. Adjust **Patrol detection** and **Search detection** in 0.05 s steps. Both rows preview crouched times. Patrol takes at least 0.10 s and search takes at least 0.05 s, always at least 0.05 s quicker than patrol. Earlier presets use the old **Time to spot** value for patrol. Set **Search duration** from 0.5 to 45 seconds and **Solo search radius** from 400 to 1200 cm. The menu previews the radius if every living guard joins, excluding priests. Earlier presets load their saved radius as the solo distance.
  - **Ladder hearing** sets how far guards hear climbing, from 0 to 1600 cm in 25 cm steps. The default is 600 cm measured in three dimensions. **Hearing range** controls footsteps, including stepping off the ladder.
- **Sentry / acolyte** and **Heavy / caster** adjust health, damage, windup, recovery and pursuit speed for each guard type, plus projectile speed for the caster.
- **Priest** controls health (50 HP), top running speed (450 cm/s), healing rate (5 HP/s), healing range (600 cm) and idle aid range (1000 cm). Set healing to zero to turn off healing and the idle search for patients.

The last three rows on **Stealth and awareness** control the short step and spoken reports.

| Control | Default | Effect |
| --- | --- | --- |
| Step-in range | 75 cm | Extra distance for a climb or takedown. Set to zero to disable the step. |
| Chase call interval | 1.25 s | Minimum delay between follow-up reports for one listener. |
| Reaction pause | 0.30 s | Time to take in a report before following it. |

On **Movement and roll**, **Invulnerable from** starts full protection. **Invulnerable until** sets the moment protection starts fading. The menu shows the remaining fade time. Set the end to the roll duration to keep full protection until the roll finishes. Setting both times equal disables protection. Changes apply on the next roll. Older presets retain their saved timings, so loading an earlier 0.28 s end time starts the fade earlier.

**Debug overlays** in Session controls the visibility of hitboxes, vision cones, search markers, the coverage panel and the tuning and capture shortcuts. Press F3 during play to hide them together. Press again to restore the layers you selected. Combat prompts, saving and tuning still work while overlays are hidden. Presets remember both the master switch and your layer choices.

To follow a search, turn on **Debug overlays** and **Draw vision cones** in Session. A white arrow shows which way each guard faces. The silver outline approximates the guard’s view at crouching height, including the effect of cover. A cyan ring shows unobstructed footstep range when the guard can respond, including during pursuit and search. Magenta shows alarm calls. An orange marker shows the reported position. Orange arcs trace the search boundary where it meets the courtyard, stairs and gallery. Green lines and rings show routes and stops.

Each square represents a spot where a crouched player could hide. Squares on the gallery and in the courtyard beneath it count separately. The **Search coverage** panel lists leaders, search radii in meters and time left in seconds. If there are more searches than fit, the last row shows how many remain. It counts all squares across active searches, including those behind the camera or hidden by scenery.

| Marker | Meaning |
|---|---|
| Large amber square | Unchecked. The search party has yet to sample this spot in view. |
| Teal square | Visible now. A guard has checked this spot and at least one party member still has a clear view. |
| Hollow blue square | Seen earlier. The party has checked this spot and everyone has since lost sight of it. |

Watch for new amber squares when more guards join, and blue squares as guards turn away. With **Draw vision cones** selected, captures record each active leader’s coverage even while overlays are hidden. The `debug_overlays` tuning field records master visibility.

In the capture, `visible_now` (teal) and `seen_earlier` (blue) add up to `seen_cells`. To find out where amber squares remain, compare `unchecked_lower` (courtyard, dais and stairs) with `unchecked_gallery`. Together they add up to `unchecked`.

Changes survive encounter restarts. Attacks already in progress keep their original timings. Press X in the menu to save your settings to `Saved/OrcenTuning.ini` and Y to load them. Each launch starts at defaults. The launcher shares the preset across checkpoints.

## Develop

The first run without a checkpoint builds the project and runs all headless test suites. The default engine directory is `~/Applications/UE_5.9.0`. Set `UE_ROOT` to override it.

| Command | Result |
| --- | --- |
| `./play.sh` | Launch the latest verified checkpoint. |
| `./play.sh --checkpoint` | Build, copy runtime files, run all suites and promote the new checkpoint on success. |
| `./play.sh --live` | Launch the current compiled workspace directly. |
| `./play.sh --verbose` | Show Unreal's full console output during play. Works with `--live` too. |
| `./play.sh --snapshot` | Test and promote the existing compiled workspace without rebuilding. |
| `./play.sh --smoke` | Verify the configured roster, the tuning menu and the west gate spawn before and after restart. |
| `./play.sh --test` | Test a copy of the compiled workspace without changing the playable checkpoint. |
| `./play.sh -OrcenOverview` | Inspect the courtyard from directly above with the HUD hidden. The west gate is on the left. |

Each checkpoint has its own folder under `Saved/Play/`. The launcher reads `Saved/Play/current` at startup. You can keep playing the previous build while another compiles. Relaunch for the new version. Old copies can be removed when no session is using them.

The launcher keeps one console log per game in [Saved/Logs](Saved/Logs/) as `play-XXXXXX.log`. When a game exits, the launcher keeps the three newest completed logs across checkpoints, `--live` and `--verbose`. Logs from running games and automated test results stay untouched.

Normal launches print the log path at startup. If the game fails, the launcher prints the last 40 lines and returns the game's exit status. Use `--verbose` to stream the full log in the terminal. Normal play and headless checks skip automatic startup of Unreal Trace Server. For profiling, pass an Unreal tracing option such as `./play.sh -trace=cpu,frame`.

### Customize the encounter

Add entries to [Config/DefaultGame.ini](Config/DefaultGame.ini) under the game mode section. This example adds a third sentry with a short patrol and a second priest to the seven enemies in [the abbey lineup](Source/Orcen/OrcenGameMode.cpp).

```ini
[/Script/Orcen.OrcenGameMode]
+Roster=(Kind=1,Start=(X=-450,Y=0,Z=100),Yaw=0,PatrolOffset=(X=200,Y=0,Z=0))
+Roster=(Kind=5,Start=(X=-1070,Y=-205,Z=100),Yaw=180)
```

For a two-enemy encounter instead, use the same rows and insert `bReplaceRoster=True` immediately below the section heading. Each row uses a kind number, world coordinates in centimeters and yaw in degrees. Kind 1 is a sentry, 2 an acolyte, 3 a heavy, 4 a caster and 5 a priest. The patrol ends at `Start + PatrolOffset`. Omit the offset for a stationary post. The HUD adds a suffix to distinguish repeated kinds.

Run `./play.sh --live` to try the edited configuration using the compiled workspace. Run `./play.sh --smoke` to check the configured enemies, then `./play.sh --snapshot` to test and publish that configuration. Use `--checkpoint` if the source also needs a build. Verification runs the menu test with your roster and the scripted encounter tests with `-OrcenDemoRoster`. The published game uses your configured roster.

### Watch scripted encounters

With a custom roster, add `-OrcenDemoRoster` to the following scripted demos to restore their expected guard positions for that launch. Watch the overhead search demo at quarter speed to see the first few seconds of coverage.

```bash
./play.sh -OrcenCoordinationTest -OrcenSearchDebug -OrcenSearchSlow
```

Two patrols arrive in sequence and a helper spots the player again. This four-guard scenario uses a 6 m call radius to stagger arrivals. Omit `-OrcenSearchSlow` to play at normal speed. The slowdown only applies to this overhead coordination demo.

| Other overhead demos | What to watch |
|---|---|
| `./play.sh -OrcenCrowdTest -OrcenSearchDebug` | All six guards fan out from the aisle and search within a 24.5 m radius. |
| `./play.sh -OrcenPartyTest -OrcenSearchDebug` | A player disappears behind a screen and a patrol joins the search. |
| `./play.sh -OrcenBodyTest -OrcenSearchDebug` | Follow a priest’s body report to the first responder, then check that each new death extends the search only once. |
| `./play.sh -OrcenSearchTest` | Check coverage across floors, helper assignments and passing on the blue stairs. |
| `./play.sh -OrcenRelayTest -OrcenSearchDebug` | A body report reaches a heavy who must travel to the search before calling a patrol. |
| `./play.sh -OrcenOpeningTest -OrcenSearchDebug` | A patrol discovers the body after the opening stealth attack. |
| `./play.sh -OrcenCasterTest` | The automated test starts at the chapel rail, vaults in a crouch, takes down the caster and exits when the heavy discovers the body. |
| `./play.sh -OrcenHeavyTest -OrcenSearchDebug` | The heavy rounds both gate shrines to inspect the last sighting after a missed swing. |
| `./play.sh -OrcenCornerTest -OrcenSearchDebug` | Guards close on stationary targets around a pier, shrine, tomb and reliquary. |

| Movement and combat demos | What to watch |
|---|---|
| `./play.sh -OrcenKnifeTest` | Check overlapping opponents, counters and steering between swings. |
| `./play.sh -OrcenPriestTest` | Watch the priest reconsider unanswered patrol posts, recruit guards, follow a search and heal wounded allies. |
| `./play.sh -OrcenApproachTest` | Test the extra step at a ledge, ladder, rail and moving target, then ambush a searching guard. |
| `./play.sh -OrcenChaseTest` | Check local relays, stale reports, direct sight and an isolated guard returning to the chase. |
| `./play.sh -OrcenCombatTest` | Check takedown damage, evading a survivor, healing between attacks and silent kills at or below the damage threshold. |
| `./play.sh -OrcenTraversalTest` | Check rung and landing sounds, crouch mid-climb, hold, reverse, try a blocked exit, vault a rail and ambush the west patrol. |
| `./play.sh -OrcenGalleryTest` | Check blocked shots on the stairs and ladder, shared climbs in both directions and how guards clear a defended landing. |
| `./play.sh -OrcenLadderTest` | Fight through occupied landings and trade blows with a guard on the same ladder. |
| `./play.sh -OrcenClimbTest` | Climb both choir tiers, watch a sentry pursue up the steps and see a guard climb an occupied tomb. |
| `./play.sh -OrcenControlsTest` | Exercise the controller, keyboard and mouse bindings. |

Each scripted scenario exits automatically.

For source changes in the interactive editor, close that editor before rebuilding.

```bash
unreal-build OrcenEditor Linux Development -Project="$PWD/Orcen.uproject"
unreal-editor Orcen.uproject
```

Press Play to generate the courtyard. The game mode builds it at runtime in Unreal's Entry map. The mannequin and locomotion clips, including `MM_Fall_Loop` and `MM_Land`, come from the installed Unreal character template. The editable knife and Blender generator are in `Art/`. Use Reimport on the existing knife mesh after updating its GLB.

The headless checks exercise simulated controller input, vertical camera controls, compatibility with older presets, stamina, sprint escapes, moving targets at multiple frame rates, line of sight, navigation around cover, larger search parties, takedowns, poses, damage, restart and the tuning menu. `-OrcenCombatTest` checks that a guard who intercepts a bolt takes full damage and shields the player, even on a lethal hit. The checks use a separate test preset and save test logs and synthetic video to the test copy’s `Saved/TEST_Captures/` folder. Check physical controller feel, camera framing, mouse interaction and readability during graphical play.

Use ordinary Git at this directory only. If the folder is a fresh copy without Git metadata, initialize it with `git init` in a writable checkout. Track `Orcen.uproject`, `Config/`, `Content/`, `Source/`, `Art/`, the launcher and documentation, including Unreal binary assets. Generated caches, binaries and playtest saves are ignored.
