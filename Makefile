TARGET = GPSemu
OBJS = main.o

CFLAGS = -Os -G0
         
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = -Os
LDFLAGS = 

PRX_EXPORTS = exports.exp
PSP_FW_VERSION = 660
USE_KERNEL_LIBS	= 0

LIBS = -lpspsystemctrl_user -lpsprtc -lpsputility -lpspnet -lpspnet_inet -lpspnet_apctl

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build_prx.mak

realclean:
	/bin/rm -f $(OBJS) $(TARGET).elf

all: realclean