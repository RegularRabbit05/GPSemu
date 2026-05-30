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

volatile char tryInit;
volatile SceUID netThid;
volatile short selectedNetwork;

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
    } else return 0;

    int stateLast = -1;
    int err = sceNetApctlConnect(idx);
    while (netThid >= 0) {
        int state;
        sceNetApctlGetState(&state);
        if (state > stateLast) stateLast = state;
        if (state == 4) return 1;
        sceKernelDelayThreadCB(50 * 1000);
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
    for (short net = 1; netThid >= 0 && net < 100; net++) if (join_network(net, fd, ssid[0] == 0 ? NULL : ssid) == 1) return net;
    e: if (fd > 0) sceIoClose(fd);
    return -1;
}

int module_event_thread(SceSize, void *) {
    const short prev = selectedNetwork;
    selectedNetwork = -1;
    join_network(prev, -1, NULL);
    if (netThid >= 0) selectedNetwork = prev;

    netThid = -1;
    sceKernelExitDeleteThread(0);
    return 0;
}

void module_event_handler(int, int state, int, int, void *) {
    if (state != PSP_NET_APCTL_STATE_DISCONNECTED || selectedNetwork < 0) return;
    
    netThid = sceKernelCreateThread("gpse_et", module_event_thread, 0x17, 1024 * 8, PSP_THREAD_ATTR_USER, NULL);
    sceKernelStartThread(netThid, 0, NULL);
}

void module_setup_net() {
    sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
    sceUtilityLoadNetModule(PSP_NET_MODULE_INET);

    sceNetInit(128 * 1024, 42, 4 * 1024, 42, 4 * 1024);
	sceNetInetInit();
	sceNetApctlInit(0x8000, 48);
}

netgateway module_find_server() {
    while (tryInit == 1) {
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
        sceKernelDelayThreadCB(10000);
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

    while (tryInit == 1) {
        const int sock = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
        if (sock < 0) {
            sceKernelDelayThreadCB(100000);
            continue;
        }
        if (sceNetInetConnect(sock, (struct sockaddr *) &server_addr, sizeof(server_addr)) == 0) return sock;
        sceNetInetClose(sock);
        sceKernelDelayThreadCB(1000000);
    }

    return -1;
}

void module_handle_server(const int sock) {
    while (tryInit == 1) {
        const char msg = '\n';
        Pck recv = {};
        const int bytes = sceNetInetRecv(sock, &recv, sizeof(Pck), 0);
        
        if (bytes == sizeof(Pck)) {
            mutexLock(&gpsLock);
            tcpData = recv;
            mutexUnlock(&gpsLock);
        }

        for (int i = 0; tryInit == 1 && i < 200; i++) sceKernelDelayThreadCB(1000);
        if (tryInit == 1) sceNetInetSend(sock, &msg, 1, 0);
    }
}

int module_net_thread(SceSize, void *) {    
    module_setup_net();
    const short net = module_find_net();
    if (net < 0) goto done;

    selectedNetwork = net;
    sceNetApctlAddHandler(module_event_handler, NULL);

    const netgateway netg = module_find_server();
    if (netg.gateway[0] == 0) return 0;
    
    const int sock = module_connect_server(netg.gateway);
    if (sock >= 0) {
        module_handle_server(sock);
        sceNetInetClose(sock);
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
    tryInit = 1;
    netThid = sceKernelCreateThread("gpse_nt", module_net_thread, 0x17, 1024 * 128, PSP_THREAD_ATTR_USER, NULL);
    sceKernelStartThread(netThid, 0, NULL);
}

void module_net_close() {
    selectedNetwork = -1;
    const SceUID thread = netThid;
    SceUInt max = 1000000;
    netThid = -1;
    if (thread >= 0) sceKernelWaitThreadEndCB(thread, &max);
}
