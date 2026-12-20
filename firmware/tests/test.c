/* Runs all PC tests. Start it with: sh tests/run.sh */
#include "check.h"

int checks_done;
int checks_failed;

void test_crsf(void);
void test_control(void);

int main(void)
{
    test_crsf();
    test_control();
    printf("%d checks, %d failed\n", checks_done, checks_failed);
    return checks_failed != 0;
}
