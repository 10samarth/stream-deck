#include "ActionConfig.h"

#include <Preferences.h>
#include <cstring>

namespace {

constexpr uint32_t PROFILE_MAGIC = 0x53444346UL;  // "SDCF"
constexpr uint16_t PROFILE_VERSION = 1;
constexpr char PREFERENCES_NAMESPACE[] = "deckButtons";
constexpr char PROFILE_KEY[] = "profile";
constexpr uint16_t ALL_SLOTS_MASK =
  static_cast<uint16_t>((1UL << ActionConfig::SLOT_COUNT) - 1UL);

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(
    ((r & 0xF8) << 8) |
    ((g & 0xFC) << 3) |
    (b >> 3)
  );
}

struct StoredProfile {
  uint32_t magic;
  uint16_t version;
  uint16_t actionCount;
  DeckAction actions[ActionConfig::SLOT_COUNT];
  uint32_t checksum;
};

Preferences preferences;
bool preferencesReady = false;
StoredProfile activeProfile;
StoredProfile pendingProfile;
bool updateActive = false;
uint16_t stagedSlots = 0;

void copyText(char* destination, size_t destinationSize, const char* source) {
  if (destinationSize == 0) {
    return;
  }
  strncpy(destination, source, destinationSize - 1);
  destination[destinationSize - 1] = '\0';
}

void setAction(
  DeckAction& action,
  ActionKind kind,
  ActionId icon,
  uint16_t color,
  const char* label,
  const char* target
) {
  memset(&action, 0, sizeof(action));
  action.kind = kind;
  action.icon = icon;
  action.color = color;
  copyText(action.label, sizeof(action.label), label);
  copyText(action.target, sizeof(action.target), target);
}

void populateDefaults(StoredProfile& profile) {
  memset(&profile, 0, sizeof(profile));
  profile.magic = PROFILE_MAGIC;
  profile.version = PROFILE_VERSION;
  profile.actionCount = ActionConfig::SLOT_COUNT;

  setAction(profile.actions[0], ACTION_KIND_OPEN_APP, ACTION_FIREFOX,
            rgb565(43, 11, 63), "Firefox", "Firefox");
  setAction(profile.actions[1], ACTION_KIND_OPEN_APP, ACTION_CHATGPT,
            rgb565(235, 235, 235), "ChatGPT", "ChatGPT");
  setAction(profile.actions[2], ACTION_KIND_OPEN_APP, ACTION_VSCODE,
            rgb565(0, 122, 204), "VS Code", "Visual Studio Code");
  setAction(profile.actions[3], ACTION_KIND_OPEN_APP, ACTION_GITHUB_DESKTOP,
            rgb565(92, 66, 135), "GitHub Desktop", "GitHub Desktop");

  setAction(profile.actions[4], ACTION_KIND_OPEN_URL, ACTION_LEETCODE,
            rgb565(30, 30, 30), "LeetCode", "https://leetcode.com");
  setAction(profile.actions[5], ACTION_KIND_OPEN_URL, ACTION_YOUTUBE,
            rgb565(255, 255, 255), "YouTube", "https://youtube.com");
  setAction(profile.actions[6], ACTION_KIND_POMODORO, ACTION_POMODORO,
            rgb565(232, 183, 64), "Pomodoro", "");
  setAction(profile.actions[7], ACTION_KIND_OPEN_URL, ACTION_YOUTUBE_MUSIC,
            rgb565(255, 255, 255), "YouTube Music", "https://music.youtube.com/");

  setAction(profile.actions[8], ACTION_KIND_OPEN_APP, ACTION_SLACK,
            rgb565(74, 21, 75), "Slack", "Slack");
  setAction(profile.actions[9], ACTION_KIND_OPEN_APP, ACTION_OUTLOOK,
            rgb565(0, 120, 212), "Outlook", "Microsoft Outlook");
  setAction(profile.actions[10], ACTION_KIND_OPEN_APP, ACTION_CHROME,
            rgb565(245, 245, 245), "Chrome", "Google Chrome");
  setAction(profile.actions[11], ACTION_KIND_OPEN_APP, ACTION_VSCODE,
            rgb565(0, 122, 204), "VS Code", "Visual Studio Code");

  setAction(profile.actions[12], ACTION_KIND_SETTINGS, ACTION_SETTINGS,
            rgb565(45, 75, 100), "Settings", "");
  setAction(profile.actions[13], ACTION_KIND_DASHBOARD, ACTION_DASHBOARD,
            rgb565(28, 92, 76), "Dashboard", "");
  setAction(profile.actions[14], ACTION_KIND_AGENT, ACTION_AGENT,
            rgb565(48, 91, 180), "Agent", "");
  setAction(profile.actions[15], ACTION_KIND_NONE, ACTION_NONE, 0, "", "");
}

uint32_t checksumFor(const StoredProfile& profile) {
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&profile);
  const size_t length = offsetof(StoredProfile, checksum);
  uint32_t checksum = 2166136261UL;
  for (size_t i = 0; i < length; i++) {
    checksum ^= bytes[i];
    checksum *= 16777619UL;
  }
  return checksum;
}

