// Root is allowed only for live installer startup, before the HTTP bind.
#include <stdint.h>
#include <string.h>
#include <unistd.h>
uint8_t hemlin_srv_installer(void);
uint64_t hemlin_srv_start(int);
uint32_t hemlin_srv_tick(uint64_t);
void hemlin_srv_stop(uint64_t);
int main(int argc,char **argv) {
    if (argc==2 && !strcmp(argv[1],"--installer")) {
        if (hemlin_srv_installer()) return 1;
    } else if (argc!=1) return 1;
    if (!getuid() || !geteuid()) return 1;
    uint64_t server = hemlin_srv_start(8199);
    if (!server) return 1;
    while (hemlin_srv_tick(server)) {}
    hemlin_srv_stop(server);
    return 0;
}
