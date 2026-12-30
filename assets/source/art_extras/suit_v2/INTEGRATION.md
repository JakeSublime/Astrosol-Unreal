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
| `jog_forward`, `jog_back`, `jog_left`, `jog_right` | 0.7 | yes | loop frame 0 | loop frame 0 |
| `jog_<dir>_start` | 0.4 | no | standing | loop frame 0 |
| `jog_<dir>_stop` | 0.4 | no | loop frame 0 | standing |
| `jog_forward_to_back` | 0.4 | no | forward frame 0 | back frame 0 |
| `jog_back_to_forward` | 0.4 | no | back frame 0 | forward frame 0 |
| `jump` | 0.4 | no | standing | `float` frame 0 |
| `float` | 1.2 | yes | `float` frame 0 | `float` frame 0 |
| `land` | 0.5 | no | `float` frame 0 | standing |
| `fall_damage_light` | 0.8 | no | standing | standing |
| `fall_damage_heavy` | 0.967 | no | standing | standing |
| `pod_fall` | 3.0 | no | standing | standing |
| `hold_tool`, `hold_item` | 0.2 | yes | right arm pose | right arm pose |
| `wrist_raise` | 0.4 | no | standing | `wrist_hold` |
| `wrist_hold` | 3.0 | yes | `wrist_hold` | `wrist_hold` |
| `wrist_lower` | 0.367 | no | `wrist_hold` | standing |
| `wrist_jog_forward`, `_back`, `_left`, `_right` | 0.7 | yes | loop frame 0 | loop frame 0 |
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

The feet in `jog_forward` travel about 2.4 m/s at normal speed. At the default 6 m/s walk speed they will slide somewhat. A play rate around 1.3 helps, and the feet are rarely visible in first person.

## Layering

- **Hold:** apply `hold_tool` or `hold_item` to `clavicle_r` and every bone below it. The left arm stays free.
- **Wrist display:** apply `wrist_raise`, `wrist_hold`, and `wrist_lower` to `clavicle_l` and every bone below it. The pose is authored for a level look. Rotate `clavicle_l` with the look pitch so the screen stays in view.
- **Wrist flow:** on key press, play `wrist_raise`, then stay in the raised state for as long as the key is held or until it is toggled off. On release, play `wrist_lower` and return to normal movement. Switching screens is code only.
- **Walking with the wrist up:** `BS_SuitV2_WristLocomotion` has the same axes and foot timing as `BS_SuitV2_Locomotion`, with `wrist_hold` at the center and the `wrist_jog_*` clips at the edges. Crossfade into it after `wrist_raise`. These clips keep the screen steady in view. Layering `wrist_hold` on the left arm also works, but the screen then sways with the chest.
- **Visor:** apply `visor_down` and `visor_up` to `clavicle_l` and its children plus `sunshade`. Keep the hold pose and converter aim active on the right arm during these clips, which `bVisorBusy` currently turns off. The shade moves between 0.35 s and 0.85 s. Afterward, keep only `sunshade` from the last frame. The shade rests raised and pitches down 92 degrees to close.
- **Tool socket:** `ToolSocket_R` is a socket on `hand_r`, and it is already aligned for the 32 cm converter. Skip the `ToolSocketHoldLocal` override and the missing-bone warning.

## Falls

`fall_damage_light` is two stumbling steps. `fall_damage_heavy` drops to the knees with both hands on the ground in view, then stands. `NEAR_ROADMAP.md` still calls the heavy reaction a face plant. The damage threshold between the two is not set yet.

`pod_fall` replaces `fall_damage` in `TumbleOutOfDropPod`. The player pitches forward, catches on both hands at 0.45 s, slumps onto one side by 0.95 s, looks up around 1.65 s, pushes off one knee at 2.05 s, and stands at 3.0 s. It fits inside the 6 s `MaxGetUpSeconds`. Starting it when the player passes the doorway, so the first 0.45 s overlaps the drop to the ground, will read better than starting it after the carry ends.

Treat all three as fall clips so the camera follows `CameraSocket` and hold poses are off. Camera pitch never goes past 80 degrees. The code currently zeroes camera roll during falls. Keep the roll for `pod_fall`, where the view tilts about 50 degrees while lying on one side.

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
