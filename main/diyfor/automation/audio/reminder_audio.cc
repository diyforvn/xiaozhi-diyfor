#include "reminder_audio.h"

#include <cstddef>

#if defined(CONFIG_LANGUAGE_VI_VN)
extern const char medication_time_start[] asm("_binary_medication_time_ogg_start");
extern const char medication_time_end[] asm("_binary_medication_time_ogg_end");
extern const char scheduled_time_start[] asm("_binary_scheduled_time_ogg_start");
extern const char scheduled_time_end[] asm("_binary_scheduled_time_ogg_end");
extern const char work_time_start[] asm("_binary_work_time_ogg_start");
extern const char work_time_end[] asm("_binary_work_time_ogg_end");

static std::string_view Embedded(const char* start, const char* end) {
    return {start, static_cast<size_t>(end - start)};
}
#endif

std::string_view ReminderAudio::Get(std::string_view recording_id) {
#if defined(CONFIG_LANGUAGE_VI_VN)
    if (recording_id == "medication_time") return Embedded(medication_time_start, medication_time_end);
    if (recording_id == "work_time") return Embedded(work_time_start, work_time_end);
    if (recording_id == "scheduled_time") return Embedded(scheduled_time_start, scheduled_time_end);
#else
    (void)recording_id;
#endif
    return {};
}
