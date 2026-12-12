/* Sprachen. Im Code steht der deutsche Text, T() liefert die eingestellte Sprache.
 * tools/check_lang.py prueft, ob jeder Text uebersetzt ist. */
#ifndef LANG_H
#define LANG_H
enum { LANG_AUTO, LANG_DE, LANG_EN, LANG_COUNT };
extern const char *const lang_code[LANG_COUNT];   /* "auto", "de", "en" */
void lang_set(int l);                             /* LANG_AUTO: Sprache der Konsole */
int  lang_de(void);
const char *T(const char *de) __attribute__((format_arg(1)));
int  lang_same(const char *text, const char *de); /* text ist de in irgendeiner Sprache */
#endif
