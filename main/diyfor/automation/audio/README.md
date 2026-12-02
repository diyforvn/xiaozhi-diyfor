# Reminder recordings

Store short Ogg Opus reminder recordings under a locale folder. Keep IDs stable
across locales so saved schedules can be reused after changing firmware language.

| ID / filename | Use |
| --- | --- |
| `medication_time.ogg` | Medication reminders |
| `work_time.ogg` | Work reminders |
| `scheduled_time.ogg` | General schedule reminders and fallback |

The scheduler accepts these IDs through `recording_id`. `auto` chooses
`medication_time` when the reminder mentions `thuốc`, `work_time` for work
reminders, and otherwise `scheduled_time`. Unknown IDs and builds without recordings fall back to the
built-in reminder chime. `speak=false` always uses the chime.

The current Vietnamese files in `vi-VN/` are embedded only in DIYfor XZ-M
automation builds configured for Vietnamese. Use Ogg Opus compatible with the
firmware's existing `AudioService::PlaySound()` playback path.
