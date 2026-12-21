# Cannon GPT-63

`cannon_gpt63` is a native C++ example based on the Cannon Flash tower-defense game.
The original SWF uses a MochiCrypt loader. Its embedded payload was decoded before the port, and the example keeps the original stage size and several original art resources.

Controls

- Click an empty grid cell to build a cannon for `$40`.
- Press `Space` to send the next wave.
- Press `R` to restart the current run.

The port keeps the core loop in `Game::Update`. Rendering in `Game::Draw` only submits cached state and draw commands. The network-backed high-score and advertisement services from the Flash version are intentionally omitted.
