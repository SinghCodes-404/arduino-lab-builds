// Tests the rules in passcode-lock/lock.h on a computer.
#include <cstdio>
#include <cstdlib>
#include "../passcode-lock/lock.h"

int checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { \
  printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

uint32_t now;
Lock::Event type(Lock &l, const char *keys) {
  Lock::Event e = Lock::NONE;
  for (; *keys; keys++) { now += 100; e = l.key(*keys, now); }
  return e;
}
Lock fresh(uint8_t failures = 0, uint32_t start = 0) {
  Lock l; now = start; l.begin("1234", failures, now); return l;
}

int main() {
  { Lock l = fresh();                                   // right code, then auto lock
    CHECK(type(l, "1234#") == Lock::OPENED && l.unlocked());
    CHECK(l.tick(now + 4999) == Lock::NONE && l.unlocked());
    CHECK(l.tick(now + 5000) == Lock::RELOCKED && !l.unlocked()); }
  { Lock l = fresh();                                   // near misses stay shut
    CHECK(type(l, "123#") == Lock::WRONG);
    CHECK(type(l, "12345#") == Lock::WRONG && !l.unlocked()); }
  { Lock l = fresh();                                   // empty enter is not a try
    CHECK(type(l, "####") == Lock::NONE && l.failures() == 0); }
  { Lock l = fresh();                                   // * clears; extra digits ignored
    CHECK(type(l, "99*1234#") == Lock::OPENED);
    CHECK(type(l, "*") == Lock::RELOCKED && !l.unlocked());
    type(l, "1234567890"); CHECK(l.typedLength() == 8); }
  { Lock l = fresh();                                   // half-typed code is forgotten
    type(l, "12"); l.tick(now + 10000); CHECK(l.typedLength() == 0); }
  { Lock l = fresh();                                   // block after 3, doubling to 8 min
    type(l, "0#0#0#"); CHECK(l.state() == Lock::BLOCKED);
    CHECK(l.blockSecondsLeft(now) == 30);
    CHECK(type(l, "1234#") == Lock::NONE && !l.unlocked());
    uint32_t expected[] = {60, 120, 240, 480, 480};
    now += 30000;
    for (uint32_t s : expected) {
      l.tick(now); CHECK(l.state() == Lock::LOCKED);
      type(l, "0#"); CHECK(l.blockSecondsLeft(now) == s);
      l.tick(now + s * 1000 - 1); CHECK(l.state() == Lock::BLOCKED);
      now += s * 1000;
    }
    l.tick(now);
    CHECK(type(l, "1234#") == Lock::OPENED && l.failures() == 0); }
  { Lock l = fresh(3); CHECK(l.state() == Lock::BLOCKED); }  // unplugging does not help
  { Lock l = fresh();                                   // change the code
    type(l, "1234#A"); CHECK(l.state() == Lock::NEW_CODE);
    CHECK(type(l, "567#") == Lock::CODE_REJECTED);
    type(l, "5678#"); CHECK(type(l, "5679#") == Lock::CODE_REJECTED);
    CHECK(!strcmp(l.code(), "1234"));
    type(l, "5678#"); CHECK(type(l, "5678#") == Lock::CODE_CHANGED);
    type(l, "*"); CHECK(type(l, "1234#") == Lock::WRONG);
    CHECK(type(l, "5678#") == Lock::OPENED); }
  { Lock l = fresh(); type(l, "A5678#");                // not while locked
    CHECK(!l.unlocked() && !strcmp(l.code(), "1234")); }
  { Lock l = fresh(); type(l, "1234#A56");              // walking away locks it
    CHECK(l.tick(now + 10000) == Lock::RELOCKED && !strcmp(l.code(), "1234")); }
  { Lock l = fresh(0, 0xFFFFFFFFu - 2000);              // millis() wraps after 49 days
    CHECK(type(l, "1234#") == Lock::OPENED);
    CHECK(l.tick(now + 4999) == Lock::NONE && l.tick(now + 5000) == Lock::RELOCKED); }
  srand(1);                                             // random keys never open it
  for (int run = 0; run < 2000; run++) {
    Lock l = fresh(); const char *k = "05678*#ABCD";    // cannot form 1234
    for (int i = 0; i < 300; i++) { now += rand() % 20000; l.key(k[rand() % 11], now);
      if (l.unlocked()) { CHECK(false); } }
  }
  checks++;
  printf("lock: %d checks passed\n", checks);
}
