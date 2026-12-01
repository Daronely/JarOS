/*
 * JarOS 0.2.0 - Shell command history (in-memory ring).
 *
 * The ring buffer is allocated from the kernel heap, so the feature is a
 * real consumer of the JarOS memory manager. Live mode is volatile by
 * design: power off and the state is gone.
 */
#include "history.h"
#include <stddef.h>

static struct command_history *hist;

void history_init(struct command_history *h)
{
    hist = h;
    for (int i = 0; i < JAROS_HISTORY_MAX; i++)
        for (int j = 0; j < JAROS_HISTORY_LINE; j++)
            h->lines[i][j] = 0;
    h->count = 0;
    h->newest = 0;
}

int history_push(struct command_history *h, const char *line)
{
    if (!line)
        return -1;

    int len = 0;
    while (line[len] && len < JAROS_HISTORY_LINE - 1)
        len++;
    if (len == 0)
        return -1;

    /* skip consecutive duplicates */
    if (h->count > 0) {
        int last = (h->newest - 1 + JAROS_HISTORY_MAX) % JAROS_HISTORY_MAX;
        int i = 0;
        while (i < len && h->lines[last][i] == line[i])
            i++;
        if (i == len && h->lines[last][i] == 0)
            return -1;
    }

    int slot = h->newest;
    for (int i = 0; i < len; i++)
        h->lines[slot][i] = line[i];
    h->lines[slot][len] = 0;

    h->newest = (h->newest + 1) % JAROS_HISTORY_MAX;
    h->count++;
    return 0;
}

const char *history_get(struct command_history *h, int pos)
{
    if (pos < 0)
        return NULL;
    int avail = h->count < JAROS_HISTORY_MAX ? h->count : JAROS_HISTORY_MAX;
    if (pos >= avail)
        return NULL;
    int idx = (h->newest - 1 - pos + JAROS_HISTORY_MAX * 2) % JAROS_HISTORY_MAX;
    return h->lines[idx];
}

int history_count(const struct command_history *h)
{
    return h->count;
}
