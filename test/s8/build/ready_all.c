/* Writes the calls of `ready` for test/s8/build/merge.c from the right sides of
   the laws in ready_all.rumor. Each law has one letter for each mesh, `o` for no
   and `i` for yes, and the last one is for a mesh that is `over`. The key of
   edge 3 changes first. The addresses are those of ready.ir. */
#include <stdio.h>
#include <string.h>

enum { LINE = 1024, EDGES = 4, LAWS = 2 * EDGES, MESHES = 81, ANSWERS = MESHES + 1 };
enum { AT_SUB = 8, AT_MESH = 9, AT_OVER = 13, AT_EDGE = 23, AT_ANSWER = 24 };

static void one_call(int law, int mesh, int yes)
{
    int place = MESHES, edge;
    printf("test sub_%d_edge_%d_mesh_%d\n", law / EDGES, law % EDGES, mesh);
    printf("poke %d 1 %d\n", AT_SUB, law / EDGES);
    for (edge = 0; edge < EDGES; edge++) {
        place /= 3;
        printf("poke %d 1 %d\n", AT_MESH + edge, mesh < MESHES ? mesh / place % 3 : 0);
    }
    printf("poke %d 1 %d\n", AT_OVER, mesh == MESHES);
    printf("poke %d 1 %d\n", AT_EDGE, law % EDGES);
    printf("call ready\npeek %d 1\nwant 0 %d\n", AT_ANSWER, yes);
}

/* The letters of one line. A word of one letter is an answer. */
static int answers(int law, int count, char *line)
{
    char *word = strtok(line, " ()\n");
    for (; word != NULL; word = strtok(NULL, " ()\n")) {
        int yes = strcmp(word, "i") == 0;
        if (!yes && strcmp(word, "o") != 0)
            continue;
        if (count < ANSWERS)
            one_call(law, count, yes);
        count++;
    }
    return count;
}

static int wrong(const char *what, int law)
{
    fprintf(stderr, "wrong: %s, law %d\n", what, law);
    return 1;
}

int main(int argc, char **argv)
{
    static char line[LINE], name[LINE];
    FILE *in = argc == 2 ? fopen(argv[1], "r") : NULL;
    int law = -1, count = ANSWERS;
    if (in == NULL)
        return wrong("the file of the laws", law);
    printf("pages 1\n");
    while (fgets(line, sizeof line, in) != NULL) {
        if (strncmp(line, "law ", 4) == 0) {
            if (count != ANSWERS)
                return wrong("the number of answers", law);
            law++;
            count = 0;
            snprintf(name, sizeof name, "law sub_%d_edge_%d : Path Answers (answers %s %d) ", law / EDGES, law % EDGES,
                     law / EDGES ? "true" : "false", law % EDGES);
            if (law >= LAWS || strncmp(line, name, strlen(name)) != 0)
                return wrong("the order of the laws", law);
        }
        if (law >= 0 && strncmp(line, "--", 2) != 0)
            count = answers(law, count, line);
    }
    if (ferror(in) || law != LAWS - 1 || count != ANSWERS)
        return wrong("the end of the file", law);
    return fclose(in) != 0 || fflush(stdout) != 0;
}
