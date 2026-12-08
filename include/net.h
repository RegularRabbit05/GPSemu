#pragma once

#include <pspnet.h>
#include <arpa/inet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <psputility_modules.h>
#include <psputility.h>
#include <pspdisplay.h>
#include <pspiofilemgr.h>

#pragma pack(push, 1)

typedef struct {
    char gateway[16];
} netgateway;

#pragma pack(pop)

volatile SceUID netThid = -1;
volatile short selectedNetwork = -1;

char join_network(const short idx, SceUID fd, const char* ssid) {
    netData name;
    if (sceUtilityCheckNetParam(idx) != 0) return 0;
    sceUtilityGetNetParam(idx, 0, &name);

    if (ssid != NULL) {
        if (strcmp_c(name.asString, ssid) != 0) return 0;
    } else if (fd > 0) {
        sceIoWrite(fd, name.asString, strlen_c(name.asString));
        sceIoWrite(fd, "\n", 1);
        return 0;
    } else if (fd != -2) return 0;

    while (netThid >= 0) {
        int state = 0;
        sceNetApctlGetState(&state);
        if (state == 4) return 1;

        if (state == 0) {
            sceNetApctlConnect(idx);
            for (int i = 0; netThid >= 0 && i < 10; i++) sceKernelDelayThreadCB(50 * 1000);
        } else sceKernelDelayThreadCB(50 * 1000);
    }
    return 0;
}

#define GPS_CONFIG_FOLDER "ms0:/SEPLUGINS/GPSEMU"
#define GPS_CONFIG_FILE GPS_CONFIG_FOLDER "/wifi.txt"
short module_find_net() {
    sceIoMkdir(GPS_CONFIG_FOLDER, 0777);
    SceUID fd = sceIoOpen(GPS_CONFIG_FILE, PSP_O_RDONLY, 0777);
    char ssid[128];
    memset_c(ssid, 0, sizeof(ssid));
    if (fd <= 0) {
        fd = sceIoOpen(GPS_CONFIG_FILE, PSP_O_WRONLY | PSP_O_CREAT, 0777);
    } else {
        int size = sceIoLseek32(fd, 0, PSP_SEEK_END);
        if (size <= 0) goto e;
        if (size > 127) size = 127;
        sceIoLseek32(fd, 0, PSP_SEEK_SET);
        char buf[size+1];
        const int term = sceIoRead(fd, buf, size);
        sceIoClose(fd);
        fd = -1;
        if (term != size) return -1;
        buf[size] = 0;
        for (int i = 0; i < term && i < 127; i++) {
            ssid[i] = buf[i];
            if (ssid[i] == '\n' || ssid[i] == 0) {
                ssid[i] = 0;
                break;
            }
        }
    }
    for (short net = 1; netThid >= 0 && net < 100; net++) {
        if (join_network(net, fd, ssid[0] == 0 ? NULL : ssid) == 1) {
            if (fd > 0) sceIoClose(fd);
            return net;
        }
    }
    e: if (fd > 0) sceIoClose(fd);
    return -1;
}

void module_setup_net() {
    sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
    sceUtilityLoadNetModule(PSP_NET_MODULE_INET);

    sceNetInit(128 * 1024, 42, 4 * 1024, 42, 4 * 1024);
	sceNetInetInit();
	sceNetApctlInit(0x8000, 48);
}

netgateway module_find_server() {
    int state = 0;
    if (sceNetApctlGetState(&state) == 0 && state == 4) {
        union SceNetApctlInfo info;
        if (sceNetApctlGetInfo(PSP_NET_APCTL_INFO_GATEWAY, &info) == 0) {
            netgateway gateway;
            memcpy_c(gateway.gateway, info.gateway, 16);
            gateway.gateway[15] = 0;
            return gateway;
        }
    }
    return (netgateway) {""};
}

#define LEBE(x) ((unsigned short)((((x) & 0x00FF) << 8) | (((x) & 0xFF00) >> 8)))
int module_connect_server(const char* gateway) {
    const unsigned short port = 52380;

    struct sockaddr_in server_addr;
    memset_c(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = LEBE(port);

    sceNetInetInetPton(AF_INET, gateway, &server_addr.sin_addr);

    while (netThid >= 0) {
        int state = 0;
        if (sceNetApctlGetState(&state) != 0 || state != 4) return -1;

        const int sock = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
        if (sock < 0) {
            sceKernelDelayThreadCB(100000);
            continue;
        }
        if (sceNetInetConnect(sock, (struct sockaddr *) &server_addr, sizeof(server_addr)) == 0) return sock;
        sceNetInetClose(sock);
        if (sceNetApctlGetState(&state) != 0 || state != 4) return -1;
        sceKernelDelayThreadCB(1000000);
    }

    return -1;
}

#define LASTRECV_TIMEOUT 30000000
void module_handle_server(const int sock) {
    Pck pkt;
    size_t offset = 0;
    const char msg = '\n';

    SceUInt lastRecv = sceKernelGetSystemTimeLow();
    SceUInt lastSend = lastRecv;

    while (netThid >= 0) {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(sock, &readfds);

        SceNetInetTimeval tv = {0, 50 * 1000};
        const int sel = sceNetInetSelect(sock + 1, &readfds, NULL, NULL, &tv);
        if (sel < 0) break;

        const SceUInt now = sceKernelGetSystemTimeLow();

        if (sel > 0 && FD_ISSET(sock, &readfds)) {
            const int bytes = sceNetInetRecv(sock, (char *)&pkt + offset, sizeof(Pck) - offset, 0);
            if (bytes <= 0) break;

            lastRecv = now;
            offset += bytes;

            if (offset == sizeof(Pck)) {
                mutexLock(&gpsLock);
                tcpData = pkt;
                mutexUnlock(&gpsLock);
                offset = 0;
            }
        } else if ((now - lastRecv) >= LASTRECV_TIMEOUT) break;

        if ((now - lastSend) >= 200000) {
            if (sceNetInetSend(sock, &msg, 1, 0) <= 0) break;
            lastSend = now;
        }
    }
}

int module_net_thread(SceSize, void *) {
    module_setup_net();
    const short net = module_find_net();
    if (net < 0) goto done;

    selectedNetwork = net;

    while (netThid >= 0) {
        if (join_network(net, -2, NULL) != 1) break;

        const netgateway netg = module_find_server();
        if (netg.gateway[0] == 0) {
            sceKernelDelayThreadCB(10000);
            continue;
        }

        const int sock = module_connect_server(netg.gateway);
        if (sock >= 0) {
            module_handle_server(sock);
            sceNetInetClose(sock);
        }
    }

    done:
    selectedNetwork = -1;
    netThid = -1;
    sceNetApctlTerm();
    sceNetInetTerm();
    sceNetTerm();
    sceUtilityUnloadNetModule(PSP_NET_MODULE_COMMON);
    sceUtilityUnloadNetModule(PSP_NET_MODULE_INET);
    sceKernelExitDeleteThread(0);
    return 0;
}

void module_net_setup() {
    if (netThid >= 0) return;
    const SceUID thid = sceKernelCreateThread("gpse_nt", module_net_thread, 0x17, 1024 * 128, PSP_THREAD_ATTR_USER, NULL);
    if (thid >= 0) {
        netThid = thid;
        sceKernelStartThread(thid, 0, NULL);
    }
}

void module_net_close() {
    selectedNetwork = -1;
    const SceUID thread = netThid;
    netThid = -1;
    if (thread >= 0) {
        SceUInt max = 1000000;
        sceKernelWaitThreadEndCB(thread, &max);
    }
}
