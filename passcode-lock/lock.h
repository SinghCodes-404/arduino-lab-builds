// The rules of the lock. No pins and no Arduino code in here, so the same file
// runs on the ESP32 and in the tests on a computer.
#pragma once
#include <stdint.h>
#include <string.h>

class Lock {
 public:
  enum State { LOCKED, UNLOCKED, BLOCKED, NEW_CODE, REPEAT_CODE };
  enum Event { NONE, KEY, OPENED, RELOCKED, WRONG, CODE_CHANGED, CODE_REJECTED };

  static const uint8_t MIN_CODE = 4;
  static const uint8_t MAX_CODE = 8;
  static const uint8_t FREE_TRIES = 3;
  static const uint32_t OPEN_MS = 5000;
  static const uint32_t IDLE_MS = 10000;
  static const uint32_t FIRST_BLOCK_MS = 30000;
  static const uint32_t MAX_BLOCK_MS = 480000;

  // failures is the count saved before a restart. If it had already reached
  // the limit, the wait starts again, so unplugging the lock does not help.
  void begin(const char *savedCode, uint8_t failures, uint32_t now) {
    copy(code_, savedCode);
    failures_ = failures;
    clear();
    enter(failures_ >= FREE_TRIES ? BLOCKED : LOCKED, now);
  }

  Event key(char k, uint32_t now) {
    Event timed = tick(now);
    if (timed != NONE) return timed;
    if (state_ == BLOCKED) return NONE;
    lastKey_ = now;

    if (state_ == UNLOCKED) {
      if (k == '*') { enter(LOCKED, now); return RELOCKED; }
      if (k == 'A') { clear(); enter(NEW_CODE, now); return KEY; }
      return NONE;
    }
    if (k >= '0' && k <= '9') {
      if (length_ == MAX_CODE) return NONE;
      typed_[length_++] = k;
      typed_[length_] = '\0';
      return KEY;
    }
    if (k == '*') { clear(); return KEY; }
    if (k == '#') return submit(now);
    return NONE;
  }

  // Call often. Handles everything that happens without a key press.
  Event tick(uint32_t now) {
    if (state_ == UNLOCKED && now - since_ >= OPEN_MS) {
      enter(LOCKED, now);
      return RELOCKED;
    }
    if (state_ == BLOCKED && now - since_ >= blockMs()) enter(LOCKED, now);
    if (state_ == LOCKED && length_ > 0 && now - lastKey_ >= IDLE_MS) clear();
    if ((state_ == NEW_CODE || state_ == REPEAT_CODE) &&
        now - lastKey_ >= IDLE_MS) {
      enter(LOCKED, now);
      return RELOCKED;
    }
    return NONE;
  }

  State state() const { return state_; }
  uint8_t typedLength() const { return length_; }
  uint8_t failures() const { return failures_; }
  const char *code() const { return code_; }
  bool unlocked() const { return state_ != LOCKED && state_ != BLOCKED; }

  uint32_t blockSecondsLeft(uint32_t now) const {
    uint32_t passed = now - since_;
    if (state_ != BLOCKED || passed >= blockMs()) return 0;
    return (blockMs() - passed + 999) / 1000;
  }

 private:
  Event submit(uint32_t now) {
    if (state_ == LOCKED) {
      if (length_ == 0) return NONE;
      bool right = strcmp(typed_, code_) == 0;
      clear();
      if (right) {
        failures_ = 0;
        enter(UNLOCKED, now);
        return OPENED;
      }
      if (failures_ < 255) failures_++;
      if (failures_ >= FREE_TRIES) enter(BLOCKED, now);
      return WRONG;
    }
    if (state_ == NEW_CODE) {
      if (length_ < MIN_CODE) { clear(); return CODE_REJECTED; }
      copy(candidate_, typed_);
      clear();
      enter(REPEAT_CODE, now);
      return KEY;
    }
    bool same = strcmp(typed_, candidate_) == 0;  // REPEAT_CODE
    if (same) copy(code_, candidate_);
    clear();
    enter(same ? UNLOCKED : NEW_CODE, now);
    return same ? CODE_CHANGED : CODE_REJECTED;
  }

  // 30 s after the third wrong code, then doubling up to 8 minutes.
  uint32_t blockMs() const {
    uint32_t wait = FIRST_BLOCK_MS;
    for (uint8_t i = FREE_TRIES; i < failures_ && wait < MAX_BLOCK_MS; i++) wait *= 2;
    return wait;
  }

  void enter(State s, uint32_t now) {
    if (s == LOCKED) clear();
    state_ = s;
    since_ = lastKey_ = now;
  }
  void clear() { length_ = 0; typed_[0] = '\0'; }
  static void copy(char *to, const char *from) {
    strncpy(to, from, MAX_CODE);
    to[MAX_CODE] = '\0';
  }

  State state_ = LOCKED;
  uint32_t since_ = 0, lastKey_ = 0;
  uint8_t length_ = 0, failures_ = 0;
  char typed_[MAX_CODE + 1] = "", code_[MAX_CODE + 1] = "", candidate_[MAX_CODE + 1] = "";
};
