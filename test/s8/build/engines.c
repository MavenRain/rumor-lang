/* Test code. `engines MODULE CALLS WASMTIME WASM_INTERP`: runs each test of the
   file CALLS (see merge.c) in both engines, each time in a new instance, and
   compares all results with the line `want` of the test. A line `want` with more
   than RESULTS numbers is an error of the file, with exit code 2. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

enum { LINE = 1024, RESULTS = 17, OUTPUT = 65536 };
static const char spaces[] = " \t\r\n\v\f";

/* Wasmtime prints signed words. The interpreter prints unsigned words
   with an i32 prefix. Count one extra word to detect a long answer. */
static int numbers(const char *text, int prefix, uint32_t got[RESULTS + 1])
{
    int count = 0;
    while (count <= RESULTS) {
        char *end;
        long long value;
        text += strspn(text, spaces);
        if (*text == 0)
            break;
        if (prefix) {
            if (strncmp(text, "i32:", 4) != 0)
                return -1;
            text += 4;
        }
        value = strtoll(text, &end, 10);
        if (end == text || value < INT32_MIN || value > UINT32_MAX)
            return -1;
        got[count++] = (uint32_t)value;
        if (prefix && *end == ',')
            end++;
        else if (*end != 0 && strchr(spaces, *end) == NULL)
            return -1;
        text = end;
    }
    return count;
}

/* Send the module, the engine path and the test name as separate arguments.
   Wasmtime warns on stderr about every result, even for a good test. */
static int run(char **args, int quiet, char text[OUTPUT])
{
    int fd[2], status, complete = 0;
    pid_t pid, done;
    size_t len = 0;
    text[0] = 0;
    if (pipe(fd) != 0)
        return 0;
    pid = fork();
    if (pid == 0) {
        close(fd[0]);
        if (dup2(fd[1], STDOUT_FILENO) < 0 ||
            (quiet && freopen("/dev/null", "w", stderr) == NULL))
            _exit(1);
        close(fd[1]);
        execvp(args[0], args);
        _exit(1);
    }
    close(fd[1]);
    if (pid < 0) {
        close(fd[0]);
        return 0;
    }
    while (len < OUTPUT - 1) {
        const ssize_t size = read(fd[0], text + len, OUTPUT - 1 - len);
        if (size < 0 && errno == EINTR)
            continue;
        if (size <= 0) {
            complete = size == 0;
            break;
        }
        len += (size_t)size;
    }
    text[len] = 0;
    close(fd[0]);
    do {
        done = waitpid(pid, &status, 0);
    } while (done < 0 && errno == EINTR);
    return complete && done == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static int agrees(char **args, int prefix, const char *want, const uint32_t *wanted, int all)
{
    static char text[OUTPUT];
    uint32_t got[RESULTS + 1];
    const int ran = run(args, !prefix, text);
    const char *values = prefix ? strstr(text, "=>") : text;
    if (ran && values != NULL && numbers(values + (prefix ? 2 : 0), prefix, got) == all &&
        memcmp(got, wanted, (size_t)all * sizeof *got) == 0)
        return 1;
    printf("wrong:");
    while (*args != NULL)
        printf(" %s", *args++);
    printf("\n  wants%s  gives %s\n", want, text);
    return 0;
}

int main(int argc, char **argv)
{
    static char buffer[LINE], name[LINE], option[LINE + sizeof "--run-export="];
    FILE *calls = argc == 5 ? fopen(argv[2], "r") : NULL;
    uint32_t wanted[RESULTS + 1];
    int tests = 0, wrong = 0, waiting = 0;
    if (calls == NULL)
        return 1;
    while (fgets(buffer, LINE, calls) != NULL) {
        const char *line = buffer + strspn(buffer, spaces);
        int all;
        char extra;
        char *wasmtime[] = { argv[3], "run", "--invoke", name, argv[1], NULL };
        char *interp[] = { argv[4], option, argv[1], NULL };
        if (strchr(buffer, '\n') == NULL && !feof(calls))
            goto bad;
        if (strncmp(line, "test", 4) == 0) {
            if (waiting || strspn(line + 4, spaces) == 0 ||
                sscanf(line + 4, "%1023s %c", name, &extra) != 1)
                goto bad;
            waiting = 1;
        }
        if (strncmp(line, "want", 4) != 0)
            continue;
        all = numbers(line + 4, 0, wanted);
        if (!waiting || strspn(line + 4, spaces) == 0 || all < 1)
            goto bad;
        if (all > RESULTS) {
            fprintf(stderr, "engines: more than %d numbers: %s", RESULTS, line);
            fclose(calls);
            return 2;
        }
        snprintf(option, sizeof option, "--run-export=%s", name);
        wrong += !agrees(wasmtime, 0, line + 4, wanted, all);
        wrong += !agrees(interp, 1, line + 4, wanted, all);
        tests++;
        waiting = 0;
    }
    if (waiting || ferror(calls))
        goto bad;
    if (fclose(calls) != 0)
        return 1;
    printf("s8 %s: %d tests in 2 engines, %d wrong\n", argv[2], tests, wrong);
    return wrong != 0 || tests == 0;

bad:
    fprintf(stderr, "engines: expected a test and one want line with numbers\n");
    fclose(calls);
    return 2;
}
