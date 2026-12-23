/* Run in build/s1, with a readable file named --check. */
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

/* No reader exists when langc starts, even if the parent ignores SIGPIPE. */
static int closed_pipe(void)
{
    int fd[2];
    return pipe(fd) == 0 && close(fd[0]) == 0
        && dup2(fd[1], STDOUT_FILENO) == STDOUT_FILENO && close(fd[1]) == 0
        && signal(SIGPIPE, SIG_DFL) != SIG_ERR;
}

static int exits_two(const char *file, int broken)
{
    int status;
    pid_t child = fork();
    if (child < 0)
        return 0;
    if (child == 0) {
        if (!broken || closed_pipe())
            execl("../langc", "langc", "fmt", file, (char *)NULL);
        _exit(125);
    }
    return waitpid(child, &status, 0) == child
        && WIFEXITED(status) && WEXITSTATUS(status) == 2;
}

int main(int argc, char **argv)
{
    int usage, output;
    if (argc != 2 || chdir(argv[1]) != 0)
        return 1;
    usage = exits_two("--check", 0);
    output = exits_two("./--check", 1);
    if (!usage)
        fputs("missing fmt operand did not give exit 2\n", stderr);
    if (!output)
        fputs("closed output pipe did not give exit 2\n", stderr);
    return !usage || !output;
}
