# Reminder recordings

Store short Ogg Opus recordings under a locale folder. Keep IDs stable across
locales so saved schedules can be reused after changing firmware language.

| Recording ID | Vietnamese filename | Use |
| --- | --- | --- |
| `medication_time` | `uong_thuoc.ogg` | Medication reminders |
| `work_time` | `day_di_lam.ogg` | Work reminders |
| `scheduled_time` | `lich_hen.ogg` | General schedule reminders and fallback |
| `di_nhau` | `di_nhau.ogg` | Reminders about going out for drinks |

The scheduler accepts these IDs through `recording_id`. With `auto`, it removes
Vietnamese accents from the reminder text and matches a registered filename
stem/ID. For example, `đi nhậu` matches `di_nhau`. If no ID matches, it uses
`scheduled_time`. Use lowercase ASCII filenames with words separated by
underscores, and register each new ID in `ReminderAudio::Get()` and the
scheduler's auto-match list. Unknown IDs and builds without recordings fall
back to the built-in reminder chime. `speak=false` always uses the chime.

Vietnamese files in `vi-VN/` are embedded only in DIYfor XZ-M automation builds
configured for Vietnamese. Use Ogg Opus compatible with the firmware's existing
`AudioService::PlaySound()` playback path.