bool isSupportedIcon(ActionId icon) {
  switch (icon) {
    case ACTION_FIREFOX:
    case ACTION_CHATGPT:
    case ACTION_VSCODE:
    case ACTION_GITHUB_DESKTOP:
    case ACTION_LEETCODE:
    case ACTION_YOUTUBE:
    case ACTION_SLACK:
    case ACTION_OUTLOOK:
    case ACTION_CHROME:
    case ACTION_POMODORO:
    case ACTION_YOUTUBE_MUSIC:
    case ACTION_SETTINGS:
    case ACTION_NONE:
    case ACTION_DASHBOARD:
    case ACTION_CUSTOM_APP:
    case ACTION_CUSTOM_URL:
    case ACTION_AGENT:
      return true;
  }
  return false;
}

bool isPrintableText(const char* text, size_t maximumLength) {
  const size_t length = strnlen(text, maximumLength + 1);
  if (length > maximumLength) {
    return false;
  }
  for (size_t i = 0; i < length; i++) {
    const uint8_t value = static_cast<uint8_t>(text[i]);
    if (value < 32 || value > 126 || value == '|') {
      return false;
    }
  }
  return true;
}

bool isValidAction(const DeckAction& action) {
  if (
    action.kind < ACTION_KIND_NONE ||
    action.kind > ACTION_KIND_AGENT ||
    !isSupportedIcon(action.icon) ||
    !isPrintableText(action.label, ACTION_LABEL_SIZE - 1) ||
    !isPrintableText(action.target, ACTION_TARGET_SIZE - 1)
  ) {
    return false;
  }

  if (action.kind == ACTION_KIND_NONE) {
    return true;
  }
  if (action.label[0] == '\0') {
    return false;
  }
  if (
    (action.kind == ACTION_KIND_OPEN_APP ||
     action.kind == ACTION_KIND_OPEN_URL) &&
    action.target[0] == '\0'
  ) {
    return false;
  }
  return true;
}

bool isValidProfile(const StoredProfile& profile) {
  if (
    profile.magic != PROFILE_MAGIC ||
    profile.version != PROFILE_VERSION ||
    profile.actionCount != ActionConfig::SLOT_COUNT ||
    profile.checksum != checksumFor(profile)
  ) {
    return false;
  }
  for (uint8_t i = 0; i < ActionConfig::SLOT_COUNT; i++) {
    if (!isValidAction(profile.actions[i])) {
      return false;
    }
  }
  return true;
}

void saveProfile() {
  if (!preferencesReady) {
    return;
  }
  activeProfile.checksum = checksumFor(activeProfile);
  preferences.putBytes(PROFILE_KEY, &activeProfile, sizeof(activeProfile));
}

}  // namespace

namespace ActionConfig {

void begin() {
  populateDefaults(activeProfile);
  activeProfile.checksum = checksumFor(activeProfile);

  preferencesReady = preferences.begin(PREFERENCES_NAMESPACE, false);
  if (!preferencesReady ||
      preferences.getBytesLength(PROFILE_KEY) != sizeof(StoredProfile)) {
    return;
  }

  StoredProfile stored;
  if (
    preferences.getBytes(PROFILE_KEY, &stored, sizeof(stored)) == sizeof(stored) &&
    isValidProfile(stored)
  ) {
    activeProfile = stored;
  }
}

const DeckAction& actionAt(uint8_t page, uint8_t button) {
  static const DeckAction emptyAction = {
    ACTION_KIND_NONE,
    ACTION_NONE,
    0,
    "",
    ""
  };
  if (page >= PAGE_COUNT || button >= BUTTONS_PER_PAGE) {
    return emptyAction;
  }
  return activeProfile.actions[page * BUTTONS_PER_PAGE + button];
}

void beginUpdate() {
  pendingProfile = activeProfile;
  pendingProfile.magic = PROFILE_MAGIC;
  pendingProfile.version = PROFILE_VERSION;
  pendingProfile.actionCount = SLOT_COUNT;
  pendingProfile.checksum = 0;
  updateActive = true;
  stagedSlots = 0;
}

bool stageAction(
  uint8_t slot,
  ActionKind kind,
  ActionId icon,
  uint16_t color,
  const char* label,
  const char* target
) {
  if (!updateActive || slot >= SLOT_COUNT || label == nullptr || target == nullptr) {
    return false;
  }

  DeckAction candidate;
  setAction(candidate, kind, icon, color, label, target);
  if (!isValidAction(candidate)) {
    return false;
  }
  pendingProfile.actions[slot] = candidate;
  stagedSlots |= static_cast<uint16_t>(1U << slot);
  return true;
}

bool commitUpdate() {
  if (!updateActive || stagedSlots != ALL_SLOTS_MASK) {
    cancelUpdate();
    return false;
  }
  pendingProfile.checksum = checksumFor(pendingProfile);
  if (!isValidProfile(pendingProfile)) {
    cancelUpdate();
    return false;
  }

  activeProfile = pendingProfile;
  updateActive = false;
  stagedSlots = 0;
  saveProfile();
  return true;
}

void cancelUpdate() {
  updateActive = false;
  stagedSlots = 0;
}

void restoreDefaults() {
  populateDefaults(activeProfile);
  saveProfile();
}

}  // namespace ActionConfig
