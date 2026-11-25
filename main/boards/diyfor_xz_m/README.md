# DIYfor XZ M

DIYfor XZ M is an independent ESP32-S3 board implementation. Its board factory and hardware initialization live in `diyfor_xz_m.cc`; shared application modules live under `main/diyfor/` and are selected from `main/CMakeLists.txt`. This keeps board pin and panel details separate from reusable robot, automation, and application logic.

Select the connected display and microphone slot in `idf.py menuconfig` under **Xiaozhi Assistant**. Build the OLED or LCD variant with `python scripts/build.py diyfor_xz_m --name diyfor-xz-m-oled` or `--name diyfor-xz-m-lcd`:

- **DIYfor XZ M Display** selects OLED (Compact WiFi I2C pins) or SPI LCD (Compact WiFi LCD pins).
- **OLED Type** or **LCD Type** selects the panel driver and geometry. Each display selection activates only its GPIO set.
- **DIYfor XZ M I2S Microphone Channel** selects left, right, or both I2S slots. Both slots are averaged to mono to preserve the existing audio pipeline format.

Current pin map:

| Peripheral | GPIO |
| --- | --- |
| I2S BCLK / WS / DIN / DOUT | 11 / 12 / 14 / 13 |
| LED / boot button | 48 / 0 |
| OLED SDA / SCL | 1 / 2 |
| OLED touch / volume up / volume down | 47 / 4 / 5 |
| LCD MOSI / CLK / DC / RST / CS / backlight | 18 / 17 / 3 / 46 / 10 / 16 |
| Lamp MCP output (OLED / LCD) | 6 / 38 |

Robot Base is optional and disabled by default. Enable it only after checking the motor/servo wiring in `main/diyfor/robot_base/ROBOT_BASE.md`; the OLED touch input and the default servo GPIO both use GPIO47, so that pin must be reassigned or the touch input disabled before enabling both. Automation schedules and scenes are separately optional under **DIYfor schedules and scenes**.

The display starts with the original Xiaozhi face unless Robot Base is enabled and no face choice has been saved. In that case it starts in robot mode. The `self.screen.switch_face` MCP tool accepts `xiaozhi`, `mochi`, or `robot`; the saved choice applies after restart. OLED supports the Mochi renderer, while TFT LCD supports animated robot eyes, so robot mode selects the face renderer available for the chosen panel. A saved face choice takes precedence over the Robot Base default.

Keep future changes in their owning layer: board-only pin and panel setup in this directory, shared robot controllers in `main/diyfor/robot_base/`, scheduling and scenes in `main/diyfor/automation/`, and optional application tools in `main/diyfor/application/`. Add each new source to the corresponding feature block in `main/CMakeLists.txt` and add its configuration under the DIYfor section in `main/Kconfig.projbuild`.
