# Orcen gameplay decisions

Include only explicit choices from design discussions or agreed revisions that should guide future mechanics, enemies or levels. Record the tradeoff in words. Keep hardcoded numbers out of this guide. See [controls](README.md#controls), [playtesting](Docs/Playtesting.md) and [tuning](Docs/Development.md#tune-a-fight) for the current demo.

## Campaign premise

Orcen is a brutalist third-person melee game. Sekiro is a reference for combat feel. A soldier of the lord's household guard investigates the church on orders from the lord's advisor, a wizard.

<details>
<summary>Planned story reveal</summary>

**Make loyalty the reason the deception works.** The wizard raised the soldier and their comrades from the dead. The church can release the dead from his control. The player can choose how to carry out the wizard's orders but can't refuse them until the dying church leader frees them. The priests storming the castle still see a dangerous undead soldier.

**Keep the companion's appearances brief.** Establish trust in the tutorial and at the monastery, then revisit it in the memory of the battle and the tower reunion. Leave the player responsible for the market intervention, the escape from the abbey and unfinished objectives after each death.

**Limit the deception to sight.** Let writing and reflections betray the spell while voices and memories remain trustworthy. Keep the tutorial small and save the soldier's last battle for a playable memory. After fighting a physical duplicate and seeing the same face in the mirror, the player sees their undead form for the rest of the campaign.

**Make resummoning part of the story.** Match the room, framing, sound and movement as the soldier climbs out of bed and later sees the same awakening from inside an open coffin. Regaining free will leaves the magic sustaining the soldier intact. Resummoning ends during the tower escape. Before taking his final form, the wizard warns the player that killing him will cost them their life. The campaign ends with a deliberate sacrifice.

See the [campaign outline](STORYLINE.md) for the missions, companion arc and proposed final encounter retry.

</details>

## Controls and aim

**Keep aim under player control.** Preserve a free camera and directional fighting without lock-on. Let the player look all the way around, including while climbing, holding a rung, and getting on or off a ladder. Let them control pitch through a vault, within the normal pitch limits. When a tap rolls and a hold sprints, releasing a sprint must never trigger an unwanted roll.

**Face the direction of travel.** The player and everyone else turn toward the direction they walk or run. Stop to watch a threat that lies behind the route. Keep the camera free to look around.

**Ease the camera back into clear space.** Base framing on the player’s movement, stance and surroundings. Lower the view in low cover and widen it on ladders where space permits. Pull in as soon as collision requires it, then ease back toward the intended view when space opens. Keep aim responsive through each adjustment.

**Let positioning change what an attack does.** Use the familiar attack input for a cut, a counter or a rear takedown. Let a short, interruptible step close the last gap to a takedown or climb so players can judge an opening without lining up exactly.

**Aim each cut.** A knife swing hits a single opponent. Favor the fighter the player aims at, with proximity breaking close calls. Let players redirect a cut during recovery and windup, then hold their facing through contact.

**Carry sprint momentum into the windup.** Starting a normal knife swing from a sprint carries some of the player’s existing movement, with scenery stopping the advance. Keep aim under player control and plant the player for the strike and recovery.

## Combat and defense

**Make commitment matter on both sides.** Let players and enemies finish attacks through ordinary nonlethal hits so trading blows carries risk. A successful parry can still stop a swing. Recovery leaves an opening to punish a miss.

**Make getting clear a deliberate choice.** Walking away should rarely be enough to escape a close swing. A well-timed sprint can carry the player out of reach if there’s room. A roll offers protection through the visible dodge, tapering as the player comes out of it.

**Share the cost of defense.** Sprinting, rolling and parrying draw on the same stamina. Walking and ordinary attacks restore stamina. A knife swing started from a sprint spends stamina at the sprint rate through windup, strike and recovery, even after the player releases sprint. Repeating a parry and dodge sequence should cost more than the player can recover during it. Exhaustion slows grounded movement and blocks sprinting until the player recovers enough stamina.

**Make running cost stamina for everyone.** Enemies spend stamina when moving faster than the player’s usual walk, whether fleeing, rallying or pursuing. Use actual ground speed so waiting at a blocked path lets them recover. Exhaustion slows them below a walk until they regain enough stamina to run again.

**Require a fresh parry for each blow.** Allow a small turn toward the threat. A tap gives the full opening window. Holding spends stamina to extend it until release, exhaustion or success. A successful parry opens a counter against that attacker. After a rapid chain of successes, briefly limit parrying while leaving other responses available.

**Reward timing over running laps.** Let guards turn quickly enough to face a player circling at close range. Once a guard commits to a swing, leave room to dodge it. Getting behind a recent melee opponent should give the player a chance to strike without immediately qualifying for a silent kill.

## Stealth and cover

**Reward a genuinely unseen approach.** Standing can work if the approach goes unnoticed. Crouch-sprinting trades speed for silence. A target already aware of danger can hear a nearby step from behind and deny the takedown. Break contact and return quietly to earn another chance, even against a searching guard.

**Make a takedown a commitment.** A silent kill takes time and can be interrupted. Apply flat damage across enemies so wounds and healing determine whether the victim survives. A failed attempt can expose the player directly to the intended victim. Allies still need to witness it or hear a call.

**Give hiding a window of risk.** Climbing into a chest takes time. Closing the lid conceals the player from anyone who didn’t personally confirm the entry. A guard who watched it happen can still attack with a blade or spell. A shout can bring others to the chest without giving them a view inside. Keep the camera free and require a clear place to climb out. Expose the player as they climb out. Start each attempt with fresh witness memory.

**Trust the moving silhouette.** Size railings and low cover to conceal a moving crouch, including a crouched sprint. Carry that protection onto stair flights and keep the rail vaultable. Preserve angles where a guard below can see a standing head. A brief view over cover can raise suspicion even when there’s too little clearance for a shot.

**Let furniture block sight.** Solid panels screen the player and stop blades on both sides. A guard can see through a clear opening and swing from outside if the player is within reach.

## Guard knowledge and calls

**Make recognition personal.** Give the player time to break a guard’s first clear view. Searchers recognize the player faster than patrols. A guard who survives a direct knife hit immediately identifies the player. Other guards still rely on their own senses and calls. Seeing the player land a killing blow also makes recognition immediate, even for a silent kill. During a search, a clear standard or close view immediately reacquires a known player. A long-only or peripheral-only view still needs the usual search buildup and can prompt a glimpse investigation if it ends early. Use ordinary pursuit tracking once the sighting is confirmed.

**Make recognition visible from below.** A guard or suspicious collaborator above the player can see down a flight of stairs while their overhead marker is outside the camera view. Show the same recognition progress in a fixed debug bar with the observer’s name. Count an unfinished sighting as suspicion and a confirmed view as spotted, even while a collaborator is still trying to reach a guard.

**Give nearby and distant sights different weight.** Keep long sight narrow enough that a distant guard must face almost directly toward the player. Use standard, peripheral and close cones for the wider views. Measure distance in three dimensions and check facing horizontally. Apply the fastest rate among the cones that can see the player. Keep recognition progress when the player crosses between cones in continuous view. An idle guard can turn toward a visible peripheral glimpse to get a focused look and reports it once confirmed. Cover still blocks sight, and a partial view takes longer to identify.

**Keep movement clues private.** Apply the same rules for sight and sound across roles. A blocked route alone gives a guard no reason to turn toward an unseen player. Standing sprints carry farther than walking, and rolls are louder still. Both crouched speeds are quiet. Walls muffle movement while shouts carry through them. A guard can turn toward a close step after recovering or check a ladder exit after hearing a reversal. Footsteps can warn a listener about nearby danger. Reports pass on confirmed sightings.

**Let reports go stale.** Witnesses keep calling out sightings as the chase moves, including to guards who come within earshot. Listeners take time to react and follow the position and direction the witness saw. Favor personal sight and reject outdated reports so changing course behind cover can fool pursuers.

**Keep relays local.** An active searcher can repeat a fresh player sighting within earshot after reacting, even while investigating something else. Prevent reports from bouncing back. Patrolling guards can respond, but need firsthand sight or an active role in a sweep before passing the news along.

## Church bell

**Give the player time to stop the warning.** When a guard or priest personally recognizes or reacquires the player within shout range of the bell, they make the usual local call and run for the rope before engaging. A secondhand report or crossing into range during an existing pursuit cannot start a bell run. A runner spends stamina and stays committed after losing sight. Stagger can interrupt the pull. Other runners can still reach the bell.

**Let the encounter choose its messengers.** Any enemy can have orders to run from anywhere on first recognition, on seeing a dead or injured person, or on either trigger. A survivor knows about their own wound. Seeing a casualty requires the usual focused view and a clear sightline.

**Let one ring reach everyone.** The first completed pull warns the whole map. The ringer initially leads the local response, even if they’re a priest or civilian. Guards already pursuing the player keep their own reports and leaders. Other civilians stay out of the pursuit. Guards keep their current sightings and reports. Anyone who only heard the bell heads to the rope. They learn the player’s position through sight or a local call. Guards out of earshot can end up searching different places.

**Keep the abbey on alert.** Recognition builds faster from the ring onward. Assign new posts and routes to guards and civilians at the ring. Idle civilians can move right away. Each character finishes urgent work such as fleeing, fighting or searching before taking up their new assignment. Searches keep their own leaders and deadlines. Expose the ring as an encounter event so a future level can make it a loss condition. The abbey remains playable.

## Coordinated searches

**Let a witness lead.** Keep the leader while they see the player. Otherwise let a guard with a fresh sighting take over. If the player reappears during a search, those who see or hear about it pursue the new sighting and start their next search with fresh ground to cover. Distant searchers continue on the existing deadline under a successor if needed.

**Start where the trail went cold.** Once everyone loses sight, nearby pursuers can hear the last witness’s final report. The first guard to reach that spot leads the search and starts the clock, even if the witness is still on the way. For the same report, favor the most recent movement a nearby teammate observed over a guess based on where a guard was standing. Check that direction first when possible and search farther along it. Allow long approaches while guards make progress. A stranded guard shouldn’t stop the others. If the search turns up nothing, return to patrol.

**Follow witnessed stair movement.** When a guard sees the player moving on a staircase, follow the flight through its bends toward the likely landing. Require a sighting on the stairs themselves to infer that route. A new sighting supersedes the stair clue.

**Keep coordination within earshot.** Two guards who see the same player or discover the same body independently start separate investigations unless they can communicate. A chain of teammates within shout range can keep a group connected. Pursuers follow their own reports until they see the player or receive an update. The bell tells everyone where the rope is. It gives no one a live view of distant guards.

**Let separated guards act on what they know.** When the last link breaks, each group keeps the ground already checked, its own reports, body discoveries and the remaining time. New information stays local. Give the existing assignments one chase call interval to survive a brief separation before redistributing the work.

**Give groups time to communicate.** Shout immediately on confirming or regaining sight of the player. For groups that happen to meet, each guard calls at regular intervals, even with a clear view of the other group. Wait for the listener’s reaction before sharing plans. If they part during that pause, cancel the exchange. A listener who already heard a specific player position can still follow that report independently. Connected searchers share one coverage map while pursuit updates travel through individual calls and relays.

**Reconcile reports after the exchange.** A fresh pursuit interrupts an investigation through the ordinary sighting and relay rules. When searchers meet, favor the latest confirmed player sighting over an older trail or a body. Share checked ground where the areas overlap. Keep the later existing deadline. Splitting and rejoining cannot add time or count a death twice.

**Divide the effort across body locations.** When both groups are checking deaths, keep the distinct locations. Divide the team’s coverage budget evenly among the sites. Extra guards expand each area less than they would for a single site. Count overlapping ground once and let searchers move to unchecked ground as they finish nearby work.

**Call for help once per local discovery.** A guard calls on reaching a body. A priest calls on discovery or when they find help. Responders never repeat the body call on arrival. Starting a sweep at the last player sighting, taking over leadership and exchanging search plans leave passing patrols alone. Searchers can call for help again when they discover another body or confirm a player sighting. A patrol can also investigate evidence it sees for itself.

**Share the work as help arrives.** Expand the area and redistribute routes as helpers join. Preserve the time remaining and ground already checked when the team changes. Guards on a collision course can trade destinations or make room to pass. When passing a stationary character, check that there is room alongside them. If a wall or railing closes that gap, go around the open side.

**Favor unseen ground.** After the initial inspection, estimate what guards can see along routes and at stops. Let them turn or take a short step for a useful view nearby. Reconsider a destination when teammates cover the expected view, and skip a scan that would reveal no new ground. Count a spot as checked only when someone actually sees it. Clearing a room leaves the floor above it unexplored. If the party checks every spot, clear shared coverage and previous destinations so guards can revisit earlier vantage points under the same leader and deadline. The deadline can expire with hiding places still unchecked. A glimpse can draw a searcher back to familiar ground without changing the party’s report.

**Require time for a distant or peripheral check.** A clear view through the standard or close cone checks a search spot immediately. When only a weaker cone reaches it, require one observer to keep it in clear view long enough to recognize a crouched player.

**Treat a body as evidence of danger.** Finding a fallen guard starts an investigation at the body, leaving the killer’s whereabouts unknown. During a pursuit or search, each newly discovered body adds time to the sweep. A body can add a location to a body investigation while a player sighting keeps priority. Share discoveries so the same death counts only once and the party keeps its progress.

## Enemy roles

**Challenge exposed perches.** Let a caster aim up at a climber or across a railing when a melee guard can’t reach. A caster can anticipate movement and aim low at a crouched target. Commit to the shot early enough for a late dodge or duck to work.

**Keep friendly fire real.** If an ally clearly blocks the shot, the caster should look for another angle or hold fire. Once a bolt is in flight, a guard crossing its path or standing behind a dodging player can take the full hit.

**Send the priest for help.** On spotting the player or finding a body, the priest calls for guards. A responding guard leads the pursuit or investigation. If nobody answers, the priest seeks help at plausible duty posts, favoring those quickest to reach. This gives the player a chance to catch the messenger.

**Distinguish silence from confirmed death.** If nobody answers, set aside the posts within earshot long enough for a patrol to return. A distant end of the same patrol may still be worth checking. Once the priest sees a guard dead, stop looking for that guard anywhere on their route. Others assigned to the same place may still be there.

**Seek stable protection.** In combat, keep the strongest available protector between the priest and the known threat. During a local search, trail the leader when possible. Follow the guard’s travel so a stationary scan doesn’t send the priest running in circles. The priest uses the same sight cones, can turn toward a glimpse while stationary, and reports only after confirming the sighting. Add the ground the priest actually sees to the escorted party’s coverage. Assign sectors and scale the search area by the guards available to sweep independently.

**Pass a glimpse to the protector.** When a priest loses a search glimpse worth investigating, they can tip off their current protector within shout range. The protector can check it like a personal glimpse, with their own evidence taking priority. The priest follows. Treat the tip as private and unconfirmed, preserving the party’s report, deadline and coverage. Reserve relays for confirmed reports.

**Make healing worth interrupting.** The priest seeks out wounded allies even outside combat. Gradual healing requires a clear view and sufficient range. A priest can help a guard overhead through an opening without climbing into danger. Drawing the guard behind cover breaks the link.

## Bystander roles

**Keep the criminal’s fight personal.** The criminal ignores the player until attacked, retaliates without alerting guards or priests, and returns to their post after losing the player.

**Make violence draw attention.** Neutral civilians ignore footsteps. A bystander already aware of danger can notice a nearby sound and keep fleeing or seeking help. Leave investigation to guards. Let bystanders shout when they see the player attack or kill someone and flee if attacked. A stray caster bolt can frighten them. Attribute the violence to the fighter who dealt the blow.

**Make an escape last through the pursuit.** After a player attack, witnesses and both kinds of collaborator keep moving away while they see the attacker or hear nearby movement. Pick another route before reaching the end of each run and turn along walls when necessary. Keep running long enough after the last cue that a brief stop or crouch cannot bait a turn. Once clear, stop and turn toward the last known threat. Fresh evidence of pursuit sends them running again. A runner stays alert to a rear grab through the turn. On open ground, let fresh runners outpace a walk while leaving enough speed advantage for a sprinting player to catch up between swings.

**Let collaborators pass on what they saw.** Collaborators shout at witnessed violence and flee from attacks. After seeing the player attack or kill, they shout again when they regain sight of the player. Continuous sight keeps their report current. If no guard acknowledges either shout, they use the same routine to check guard posts and patrol endpoints. They can also share a recent sighting when active searchers request an update. After reporting, they go back to their own routine.

**Let a suspicious collaborator identify the player before any violence.** Use a patrolling guard’s sight cones and recognition timing from the start. Give the player a chance to break sight, with more time when crouched or partly hidden. Once they recognize the player, they shout, seek help if needed and report later sightings just like a collaborator who saw an attack. Leave pursuit and combat to the guards. Both kinds of collaborator remain optional encounters.

**Keep watching at the post.** A stationary suspicious collaborator turns toward a visible player even after a guard answers their report. When running for help or returning home, they face the route. Crouching keeps footsteps quiet, but circling in plain view still exposes the player. Once sight breaks, let the usual threat memory expire so a quiet rear approach can work again.

## Encounters and traversal

**Vary the size and setting of levels.** Explore progressively larger spaces, including town streets and castle grounds with several buildings. Let routes cross between buildings and extend over multiple floors. The first 48 layouts felt too small. Check scale in a larger playable space before designing another set.

**Treat the demo as an example.** Encounters can vary the number, mix and placement of guards. Let the duties and terrain of the new space shape how guards search, rally and pursue.

**Let terrain shape movement and sight.** Use the same ground surface for movement, route planning and search coverage. Let crests conceal the player where the terrain blocks the view.

**Compare routes by travel time.** Account for obstacles, turns, slopes, climbing distance, ladder congestion and the slower pace where a guard has to duck. On winding stairs, measure the remaining walk along the steps and landings. Reconsider the route as conditions change.

**Let players choose their exposure.** Allow diagonal approaches toward a rail and check for obstructions through takeoff, crossing and release. Let the time to brace reflect the distance actually traveled. Let normal falling physics resolve contact with guards and scenery below. Stair treads can serve as both takeoff and landing points. Preserve a quiet crouched landing after a vault. On a ladder, allow stopping, reversing and switching to a silent climb. Crouch keeps the climber’s head below the gallery lip until the top dismount or a ladder strike can expose it. A guard at the opening can look down the ladder, and a guard below can still spot the climber when they have a clear view.

**Allow a rear takedown from the top grip.** Use the normal attack input, awareness checks, damage and timing. Keep one hand braced on the ladder through the attack. Leave the player on the rungs to decide whether to climb out or retreat. A defender who sees the approach can still fight at the opening.

**Let space decide who fits.** Let climbers enter from either end when the first grip is free, even if the far landing is occupied. At a blocked upper exit, changing stance keeps the climber on the top grip until they can pull out. Climbers physically block each other where they meet. When allies meet head-on, let the one who can clear the ladder sooner yield toward their landing. Hostiles can fight on the shared rungs. A healthy guard leading an ascent should try to clear space for followers. A trapped or badly wounded guard may need to strike first.

**Share low routes.** Pursuers and searchers can duck into the same passages and hiding places as the player. Both sides can swing while crouched, and an unseen player can perform a takedown without standing. Overhead clearance determines when a fighter can stand or use a move that requires more room.
