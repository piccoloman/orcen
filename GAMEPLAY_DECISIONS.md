# Orcen gameplay decisions

Include only explicit choices from design discussions or agreed revisions that should guide future mechanics, enemies or levels. Record the tradeoff in words. Keep hardcoded numbers out of this guide. See [controls](README.md#controls), [playtesting](Docs/Playtesting.md) and [tuning](Docs/Development.md#tune-a-fight) for the current demo.

## Original brief

Orcen is a brutalist third-person melee game. Sekiro is a reference for combat feel. The player fights for a resistance trying to root out corruption in the church.

<details>
<summary>Planned story reveal</summary>

The player is an undead monster. The resistance leader is a necromancer who needs the church eliminated to seize dominion. This is unknown to the player at first.

</details>

## Controls and aim

**Keep aim under player control.** Preserve a free camera and directional fighting without lock-on. Keep movement, looking and attacking comfortable together. When a tap rolls and a hold sprints, releasing a sprint must never trigger an unwanted roll.

**Let positioning change what an attack does.** Use the familiar attack input for a cut, a counter or a rear takedown. Let a short, interruptible step close the last gap to a takedown or climb so players can judge an opening without lining up exactly.

**Aim each cut.** A knife swing hits a single opponent. Favor the fighter the player aims at, with proximity breaking close calls. Let players redirect a cut during recovery and windup, then hold their facing through contact.

## Combat and defense

**Make commitment matter on both sides.** Let players and enemies finish attacks through ordinary nonlethal hits so trading blows carries risk. A successful parry can still stop a swing. Recovery leaves an opening to punish a miss.

**Make getting clear a deliberate choice.** Walking away should rarely be enough to escape a close swing. A well-timed sprint can carry the player out of reach if there’s room. A roll offers protection through the visible dodge, tapering as the player comes out of it.

**Share the cost of defense.** Sprinting, rolling and parrying draw on the same stamina. Let the player recover while walking or attacking. Repeating a parry and dodge sequence should cost more than the player can recover during it. Exhaustion slows grounded movement and blocks sprinting until the player recovers enough stamina.

**Require a fresh parry for each blow.** Allow a small turn toward the threat. A tap gives the full opening window. Holding spends stamina to extend it until release, exhaustion or success. A successful parry opens a counter against that attacker. After a rapid chain of successes, briefly limit parrying while leaving other responses available.

**Reward timing over running laps.** Let guards turn quickly enough to face a player circling at close range. Once a guard commits to a swing, leave room to dodge it. Getting behind a recent melee opponent should give the player a chance to strike without immediately qualifying for a silent kill.

## Stealth and cover

**Reward a genuinely unseen approach.** Standing can work if the approach goes unnoticed. Crouch-sprinting trades speed for silence. Even a searching guard can be surprised after the player escapes attention and earns another approach.

**Make a takedown a commitment.** A silent kill takes time and can be interrupted. Apply flat damage across enemies so wounds and healing determine whether the victim survives. A failed attempt can expose the player directly to the intended victim. Allies still need to witness it or hear a call.

**Trust the moving silhouette.** Size railings and low cover to conceal a moving crouch, including a crouched sprint. Carry that protection onto stair flights and keep the rail vaultable. Preserve angles where a guard below can see a standing head. A brief view over cover can raise suspicion even when there’s too little clearance for a shot.

**Let furniture block sight.** Solid panels screen the player and stop blades. A guard looking through an opening can still spot the player.

## Guard knowledge and calls

**Make recognition personal.** Give the player time to break a guard’s first clear view. Searchers recognize the player faster than patrols. Seeing the player land a killing blow makes recognition immediate, even for a silent kill. Once a guard knows the player, the next clear sighting is enough. They still have to look in the right direction.

**Keep movement clues private.** Walls muffle footsteps while shouts carry through them. A guard can turn toward a close step after recovering or check a ladder exit after hearing a reversal. Going quiet should leave the guard guessing.

**Let reports go stale.** Witnesses keep calling out sightings as the chase moves, including to guards who come within earshot. Listeners take time to react and follow the position and direction the witness saw. Favor personal sight and reject outdated reports so changing course behind cover can fool pursuers.

**Keep relays local.** An active searcher can repeat a fresh report within earshot after reacting, even while investigating something else. Prevent reports from bouncing back. Patrolling guards can respond, but need firsthand sight or an active role in a sweep before passing the news along.

## Coordinated searches

**Let a witness lead.** Keep the leader while they see the player. Otherwise let a guard with a fresh sighting take over. If the player reappears during a search, those who see or hear about it pursue the new sighting and start their next search with fresh ground to cover. Distant searchers continue on the existing deadline under a successor if needed.

**Start where the trail went cold.** Once everyone loses sight, nearby pursuers can hear the last witness’s final report. The first guard to reach that spot leads the search and starts the clock, even if the witness is still on the way. For the same report, favor the most recent movement a nearby teammate observed over a guess based on where a guard was standing. Check that direction first when possible and search farther along it. Allow long approaches while guards make progress. A stranded guard shouldn’t stop the others. If the search turns up nothing, return to patrol.

**Follow witnessed stair movement.** When a guard sees the player moving on a staircase, follow the flight through its bends toward the likely landing. Require a sighting on the stairs themselves to infer that route. A new sighting supersedes the stair clue.

**Share the work as help arrives.** Searchers recruit nearby patrols as they come within earshot. Expand the area and redistribute routes as helpers join. Preserve the time remaining and ground already checked when the team changes. Guards on a collision course can trade destinations or make room to pass.

**Favor unseen ground.** Prioritize places teammates aren’t already heading to check. Count a hiding place as checked only when someone sees it. Clearing a room leaves the floor above it unexplored. A glimpse can draw a searcher back to familiar ground without changing the party’s report.

**Treat a body as evidence of danger.** Finding a fallen guard starts an investigation at the body, leaving the killer’s whereabouts unknown. During a pursuit or search, each new body adds time to the sweep. Share discoveries so the same death counts only once and the party keeps its progress.

## Enemy roles

**Challenge exposed perches.** Let a caster aim up at a climber or across a railing when a melee guard can’t reach. A caster can anticipate movement and aim low at a crouched target. Commit to the shot early enough for a late dodge or duck to work.

**Keep friendly fire real.** If an ally clearly blocks the shot, the caster should look for another angle or hold fire. Once a bolt is in flight, a guard crossing its path or standing behind a dodging player can take the full hit.

**Send the priest for help.** On spotting the player or finding a body, the priest calls for guards. A responding guard leads the pursuit or investigation. If nobody answers, the priest seeks help at plausible duty posts, favoring those quickest to reach. This gives the player a chance to catch the messenger.

**Distinguish silence from confirmed death.** If nobody answers, set aside the posts within earshot long enough for a patrol to return. A distant end of the same patrol may still be worth checking. Once the priest sees a guard dead, stop looking for that guard anywhere on their route. Others assigned to the same place may still be there.

**Seek stable protection.** In combat, keep the strongest available protector between the priest and the known threat. During a search, trail the leader when possible. Follow the guard’s travel so a stationary scan doesn’t send the priest running in circles. Add the ground the priest actually sees to the escorted party’s coverage. Assign sectors and scale the search area by the guards available to sweep independently.

**Make healing worth interrupting.** The priest seeks out wounded allies even outside combat. Gradual healing requires a clear view and sufficient range. A priest can help a guard overhead through an opening without climbing into danger. Drawing the guard behind cover breaks the link.

## Bystander roles

**Keep the criminal’s fight personal.** The criminal ignores the player until attacked, retaliates without alerting guards or priests, and returns to their post after losing the player.

**Make violence draw attention.** Bystanders ignore ordinary movement. Let them shout an alert if they see the player attack or kill someone. If attacked, they flee. A stray caster bolt can frighten them. Attribute the violence to the fighter who dealt the blow.

**Let collaborators pass on what they saw.** Collaborators also shout at witnessed violence and flee from attacks. If nobody answers, they check guard posts and patrol endpoints to deliver the report. They can also share an observed sighting when active searchers request an update. After reporting, they go back to their own routine.

## Encounters and traversal

**Vary the size and setting of levels.** Explore progressively larger spaces, including town streets and castle grounds with several buildings. Let routes cross between buildings and extend over multiple floors. The first 48 layouts felt too small. Check scale in a larger playable space before designing another set.

**Treat the demo as an example.** Encounters can vary the number, mix and placement of guards. Let the duties and terrain of the new space shape how guards search, rally and pursue.

**Compare routes by travel time.** Account for obstacles, turns, slopes, climbing distance and the slower pace where a guard has to duck. On winding stairs, measure the remaining walk along the steps and landings. Reconsider the route as conditions change.

**Let players choose their exposure.** Allow vaults over reachable rails when the path is clear and the landing is walkable. Stair treads can serve as both takeoff and landing points. Preserve a quiet crouched landing after a vault. On a ladder, allow stopping, reversing and switching to a silent climb. A distant guard can spot a head rising above the lip. A guard at the opening can look all the way down.

**Let space decide who fits.** A free grip can make a climb possible even with an occupied exit. Let fighters contest the rungs and landings when crowded. A healthy guard leading an ascent should try to clear space for followers. A trapped or badly wounded guard may need to strike first.

**Share low routes.** Pursuers and searchers can duck into the same passages and hiding places as the player. Both sides can swing while crouched, and an unseen player can perform a takedown without standing. Overhead clearance determines when a fighter can stand or use a move that requires more room.
