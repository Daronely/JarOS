/*
 * JarOS 0.3.0 - Kernel COM1 serial logging.
 */
#ifndef JAROS_KSERIAL_H
#define JAROS_KSERIAL_H

/* printf-style log line to COM1 (the machine readable boot/console log) */
void klog(const char *fmt, ...);
/* raw write (no formatting) */
void serial_write(const char *s);

#endif /* JAROS_KSERIAL_H */
