/*
 * JarOS 0.3.0 - Shell command table.
 */
#ifndef JAROS_COMMANDS_H
#define JAROS_COMMANDS_H

/* Execute one command. `raw` is the complete input line (for echo). */
void commands_dispatch(int argc, char *argv[], const char *raw);

/* helpers shared with the shell */
extern struct command_history *shell_history(void);

#endif /* JAROS_COMMANDS_H */
