/* Export some stores in one process. The state of an export that ended or was
   refused must not change the next one. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "export.h"

static int gives(const char *store, const char *folder, const char *code)
{
    ExportCounts counts;
    Diagnostic error;
    Status status = store_export(store, folder, &counts, &error);
    const char *got = error.fault != NULL ? error.fault->code : "no fault";
    int same = code == NULL
        ? status == ACCEPTED && error.fault == NULL && counts.modules != 0 && counts.items != 0
        : status == REFUSED && strcmp(got, code) == 0 && counts.modules == 0 && counts.items == 0;
    if (!same)
        fprintf(stderr, "%s failed (%s)\n", folder, got);
    return same;
}

int main(int argc, char **argv)
{
    if (argc != 2 || chdir(argv[1]) != 0)
        return 2;
    return !(gives("export-more.ok.db", "export-twice.ok.first", NULL)
        && gives("export-more.ok.db", "export-twice.ok.second", NULL)
        && gives("export-ambiguous.ok.db", "export-twice.ok.no", "EXPORT_AMBIGUOUS")
        && gives("export.db", "export-twice.ok.other", NULL)
        && gives("export-more.ok.db", "export-twice.ok.last", NULL));
}
