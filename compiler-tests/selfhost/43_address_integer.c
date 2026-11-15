// EXPECT: 0
// SELF_CONTAINED
int main(void)
{
    int value = 17;
    char byte = 3;
    int *pointer = &value;
    char *bytes = &byte;
    unsigned long address = (unsigned long)&value;
    if (address != (unsigned long)pointer) return 1;
    if ((unsigned long)&byte != (unsigned long)bytes) return 2;
    if (*(int *)address != 17) return 3;
    return 0;
}
void __tlibc_start(void)
{
    int status = main();
    __asm__ __volatile__("syscall" : : "a"(60), "D"(status) : "rcx", "r11", "memory");
}
