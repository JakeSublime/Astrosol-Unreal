# Suit v2 animation integration

These are art assets only. The game still uses the first suit in `/Game/Astrosol/Equipment/Suit`.

- Clips: `/Game/Astrosol/Equipment/SuitV2/Animations/A_SuitV2_<name>`, 30 fps, on `SKEL_SuitV2`.
- Source: `temp/art_extras/unused_art/equipment/suit_v2/animations/suit_v2_anims.glb`.
- The suit faces +Y in mesh space with its root on the ground, like the Unreal mannequin. The current code leaves the mesh at the capsule center with no rotation. For this suit, lower it by the capsule half-height and rotate it -90 degrees in yaw.
- Every clip is in place. There is no root motion.
- Drive `SK_SuitV2_Body` and let the other parts follow it with `SetLeaderPoseComponent`. Each mesh has extended bounds covering every pose, because there is no physics asset. Keep those bounds, or the arms and sunshade get culled in first person.
- Sockets and the `helmet`, `sunshade`, and `camera` bones use +X forward and +Z up.

## Clips

| Clip | Seconds | Loops | Starts in | Ends in |
| --- | --- | --- | --- | --- |
| `idle` | 4.0 | yes | standing | standing |
| `jog_forward`, `jog_back`, `jog_left`, `jog_right` | 1.8 | yes | loop frame 0 | loop frame 0 |
| `sprint_forward` | 1.5 | yes | loop frame 0 | loop frame 0 |
| `jog_<dir>_start` | 0.4 | no | standing | loop frame 0 |
| `jog_<dir>_stop` | 0.4 | no | loop frame 0 | standing |
| `jog_forward_to_back` | 0.4 | no | forward frame 0 | back frame 0 |
| `jog_back_to_forward` | 0.4 | no | back frame 0 | forward frame 0 |
| `jump` | 0.4 | no | standing | `float` frame 0 |
| `float` | 1.2 | yes | `float` frame 0 | `float` frame 0 |
| `land` | 0.5 | no | `float` frame 0 | standing |
| `fall_damage_light` | 0.8 | no | standing | standing |
| `fall_damage_heavy` | 0.967 | no | standing | standing |
| `pod_fall` | 8.0 | no | standing | standing |
| `hold_tool`, `hold_item` | 0.2 | yes | right arm pose | right arm pose |
| `wrist_raise` | 0.4 | no | standing | `wrist_hold` |
| `wrist_hold` | 3.0 | yes | `wrist_hold` | `wrist_hold` |
| `wrist_lower` | 0.367 | no | `wrist_hold` | standing |
| `wrist_jog_forward`, `_back`, `_left`, `_right` | 1.8 | yes | loop frame 0 | loop frame 0 |
| `wrist_sprint_forward` | 1.5 | yes | loop frame 0 | loop frame 0 |
| `visor_down` | 1.2 | no | standing, shade up | standing, shade down |
| `visor_up` | 1.2 | no | standing, shade down | standing, shade up |

## Smooth movement

`UAstrosolSuitComponent` currently cuts between clips. The clips remove the pose mismatch at their joins, but the code also has to crossfade, because players stop and reverse at any point in a stride.

**Recommended: use `BS_SuitV2_Locomotion`.** It is a 2D blend space in the same folder. X is `RightSpeed` and Y is `ForwardSpeed`, both in cm/s from -600 to 600, relative to the character. `idle` sits at the center and the four jog loops sit at the edges. Input smoothing is 0.2 s and weight smoothing is 4 per second, so starting, stopping, and reversing ease through the standing pose on their own. All four loops share the same length and foot timing.

**Alternative: chain the clips.** Play `jog_<dir>_start`, then the loop from time 0. On release, play `jog_<dir>_stop`. On a reversal, play `jog_forward_to_back` or `jog_back_to_forward`, then the new loop from time 0. Start and reversal clips join exactly. Stop and reversal clips only join exactly at frame 0, so crossfade into them.

Suggested crossfades:

- Into a stop, a reversal, or another direction mid-stride: 0.15 to 0.2 s.
- Into `jump` or `land`: 0.1 s.
- Into a fall clip: 0.08 s.
- Out of any clip back to movement: 0.15 s.
- Raising or lowering a hold pose: 0.2 s.

The head stays level in every idle, jog, jump, float, and land clip. It only bobs a few centimeters. The jog clips counter-rotate the neck against the chest, so do not copy the local `head` rotation from `hold_tool` the way `FAstrosolSuitAnimProxy::Evaluate` does now. That would put the chest lean back into the helmet. Apply look in component space on the `helmet` bone instead.

The jog loops are a low-gravity lope. Each foot is on the ground for 15% of the cycle, and the rest is a float to the next step. At `suit_jog_rate` 1.3 one cycle lasts 1.38 s. The camera rises and falls about 10 cm per step. The clips are authored for that 1.3 rate, so leave it as it is.

### Sprint

`A_SuitV2_sprint_forward` and `A_SuitV2_wrist_sprint_forward` are in `/Game/Astrosol/Equipment/SuitV2/Animations`. The game code does not use them yet. Sprinting should only work while moving forward.

- Limit `AAstrosolCharacter::WantsSprintSpeed` to forward movement. The clips suit straight ahead and gentle forward diagonals.
- In `UAstrosolSuitComponent::UpdateStride`, stop multiplying `Rate` by `sprint_speed_multiplier`. While sprinting, advance `StridePhase` by `Rate / 1.5 s`, which gives a 1.15 s cycle at `suit_jog_rate` 1.3.
- The sprint clips share the jog foot timing: the left foot lands at phase 0 and the right at 0.5. Sample them at `StridePhase * length` and blend from the locomotion pose over about 0.25 s.
- With the wrist up, use `wrist_sprint_forward` in place of `BS_SuitV2_WristLocomotion` for the left arm.
- The camera rises and falls about 13.5 cm per step while sprinting.

