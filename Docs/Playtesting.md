# Playtesting the abbey

Use the default roster and settings for these checks. Restart between routes if patrols have moved.

[Controls](../README.md#controls) · [Tune a fight](Development.md#tune-a-fight) · [Gameplay decisions](../GAMEPLAY_DECISIONS.md)

[Opening ambush](#opening-ambush) · [Combat](#combat) · [Crouch cover](#crouch-cover) · [Gallery](#gallery) · [Ladder](#ladder) · [Caster and priest](#caster-and-priest) · [Bystanders](#bystanders) · [Detection](#detection) · [Search](#search)

**Set the camera.** In **Stamina / camera**, invert mouse and controller pitch separately. Vertical sensitivity starts at 0.65×, with 15° up and 40° down. Raising the upper limit past about 22° can push the camera against the ground and bring it closer.

## Opening ambush

1. Crouch and sprint up the center aisle behind the sentry. Release sprint and attack when **Silent kill** appears.
2. Stay low. Sprint back past the starting spot and turn behind the shrine on the left of the aisle. Stop behind its center so your head stays hidden.
3. Watch the acolyte round the pier. A fast kill gives you about 4.5 seconds to hide before the patrol sees the body, roughly 8.3 seconds after the encounter starts. If you stayed hidden, the acolyte investigates the body.

### Read the attack prompt

| Prompt | What attack does |
| --- | --- |
| **Counter** | Targets the guard you just parried for 0.60 s. Takes priority over a takedown. |
| **Silent kill** | Finishes an unsuspecting target with 100 HP or less. Anyone watching can still see the kill. |
| **Ambush** | Deals the same 100 damage. The heavy starts at 140 HP and survives with 40. |
| No prompt | Swings at one fighter. Aim at their center. At similar angles the closer target wins. |

Face the guard’s back. Standing works if you arrive unnoticed. **Closing in** or **Step up** means the fighter is covering a gap of up to 75 cm. Press once. A blocked path, a hit or a guard turning around can interrupt the approach.

A surviving victim can call for help. Breaking a grab or interrupting the approach exposes you directly only to that guard, within reach and clear view. If the prompt vanishes just before you attack, you still swing. For 0.25 seconds of real time, that swing can also expose you if you’re still aiming at the guard within clear knife reach.

## Combat

Watch **orange** for windup and **blue** for recovery. Redirect the next cut with movement during recovery or windup, or release movement and turn the camera. Facing holds through contact. A normal cut deals 20 damage. A counter deals 45.

| Opponent | HP | Damage | Windup | Recovery | Try this |
| --- | ---: | ---: | ---: | ---: | --- |
| Sentry | 70 | 18 | 0.55 s | 0.70 s | Sprint across the committed lunge and turn back to strike. |
| Acolyte | 55 | 12 | 0.35 s | 0.80 s | Slip behind a stone corner after the first swing to block the follow-up. |
| Heavy | 140 | 36 | 0.90 s | 1.10 s | Wait for the final step. Close up, the heavy tracks longer before committing. |
| Caster | 60 | 25 | 1.10 s | 1.40 s | Duck late or sidestep the bolt. |

During pursuit, guards turn at 600°/s. Lining up a cut, the acolyte turns at 880°/s, the sentry at 790°/s and the heavy at 670°/s. Try walking a tight circle, then sprinting. Sprinting can clear the arc but gives no damage protection.

Nonlethal damage lets both sides finish swings, counters, ladder attacks and spells. Death stops an attack. A parry stops a melee strike. A hit during recovery can stagger you and clear a queued cut.

### Manage stamina

| Action | Cost from a full bar of 100 | Timing |
| --- | --- | --- |
| Sprint | 20/s in either stance | On controller, hold for at least 150 ms of real time. Release to stop without rolling. |
| Roll | 25 | Release before 150 ms on controller. Take full damage for 50 ms, none until 360 ms, then increasing damage until 450 ms. |
| Parry | 10 even on a miss | A tap covers 0.18 s. **Parry held** extends it for 30/s. A full bar lasts 3.18 s. |

- **Parry twice.** Face a melee strike, even the heavy’s. Bolts bypass a parry. Movement can steer the blade up to 30° in total. Release and press again after each success. Two successes within 0.60 s start the amber **PARRY** countdown. During that 0.60 s cooldown you can still counter, attack or roll.
- **Watch the bar.** An amber notch means you can’t afford a roll. A rejected press costs nothing. Walking, resting and attacking restore 25/s. Rolls, parries and the 0.30 s recovery after a miss pause regeneration. By default, exhaustion slows walking and crouch-walking by 15%. Normal speed and sprinting return at 25% stamina.
- **Check a late roll.** Teal means full protection. As the bar turns gold, the label shows incoming damage. A heavy hit at 405 ms deals 18 and can interrupt the roll.

## Crouch cover

**Hide under the desk.** From spawn, go left past the shrine to the desk under the gallery. Crouch and enter from the side facing the starting gate. The back and both sides block sight and knife strikes. Try hiding before a patrol arrives, then let a guard see you enter. A pursuer can duck through the opening and attack you inside.

**Cross the low passage.** From spawn, go right past the shrine and reliquary to the stone tunnel with amber lights. Walk up to either entrance standing to check that the roof stops you. Crouch-walk through and press crouch again midway. The fighter stays low. Try crouch-sprinting back through from the other end.

**Watch for Low clearance.** Face a pursuer and press **RB** or **left mouse** to swing while crouched. Guards can follow through the passage and strike back. Approach an unaware guard from behind and watch for **Silent kill**. The same attack button performs a takedown while you stay low. Move clear to stand, parry, roll or climb.

## Gallery

**Climb the choir platform.** From the gate, walk forward and turn right toward the red runner. Face the stone edge. **Climb** takes you out of crouch and needs standing room. A knife from the aisle can reach the 75 cm tier. The 120 cm landing is above reach, but guards can use the stairs or climb low cover.

**Walk the circuit.** Follow the right wall to the gold arrows. Take the straight red stairs toward the chapel, follow the gallery 4.2 m above the courtyard and descend the straight blue stairs. Watch for Acolyte II on the blue side and Sentry II near the west ladder.

**Try the chapel stairs.** Walk toward the chapel at the far end of the courtyard. On the right, go around the stone pillar to the gallery side and follow the green runner up the spiral. On the left, take the blue stairs toward the chapel and turn left at the brass diamond on the square landing. Use normal movement on both routes. Try leading a group around a bend, then hide at the top. Watch for guards keeping right to pass when a searcher turns back down the stairs.

**Test the rail.** Crouch-walk and crouch-sprint behind the stone rail on the gallery, either straight flight, the spiral or the turning stairs. Try standing in the same spot. A guard across the courtyard or below at a shallow angle can see your head. Watch for exposed angles at the ladder opening and the ends of the stairs.

**Vault onto or off stairs.** Face the rail and press **A** or **Space** when **Vault Rail** appears. From the gallery, try the long side or short end of a stairwell, or drop onto the lower spiral steps. From the stairs, face out over the rail toward the courtyard. You can stay crouched through the landing. If a guard or obstacle blocks the drop, move along the rail to find a clear landing.

**Drop behind the caster.** At the chapel’s red double doors, line up with the center seam and face the starting gate. Crouch, approach a straight section and use **Vault Rail**. Release movement during the drop. You can be seen in the air but land quietly, still crouched. If the caster is in position, creep straight ahead about 2 m for **Silent kill**. Watch for **WITNESS** behind the caster to shout if they see you land the killing blow.

## Ladder

Step diagonally back and left from spawn to find the brass ladder. Two amber lights mark the opening above. A full crossing takes about 3.25 s. Guards can choose any of the staircases as your position and travel times change.

1. **Pause under the lip.** Grab the ladder, climb to about 40% and release movement. Up and down stay the same as you pan. Resume or reverse. Just past halfway, your head rises into view from the gallery. Within 2.25 m of the opening, a guard facing you can look all the way down.
2. **Slip behind Sentry II.** Toggle crouch before mounting or on the rungs. **Silent climb** keeps your speed and head height unchanged. Resume as the sentry passes around 9 s. Keep moving through the exit. The final pull is automatic. Release or change direction to walk away crouched.
3. **Make noise on the return.** Reverse during an audible descent. A listener can redirect toward the other landing. Stepping off makes a footstep. Steps within 2.5 m of an exit can correct a wrong guess. Holding still or pushing against a blocked rung is silent.

**Let the collaborator see the takedown.** On a fresh run, climb quietly behind Sentry II as in step 2. Follow while crouched and attack when **Silent kill** appears just south of the upper landing. **COLLABORATOR** watches the patrol from the back edge of the gallery and may seek a guard if the shout goes unanswered.

**Entry blocked** means there’s no room for the first grip. A crowded far exit still allows entry. If **Blocked** on the ladder, reverse or fight. Aim up or down to choose a side, or attack the nearest opponent in reach. Watch both landings. Landing a hit gives you away to that guard. Between attacks, a blow briefly stuns a climber and a bolt can knock a lone climber off.

**Hold the top.** Guards follow as soon as space opens. A leader with a climber behind can pull over either side of the rail to clear the exit. Strike during the move. If all exits are blocked or the guard has 20 HP or less, expect a swing from the rungs.

## Caster and priest

**Dodge a bolt.** Watch for **CASTER / INCOMING**, even offscreen. Aim locks 0.30 s before release. Duck too early and the caster aims low. Change height on the ladder or take cover behind stone. The caster can fire upward from 14.5 m, though a visible head may leave too little clearance for a bolt.

**Draw friendly fire.** A caster can sidestep or hold fire if a guard blocks the shot. Dodge after release and the straight bolt can deal full damage to a guard behind you. Guard melee attacks spare allies.

**Cut off the priest.** Look for green armor and a gold halo. The unarmed priest calls for guards, then goes **RALLYING** if nobody answers. Sprint upright to gain 2.7 m/s. Close the gap before each cut. Three ordinary hits defeat the priest. In combat, flank the strongest guard shielding them.

**Follow a rally.** The priest tries each post once, then returns home. Unanswered posts become eligible on a later rally after a patrol round trip, or 18 s for stationary guards. A guard arriving nearby can still answer. Seeing a dead guard rules out their posts for the encounter.

**Break the mint beam.** The priest notices injuries within 10 m and heals one guard at 5 HP/s within 6 m. Look for **HEALING** and a green health bar with a plus sign. Pull the patient behind stone or out of range. The priest can heal upward through the ladder opening, but stops while climbing and can retreat from a blocked exit.

## Bystanders

**Provoke the criminal.** Look just south of the southwest confessional screen. Pass by, then land a hit and see them fight back. Break contact behind stone and watch them return to their post.

**Test a witness.** Find **WITNESS** behind the caster and north of the center aisle. Try the [caster takedown](#gallery) or let them see both you and someone you strike. On a fresh run, attack the witness and watch them flee. A stray caster bolt can also make them flee. They report attacks they attribute to you.

**Follow a collaborator’s report.** Find **COLLABORATOR** on the upper gallery just south of the west ladder. Try the [Sentry II takedown](#ladder). When a shout goes unanswered, watch them visit guard posts and patrol endpoints. During a search, a collaborator can relay a recent sighting when a nearby guard requests an update. Even a quiet pass in view can give them a sighting to share. They return to their own post after reporting.

The criminal, bystander and collaborator are optional encounters. Victory still depends on defeating the guards and priest.

## Detection

The gold bar under a guard’s health tracks recognition in a 135° cone out to 14.5 m. Break sight before it fills to reset progress. Crouch-walk or crouch-sprint behind a tomb or prayer desk. A guard on the same floor can see you if you stand or move beyond the edge. Use a pier or shrine for standing cover.

| Guard state | Standing | Crouched | Head only |
| --- | ---: | ---: | ---: |
| Patrol | 0.50 s | 1.00 s | 1.50 s |
| Search | 0.25 s | 0.50 s | 0.75 s |

Seeing both attacker and victim at the killing blow skips the delay, even for a silent kill. Finding the body later, hearing a report or witnessing friendly fire gives no instant recognition. A guard who already recognized you needs only a fresh clear view until the encounter restarts.

| Marker | Watch for |
| --- | --- |
| **?** | Suspicion or an approach to a sound or body |
| **??** | Moving between search points or scanning |
| **!** | Pursuing a reported position |
| **!!** | Direct contact |
| **CALLING** / **RESPONDING** | Speaker and listener during a 0.30 s reaction |

**Compare sounds.** Steps carry 4 m, rolls and climbing 6 m. Stone halves those distances. Stand still or crouch to move quietly. A patrol can check a sound alone for up to 4 s within 3.4 m.

**Try a rear approach after fighting.** A guard can remember an audible step or roll within 2 m across clear ground through a stagger or recovery. Allow 0.30 s for a half turn toward that spot. Slip away silently and return after the first post-melee inspection, about 1.05 s. Wait for a scan and a takedown prompt. A fresh call can interrupt your approach.

## Search

**Break contact and double back.** The first witness or guard answering the priest leads. Another witness takes over if the leader loses sight. Shouts reach 16 m through walls and between floors. Active searchers can relay a report once after reacting. Patrols can hear it but can’t immediately relay it. Distant guards keep their previous route or sweep until told.

**Watch for a redirect.** During a chase, a pursuer follows their own sighting for at least 0.45 s after losing you. Follow-up reports need at least 1.25 s between calls and a change of at least 1 m. When everyone loses sight, the chase leader can call out one final correction to nearby pursuers with older information. Change course while the listener reacts and watch where they go.

**Watch the clock.** The first guard to reach the latest report within 30 cm takes the lead and starts an 18 s sweep. Try breaking sight on the stairs with the last witness at the back of the group. Helpers join with a clear approach within 2.2 m of the spot or active leader. A stalled guard can abandon an approach after 24 s without progress.

**Follow a stair sighting.** Let a guard see you moving on the spiral or turning stairs, then break sight around a bend. The search follows the flight toward the likely landing. If you disappear before reaching the stairs, the guards work from your last sighting. Let them see you again to redirect the search.

**Watch where they look.** Break contact while moving in one direction, then double back out of view. When the guards infer a direction, the sweep extends by a quarter of its current radius along that bearing. With one guard at default range, the search boundary reaches 12.5 m forward when the extension starts at the report. Cover and available routes still affect which hiding places the guards can check.

The priest trails the search leader and can check ground visible from the escort route. Sector assignments and the radius depend on the searching guards.

| Guards searching | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Base radius | 10 m | 14.1 m | 17.3 m | 20 m | 22.4 m | 24.5 m |

The base radius scales with the square root of the participating guard count. Watch guards trade destinations or pass on the stairs. They favor unseen ground and can return upstairs if time allows. The floor beneath a gallery and the deck above count separately.

**Draw one guard away.** Show yourself to a searcher for at least 0.06 s, then hide before recognition. That guard can spend up to 3 s approaching the last visible point and 0.6 s looking around. The party keeps the same report and deadline.

**Leave another body.** A patrol approaches a body before calling. The priest calls immediately and seeks help if unanswered. A new body adds 6 s to the default sweep, including discoveries made during pursuit. The same body adds time only once.
