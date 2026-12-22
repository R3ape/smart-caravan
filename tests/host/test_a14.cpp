#include <cstdio>
#include <cstring>
#include <cstdint>
struct Jbd {                       // 1:1 aus sensor-esp/src/JbdBms.cpp:134
  uint8_t frame_[256]{};
  size_t frameLength_ = 0;
  void receive(const uint8_t* bytes, size_t length) {
    if (length == 0 || length > sizeof(frame_)) { frameLength_ = 0; return; }   // GEPATCHT
    if (length > sizeof(frame_) - frameLength_) frameLength_ = 0;
    memcpy(frame_ + frameLength_, bytes, length);   // <-- length weiterhin ungeprueft
    frameLength_ += length;
  }
};
int main(int argc, char**) {
  Jbd* j = new Jbd();
  uint8_t big[600]; memset(big, 0xDD, sizeof(big));
  printf("Notify-Laenge 600 B in frame_[256] ...\n");
  j->receive(big, sizeof(big));
  printf("kein Absturz\n"); delete j; return 0;
}
