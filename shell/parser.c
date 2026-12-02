/*
 * JarOS 0.4.1 - Shell command line parser.
 *
 * Simple whitespace tokeniser: no quoting magic, transparent behaviour.
 */
#include "parser.h"

int parse_line(char *line, char *argv[], int max_args)
{
    int argc = 0;
    char *p = line;

    while (*p) {
        while (*p == ' ' || *p == '\t')
            *p++ = 0;
        if (!*p)
            break;
        if (argc < max_args)
            argv[argc++] = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
    }
    argv[argc] = (char *)0;
    return argc;
}

void parse_join(char *const argv[], int argc, char *out, int outsz)
{
    if (!out || outsz <= 0)
        return;
    int o = 0;
    for (int i = 1; i < argc && o < outsz - 1; i++) {
        if (i > 1 && o < outsz - 1)
            out[o++] = ' ';
        for (const char *p = argv[i]; *p && o < outsz - 1; p++)
            out[o++] = *p;
    }
    out[o] = 0;
}
