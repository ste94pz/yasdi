/* Exercise repeated library initialization and shutdown without hardware. */
#include "os.h"
#include "libyasdimaster.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
   char dir[] = "/tmp/yasdi-lifecycle-XXXXXX";
   char path[256], cache[256];
   CHECK(mkdtemp(dir));
   snprintf(path, sizeof(path), "%s/yasdi.ini", dir);
   snprintf(cache, sizeof(cache), "%s/devices", dir);
   for (int mode = 0; mode < 2; mode++)
   {
      FILE *f = fopen(path, "w");
      CHECK(f);
      fprintf(f, "[DriverModules]\nDriver0=yasdi_drv_serial\n[COM1]\nDevice=/dev/null\nMedia=RS232\nBaudrate=1200\nProtocol=SMANet\n[Misc]\nNoThread=%d\n", mode);
      fclose(f);
      for (int i = 0; i < 5; i++)
      {
         DWORD count = 0;
         CHECK(yasdiMasterInitialize(path, &count) == 0);
         CHECK(count == 1);
         yasdiReset();
         yasdiMasterShutdown();
         yasdiMasterShutdown();
      }
   }
   #ifdef YASDI_TEST_IP
   /* Exercise UDP module allocation and cleanup without opening a socket. */
   FILE *f = fopen(path, "w");
   CHECK(f);
   fprintf(f, "[DriverModules]\nDriver0=yasdi_drv_ip\n[IP1]\nProtocol=SMANet\nDevice0=127.0.0.1\n");
   fclose(f);
   for (int i = 0; i < 5; i++)
   {
      DWORD count = 0;
      CHECK(yasdiMasterInitialize(path, &count) == 0);
      CHECK(count == 1);
      yasdiMasterShutdown();
   }
   #endif
   unlink(path);
   rmdir(cache);
   rmdir(dir);
   puts("PASS: repeated initialization, reset and shutdown in both scheduler modes");
   return 0;
}
