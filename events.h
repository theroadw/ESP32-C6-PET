#pragma once
// Included from the sketch after its globals
// Every face + sound goes through here, so events never talk over each other.
//   * your taps and buttons start at once
//   * a more important event (motion > mood > idle) takes over
//   * anything else is dropped
enum Prio : uint8_t { P_IDLE, P_MOOD, P_MOTION, P_USER, P_SYSTEM };
Prio source = P_IDLE, playing = P_IDLE;          // who is asking / who is on screen

void startEvent(int id, const Sfx *s, int loops, Prio p) {
  if (mode == CLOCK && p >= P_MOOD) mode = FACE;
  if (!s && id == A_SUNGLASSES) s = &S_OOO;
  if (!s && id == A_READING) s = &S_MHM;           // mhhh... mhhh... mhhh
  playing = p;
  userReaction = p == P_USER;
  anim = id; frameNo = 0; loopsLeft = loops; nextFrame = millis();
  eyes.start(id);
  if (s && !quietHours()) soundPlay(*s);
}
void request(int id, const Sfx *s, int loops) {
  bool yours = source >= P_USER;                 // you, or wake/sleep
  bool free = anim < 0 || anim == A_BLINK;
  if (!yours && !free && source <= playing) return;   // something equal or bigger is on screen
  if (yours) soundStop();
  startEvent(id, soundBusy() && !yours ? nullptr : s, loops, source);
}
void play(int id, int loops) { request(id, nullptr, loops); }
void react(int id, const Sfx &s, int loops) { request(id, &s, loops); }

