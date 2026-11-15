// EXPECT: 0
// SELF_CONTAINED
int main(void)
{
    int count = 0;
    int conditions = 0;
    do {
        ++count;
        if (count > 10) return 1;
        continue;
    } while (++conditions < 3);
    if (count != 3 || conditions != 3) return 2;
    return 0;
}
void __tlibc_start(void)
{
    int status = main();
    __asm__ __volatile__("syscall" : : "a"(60), "D"(status) : "rcx", "r11", "memory");
}
