// DIYfor dual-screen mode.
//
// A second, TEXT-ONLY screen mirrors the textual events that the core display classes
// already receive (status, notification, chat) and the device IP. The primary display is
// untouched: Board::GetDisplay() still returns the board's own display object, so every
// dynamic_cast / screensaver / multimedia path keeps working.
//
// This header must only be included under `#ifdef CONFIG_DIYFOR_DUAL_SCREEN_ENABLE`.
// When the option is off nothing from this folder is compiled or referenced.
#ifndef DIYFOR_DUAL_SCREEN_H
#define DIYFOR_DUAL_SCREEN_H

#include "sdkconfig.h"

#ifndef CONFIG_DIYFOR_DUAL_SCREEN_ENABLE
#error "dual_screen.h included while CONFIG_DIYFOR_DUAL_SCREEN_ENABLE is off"
#endif

namespace dual_screen {

// Creates the secondary display once. Call from Application::Initialize() right after the
// primary display's SetupUI(). Never fatal: on any hardware error the secondary screen is
// simply left disabled and the firmware continues with the primary screen only.
void Init();

// True once the secondary screen is up and running.
bool IsActive();

// True when the primary screen must not draw chat text (secondary active + Kconfig option).
bool PrimaryChatHidden();

// Text mirrors. All are safe to call from any task and are no-ops until Init() succeeded.
void SetStatus(const char* status);
void ShowNotification(const char* notification, int duration_ms);
void SetChatMessage(const char* role, const char* content);
void RemoveChatMessage(const char* role, const char* content);
void ClearChatMessages();

}  // namespace dual_screen

#endif  // DIYFOR_DUAL_SCREEN_H
