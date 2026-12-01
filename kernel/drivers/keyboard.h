/*
 * JarOS 0.2.0 - PS/2 keyboard driver.
 */
#ifndef JAROS_KEYBOARD_H
#define JAROS_KEYBOARD_H

/* special (non-ASCII) key codes */
#define KKEY_UP     (-1)
#define KKEY_DOWN   (-2)
#define KKEY_LEFT   (-3)
#define KKEY_RIGHT  (-4)
#define KKEY_HOME   (-5)
#define KKEY_END    (-6)
#define KKEY_DELETE (-7)

void kbd_init(void);
void kbd_irq(void);                    /* called from the IRQ1 dispatcher */

int kbd_available(void);               /* number of pending keys */
int kbd_getkey(void);                  /* blocking read; ASCII or KKEY_* */

#endif /* JAROS_KEYBOARD_H */
