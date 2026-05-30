#pragma once

#pragma pack(push, 1)

typedef struct {
	short y;
	short m;
	short d;
	short h;
	short mm;
	short ss;
	float unk1;
	float hdop;
	u32 unk2;
	float lat;
	float lon;
	float alt;
	float unk3;
	float kms;
	float azi;
} Gps;

typedef struct {
	unsigned char id;
	unsigned char alt;
	short azi;
	unsigned char snr;
	unsigned char ok;
	short unk1;
} Sat;

typedef struct {
	short sats;
	short unk1;
	Sat satInfo[24];
} SatList;

typedef struct {
   Gps gpsData;
   SatList satData;
} Pck;

#pragma pack(pop)

Pck dummyGpsDataGenerator() {
   ScePspDateTime timeNow = {};
   sceRtcGetCurrentClock(&timeNow, 0);
   return (Pck) {
      .gpsData = (Gps) {
         .y = timeNow.year,
         .m = timeNow.month,
         .d = timeNow.day,
         .h = timeNow.hour,
         .mm = timeNow.minute,
         .ss = timeNow.second,

         .unk1 = 0.0f,
         .hdop = 1.2f,
         .unk2 = 513,
         .lat = 41.8933f,
         .lon = 12.4829f,
         .alt = 21.0f,
         .unk3 = 0.0f,
         .kms = 67.0f,
         .azi = 0.0f,
   
      },

      .satData = (SatList) {
         .sats = 4,

         .satInfo = {
            (Sat) {
               .id = 14,
               .alt = 75,
               .azi = 110,
               .snr = 48,
               .ok = 1,
               .unk1 = 0,
            },
            (Sat) {
               .id = 22,
               .alt = 45,
               .azi = 240,
               .snr = 42,
               .ok = 1,
               .unk1 = 0,
            },
            (Sat) {
               .id = 31,
               .alt = 20,
               .azi = 15,
               .snr = 37,
               .ok = 1,
               .unk1 = 0,
            },
            (Sat) {
               .id = 19,
               .alt = 60,
               .azi = 330,
               .snr = 45,
               .ok = 1,
               .unk1 = 0,
            }
         }
      }
   };
}
