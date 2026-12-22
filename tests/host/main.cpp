#include <cstdio>
#include "VeDirect.h"     // mit -Dprivate=public uebersetzt -> serial_ erreichbar
#include "stream.h"
int main() {
  VeDirect ve;
  ve.begin();
  for (unsigned char c : VEDIRECT_STREAM) ve.serial_.feed.push_back(c);
  printf("Eingespeist: %zu Bytes = 3 protokollkonforme Bloecke\n", sizeof(VEDIRECT_STREAM));
  for (int i = 0; i < 40; ++i) ve.tick();
  printf("\nErgebnis:\n");
  printf("  status.online = %s\n", ve.status.online ? "true" : "FALSE");
  printf("  status.error  = \"%s\"\n", ve.status.error);
  const SolarData& d = ve.data();
  printf("  PPV = %.1f W  (erwartet 32)\n", d.power);
  printf("  V   = %.3f V  (erwartet 26.201)\n", d.batteryVoltage);
  printf("  I   = %.3f A  (erwartet 1.200)\n", d.current);
  printf("  CS  = %s      (erwartet BULK)\n", d.state);
  return ve.status.online ? 0 : 1;
}
