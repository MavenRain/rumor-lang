/* Run the reader with a known exit code and stand in for both engines.
   The module name must reach the engine as one argument. */
#define main run_tests
#include "engines.c"
#undef main

int main(int argc, char **argv)
{
    char module[] = "module with spaces";
    int i;
    if (argc == 3 && argv[1][0] != '-') {
        char *args[] = { argv[0], module, argv[1], argv[0], argv[0], NULL };
        return run_tests(5, args) != atoi(argv[2]);
    }
    if (argc == 5 && strcmp(argv[1], "run") == 0 &&
        strcmp(argv[2], "--invoke") == 0 && strcmp(argv[3], "numbers_17") == 0 &&
        strcmp(argv[4], module) == 0) {
        for (i = 1; i <= 17; i++)
            printf("%d\n", i);
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--run-export=numbers_17") == 0 &&
        strcmp(argv[2], module) == 0) {
        printf("numbers_17() =>");
        for (i = 1; i <= 17; i++)
            printf(" i32:%d,", i);
        puts("");
        return 0;
    }
    return 1;
}
