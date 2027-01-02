# Playtesting Orcen

Use the default roster and settings for the abbey checks. Restart between routes if patrols have moved.

[Controls](../README.md#controls) · [Tune a fight](Development.md#tune-a-fight) · [Gameplay decisions](../GAMEPLAY_DECISIONS.md)

[Opening ambush](#opening-ambush) · [Combat](#combat) · [Hiding place](#hiding-place) · [Crouch cover](#crouch-cover) · [Gallery](#gallery) · [Ladder](#ladder) · [Caster and priest](#caster-and-priest) · [Bystanders](#bystanders) · [Detection](#detection) · [Search](#search) · [Hills](#hills)

**Set the camera.** In **Stamina / camera**, invert mouse and controller pitch separately. Vertical sensitivity starts at 0.65×, with 15° up and 40° down. Raising the upper limit past about 22° can push the camera against the ground and bring it closer. Try turning beside a wall and then walking around its corner. Your aim follows your input while the camera pulls in for clearance and eases back once the view opens. If the camera gets close enough that your character fills the view, the body and knife fade until there’s more room.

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
- **Watch the bar.** An amber notch means you can’t afford a roll. A rejected press costs nothing. Walking, resting and ordinary attacks restore 25/s. Start a knife swing while sprinting, then release sprint. The bar still drains at the sprint rate through windup, strike and recovery. Rolls, parries and the 0.30 s recovery after a missed parry pause regeneration. By default, exhaustion slows walking and crouch-walking by 15%. Normal speed and sprinting return at 25% stamina.
- **Check a late roll.** Teal means full protection. As the bar turns gold, the label shows incoming damage. A heavy hit at 405 ms deals 18 and can interrupt the roll.

## Hiding place

From spawn, head toward the first sentry. On the left, look for a brass cross on a wooden chest between the stone tomb and the pillar. Approach the latch on the aisle side. Press **Y** or **E** when **Hide in box** appears.

1. Enter unseen and look around as a patrol passes. The lid takes 1.2 seconds to close. While hidden you can watch, but you can’t move or attack.
2. Try again in a guard’s view. If they recognize you during entry, **Entry spotted** warns that their attacks can still reach you. A guard following their shout can approach the chest without seeing you inside.
3. Press **Y** or **E** again to climb out. You’re exposed during the 0.85-second exit. If a guard stands at the latch, you can use either end of the open side. If all three spots are blocked, wait for space and try again.

## Crouch cover

**Hide under the desk.** From spawn, go left past the shrine to the desk under the gallery. Crouch and enter from the side facing the starting gate. Stop and look up, down and side to side. The third-person camera stays lowered as you aim. Back out and re-enter while crouched to see the camera ease back up and lower again. The back and both sides block sight and knife strikes. Try hiding before a patrol arrives, then let a guard see you enter. A pursuer can duck through the opening and attack you inside.

**Cross the low passage.** From spawn, go right past the shrine and reliquary to the stone tunnel with amber lights. Walk up to either entrance standing to check that the roof stops you. Crouch-walk through and press crouch again midway. The fighter stays low. Try crouch-sprinting back through from the other end.

**Watch for Low clearance.** Face a pursuer and press **RB** or **left mouse** to swing while crouched. Wait just inside a clear opening and watch a guard swing from outside if you’re in reach. Solid panels stop both fighters’ blades. A guard can also follow through the passage and strike back. Approach an unaware guard from behind and watch for **Silent kill**. The same attack button performs a takedown while you stay low. Move clear to stand, parry, roll or climb.

## Gallery

**Climb the choir platform.** From the gate, walk forward and turn right toward the red runner. Face the stone edge. **Climb** takes you out of crouch and needs standing room. A knife from the aisle can reach the 75 cm tier. The 120 cm landing is above reach, but guards can use the stairs or climb low cover.

**Walk the circuit.** Follow the right wall to the gold arrows. Take the straight red stairs toward the chapel, follow the gallery 4.2 m above the courtyard and descend the straight blue stairs. Watch for Acolyte II on the blue side and Sentry II near the west ladder.

**Try the chapel stairs.** Walk toward the chapel at the far end of the courtyard. On the right, go around the stone pillar to the gallery side and follow the green runner up the spiral. On the left, take the blue stairs toward the chapel and turn left at the brass diamond on the square landing. Use normal movement on both routes. Try leading a group around a bend, then hide at the top. Watch for guards keeping right to pass when a searcher turns back down the stairs.

**Test the rail.** Crouch-walk and crouch-sprint behind the stone rail on the gallery, either straight flight, the spiral or the turning stairs. Try standing in the same spot. A guard across the courtyard or below at a shallow angle can see your head. Watch for exposed angles at the ladder opening and the ends of the stairs.

**Vault onto or off stairs.** Approach a rail straight on or diagonally and press **A** or **Space** when **Vault Rail** appears. Compare a vault close to the rail with one that needs a step to brace. Set your view before starting, then look up or down during the vault to check that pitch follows your input. From the gallery, try the long side or short end of a stairwell, or drop onto the lower spiral steps. From the stairs, approach the rail outward toward the courtyard. Try vaulting with a guard below. A clear route through release lets you vault, and normal falling collision handles contact below. You can stay crouched through the landing.

**Drop behind the caster.** At the chapel’s red double doors, line up with the center seam and face the starting gate. Crouch, approach a straight section and use **Vault Rail**. Release movement during the drop. You can be seen in the air but land quietly, still crouched. If the caster is in position, creep straight ahead about 2 m for **Silent kill**. Watch for **WITNESS** behind the caster to shout if they see you land the killing blow.

## Ladder

Step diagonally back and left from spawn to find the brass ladder. Two amber lights mark the opening above. A full crossing takes about 3.25 s. Guards compare the ladder with the stairs as your position, travel times and ladder traffic change.

1. **Pause under the lip.** Grab the ladder, climb to about 40% and release movement. The camera eases out to a wider view as you get on and returns to its usual distance once you’re fully off. Pan all the way around while holding still, then look around again as you climb, mount or dismount. Horizontal look follows your input, and up and down on the ladder stay the same as you pan. The camera still moves closer around stone and respects pitch limits. While climbing upright, watch your head rise into view from the gallery. A guard facing the opening from nearby can look down. Guards below can still see you when they have a clear view, even when you’re crouched.
2. **Slip behind Sentry II.** Toggle crouch before mounting or on the rungs. **Silent climb** keeps your pace and lowers your head below the gallery lip until the final pull. A ladder strike can expose you sooner. Resume as the sentry passes around 9 s. Keep moving through the exit. The final pull is automatic. Release or change direction to walk away crouched.
3. **Make noise on the return.** Reverse during an audible descent. A listener can redirect toward the other landing. Stepping off makes a footstep. Steps within 2.5 m of an exit can correct a wrong guess. Holding still or pushing against a blocked rung is silent.

**Let the collaborator see the takedown.** On a fresh run, climb quietly behind Sentry II as in step 2. Follow while crouched and attack when **Silent kill** appears just south of the upper landing. **COLLABORATOR** watches the patrol from the back edge of the gallery and may seek a guard if the shout goes unanswered.

**Attack from the top grip.** Climb quietly to the last hold at 68%. A defender standing close enough can block the exit. If they’re facing away and unaware, release movement and press **RB** or **Left mouse** for **Silent kill**. **Ambush** means they have enough health to survive. A hit can break your hold on the target. After recovery, climb out or back down. Watch the courtyard as well as the landing. Crouching quiets the climb but still leaves you visible from below.

**Contest the rungs.** Try entering from each end when another climber is partway across. Hold a rung and keep your aim still as a guard joins or leaves. The wider framing stays steady. **Entry blocked** means there’s no room for the first grip. A crowded far exit still allows entry. If **Blocked** on the ladder, reverse or fight. Hold the left stick up or down, or hold **W** or **S**, as you attack to strike in that direction. With movement released, the attack targets the nearest opponent in reach. Landing a hit gives you away to that guard. Between attacks, a blow briefly stuns a climber and a bolt can knock a lone climber off.

**Watch guards meet.** Draw guards toward opposite ends and watch which climber yields. When allies meet on the ladder, the one who can clear it sooner should back toward their landing so the other can pass. Guards approaching a busy ladder may take the stairs if that route is quicker.

**Hold the top.** If the upper exit is blocked, toggle crouch and check that you stay on the top grip. Keep climbing once there’s room to pull out. Guards follow as soon as space opens. A leader with a climber behind can pull over either side of the rail to clear the exit. Strike during the move. If all exits are blocked or the guard has 20 HP or less, expect a swing from the rungs.

## Church bell

1. Approach the caster in the central aisle. The bell hangs in front of the red doors at the east end, below the gallery. Let the caster identify you. Watch for **TO BELL** and the yellow line to the bell with vision cones enabled.
2. Pursue the runner. The usual trigger requires firsthand recognition within the current alert radius (16 m by default). A guard or priest following the shout keeps pursuing the report, even after entering that radius. If they spot you themselves, they can also run for the rope. Stagger a runner during the 0.32 s pull to interrupt it. They can try again when they recover.
3. Let one runner finish while another guard can still see you. **BELL / HIGH ALERT** should appear immediately and stay up. That guard should keep chasing you. Guards who only heard the bell head to the rope until they spot you or hear a local report. Check that nobody rings twice.
4. Watch idle civilians walk to their new posts while guards are still pursuing you. Break sight and let guards reach their last lead. They start a sweep (18 s by default, longer with new body discoveries).
5. Let one group spot you again while another is out of earshot. The distant group can finish its search and return to its new patrol independently. A fresh observer with a clear standard view now takes about 0.33 s to recognize a standing player or 0.67 s for a crouching one. Restart to restore the quiet abbey.

To try a messenger outside the normal radius, [configure an enemy’s bell triggers](Development.md#customize-the-encounter).

## Caster and priest

**Dodge a bolt.** Watch for **CASTER / INCOMING**, even offscreen. Aim locks 0.30 s before release. Duck too early and the caster aims low. Change height on the ladder or take cover behind stone. The caster can fire upward from 14.5 m, though a visible head may leave too little clearance for a bolt.

**Draw friendly fire.** A caster can sidestep or hold fire if a guard blocks the shot. Dodge after release and the straight bolt can deal full damage to a guard behind you. Guard melee attacks spare allies.

**Cut off the priest.** Look for green armor and a gold halo. The unarmed priest calls for guards, then goes **RALLYING** if nobody answers. Sprint upright to gain 2.7 m/s. Close the gap before each cut. Three ordinary hits defeat the priest. In combat, flank the strongest guard shielding them.

**Follow a rally.** The priest tries each post once, then returns home. Unanswered posts become eligible on a later rally after a patrol round trip, or 18 s for stationary guards. A guard arriving nearby can still answer. Seeing a dead guard rules out their posts for the encounter.

**Break the mint beam.** The priest notices injuries within 10 m and heals one guard at 5 HP/s within 6 m. Look for **HEALING** and a green health bar with a plus sign. Pull the patient behind stone or out of range. The priest can heal upward through the ladder opening, but stops while climbing and can retreat from a blocked exit.

## Bystanders

**Provoke the criminal.** Look just south of the southwest confessional screen. Pass by, then land a hit and see them fight back. Break contact behind stone and watch them return to their post.

**Test a witness.** Find **WITNESS** behind the caster and north of the center aisle. Try the [caster takedown](#gallery) or let them see both you and someone you strike. On a fresh run, attack the witness and watch them flee. A stray caster bolt can also make them flee. They report attacks they attribute to you.

**Chase a runner.** Land a nonlethal hit on a witness or either collaborator with open ground behind them. Walk after them and watch the gap widen. At default speeds a fresh runner moves at 5.4 m/s, between your walk at 4.5 m/s and sprint at 7.2 m/s. Sprint to get close enough for a moving strike. Watch their facing as you alternate between walking, stopping and crouching. Brief pauses should leave them running forward. A silent kill stays unavailable during flight.

**Watch for exhaustion.** With debug overlays on, a thin blue bar under an enemy’s health shows remaining stamina. It turns amber during exhaustion. Recognition and combat cues take priority in that space. Keep pace with a runner for five seconds and watch their speed drop to about 3.83 m/s. At default settings they recover enough to run again in one second. Guards and priests use the same rules whenever they exceed your walking speed.

**Lose the runner.** Stay quiet and out of view for four seconds. The runner should slow to a stop and turn toward the last place they saw or heard you. If you’re still in sight or they hear you during that turn, they run again. Try the same thing behind cover and wait for them to leave.

**Compare a quiet pass with noisy pursuit.** Walk behind a neutral civilian and watch them carry on. After a witness flees or a collaborator sets out for help, try following close behind at a run. They can hear you and keep moving, with any new shout tied to a sighting or attack. Break contact and come back quietly if you want another chance at a rear takedown.

**Follow a collaborator’s report.** Find **COLLABORATOR** on the upper gallery just south of the west ladder. Try the [Sentry II takedown](#ladder) and listen for the shout. Stay in view briefly, then break sight and come back into view without attacking again. Listen for a fresh shout when they see you return. If no guard acknowledges the shout, watch the collaborator check guard posts and patrol endpoints again. During a search, a nearby guard can ask them to relay a recent sighting, even from a quiet pass. They return to their own post after reporting.

**Get spotted without attacking.** Take the straight red stairs on the right to the upper gallery. Look for the orange **SUSPICIOUS COLLABORATOR** watching the landing. They can see down the flight before you reach the first step. Watch the upper-right debug bar as you approach, then retreat out of view to clear it. Stay visible for the full [patrol recognition time](#detection) to trigger a shout. If nobody answers, they set off to find a guard. Once they know you, they can shout again as soon as you reappear after a break in sight.

**Try circling after the shout.** When a guard answers, crouch-walk around the suspicious collaborator on the open gallery. They should turn to keep you in view without chasing you. Watch for **SPOTTED** and check that **Silent kill** stays unavailable on that collaborator. Break sight behind cover, wait for their attention to fade, then approach quietly from behind for another chance.

The criminal, witness and both collaborators are optional encounters. Victory still depends on defeating the guards and priest.

## Detection

The gold bar under a guard’s or suspicious collaborator’s health tracks recognition. With debug overlays on, the upper right shows each observer’s name, bar and percentage even when their overhead marker is offscreen. Press **F3** to toggle overlays. Watch **SUSPECTED** change to **SPOTTED** when they recognize you.

Range includes height differences. The table gives the full angle, so the close cone reaches 90° to each side. On a ladder you can be less than 1.5 m away horizontally and still be too far below the guard for that cone. In overlapping cones, only the fastest rate applies. Progress carries across cones while you stay visible. Break sight to reset it before the guard recognizes you.

| Sight cone | Range | Full angle | Recognition rate |
| --- | ---: | ---: | ---: |
| Standard | 14.5 m | 135° | 1× |
| Long | 24 m | 10° | 0.6× |
| Peripheral | 5 m | 160° | 0.75× |
| Close | 1.5 m | 180° | 1× |

Try walking behind a guard at 5 m, then sprint past at the same distance. On open ground, the default hearing radius is 4 m for walking, 5.4 m for an upright sprint and 6 m for a roll. Solid cover halves those distances. Crouch-walking and crouch-sprinting stay quiet.

Crouch-walk or crouch-sprint behind a tomb or prayer desk. A guard can see you if you stand or move beyond the edge. Use a pier or shrine for standing cover. At the standard or close rate, these are the default recognition times.

| Guard state | Standing | Crouched | Head only |
| --- | ---: | ---: | ---: |
| Patrol | 0.50 s | 1.00 s | 1.50 s |
| Search | 0.25 s | 0.50 s | 0.75 s |

A guard who survives your knife hit recognizes you immediately, even if you struck from behind. Other guards still react to their own senses and calls. Seeing both attacker and victim at the killing blow skips the delay, even for a silent kill. Finding the body later, hearing a report or witnessing friendly fire gives no instant recognition. During a search, a guard who already knows you reacquires you immediately in clear standard or close view. A long-only or peripheral-only view still fills the bar at the usual search detection rate. Confirmed pursuit works as before.

**Test the edge of a guard’s view.** Cross an idle guard’s peripheral cone in the open and watch for them to turn toward you. Break sight behind cover before they confirm the glimpse to cut off the report.

| Marker | Watch for |
| --- | --- |
| **?** | Suspicion or an approach to a sound or body |
| **??** | Moving between search points or scanning |
| **!** | Pursuing a reported position |
| **!!** | Direct contact |
| **CALLING** / **RESPONDING** | Speaker and listener during a 0.30 s reaction |

**Compare sounds.** Steps carry 4 m, rolls and climbing 6 m. Stone halves those distances. Stand still or crouch to move quietly. A patrol can check a sound alone for up to 4 s within 3.4 m.

**Try a rear approach after fighting.** A guard can remember a close audible step or roll through a stagger or recovery. Even from behind, those sounds can spoil a takedown. Slip away and return quietly after the first post-melee inspection. Wait for a scan and a takedown prompt. A fresh call can interrupt your approach.

## Search

**Break contact and double back.** The first witness or guard answering the priest leads. Another witness takes over if the leader loses sight. Shouts reach 16 m through walls and between floors. Active searchers can relay a fresh player sighting once after reacting. Patrols can hear it but can’t immediately relay it. Distant guards keep their previous route or sweep until told.

**Watch who answers a body report.** Stay hidden through the first inspection. Guards in earshot can respond to that shout. Watch a patrol pass a searcher later. It should continue on its route unless it sees evidence or hears a new alert. Let a searcher spot you or find another fallen guard to draw in nearby help.

**Separate two groups.** Draw guards more than 16 m apart and break the chain of teammates between them. Each group keeps the ground already checked and follows its last lead. After a brief separation, watch them redistribute their sectors. Bring them back into earshot, either face to face or around a corner. Watch for the next call (every 1.25 s) and allow another 0.30 s before they compare coverage. Pull them apart during that pause to interrupt the exchange. The most recent player sighting wins and the later search deadline survives.

**Watch for a redirect.** During a chase, a pursuer follows their own sighting for at least 0.45 s after losing you. Follow-up reports need at least 1.25 s between calls and a change of at least 1 m. When everyone loses sight, the chase leader can call out one final correction to nearby pursuers with older information. Change course while the listener reacts and watch where they go.

**Watch the clock on a local alert.** The first guard to reach the latest report within 30 cm takes the lead and starts an 18 s search. Try breaking sight on the stairs with the last witness at the back of the group. Helpers join with a clear approach within 2.2 m of the spot or active leader. A stalled guard can abandon an approach after 24 s without progress.

**Follow a stair sighting.** Let a guard see you moving on the spiral or turning stairs, then break sight around a bend. The search follows the flight toward the likely landing. If you disappear before reaching the stairs, the guards work from your last sighting. Let them see you again to redirect the search.

**Watch where they look.** Break contact while moving in one direction, then double back out of view. When the guards infer a direction, the sweep extends by a quarter of its current radius along that bearing. With one guard at default range, the search boundary reaches 12.5 m forward when the extension starts at the report. Cover and available routes still affect which hiding places the guards can check.

The priest trails the search leader and checks ground visible from the escort route using the same vision cones. Briefly cross the edge of the priest’s vision, then break sight before confirmation. If the glimpse lasted long enough, the priest can tip off their protector within shout range and follow as that guard investigates. The protector’s own evidence takes priority. Other guards keep searching from the same report and deadline. A confirmed sighting can still trigger a shared call. Sector assignments and the radius depend on the searching guards.

| Guards searching | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Base radius | 10 m | 14.1 m | 17.3 m | 20 m | 22.4 m | 24.5 m |

For a single site, the base radius scales with the square root of the participating guard count. For multiple body locations, use the average number of guards per site. Four guards searching two locations get 14.1 m around each. Overlapping ground counts once. Watch guards trade destinations or pass on the stairs. They favor unseen ground and can return upstairs if time allows. The floor beneath a gallery and the deck above count separately.

**Watch the route as well as the stop.** Turn on [search coverage](Development.md#inspect-search-coverage) after guards inspect your last reported position. Watch for a turn or a short step to see nearby unchecked ground. If two routes would reveal the same ground, a guard may change course or skip a stop once someone else sees it. Clear standard and close views count right away. Long-only or peripheral-only views count after one observer has a continuous clear view for long enough to recognize a crouched player. Some hiding places can stay unchecked when time runs out.

**Watch for another sweep.** Once the party has seen every spot, those spots become unchecked and the guards’ previous destinations clear. The same leader and deadline carry over. Guards choose where to look from their current positions and can revisit earlier vantage points.

**Draw one guard away.** Show yourself to a searcher for at least 0.06 s, then hide before they confirm the sighting. If the guard already knows you, stay at long range or on the edge of their vision and outside their standard and close cones. The guard can spend up to 3 s approaching the last visible point and 0.6 s looking around. The party keeps the same report and deadline.

**Leave another body.** A patrol approaches a body before calling. The priest calls immediately and seeks help if unanswered. A new body adds 6 s to the search clock by default, including discoveries made during pursuit. The same body adds time only once.

## Hills

Run `./play.sh --hills` for the alternate terrain encounter. You start on level ground facing the nearest knoll. A sentry, an acolyte and a heavy patrol the hills. Restart to repeat the encounter from the same posts.

**Compare approaches.** Open the **Session** page with **Menu** or **F2** and enable **Debug overlays** and **Draw vision cones**. The **HEIGHT / SLOPE** readout shows the ground beneath you in metres and degrees. Walk over the rounded knoll ahead. Farther east, try the long ridge to the south and the taller shoulder to the north. Try each from different sides, then circle along the lower ground. Cross a crest standing, then crouch and use the slope to break sight.

**Lead a pursuit.** Watch a guard patrol across the slopes before drawing their attention. Run directly over a crest, then repeat along a flank. Watch where the guard follows and whether the other patrols can join.

**Watch the search.** Once you have been spotted, break sight behind a crest and change direction. With the vision overlay enabled, watch the search routes and coverage squares as guards look over the crest and around the flanks. Compare positions they can see from the high ground with those still hidden by the slope.
