# Cameras

The kinds of cameras the applications need, the operations each one supports and the inputs bound to them.

## Terms

- **Position**: where the camera is (`camera::eye`).
- **Origin**: the point an orbiting camera circles around and looks at (`camera::target`). The other cameras turn around their own position.
- **Yaw**, **pitch** and **roll**: the turns of the camera around the vertical axis, the horizontal axis across the view and the axis of the view. The pitch goes from -90° (looking straight down) to 90° (looking straight up).

## Operations

A camera may support any of these:

- **turn** clockwise or counter-clockwise: a change of the yaw. Clockwise is as seen from above, looking down along the up vector;
- **turn** up or down: a change of the pitch;
- **roll** clockwise or counter-clockwise: a change of the roll;
- **zoom** in or out: a move along the view, towards the origin or away from it;
- **truck** left, right, forward, back, up or down: a move of the position through the scene, with no change of the view direction. The directions are the camera's own, as it is turned now: up is the top of the screen, not the sky, and forward is the view direction, not the horizon.

## Kinds of cameras

- **Player-bound camera** takes no input of its own: it follows the player, who takes the input. Dollhouse may use it in a "walk around" mode.
- **Free-flying camera** turns and rolls independently of its trucking.
- **Orbiting camera** is bound to its origin, so some of the operations work the other way around:
  - A change of the yaw or the pitch also moves the position, which stays at the same distance from the origin.
  - Turning clockwise changes the yaw of the other cameras clockwise, around their position. The orbiting camera spins the whole scene clockwise around the origin instead. So its yaw changes the other way, and its position moves along the yaw circle around the origin, to keep looking at it.
  - Turning up adds to the pitch of the other cameras, up to 90°. The orbiting camera shows more of the top of the model instead. So it _subtracts_ from the pitch, down to -90°, and its position moves along the pitch circle around the origin, to keep looking at it.
  - Rolling works as in the other cameras.
  - Zooming in stops at some distance from the origin, say a centimeter, so the position never reaches the origin and the angles between them stay defined. Zooming out may need no limit; if it does, the limit depends on the size of the model. Open question: can a model be too big to be seen whole when zoomed out?
  - Trucking moves the origin together with the position, as if the origin was moved and the camera followed it.

## Input bindings

### Player-bound camera (Dollhouse)

_TODO:_ It should reject the bindings, or forward them to the player it follows. To be settled once Dollhouse needs walking around.

### Free-flying camera (Dollhouse)

The free-flying camera does not roll. Zooming flies along the view, forward or back, as there is no origin to come closer to; trucking forward and back flies along the view, as the zoom does, and trucking left and right moves across it, as the games have it. The zoom keeps the bindings of the [Inspector](#orbiting-camera-inspector).

The mouse looks around only while it is locked to the view. A click on the view, outside of the panels and the menu, locks it: the pointer hides, the UI stops seeing the mouse, and each move of the mouse turns the camera the same way, as a move by the whole height of the window turns the view by its vertical field of view. Esc lets the mouse go, and so does the window losing the focus or opening a project. The gamepad behaves as if it was always locked: its right stick turns the camera with no click first.

While the mouse is locked, a crosshair marks the middle of the view, and the active object under it is outlined, as the Inspector outlines the one under the pointer. The walls of the house, and every surface of no object, hide what is behind them. The next click, Enter or the south button of the gamepad (A on Xbox, Cross on PlayStation) takes the default action of that object. While the mouse is not locked, the same click or button locks it first, so Enter and the south button are a way into the view without the mouse.

| Operation | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Lock the mouse | Enter | LMB on the view | South button |
| Activate the object under the crosshair | Enter, locked | LMB, locked | South button, locked |
| Unlock the mouse | Esc | | |
| Turn clockwise | Right | Move right, locked | Right stick right |
| Turn counter-clockwise | Left | Move left, locked | Right stick left |
| Turn up | Up | Move up, locked | Right stick up |
| Turn down | Down | Move down, locked | Right stick down |
| Zoom in (fly forward) | Home | Wheel away from you (positive delta) | Left trigger |
| Zoom out (fly back) | End | Wheel toward you (negative delta) | Right trigger |
| Truck forward (fly along the view) | W | | Left stick up |
| Truck left | A | | Left stick left |
| Truck back (fly back along the view) | S | | Left stick down |
| Truck right | D | | Left stick right |

### Orbiting camera (Inspector)

The Inspector does not roll the camera, and it does not truck forward or back. To move that way, turn the camera all the way up or down, then truck up or down: seen from straight above or below, up and down on the screen are forward and back in the scene.

The keyboard and the gamepad move the camera. The mouse moves the model instead: pressing a button and moving the mouse drags the model under the pointer, so the mouse goes the other way than the keys and the sticks.

- With the right button, the model follows the pointer: the point under the pointer when the button went down stays under it all the way, at least at the depth of the origin. So the camera trucks the other way.
- With the left button, the model turns as if grabbed and pulled: dragging to the right turns its front to the right, dragging up tips its front up and shows more of its bottom. So the camera turns the other way. A drag across the whole height of the window turns the model by 180°.

| Operation | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Turn clockwise | Right | LMB + move left | Left stick right |
| Turn counter-clockwise | Left | LMB + move right | Left stick left |
| Turn up | Up | LMB + move down | Left stick up |
| Turn down | Down | LMB + move up | Left stick down |
| Zoom in | Home | Wheel away from you (positive delta) | Left trigger |
| Zoom out | End | Wheel toward you (negative delta) | Right trigger |
| Truck up | W | RMB + move down | Right stick up |
| Truck left | A | RMB + move right | Right stick left |
| Truck down | S | RMB + move up | Right stick down |
| Truck right | D | RMB + move left | Right stick right |
| Center on the model | C | MMB | Left stick pressed in |
