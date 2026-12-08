/* Prints what the CPUID instruction reports to Windows programs under Rosetta:
 * vendor, the "hypervisor present" bit, and the hypervisor vendor leaf.
 * Licence managers (FlexNet) use these to decide they are inside a virtual machine. */
#include <stdio.h>
#include <string.h>
#include <cpuid.h>
int main(void)
{
    unsigned a, b, c, d; char v[13] = {0}, h[13] = {0}, brand[49] = {0};
    __cpuid(0, a, b, c, d); memcpy(v, &b, 4); memcpy(v + 4, &d, 4); memcpy(v + 8, &c, 4);
    printf("vendor: %s  max leaf: %#x\n", v, a);
    __cpuid(1, a, b, c, d);
    printf("leaf 1: eax=%08x ecx=%08x edx=%08x  hypervisor bit (ecx[31]) = %u\n", a, c, d, c >> 31);
    __cpuid(0x40000000, a, b, c, d); memcpy(h, &b, 4); memcpy(h + 4, &c, 4); memcpy(h + 8, &d, 4);
    printf("leaf 0x40000000: eax=%08x vendor=\"%s\"\n", a, h);
    __cpuid(0x80000000, a, b, c, d);
    if (a >= 0x80000004) { unsigned *p = (unsigned *)brand; int i;
        for (i = 0; i < 3; i++) __cpuid(0x80000002 + i, p[i*4], p[i*4+1], p[i*4+2], p[i*4+3]);
        printf("brand: %s\n", brand); }
    return 0;
}
