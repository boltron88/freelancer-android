# Controller support (TASK-0028)

Status: key/button mapping and left-stick/trigger mapping are implemented in
`MainActivity.dispatchKeyEvent` / `dispatchGenericMotionEvent`. Verified on
SM-S908E via `adb shell input keyevent`: DPAD steering changes yaw. Physical
Bluetooth/USB gamepad axes were not exercised because no controller was paired.

## Mapping

| Gamepad input | Android key/axis | Action |
|---|---|---|
| A / DPAD center / Enter | `KEYCODE_BUTTON_A`, `KEYCODE_DPAD_CENTER`, `KEYCODE_ENTER` | Hold to FIRE |
| B / R1 | `KEYCODE_BUTTON_B`, `KEYCODE_BUTTON_R1` | Cycle target |
| X / L1 | `KEYCODE_BUTTON_X`, `KEYCODE_BUTTON_L1` | DOCK / act on docking prompt |
| Y | `KEYCODE_BUTTON_Y` | Toggle nav map |
| DPAD left/right | `KEYCODE_DPAD_LEFT/RIGHT` | Steer (yaw) while held |
| DPAD up/down | `KEYCODE_DPAD_UP/DOWN` | Throttle up/down while held |
| Left stick X/Y | `AXIS_X`, `AXIS_Y` (Y inverted) | Steer (yaw/pitch), 0.15 deadzone |
| Right stick Y / RT | `AXIS_RY` (up = throttle), `AXIS_RTRIGGER` | Throttle, summed and clamped [-1, 1] |

Touch controls and on-screen buttons are unchanged and take priority when no
controller input is active.
