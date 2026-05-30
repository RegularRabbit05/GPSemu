#include <pspsdk.h>
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <systemctrl.h>
#include <pspiofilemgr.h>
#include <psprtc.h>
#include "include/gps.h"

void memset_c(void* a, char v, const int size) {
   for (int i = 0; i < size; i++) ((char*)a)[i] = v;
}

void memcpy_c(char* a, const char* b, const int size) {
   for (int i = 0; i < size; i++) a[i] = b[i];
}

int strcmp_c(const char* a, const char* b) {
   int i = 0;
   while (a[i] != '\0' && a[i] == b[i]) i++;
   return (unsigned char)a[i] - (unsigned char)b[i];
}

int strlen_c(const char* a) {
   int i = 0;
   while (a[i] != '\0') i++;
   return i;
}

#define EXPORT __attribute__((used))
PSP_MODULE_INFO("GPSEMU", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(512);

#define GPS_OFF   0
#define GPS_ON    3

volatile char isOpen;
volatile u32 gpsLock;
volatile Pck tcpData;

#include "include/llsc-atomic.h"
#include "include/net.h"

u32 (*_sceUsbGpsOpen)(void) = NULL;
u32 hook_sceUsbGpsOpen() {
   isOpen = GPS_ON;
   return 0;
}

u32 (*_sceUsbGpsClose)(void) = NULL;
u32 hook_sceUsbGpsClose() {
   isOpen = GPS_OFF;
   return 0;
}

u32 (*_sceUsbGpsGetData)(u32, u32) = NULL;
u32 hook_sceUsbGpsGetData(Gps * gpsData, SatList * satData) {
   if (gpsData == NULL && satData == NULL) return 0;
   mutexLock(&gpsLock);
   if (gpsData) *gpsData = tcpData.gpsData;
   if (satData) *satData = tcpData.satData;
   mutexUnlock(&gpsLock);
   return 0;
}

u32 (*_sceUsbGpsGetState)(u32) = NULL;
u32 hook_sceUsbGpsGetState(u32 * gpsState) {
   *gpsState = isOpen;
   return 0;
}

u32 (*_sceUsbGpsGetInitDataLocation)(u32) = NULL;
u32 hook_sceUsbGpsGetInitDataLocation(u32) {
   return 0;
}

#define PATCH(patch, copy, module, library, nid) {copy = (void*) sctrlHENFindFunction(module, library, nid); if (copy != NULL) sctrlHENPatchSyscall(copy, patch);}
void module_patch_sceUsbGps() {
   if (isOpen != GPS_OFF || _sceUsbGpsOpen != NULL) return;
   tcpData = dummyGpsDataGenerator();
   mutexUnlock(&gpsLock);

   PATCH(hook_sceUsbGpsOpen, _sceUsbGpsOpen, "sceUSBGps_Driver", "sceUsbGps", 0x9F267D34);
   PATCH(hook_sceUsbGpsClose, _sceUsbGpsClose, "sceUSBGps_Driver", "sceUsbGps", 0x54D26AA4);
   PATCH(hook_sceUsbGpsGetData, _sceUsbGpsGetData, "sceUSBGps_Driver", "sceUsbGps", 0x934EC2B2);
   PATCH(hook_sceUsbGpsGetState, _sceUsbGpsGetState, "sceUSBGps_Driver", "sceUsbGps", 0x7C16AC3A);
   PATCH(hook_sceUsbGpsGetInitDataLocation, _sceUsbGpsGetInitDataLocation, "sceUSBGps_Driver", "sceUsbGps", 0x54D26AA4);

   module_net_setup();
}

STMOD_HANDLER _StartModuleHandler;
int StartModuleHandler(SceModule * module) {
   const int ret = _StartModuleHandler == NULL ? 0 : _StartModuleHandler(module);
   if (strcmp_c(module->modname, "sceUSBGps_Driver") == 0) module_patch_sceUsbGps();
   return ret;
}

EXPORT int module_start(SceSize args, void *argp) {
   isOpen = GPS_OFF;
   _sceUsbGpsOpen = NULL;
   gpsLock = 0;
   _StartModuleHandler = sctrlHENSetStartModuleHandler(StartModuleHandler);
   return 0;
}

EXPORT int module_stop(SceSize args, void *argp) {
   module_net_close();
   return 0;
}
