#pragma once

#include "display_history.h"

class DisplayHistoryStorage {
 public:
  bool begin(DisplayHistory& history);
  bool saveIfDue(const DisplayHistory& history);

 private:
  static uint32_t readSlot(int slot, DisplayHistory* destination = nullptr);
  static uint32_t readLegacySlot(int slot, DisplayHistory* destination = nullptr);

  bool mounted_ = false;
  int activeSlot_ = -1;
  uint32_t lastAttemptBucket_ = 0;
};
