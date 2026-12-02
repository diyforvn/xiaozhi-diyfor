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
firmware for the matching language. The Vietnamese recordings currently use the
IDs `medication_time`, `work_time`, and `scheduled_time`. Pass `recording_id`
to `self.reminder.add` or `self.schedule.add`; `auto` selects a suitable clip
from the reminder text and defaults to `scheduled_time`. Existing schedules
without an audio ID use the same `auto` behavior. Add future locale recordings
with the same IDs to keep schedules portable between languages.

The public Xiaozhi `listen/detect` message is a wake-word signal, not a text-to-speech
request, so scheduled reminders play these local recordings instead of sending
reminder text to the server.
