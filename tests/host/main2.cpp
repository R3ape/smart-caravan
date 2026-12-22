#include <cstdio>
#include <cmath>
#include "VeDirect.h"
#include "stream2.h"
int main() {
  VeDirect ve; ve.begin();
  for (unsigned char c : VEDIRECT_STREAM2) ve.serial_.feed.push_back(c);
  int got[8]; int n = 0; float prev = NAN;
  while (ve.serial_.available()) {
    ve.tick();
    const float p = ve.data().power;
    if (std::isfinite(p) && !(std::isfinite(prev) && p == prev)) { if (n < 8) got[n++] = (int)p; prev = p; }
  }
  const int* exp = EXPECT_VALID_PPV;
  const int expN = (int)(sizeof(EXPECT_VALID_PPV)/sizeof(EXPECT_VALID_PPV[0]));
  printf("akzeptiert: "); for (int i=0;i<n;++i) printf("%d ", got[i]);
  printf("\nerwartet  : "); for (int i=0;i<expN;++i) printf("%d ", exp[i]);
  bool ok = (n == expN);
  for (int i = 0; i < n && ok; ++i) ok = (got[i] == exp[i]);
  printf("\nbeschaedigter Block (PPV=77) verworfen: %s\n", [&]{ for(int i=0;i<n;++i) if(got[i]==77) return "NEIN"; return "ja"; }());
  printf("Endstatus: online=%s error=\"%s\"\n", ve.status.online?"true":"FALSE", ve.status.error);
  printf("%s\n", ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
