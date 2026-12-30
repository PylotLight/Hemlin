// Static x86_64 entry point for the Hemlin HTTP host. No privileged worker.
#include <stdint.h>
uint64_t hemlin_srv_start(int);
uint32_t hemlin_srv_tick(uint64_t);
void hemlin_srv_stop(uint64_t);
int main(void) {
    uint64_t server = hemlin_srv_start(8199);
    if (!server) return 1;
    while (hemlin_srv_tick(server)) {}
    hemlin_srv_stop(server);
    return 0;
}
