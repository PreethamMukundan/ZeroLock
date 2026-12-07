# Animation: Deadlock hero anim system

One template anim blueprint, `/Game/ZERO/Animation/Deadlock/ABP_DeadlockHero`, drives every imported Deadlock hero.
Its AnimGraph is a single **Deadlock Hero** node → Output Pose. All logic is C++.

```
AZeroMoverPawn ──DeadlockAnimSet──► DA_<Hero>_AnimSet (UZL_DeadlockAnimSet: clips + tuning)
   └ Mesh, Anim Class = ABP_DeadlockHero (parent UZL_DeadlockAnimInstance)
        NativeUpdateAnimation reads UZeroMoverComponent → FZLDeadlockAnimState
        AnimGraph: FAnimNode_ZLDeadlockHero → layers → aim offset → montage slots → strip root motion
```

## Files

| File | Role |
|---|---|
| `Source/ZeroLock/Public/Animation/ZL_DeadlockAnimSet.h/.cpp` | Per-hero data asset. Clip slots, `FZLDirectionalAnims` (8-way, N=0 clockwise, `GetWithFallback` searches ±4), `FZLAimAnims` (Center/Up/Down), tuning. **Bones** (2026-12-07): `UpperBodyRootBone`, `AimRootBone`, `RootMotionBone`, `PelvisBone`, empty = the Deadlock names (`spine_1`, `spine_0`, `root_motion`, `pelvis`); for heroes retargeted onto a non-Deadlock skeleton. The node rebuilds its bone cache when the set changes (`RebuildBoneCache`); a missing aim/upper-body bone means weight 1 on every bone, so a wrong name bends the legs with the aim. |
| `Source/ZeroLock/Public/Animation/ZL_DeadlockAnimInstance.h/.cpp` | ABP parent class. Game thread. Mover → `State`. Never touches bones. |
| `Source/ZeroLock/Public/Animation/AnimNode_ZLDeadlockHero.h/.cpp` | Runtime node (~680 lines). Whole pose. |
| `Source/ZeroLockUncooked/.../AnimGraphNode_ZLDeadlockHero.h/.cpp` | Graph node ("Deadlock Hero", category ZeroLock) in the **UncookedOnly** module `ZeroLockUncooked` (AnimGraph, AnimGraphRuntime, BlueprintGraph). It must not live in an Editor module: uncooked `UnrealEditor.exe -game` runs don't load Editor modules but do recompile anim blueprints on load (KismetCompiler), so the ABP compiled without its only node and every hero had no animation. CoreRedirect from `/Script/ZeroEditorModule.AnimGraphNode_ZLDeadlockHero` in `DefaultEngine.ini`. |
| `UZeroMoverComponent::DashCount / LastDashDirection` | Bumped in `HandleDashInputs` (skipped while resimulating) so the anim can see dashes, which are layered moves, not a mode. |
| `AZeroMoverPawn::DeadlockAnimSet` | Per-pawn anim set (Class Defaults). |

## Anim instance (`UZL_DeadlockAnimInstance`)
- `ResolveAnimSet()`: instance `AnimSet` override, else pawn `DeadlockAnimSet`. On change it measures:
  - run / crouch authored speed from `root_motion` bone travel of the N clip (`MeasureCycleSpeed`), falling back to `ReferenceRunSpeed` 600 / `ReferenceCrouchSpeed` 300 when the clip is in place;
  - `SlideFromAirStartTime`: the asset value, or (when -1) the lowest pelvis point in the first 60% of `SlideStart` (`MeasureSlideLandTime`).
