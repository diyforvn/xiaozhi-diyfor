# Automation

Automation is initialized once by `InitAutomationSubsystem()` from
`Application::Initialize()` when **DIYfor schedules and scenes** is enabled in
menuconfig. Its sources are selected as one feature group in
`main/CMakeLists.txt`. It has two functional modules:

- `schedule/` is the single scheduler for alarms and reminders. One schedule
  can run at a clock time, repeat on selected weekdays, run on a specific date,
  or run after a delay. At its due time it shows a notification and plays a
  local recording when `speak=true` (or the built-in chime if no recording is
  available); `speak=false` plays only the chime. It can also invoke an
  existing MCP device tool.
- `scene/` stores and runs an ordered sequence of MCP tools. A schedule can
  invoke `self.scene.run` as its device action.

Use `self.schedule.*` as the canonical scheduling API. The older
`self.alarm.*` and `self.reminder.*` tools remain aliases backed by the same
manager and NVS list. Existing reminder data remains in the `reminder` NVS
namespace. Existing alarm data in `alarms` is migrated on startup and removed
from the legacy key only after it has been saved in the unified list. Scene
data remains in its existing `scenes` NVS namespace.

Reminder audio recordings live in `audio/<locale>/` and are embedded in the
firmware for the matching language. For Vietnamese custom recordings, use a
lowercase, unaccented filename with words separated by underscores, matching
the phrase in the reminder. For example, `đi nhậu` matches
`audio/vi-VN/di_nhau.ogg`. The filename stem is the `recording_id`; each new ID
must also be registered in `ReminderAudio::Get()` and the auto-match ID list in
the scheduler. Pass `recording_id` to `self.reminder.add` or
`self.schedule.add` to select a clip explicitly. `auto` normalizes Vietnamese
accents and matches the reminder text against registered IDs, then defaults to
`scheduled_time`. Add matching IDs in other locale folders to keep schedules
portable between languages.

The public Xiaozhi `listen/detect` message is a wake-word signal, not a text-to-speech
request, so scheduled reminders play these local recordings instead of sending
reminder text to the server.
