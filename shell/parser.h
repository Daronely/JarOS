/*
 * JarOS 0.4.1 - Shell command line parser.
 */
#ifndef JAROS_PARSER_H
#define JAROS_PARSER_H

#define JAROS_MAX_ARGS 16

/* Tokenises `line` in place into argv (pointers into the line buffer).
 * Returns argc. */
int parse_line(char *line, char *argv[], int max_args);

/* copies the argument part (after argv[0]) back into `out`, single
 * spaced - used by `echo` to keep the user's text readable */
void parse_join(char *const argv[], int argc, char *out, int outsz);

#endif /* JAROS_PARSER_H */