- `NativeUpdateAnimation`: velocity (and dash direction) in the space of the **drawn** facing: mesh rotation × inverse of Mover's base visual rotation, because smoothing turns the mesh between sim steps while the actor only turns on them (Movement.md "Facing and smoothing"), ground/vertical speed, aim pitch (`GetBaseAimRotation`), mode flags by name (`Sliding`, `Dashing`, `Ziplining`, `WallJumping`, `AirJumping`).
- `bStunned`: the pawn's ASC has `ZeroLock.Stun` (`TAG_STUN`; replicated tag, so simulated proxies see it). The node then plays `StunStart` (optional, once) into `StunLoop` full body, no aim offset, no dash layer. A set without either clip shows no stun pose. The importer fills `stun_loop` from `standing_stunned` / `crouching_stunned` / `knockdown_medium_loop`; `StunStart` is set by hand.
- `bHeavyMelee`: Mover mode `MeleeModeName` ("Melee", the heavy melee lunge, `MaxDuration` 0.5 s / `LungeSpeed` 750 on the hero BPs) → `HeavyMeleeStart` (`melee_start`, 0.47 s) squeezed into `HeavyMeleeStartTime` 0.15 s (sped up, never slowed), then `HeavyMeleeLoop` (`melee_dash`) until the lunge ends, blended in over `JumpBlendTime`. Leaving the Melee mode bumps `HeavyMeleeEndCount` → `HeavyMeleeHit` (`melee_hit`, 0.67 s) one-shot. It plays at the end of **every** lunge, hit or whiff, because the strike sweep (`AZeroLockCharacter::MeleeStrike`) runs either way. `bHeavyMeleeInAir` (set on entering the mode, from the previous frame's ground state) picks `HeavyMeleeAir{Start,Loop,Hit}` (`melee_in_air_*`), each falling back to the ground clip. The hero BPs' `HeavyMeleeMontage` (`AM_<Hero>_Melee_Hit`) is only used by the unused `UZeroBase_HeavyMelee`. `LightMeleeMontage` (`AM_<Hero>_Melee_Quick1`) is used by `UZeroBase_LightMelee`. Importer: `ANIM_SET_SLOTS` + `ANIM_SET_MONTAGES`; a full import now builds montages before the anim set. Fill existing sets with `py ".../ue_import.py" Lash Pocket Apollo --anim-set-only` (resets hand edits to those sets).
- One-frame events are **counters** (`JumpCount`, `LandCount`, `DashCount`) so the worker thread can't miss them:
  - Dash: Mover `DashCount` changed (local/server), or fallback speed burst > `DashSpeed × 0.75` with 0.35 s debounce (simulated proxies).
  - Jump: took off going up (>100), air kick (+250 in one frame), or entered AirJumping/WallJumping. Not within 0.3 s of a mantle or wall bounce (their kick isn't a jump).
  - Mantle / wall bounce: `FZeroMoverSimState::MantleCount` (+ `MantleHeight`) / `WallJumpCount` changed (Movement.md). These are layered moves, not modes, so there's no mode to watch. The counters live in the sync state, so they roll back with resimulation and reach simulated proxies.
  - Land: touched ground after >0.2 s airborne; `LastLandingSpeed` = max fall speed.

## Node (`FAnimNode_ZLDeadlockHero`)
**Layer stack** (max 4). A state change pushes a layer that fades in over its blend time; older layers share the remaining weight proportionally and are removed under 0.001. `PushLayer(State, BlendTime, Clip, StartTime)`.

**Update** order: counters → `TimeSinceAirborne` → dash (`ChooseDashClip` by dominant axis; held for `DashHoldTime` 0.45 s or while bursting, jump cancels) → `ChooseState()` priority Stunned > HeavyMelee > Zipline > Slide > WallJump > Air > Crouch/Ground → per-state push rules:
- One-shot events (before `ChooseState`): mantle → **Mantle** layer with `ChooseMantleClip()` (the `Mantles` entry whose `LedgeHeight` is nearest the mantle's ledge height; importer: `mantle_32/64/96/128` at 60/110/160/210 cm) played at `MantlePlayRate` 1.5. Wall bounce → **WallJump** layer (`WallJump`, else `AirJumpStart`, else `JumpStart`; only Lash and Viscous have `wall_jump`), which runs into the in-air loops and stays until landing or the next jump. Lunge end → **HeavyMeleeHit**. Mantle and HeavyMeleeHit hold until the clip ends. Jump, dash, stun, lunge, slide or zipline end them at once. Moving on the ground ends them once `MantleMoveExitFraction` 0.6 of the clip has played (mantle) or after `HeavyMeleeHitMoveExitTime` 0.3 s (hit).
- Air: new jump restarts with `JumpStart`/`AirJumpStart` (0.08 s); ledge walk-off has no clip (0.2 s).
- Ground/Crouch: Land layer (0.06 s, `HardLand` above `HardLandSpeed` 1400) only when landing nearly stopped; Land exits after min(clip, `LandHoldTime` 0.35) or 0.1 s if moving.
- Slide: within 0.25 s of being airborne → start `SlideStart` at `SlideFromAirStartTime` with 0.08 s blend (skips the clip's hop). From a run → from 0 with 0.2 s.
- Then: layer clocks, weights, `UpdateLocomotion` (MoveDir angle eased at 12/s, shortest way round; easing the vector and renormalizing got stuck on 180° reversals; MoveAlpha toward speed/150; shared stride `Phase` with play rate clamp 0.65–1.6), aim weight/pitch, slot weight bookkeeping (UpperBody, DefaultSlot).

**Evaluate**: each layer → blend; `ApplyAimOffset` (Up/Down minus Center as additive, × |pitch/80°| × AimWeight, from `spine_0` up) → `ApplySlots` (UpperBody per-bone from `spine_1`, then DefaultSlot full body) → `StripRootMotion` → `SnapWeaponToHand` → `StripRootMotion` (subtract `root_motion` offset from it and its siblings `pelvis`/IK targets). Clips are sampled with `GetAnimationPose` directly; no sequence players.

## Hooking up a hero
**The importer does steps 1-3 and the hero select entry** (`setup_hero` in `ue_import.py`, on a full import or `--hero-only`; config `hero_setup` in `config.json`). It never overwrites an existing BP or data asset:
- `BP_Deadlock_<Hero>` = duplicate of `template_bp` (`BP_Deadlock_Lash`: Mover setup, Cubed/GooBall mode classes, `TurningRate` -1, weapon and **Lash's abilities**, kept on purpose so the hero is playable at once), compiled, then on the CDO: mesh `SK_<Hero>`, anim class `ABP_DeadlockHero`, `DeadlockAnimSet`, `LightMeleeMontage` = `AM_<Hero>_Melee_Quick1`, `HeavyMeleeMontage` = `AM_<Hero>_Melee_Hit`, the Deadlock camera (`apply_camera`, Movement.md "Camera") and `DefaultGameplayEffect` = `GE_<Hero>_DefaultStats`.
- Weapon montages (`WEAPON_MONTAGES` in `ue_import.py`): `build_montages` also makes `Montages/Reload/AM_<Hero>_Reload` (first of `reload_idle`, `reload_stand_idle`, `reload_quick_idle`, `reload_run`, `primary_stand_reload`) and `Montages/Shoot/AM_<Hero>_Shoot` (`shoot_idle`, `shoot_run`, `primary_stand_shoot`), moves them to the `UpperBody` slot (`unreal.ZL_EditorAssetLibrary.set_montage_slot`, `ZeroEditorModule`; Python can't reach `SlotAnimTracks`) and sets them as the anim set's `ReloadMontage` / `ShootMontage` (also on an existing anim set, so `--montages-only` is enough).
- Muzzle: the export reads the primary muzzle attachment (`CitadelMuzzleSettings_t.m_vecPrimaryMuzzles`, else `muzzle_flash`, else `muzzle_fx`) and its bone from the full model dump (`S2V -a`, ~3 s; attachments are in the MDAT blocks, not DATA) into `stats.muzzle`; `apply_weapon_stats` sets `WeaponStats.MuzzleSocket` to that bone if the skeleton has it.
- `GE_<Hero>_DefaultStats` (in the hero folder) = duplicate of `template_stats_ge` (`Deadlock/_Shared/GE_Deadlock_DefaultStats`: Instant, one Override per attribute, plus Soul Override 0 + AddBase 1200) with the hero's Deadlock values (GAS.md "Deadlock stats").
- Game data: `deadlock_import.py` writes `camera` (model keyvalues `CitadelCameraSettings_t`, read with `S2V -b DATA`, <1 s) and `stats` (`starting` = `m_mapStartingStats` over `hero_base`'s from `heroes.vdata`; `weapon` = the `ESlot_Weapon_Primary` ability's numbers from `abilities.vdata`, falling back to `hero_weapon_base`) into the manifest. `deadlock_import.bat <hero> --data-only` refreshes just those, then `ue_import.py <Hero> --camera-only --stats-only` applies them to an existing BP (`--stats-only` rewrites the GE's values, like `--anim-set-only`).
- `DA_<Hero>_Hero` (`UZL_Character_Data_Asset`) = duplicate of `template_data` (`DA_Lash_Hero`: icon, icon colour and preview framing still Lash's, change them) with name = manifest display name, empty description, class, mesh, pose = first of `display_anims` (`ui_hero_select`, `ui_pose`, `hero_pose`, idles) at pose time 0.
- A `<Hero>` row → `DA_<Hero>_Hero` in `DT_HeroList` (export to JSON, append, `fill_data_table_from_json_string`), skipped if the row exists. This puts Valve assets in a shipping table, by the user's choice (2026-10-25), like the five heroes already listed.

By hand:
1. Duplicate `BP_Deadlock_Lash` (or `BP_Mover_Monkey`) → `BP_Deadlock_<Hero>`.
2. Mesh: `SK_<Hero>`, Anim Class `ABP_DeadlockHero`, scale ≈0.7.
3. Class Defaults: Deadlock Anim Set = `DA_<Hero>_AnimSet`. Also fix or clear **Light/Heavy Melee Montage** (Animation/melee): a duplicate keeps the source hero's, and they win over the anim set's `LightMeleeMontage` (BP_Deadlock_Pocket played Lash's light melee until 2026-10-19).
4. Abilities play `AM_<Hero>_<Ability>_*` (DefaultSlot). Switch a montage to `UpperBody` to keep legs running.
- ABP Root Motion Mode is "Root Motion from Montages Only"; the node strips root motion in the pose anyway.
- Debug: `ShowDebug Animation` prints set, speed, MoveAlpha, aim, layer weights. Animation Insights shows state + set.

## Additive clips (found 2026-10-25)
- Many Deadlock clips are **additive** (deltas the game layers on the live pose): every hero's `shoot_*` except Solomon's, `aim_*`, `landing_impact` / `land_impact_idle`, `run_to_stop_*`, Doorman's `reload_additive`. `reload_idle` and the other weapon clips are full poses. The clip resource has no readable flag; the compiler leaves `<clip>.vnmclip+non_additive.vnmclip_c` beside each additive one, and `deadlock_import.py` (`read_additive_clips`, also on `--data-only`) lists those in the manifest's `additive_clips`.
- The export uses S2V `--gltf_compose_additive`, which bakes them **over the bind pose**: played as normal clips they show a near T-pose with a little arm motion (the shoot montage did this until 2026-10-25).
- `ue_import.py` `make_additive` sets montage clips in `additive_clips` to Additive Anim Type Local Space, Base Pose Type Ref Pose, which subtracts the bind pose again; the `UpperBody` slot then adds the delta over the live pose (the engine's `SlotEvaluatePose` handles additive tracks). `build_anim_set` skips additive clips for full-pose slots (`Land` is `jump_landing`, Apollo has none); the aim slots keep them since the node only uses Up/Down minus Center.

## Weapon bone (measured 2026-10-25, Apollo/Doorman)
- Apollo, Solomon and Doorman hang the weapon off `root_motion > weaponPivot > weapon`, not off a hand (Lash, Pocket, Viscous have no `weaponPivot`). In the ref pose `weapon` sits at the origin. Deadlock snaps it onto `weapon_target_hand_R` (child of `hand_R`) at runtime: in every full clip the two coincide to 0.01 cm; additive clips (shoot) leave `weapon` alone and move only the hand.
- So the node's last step, `SnapWeaponToHand` (`.cpp` namespace), sets `weapon` onto `weapon_target_hand_R` whenever the weapon isn't already below that hand. Without it UpperBody montages moved the arms but left the weapon at the locomotion pose.
- Don't put `weaponPivot` in the UpperBody/aim weights: the ref pose's `root_motion` is rotated (roll 90) unlike every clip's (yaw 90), so additive clips carry a huge bogus rotation on `root_motion`'s children, which threw the weapon into the air (tried 2026-10-25).

## Clip data facts (measured, Lash/Pocket)
- `weapon_run_*` are in place; `primary_walk/sprint_*` and crouch runs carry clean root motion on `root_motion` (332 / 1246 / 340 cm/s).
- `pelvis` is a sibling of `root_motion`, not a child; both move together.
- `slide_start` opens with a ~0.3 s hop (feet 80–115 cm up) before dropping into the slide.
- No start / pivot / plant clips exist. **Motion matching was evaluated and rejected (2026-10-06)**: data doesn't support it. Improve smoothness with inertialization, stride/orientation warping, distance-matched stops, foot IK instead.

## Retargeting Deadlock clips onto another skeleton
**Ability montages** (2026-12-07): `UZL_DeadlockAnimSet::AbilityMontages` (name → montage), read by `FindAbilityMontage(Hero, Override, Key)` / `PlayAbilityMontage(Ability, Override, Key, Rate)` (ASC `PlayMontage`: predicted, replicated, keeps playing after an instant ability ends); Patch's abilities use it (Heroes.md). Done for Patch (Heroes.md "Character model"; `Saved/PatchModel/ue/retarget_deadlock.py`, Valve clips, local only; the shipping set uses Paragon clips, `retarget_paragon.py`). **4-way cycles** (2026-12-07): `FZLDirectionalAnims::IsFourWay()` (N/E/S/W set, no diagonals) makes `EvaluateLocomotion` blend over 90-degree sectors; with the 8-way fallback, moving at 45 degrees played pure forward. The Deadlock skeletons carry a **x100 scale on their root bone** (the importer's Blender FBX): the retargeter's **Run IK Rig** op solves hand/foot goals in that space and threw the whole body tens of metres away, so it is disabled; Pelvis Motion + FK Chains alone are right. `root_motion`'s reference rotation (roll 90) differs from every clip's (yaw 90), so don't map it as a chain. Root motion doesn't transfer (target root stays put); fine, since the node strips it and the weapon runs are in place. Python property names on the set: `air_apex` / `air_fall` (not `in_air_*`). A headless child Blueprint of a Mover hero won't save (references the parent's private Mover mode subobjects): duplicate the BP instead.

## Importer
`Tools/DeadlockImporter/` (see its README). Export with `deadlock_import.bat <hero>` (Source2Viewer-CLI → Blender headless → FBX), import with `py ".../ue_import.py" <Hero>` in the editor console. Builds `SK_`, materials, `A_` clips, `DA_<Hero>_AnimSet` (alias tables in `ANIM_SET_SLOTS`) and ability montages under `<Hero>/Montages/<AbilityName>/`.
Output goes to `/Game/Developers/rpm86/Deadlock/<Hero>/`. **Valve assets: prototyping only, never ship or move out of Developers.**
