/*
 * JarOS 0.4.0 - Shell command history.
 */
#ifndef JAROS_HISTORY_H
#define JAROS_HISTORY_H

#define JAROS_HISTORY_MAX 32
#define JAROS_HISTORY_LINE 128

struct command_history {
    char lines[JAROS_HISTORY_MAX][JAROS_HISTORY_LINE];
    int count;      /* total valid entries (may exceed JAROS_HISTORY_MAX) */
    int newest;      /* index one past the newest entry */
};

void history_init(struct command_history *h);
/* returns 0 on success, -1 when the line is empty or a duplicate of the
 * newest entry */
int history_push(struct command_history *h, const char *line);
/* pos 0 = newest, 1 = one older ...; NULL when out of range */
const char *history_get(struct command_history *h, int pos);
int history_count(const struct command_history *h);

#endif /* JAROS_HISTORY_H */
