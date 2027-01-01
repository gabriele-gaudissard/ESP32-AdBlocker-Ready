#pragma once
#include <cstdint>
#if __has_include("telegramSecrets.h")
#define TELEGRAM_CUSTOM_CONFIG 1
#include "telegramSecrets.h"
#else
#define TELEGRAM_CUSTOM_CONFIG 0
// Public firmware contains no account credentials. Optional per-owner build only.
constexpr char PERSONAL_TELEGRAM_TOKEN[]="";
constexpr int64_t PERSONAL_TELEGRAM_USERS[]={0LL,0LL};
constexpr int64_t PERSONAL_INITIAL_PAUSE_UNTIL=0;
#endif
