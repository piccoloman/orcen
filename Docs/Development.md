# Orcen development guide

[Play Orcen](../README.md) · [Playtesting](Playtesting.md) · [Gameplay decisions](../GAMEPLAY_DECISIONS.md)

| Task | Start here |
| --- | --- |
| Run a local change or publish a verified build | [Develop](#develop) |
| Change guard placement or patrols | [Customize the encounter](#customize-the-encounter) |
| Reproduce a scenario | [Watch scripted encounters](#watch-scripted-encounters) |
| Adjust combat, movement or perception | [Tune a fight](#tune-a-fight) |
| See what guards have checked | [Inspect search coverage](#inspect-search-coverage) |
| Save gameplay and optional video | [Save a combat example](#save-a-combat-example) |
| Investigate a saved run | [Read a capture](#read-a-capture) |

## Develop

Run commands from the directory containing [Orcen.uproject](../Orcen.uproject). The [launcher](../play.sh) uses `~/Applications/UE_5.9.0` by default. Set `UE_ROOT` to the Unreal installation directory to override it. On the first launch without a checkpoint, the launcher builds the project and runs all headless suites.

### Choose a build

| Command | Result |
| --- | --- |
| `./play.sh` | Launch the latest verified checkpoint. |
| `./play.sh --hills` | Play the alternate hills encounter using the latest verified checkpoint. Combine with `--live` to use the current compiled workspace. |
| `./play.sh --checkpoint` | Build, copy runtime files, run all suites and promote the new checkpoint on success. |
| `./play.sh --live` | Launch the current compiled workspace directly. |
| `./play.sh --verbose` | Show Unreal's full console output during play. Works with `--live` too. |
| `./play.sh --snapshot` | Test and promote the existing compiled workspace without rebuilding. |
| `./play.sh --smoke` | Verify the configured roster, the tuning menu and the west gate spawn before and after restart. |
| `./play.sh --test` | Test a copy of the compiled workspace without changing the playable checkpoint. |
| `./play.sh -OrcenOverview` | Inspect the courtyard from directly above with the HUD hidden. The west gate is on the left. |

The hills encounter has its own fixed roster. Restart from the menu to reload the hills, or launch without `--hills` to return to the abbey.

Each checkpoint lives under `Saved/Play/`. The launcher reads `Saved/Play/current` at startup. You can keep playing the previous build while another compiles. Relaunch to pick up the new version. Remove old copies only when no session is using them.

### Rebuild and open the editor

After changing source, close the interactive editor before rebuilding.

```bash
unreal-build OrcenEditor Linux Development -Project="$PWD/Orcen.uproject"
unreal-editor Orcen.uproject
```

Press **Play** to generate the courtyard. The game mode builds it at runtime in Unreal's Entry map. The mannequin and locomotion clips, including `MM_Fall_Loop` and `MM_Land`, come from the installed Unreal character template. The editable knife and Blender generator are in [Art/](../Art/). After updating its GLB, use **Reimport** on the existing knife mesh.

### Find a launch log or profile a run

The launcher writes one console log per game to `Saved/Logs/play-XXXXXX.log`. On exit it keeps the three newest completed logs across checkpoints, `--live` and `--verbose`. Running sessions and automated test results keep their logs.

- On a normal launch, the terminal shows the log path. If the game fails, the launcher prints the last 40 lines and returns the game’s exit status.
- Use `--verbose` to stream the full log in the terminal.
- Normal play and headless checks skip automatic startup of Unreal Trace Server. To profile a run, pass a tracing option such as `./play.sh -trace=cpu,frame`.

### Track source and assets

Use ordinary Git at the project root. For a fresh copy without Git metadata, run `git init` in a writable checkout. Track `Orcen.uproject`, `Config/`, `Content/`, `Source/`, `Art/`, the launcher and documentation, including Unreal binary assets. Generated caches, binaries and playtest saves are ignored.

### Customize the encounter

Add entries to [Config/DefaultGame.ini](../Config/DefaultGame.ini) under the game mode section. This example adds a third sentry with a short patrol, a second priest and a witness with a new post after the bell to [the abbey lineup](../Source/Orcen/OrcenGameMode.cpp).

```ini
[/Script/Orcen.OrcenGameMode]
+Roster=(Kind=1,Start=(X=-450,Y=0,Z=100),Yaw=0,PatrolOffset=(X=200,Y=0,Z=0),SecondaryPatrolOffset=(X=600,Y=0,Z=0),bBellOnRecognition=True)
+Roster=(Kind=5,Start=(X=-1070,Y=-205,Z=100),Yaw=180,bBellOnCasualty=True)
+Roster=(Kind=7,Start=(X=-840,Y=360,Z=98),Yaw=180,SecondaryPostOffset=(X=200,Y=0,Z=0))
```

To use only these three characters, insert `bReplaceRoster=True` immediately below the section heading.

| Field | Meaning |
| --- | --- |
| `Kind` | 1 sentry, 2 acolyte, 3 heavy, 4 caster, 5 priest, 6 criminal, 7 witness, 8 collaborator, 9 suspicious collaborator. The HUD adds a suffix for repeated kinds. Kinds 6–9 are optional encounters and stay out of the victory tally. |
| `Start` | Spawn position in world coordinates, in centimeters. |
| `Yaw` | Facing in degrees. |
| `PatrolOffset` | A guard’s patrol ends at `Start + PatrolOffset`. Omit it for a stationary post. Bystanders return to their spawn posts before the alarm. |
| `SecondaryPostOffset` | At the ring, move the assigned post by this offset from the original home. Applies to guards and civilians. A post offset alone gives the character a new stationary post. |
| `SecondaryPatrolOffset` | Patrol from the assigned post to that post plus this offset. With only a patrol offset, the original post stays in place. |
| `bBellOnRecognition` | Run to the bell upon personal identification from any distance. Enables visual recognition on a civilian who would usually ignore a quiet player. Defaults to false. |
| `bBellOnCasualty` | Run from any distance on seeing a dead or injured NPC, or after surviving an injury. Defaults to false. |

With both secondary offsets zero, the game looks for a nearby walkable location on the same floor. Guards patrol to it and back. Civilians relocate there. Assignments change immediately at the ring, and normal AI priorities determine when each character moves.

The two flags work independently on any roster entry. With both flags off, guards and priests run only on personal recognition or reacquisition within the alert radius. A relayed call never counts as recognition. In the same game mode section, `bEnableBell=False` removes the abbey bell. `BellFloor=(X=2160,Y=0,Z=0)` locates the floor under its rope. `BellRecognitionMultiplier=1.5` controls the persistent increase in detection speed. Hills has no bell.

The game mode’s `HideBoxes` array places chests by floor position and rotation. The stock abbey uses one at (−1000, −500, 0) facing 180°. The latch faces local −Y. Keep the ground level on that side for the entry and exit. An `AOrcenHideBox` also exposes `EnterSeconds` and `ExitSeconds`. Captures record `box_progress`, `entry_seen` and a `box_witnessed` event for each enemy that confirms the entry.

Subscribe to `AOrcenGameMode::OnBellRung` for level-specific consequences. It broadcasts the ringer once, after the new posts are assigned and guards join the pursuit. `HasBellRung()` stays true for the rest of the encounter. Each group manages its own search. Captures include `bell_casualty`, `bell_run`, `bell_rung` and `bell_patrol` events. Fighter frames flag `bell_run`, `heard_bell` and `secondary_patrol` when active.

1. Run `./play.sh --live` to try the edited configuration using the compiled workspace.
2. Run `./play.sh --smoke` to check the configured roster.
3. Use `./play.sh --snapshot` to test and publish the configuration. Use `./play.sh --checkpoint` if source changes also need a build.

Verification runs the menu test with your roster. The published game uses your configured roster.

### Watch scripted encounters

Use `-OrcenDemoRoster` to load the original guard and priest posts without the bell or civilian witnesses for isolated scripted tests. The bystander test stages its own civilians. Use the default roster for the [witnessed takedowns](Playtesting.md#bystanders). Watch the overhead search demo at quarter speed to see the first few seconds of coverage.

```bash
./play.sh -OrcenCoordinationTest -OrcenDemoRoster -OrcenSearchDebug -OrcenSearchSlow
```

Two patrols arrive in sequence and a helper spots the player again. This four-guard scenario uses a 6 m call radius to stagger arrivals. Omit `-OrcenSearchSlow` to play at normal speed. The slowdown only applies to this overhead coordination demo.

Each scenario exits automatically.

| Search and pursuit demos | What to watch |
|---|---|
| `./play.sh -OrcenHideTest -OrcenHideShots` | Check the lid, concealment, exit clearance, controls and attacks by eyewitnesses. Saves three views in `Saved/Screenshots/OrcenHide/`. |
| `./play.sh -OrcenBellSceneTest -OrcenBellShots` | Watch the caster pull the rope, civilians relocate and guards complete their searches. The test saves pull and swing views under `Saved/Screenshots/OrcenBell/`. |
| `./play.sh -OrcenBellTest` | Check direct recognition, relayed calls, entering range after losing sight, interrupted pulls, casualty sightlines, one ring during combat, civilian relocation, local reports, split searches, reacquisition and persistent recognition. Add `-OrcenBellRinger=5` to test priest succession or `-OrcenBellRinger=9` for a suspicious collaborator. Both bell tests use the stock chapel settings. |
| `./play.sh -OrcenCrowdTest -OrcenDemoRoster -OrcenSearchDebug` | All six guards fan out from the aisle and sweep a base radius of 24.5 m with extra reach along the inferred escape route. |
| `./play.sh -OrcenCommunicationTest -OrcenDemoRoster` | Check independent sightings, periodic calls, interrupted exchanges, separated search maps, reunions, priorities, deadlines and the radius around multiple bodies. |
| `./play.sh -OrcenPartyTest -OrcenSearchDebug` | A player disappears behind a screen and a patrol joins the search. |
| `./play.sh -OrcenBodyTest -OrcenSearchDebug` | Follow a priest’s body report to the first responder, then check that each new death extends the search only once. |
| `./play.sh -OrcenSearchTest -OrcenDemoRoster` | Check coverage across floors, helper assignments and passing on the blue stairs. |
| `./play.sh -OrcenCoverTest` | Check paths around cover, gaps in a search and coverage as more helpers arrive. |
| `./play.sh -OrcenDetectionTest` | Check recognition, witness calls and reactions to nearby footsteps. |
| `./play.sh -OrcenRelayTest -OrcenSearchDebug` | Check the first body call, passing patrols, leadership succession and a fresh call after another death. |
| `./play.sh -OrcenOpeningTest -OrcenSearchDebug` | A patrol discovers the body after the opening stealth attack. |
| `./play.sh -OrcenCasterTest` | Run the same vault and takedown with the default roster. The witness reports the kill. Guards can respond to the report, and the priest can hear it and rally help. |
| `./play.sh -OrcenCasterTest -OrcenDemoRoster` | The isolated test starts at the chapel rail, vaults in a crouch, takes down the caster and exits when the heavy discovers the body. |
| `./play.sh -OrcenHeavyTest -OrcenSearchDebug` | The heavy rounds both gate shrines to inspect the last sighting after a missed swing. |
| `./play.sh -OrcenCornerTest -OrcenDemoRoster -OrcenSearchDebug` | Guards close on stationary targets around a pier, shrine, tomb and reliquary. |

| Movement and combat demos | What to watch |
|---|---|
| `./play.sh -OrcenKnifeTest` | Check overlapping opponents, counters and steering between swings. |
| `./play.sh -OrcenPriestTest -OrcenDemoRoster` | Watch the priest reconsider unanswered patrol posts, recruit guards and heal wounded allies. Check coverage from the priest’s view while they escort a search on the gallery. |
| `./play.sh -OrcenBystanderTest` | Check quiet encounters, retaliation, recognition and guard reports. Replay the Heavy passing a stationary collaborator beside the gallery rail at 30, 60 and 120 Hz. Compare a walking pursuit with repeated sprinting attacks. Check stamina during flight, pursuit and a fast priest rally. Check forward flight around a wall, stop-and-start pursuit, the stationary turn after losing contact and renewed flight when the attacker returns. |
| `./play.sh -OrcenApproachTest` | Test the extra step at a ledge, ladder, rail and moving target, then ambush a searching guard. |
| `./play.sh -OrcenChaseTest -OrcenDemoRoster` | Check local relays, stale reports, direct sight, isolated guards returning to a pursuit and close-range circling. |
| `./play.sh -OrcenCombatTest -OrcenDemoRoster` | Check takedown damage, evading a survivor, healing between attacks and silent kills at or below the damage threshold. |
| `./play.sh -OrcenSprintTest` | Compare a walk, sprint and late escape against melee attacks and a spell. |
| `./play.sh -OrcenTraversalTest -OrcenDemoRoster` | Check ladder movement, sound and the west patrol ambush in an isolated roster. Vault from the gallery onto the steps and from every staircase into the courtyard. Check overhead clearance and contact during the fall. |
| `./play.sh -OrcenGalleryTest -OrcenDemoRoster` | Check blocked shots on the stairs and ladder, shared climbs in both directions and how guards clear a defended landing. |
| `./play.sh -OrcenStairTest -OrcenDemoRoster` | Check movement and travel times on the spiral and turning stairs. Test crouch cover on every flight and recreate a pursuit with the priest in the queue and the last witness at the rear. Verify the first arrival leads the search and the group keeps moving. |
| `./play.sh -OrcenLadderTest` | Test a quiet rear takedown at a blocked exit, interruption, a heavy surviving and the final dismount. Fight through occupied landings and trade blows with a guard on the same ladder. |
| `./play.sh -OrcenClimbTest` | Climb both choir tiers, watch a sentry pursue up the steps and see a guard climb an occupied tomb. |
| `./play.sh -OrcenLowCoverTest` | Test sightlines, pursuit, melee and takedowns under cover. Check that the same guard takes the tunnel or goes around as crouch speed changes. |
| `./play.sh -OrcenHillsTest` | Check ground support, pursuit and shared search across a crest. Confirm that hidden ground counts only after a guard sees it. Look for `ORCEN_HILLS_TEST PASS` in the log. |
| `./play.sh -OrcenControlsTest` | Exercise the controller, keyboard and mouse bindings. |
| `./play.sh -OrcenCameraTest` | Check pitch limits, held input and recorded turns under low cover. |
| `./play.sh -OrcenOrbitTest -OrcenDemoRoster` | Replay the moving approach to the desk, then check a crouched ladder hold and ascent, full orbit in the open and against a wall, close-range fade and recovery to the clear view. Look for `ORCEN_ORBIT_TEST PASS` in the log. |

### Check a build without publishing it

Run `./play.sh --test` on the compiled workspace. The launcher prints the test copy’s `Saved/` directory. Each suite writes a log there and checks for its pass marker. Test captures and synthetic video go in that copy’s `Saved/TEST_Captures/`. The checks use a separate test preset.

Headless tests cover simulated controller input, vertical camera controls, older presets, stamina, sprint escapes, moving targets at multiple frame rates, line of sight, navigation around cover, larger search parties, takedowns, poses, damage, restart and the tuning menu. `-OrcenCombatTest` also verifies that a guard who intercepts a bolt takes full damage and shields the player, even on a lethal hit.

Use [graphical playtesting](Playtesting.md) to check physical controller feel, camera framing, mouse interaction and readability.

## Tune a fight

Press **Menu (Start)** or **F2** to pause and open tuning. Changes survive encounter restarts. Attacks already in progress keep their original timings.

| Action | Controller | Keyboard |
| --- | --- | --- |
| Switch pages | LB / RB | Q / E |
| Select a row | D-pad up / down | Up / down |
| Adjust a value | D-pad left / right | Left / right |
| Activate a button or toggle | A | Enter |
| Save / load a preset | X / Y | X / Y |
| Resume play | Menu or B | F2 or Escape |

You can also click the page and value arrows. Each launch starts at defaults. Save and reload settings with the menu open. The launcher shares `Saved/OrcenTuning.ini` across checkpoints.

### Choose a tuning page

| Page | Controls |
| --- | --- |
| Session | Simulation speed, invincibility, AI, hitbox and vision overlays, video buffering, saving a capture, starting a fresh encounter and restoring default tuning. |
| Movement and roll | Health, walking and crouching speeds, both sprint speeds, roll timing and cost, climb height and duration. |
| Stamina and camera | Capacity, drain, regeneration, threshold for sprinting again and camera setup. |
| Knife / parry | Damage, reach, attack timing, impact camera kick and defensive windows. |
| Stealth / awareness | Takedowns, baseline detection timing, hearing, alarms, pursuit and search. |
| Sentry / acolyte and Heavy / caster | Health, damage, windup, recovery and pursuit speed for each type, plus caster projectile speed. |
| Priest | Defaults of 50 HP, 450 cm/s top speed, 5 HP/s healing, 600 cm healing range and 1000 cm idle aid range. Set healing to zero to disable both healing and the idle search for patients. |
| Vision cones | Range, full angle and recognition rate for standard, long, peripheral and close sight. |

### Adjust climbing, rolls and parries

- **Climb height** sets the maximum ledge height from 50 to 180 cm. **Climb duration** applies to a full climb. Lower ledges take slightly less time.
- **Roll stamina cost** ranges from 0 to 500. A cost above capacity consumes the full bar. Set it to zero for free rolls during testing. The preview shows how many rolls a full bar buys.
- **Invulnerable from** starts full protection. **Invulnerable until** starts the fade. The menu shows the remaining fade time. Set the end to the roll duration for full protection through the roll. Equal start and end times disable protection. Changes apply on the next roll. Older presets keep their saved timings, so a saved 0.28 s end starts the fade earlier.
- **Parry turn** limits the total turn from movement input during a parry. Set it to zero to hold your facing. **Parry cooldown** sets the wait after two successes within 0.60 seconds.
- **Parry cost** ranges from 0 to 500 and caps at stamina capacity. **Parry drain** sets the cost of holding after the **Parry window** ends, from 1 to 120 stamina per second.

### Adjust stealth and awareness

| Control | Range or default | What to check |
| --- | --- | --- |
| Takedown damage | 1–500 HP | Adjust reach and duration on the same page. |
| Patrol detection and Search detection | 0.05 s steps | Both preview crouched times. Patrol takes at least 0.10 s and search at least 0.05 s. Search stays at least 0.05 s faster. Earlier presets use **Time to spot** for patrol. |
| Search duration | 0.5–45 s | Duration of the shared sweep. |
| Solo search radius | 400–1200 cm | The preview includes every living guard except priests. Earlier presets load their saved radius as the solo distance. |
| Ladder hearing | 0–1600 cm in 25 cm steps | Default 600 cm, measured in three dimensions. **Hearing range** controls ordinary footsteps, including stepping off the ladder. |
| Combat turn | 320–850°/s in steps of 10 | Pursuit turns toward a report or footstep. At the default 600°/s, a half turn takes 0.30 s. The moving player turns at 850°/s. Captures record `CombatTurnRate`. |
| Step-in range | 75 cm | Extra distance for a climb or takedown. Set to zero to disable the step. |
| Chase call interval | 1.25 s | Interval between calls to other groups and minimum delay between follow-up reports for one listener. |
| Reaction pause | 0.30 s | Time to take in a report or exchange plans after hearing a call. |

On **Vision cones**, the detection value multiplies recognition progress for a visible target. The fastest matching cone governs the rate, and progress carries across cones while a target remains visible. The long cone defaults to 10° across, 5° on each side of the forward direction. See the [vision defaults](Playtesting.md#detection) for each range, angle and rate. Older presets still load their saved standard range and angle.

### Inspect search coverage

**Debug overlays** in Session controls the visibility of hitboxes, vision cones, search markers, the coverage panel and the tuning and capture shortcuts. Press F3 during play to hide them together. Press again to restore the layers you selected. Combat prompts, saving and tuning still work while overlays are hidden. Presets remember both the master switch and your layer choices.

Turn on **Debug overlays** and **Draw vision cones** in Session.

| Marker | Meaning |
| --- | --- |
| White arrow | Guard facing. |
| Ivory, light blue, amber and violet outlines | Close, standard, peripheral and long sight. The edges show the unobstructed view at crouching height on the player’s walking level. |
| Cyan ring | Unobstructed hearing range for the player’s current movement. Walking uses the base range, sprinting uses 1.35× and rolling uses 1.5×. Quiet crouched steps have no ring. |
| Magenta | Alarm call. |
| Orange marker and arcs | Reported position and the search boundary, including its directional extension, on the courtyard, stairs and gallery. |
| Green lines and rings | Routes and stops. |
| Large amber square | Unchecked. No searcher has checked this spot, and it is currently out of view. |
| Light amber square | Unchecked but visible now. A long-only or peripheral-only view needs to stay clear for one observer before it counts. |
| Teal square | Visible now. A searching guard or the escorting priest has checked this spot and there is still a clear view from the party. |
| Hollow blue square | Seen earlier. The party has checked this spot and no searcher or escort still sees it. |

Each square represents a spot where a crouched player could hide. Squares on the gallery and in the courtyard beneath it count separately. The **Search coverage** panel lists leaders, radii before the directional extension and time left in seconds. If there are more searches than fit, the last row shows how many remain. It counts all squares across active searches, including those behind the camera or hidden by scenery.

Watch for new amber squares when more guards join, and blue squares as guards turn away. With **Draw vision cones** selected, captures record each active leader’s coverage even while overlays are hidden. The `debug_overlays` tuning field records master visibility.

In the capture, `visible_now` (teal) and `seen_earlier` (blue) add up to `seen_cells`. To find out where amber squares remain, compare `unchecked_lower` (courtyard, dais and stairs) with `unchecked_gallery`. Together they add up to `unchecked`, including both shades of amber.

## Save a combat example

Press **F8** just after an interesting exchange to save the last 15 seconds. On a controller, press **Menu (Start)**, select **Save last 15s** on the Session page and press **A**. The capture clock keeps running while paused, so save promptly.

Each save writes a time-stamped `.jsonl` file to the project’s `Saved/Captures/` folder. Files stay local until you choose to share them.

**For a matching silent video**, turn on **Video buffer** in Session before the fight. It starts off at each launch. The game samples the viewport, including the HUD, at up to 8 frames per second and up to 800 pixels on the longer side. History covers only the time buffering was on, up to 15 seconds or 96 MiB of compressed frames, whichever fills first. The `.avi` clip shares the gameplay log’s filename stem.

**Keep a favorite** by copying both files elsewhere. Checkpoints and `--live` share the same folder. Each successful save keeps the three newest captures and removes older ones. A gameplay log and its matching video count as one capture.

## Read a capture

Start with the `session` header and the surrounding `frame` records. Then compare the relevant inputs and events. See [OrcenRecorder.cpp](../Source/Orcen/OrcenRecorder.cpp) for the full schema.

- **Time.** The version 3 header includes the build and the maximum capture duration in `window_s`. The `t` field counts real seconds relative to saving at zero. Use `encounter` to separate restarts, then compare `game_s`, `time_scale` and `paused` for in-game timing. Movement and camera frames are sampled about every 0.1 real seconds. Use events for action timing between samples.
- **Identities.** The player has `id` 0. Other fighters get consecutive IDs in spawn order starting at 1. The default priest is 7. Look up actors, targets, callers and leaders in the header’s `ids` array. Scripts with sparse IDs may also provide `additional_ids` keyed by ID. The `kind` field identifies the roster archetype.
- **State.** Check the `fighters` array for positions, velocity, facing, health, action state and stamina. Compare the tuning records with the settings you meant to test. Some fields appear only while the corresponding action or debug layer is active.

### Check inputs and camera direction

Each `input` record names the `action`. Check `pressed` for a press (1) or release (0) and `gamepad` for controller input. Compare the press with the actual combat event to see whether an action started.

For camera troubleshooting, gameplay frames include `mouse_y` and `right_stick_y` before inversion. Positive values point up. The `look` pair gives controller yaw and pitch in degrees. `camera_pos` gives the eye position as world X, Y and Z in centimeters. The `camera` object, when present, describes the local camera solver’s intended view and final result. [Read the camera diagnostics](CameraPlan.md#read-the-capture).

B presses and releases record `roll_sprint`. Check `sprinting` for actual movement and `roll_spent` or `roll_denied` for the result of a roll attempt. Left Shift records `sprint`, and Left Alt or Mouse 4 records `roll`. The `left_trigger` and `right_trigger` fields record raw trigger positions for input troubleshooting.

### Trace an attack

| Record | How to read it |
| --- | --- |
| `attack` | RB and left mouse both record this input. Player frames give available guard IDs in `counter` and `stealth`, or -1 for none. |
| `approach`, `approach_target` | The short step is for a climb or takedown. The target gives the destination. |
| `knife_contact` | Check the attacker’s facing, selected guard in `other` and guard position in `target_pos`. Read `hit` for damage dealt and the struck guard’s `has_identified` for recognition. |
| `takedown` | Knife impact during a grab. The HP removed appears in `amount`. |
| `takedown_failed` | The attempt exposed the attacker in `actor` to the intended victim in `other`. A nonlethal ambush produces both takedown events and sets the survivor’s `wounded` flag. |

For caster shots, `bolt_fired` records the caster in `actor` and the intended target in `other`. In `bolt_hit`, `actor` is the fighter who took damage, `other` is the caster and `hp` is the victim’s remaining health. An `actor` ID above zero identifies a guard or civilian hit by the bolt. A bolt that hits stone produces `bolt_blocked`. A cast canceled at release because an ally blocked the shot produces `bolt_withheld`.

### Check defensive timing and stamina

All fighters record `sprinting`, `stamina`, `max_stamina` and `exhausted`. Compare the horizontal speed in `vel` to `WalkSpeed` for enemy movement. `exhausted` and `sprint_ready` events identify the fighter who ran out and recovered. The default priest rally matches the walking threshold, so raise the priest’s pursuit speed to test a faster rally.

For roll timing, `roll_spent` records how much stamina a roll used and `roll_denied` records how much was required when you tried to roll with too little stamina. Player frames include the effective `roll_cost`, the `roll_affordable` flag and the brief `roll_denied` warning. Player frames and events during rolls include `roll_damage_fraction`. A value of 0 means full protection and 1 means full damage. The `amount` in `hit` and `bolt_hit` events reflects the scaled damage.

A `parry` event records a successful deflection. Player frames show seconds remaining for a second quick parry in `parry_chain_left` and time until parrying becomes available again in `parry_cooldown_left`. The `parry_cooldown` event marks the start of the cooldown. Pressing parry during that time records `parry_denied` with the remaining seconds in `amount`.

Every parry that starts records `parry_spent` with the initial cost in `amount`. If stamina is too low, `parry_exhausted` records the stamina available at the time of the press. Player frames include the effective `parry_cost`, the `parry_affordable` flag and the brief `parry_exhausted` warning.

During an extended parry, `parry_held` is 1 and `parry_drain` shows stamina spent per second. The `parry_hold` event records the rate in `amount`. When the extended parry ends, `parry_release` records the extra stamina spent, including when a successful deflection ends the hold.

### Follow a climb or ladder fight

For ledges, check `can_climb`, `climbing`, `climb_target` and `airborne`. The `traversal_prompt` field distinguishes `climb`, `ladder_up`, `ladder_down`, `vault` and `none`. A successful ledge climb produces a `climb` event followed by `climb_complete`. The `amount` gives the height climbed in centimeters.

For rail vaults, compare the player’s position at `vault` and `vault_release`. The distance to the brace point affects the time before release. At release, `amount` gives the planned drop in centimeters. Follow subsequent airborne frames to see how falling collision resolves contact with guards or scenery.

Player and guard frames include `on_ladder`. While it is 1, `ladder_progress` runs from 0 at the bottom to 1 at the top. Positive `ladder_input` means ascending, negative means descending and zero means holding. This includes the automatic movements to get on and off. A `ladder_blocked` value of 1 means an obstacle stopped the climber. The player's `crouched` flag shows whether they'll step off crouched.

When a player frame catches audible movement, `ladder_sound` is 1 going up, -1 going down or 0 for the step off. A patrol guard who starts a solo check records `investigate_sound`. For a guard detouring from pursuit or search, `ladder_heard` gives the landing height in `amount` and `checking_ladder_sound` stays at 1 during the check. Compare `search_destination` with `last_known` to see where they’re going and what their party knows.

During a ladder strike, `ladder_attack_direction` is 1 for up or -1 for down, and `ladder_attack_progress` runs from 0 to 1. The `ladder_attack` event identifies the target in `other`. Check `ladder_hit` or `ladder_miss` for the outcome. A `ladder_stagger` event marks a parried strike or a stun between attacks.

An upper-grip ambush uses the same `stealth` target ID as a ground takedown. A `ladder_takedown` event starts the hold. Follow `ladder_attack_progress` through impact and recovery, and check `takedown` for damage. The climber keeps the same `ladder_progress` throughout.

### Trace a sighting or call

`detection_progress` runs from 0 to 1 for first sightings and for long-only or peripheral-only reacquisition during search. A guard who knows you can have `has_identified` set while the bar is still building and `personal_contact` is false. A turn toward a peripheral glimpse can show up in the guard’s `yaw` before a call. The standard and close cones can immediately restore contact in a clear view. Each `guard_call` records its `party_id`, `body_search` flag and caller-to-recipient `distance` in cm. Check `body_id` for a casualty report and `source_has_contact` for direct sight. A `party_call` marks a periodic exchange between active groups. A caller with `source_in_sweep` can report fresh evidence without repeating the original alarm.

The tuning record lists `SightDistance`, `SightAngle` and `SightRate` for the standard cone. The other cones use the `LongSight`, `PeripheralSight` and `CloseSight` prefixes with the same suffixes.

A fighter frame includes `threat_aware: 1` while the fighter is briefly aware of a nearby threat, such as after hearing footsteps. This is private awareness. Use contact fields and call events to trace confirmed sightings and alerts.

For spoken reports, compare `reported_pos` and `party_id` in the speaker’s `chase_call` and the listener’s `chase_update`. A `chase_relay` marks a searcher repeating a report. Its `actor` is the guard passing it on, `other` is the previous speaker, and `amount` is the original sighting’s serial number. Follow that number across relays to trace a single report. Guard frames include `calling`, `listening` and `report_source` while a call is active.

For `kill_witnessed`, `actor` is the witness who saw the player land the killing blow and `other` is the victim. The witness remembers the death immediately. A guard or priest who first sees the body later records `body_seen` with the same ID conventions. For a body report, `guard_call` records the guard or priest in `source`, the listener in `recipient`, the victim in `body_id` and the observed location in `reported_pos`.

### Follow a bystander

Civilian frames use roster kinds 6–9. The fields `retaliating`, `fleeing` and `seeking_help` track the response. For a suspicious collaborator (kind 9), compare `detection_progress` with the upper-right debug bar. It reaches 1 on identification and drops to 0 when contact ends. The `has_identified` flag stays set.

When both `fleeing` and `seeking_help` are set, escape takes priority. A collaborator can still deliver a report to a guard in range. Compare `yaw`, `vel` and `route_point` across frames to follow each leg of the escape. After four seconds without a cue, `fleeing` stays set while the civilian brakes and turns in place toward the last known threat. A new `bystander_flees` event can mark a fresh sighting of a previous attacker even without another hit.

In `bystander_shout`, `actor` is the civilian who shouted. The `other` field identifies the victim for an attack or the player for a sighting. A repeat sighting also produces a `bystander_reacquired` event just before the shout. In `bystander_retaliates` and `bystander_flees`, `other` is the attacker. Events involving a civilian include `actor_kind` and `other_kind`. Guard calls use `source_kind` and `recipient_kind`.

When a collaborator picks a guard post or patrol endpoint to check, `bystander_post` identifies them in `actor`. It records their position at the time of selection. In `bystander_ask`, `actor` is the searching guard who asks and `other` is the collaborator. If the guard accepts the update, `bystander_answer` reverses those roles. Check the associated `chase_update` for `reported_pos`.

### Diagnose a search or blocked route

Before the sweep, compare each pursuer’s `last_known` and `pursuit_heading`. A value of 1 for `heading_from_motion` means that direction came from observed movement, either seen directly or passed along in a call. When the inspector uses a teammate’s stronger observation for the same report, `search_direction` records the inspector in `actor` and the teammate in `other`.

To follow a chase, look for `search_leader` when leadership changes, `party_split` when a group loses contact, `party_call` when a guard initiates an exchange, `party_merge` when the exchange completes, and `report_unreachable` when a guard abandons a stalled approach. During a sweep, `search_coordinate` marks helpers turning toward new sectors and `search_reacquired` marks a fresh sighting.

In `party_call`, `actor` identifies the caller, `other` the listener and `amount` the reaction time in seconds. A call can go unanswered if the guards separate. In `party_split` and `party_merge`, `amount` is the resulting party ID. A live sighting travels through `chase_call` and `chase_update`.

Use `search_heading` and `search_leg` to check assignments. During the sweep, `search_radius_cm` gives the radius around the report after scaling for the number of guards. When guards infer an escape direction, the extension is 25% of that radius and scales as the party grows or shrinks. Check `inspecting`, `scanning` and `coordinating` alongside the [coverage counts](#inspect-search-coverage).

For a pursuit sweep with extra reach, `search_extension_cm` gives the distance added along the vector in `search_extension_directions`, starting at `search_extension_origin`. The origin can be a walkable landing near the report. When the extension is confined to a floor, `search_extension_gallery` is 1 for the gallery or 0 for the lower level.

The `search_glimpse` event records the investigating guard in `actor` and the seconds of uninterrupted sight in `amount`. During the detour, that guard’s `search_destination` shows the temporary goal while `last_known` keeps the confirmed report.

To check movement around cover, compare a guard’s `steering` direction with its measured velocity `vel`. Frames with movement input include the next `route_point` in world coordinates. This can differ from the final `search_destination` while the guard rounds an obstacle. A `search_trade` event identifies two guards who exchanged assignments. Its `amount` estimates their combined travel savings in centimeters.

A party can already know about a death from another guard’s report. Only a new discovery for the party triggers `search_extended` during a pursuit or sweep. The event records the `party_id` and the extra seconds in `amount`. With `during_sweep` set to 1, `search_seconds_left` includes the extra time. With it set to 0, the extra time applies at the start of the sweep.

### Follow the priest

Priest frames record `healing_target` and `priest_protector` as fighter IDs, with -1 for none. Check `seeking_guards` and the world position `priest_goal` to follow the priest’s movement. The `heal_start` and `heal_end` events identify the priest in `actor` and patient in `other`. The `amount` in `heal_end` gives total HP restored during that spell.

While the priest contributes sight to an escorted search, `escort_search_leader` gives the leader’s ID and `first_seen_by_guard` counts the party’s cells first checked by the priest. The priest uses the same cones and can turn toward a glimpse while keeping cover with their guard.

When a protector accepts a glimpse tip, `priest_glimpse_tip` records the priest in `actor`, the protector in `other` and the priest’s location in `pos`. In the protector’s frames, compare the temporary `search_destination` with `last_known`. The party keeps its shared report, deadline and coverage. Use the contact and call fields to check when a sighting becomes a confirmed report.