### Footsteps

Every jog, sprint, and wrist locomotion loop has two sync markers on a `Footsteps` track: `Footstep_L` where the left foot lands and `Footstep_R` where the right foot lands. Each one should play a random sound from `assets/audio/footsteps`.

`FAstrosolSuitAnimProxy` samples poses directly, so Unreal will not fire animation events on its own. Check the markers in `UAstrosolSuitComponent::UpdateStride`:

- Read `AuthoredSyncMarkers` from one clip: the one `StrideSeconds` came from, or `A_SuitV2_sprint_forward` while that clip is playing. All jog loops share the same timing, so one clip covers diagonals without double steps. Do not also fire from the wrist clips.
- Turn each marker into a phase with `Marker.Time / Clip->GetPlayLength()`. Fire when `StridePhase` passes it this frame, including when the phase wraps from 1 back to 0. `Footstep_L` sits at phase 0, so use a range that is closed on one end only.
- Only fire while the character is moving on the ground and `Stride` is above about 0.3, so steps stay quiet when standing or easing to a stop.
- In `UAstrosolSoundBoard`, list `assets/audio/footsteps/*.ogg` once at load and decode each with `LoadOgg(TEXT("footsteps/<file>"), false)`. Pick at random and avoid repeating the previous sound. `PlayCue` shares four voices with the other cues.

## Layering

- **Hold:** apply `hold_tool` or `hold_item` to `clavicle_r` and every bone below it. The left arm stays free.
- **Wrist display:** apply `wrist_raise`, `wrist_hold`, and `wrist_lower` to `clavicle_l` and every bone below it. The pose is authored for a level look. Rotate `clavicle_l` with the look pitch so the screen stays in view.
- **Wrist flow:** on key press, play `wrist_raise`, then stay in the raised state for as long as the key is held or until it is toggled off. On release, play `wrist_lower` and return to normal movement. Switching screens is code only.
- **Walking with the wrist up:** `BS_SuitV2_WristLocomotion` has the same axes and foot timing as `BS_SuitV2_Locomotion`, with `wrist_hold` at the center and the `wrist_jog_*` clips at the edges. Crossfade into it after `wrist_raise`. These clips keep the screen steady in view. Layering `wrist_hold` on the left arm also works, but the screen then sways with the chest.
- **Visor:** apply `visor_down` and `visor_up` to `clavicle_l` and its children plus `sunshade`. Keep the hold pose and converter aim active on the right arm during these clips, which `bVisorBusy` currently turns off. The shade moves between 0.35 s and 0.85 s. Afterward, keep only `sunshade` from the last frame. The shade rests raised and pitches down 92 degrees to close.
- **Tool socket:** `ToolSocket_R` is a socket on `hand_r`, and it is already aligned for the 32 cm converter. Skip the `ToolSocketHoldLocal` override and the missing-bone warning.

## Falls

`fall_damage_light` is two stumbling steps. `fall_damage_heavy` drops to the knees with both hands on the ground in view, then stands. An older near-roadmap note called the heavy reaction a face plant. The damage threshold between the two is not set yet.

`pod_fall` plays on leaving the drop pod. The player catches on both hands at 0.45 s, slumps back by 1.5 s, looks away from the sun until 2.9 s, turns to the sun by 3.95 s, checks the left wrist from about 5.1 to 6.45 s with the right hand on the ground, and stands at 8.0 s. The sync markers `WristScreenOn` (4.6 s) and `WristScreenOff` (6.7 s) light the display. `MaxGetUpSeconds` is 12 s. `POD_SUN` in `clips.py` holds the sun direction and has to change if `drop_pod_sun_angle_deg` or `day_start_fraction` changes.

Treat all three as fall clips so the camera follows `CameraSocket` and hold poses are off. Camera pitch never goes past 80 degrees. The code currently zeroes camera roll during falls. Keep the roll for `pod_fall`, where the view tilts about 40 degrees after landing.

## Wrist display

The screen on `SK_SuitV2_ArmL` is blank. It is 11.2 by 7.6 cm, about 1.47 to 1, so a 448 by 304 render target fits.

- Material slot `WristScreen` uses `MI_SuitV2_WristScreen`, an unlit material.
- `ScreenTexture` takes a texture or render target drawn on black. It defaults to black.
- `Brightness` scales that texture. `Background` is the color of the empty screen.
- UVs run 0 to 1 with the top-left of the texture at the top-left of the screen.
- To use a world-space widget instead, attach it to `WristDisplay_L` on `lowerarm_l`. +X points out of the screen and +Z is the top of the screen.

## Oxygen leak

The old `oxygen_leak` clip only moved gas cards, so it is replaced by one static mesh, `/Game/Astrosol/Equipment/SuitV2/Effects/SM_SuitV2_OxygenLeak`. Its material moves the gas. It is a faint plume entirely outside the glass, going straight out from the crack.

- Attach it to `LeakSocket` on `helmet` with no offset. The socket sits on the impact point of `CrackHeavy`.
- Show it together with `CrackHeavy`.
- Turn off collision and shadows, and set its translucency sort priority to 9, below the visor and cracks at 10 so they draw over the gas, and above the dust and mining effects.
- `MI_SuitV2_OxygenLeak` has `Opacity`, `Speed`, `Brightness`, and `Tint`.
