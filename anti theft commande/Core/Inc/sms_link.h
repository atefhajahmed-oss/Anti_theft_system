#ifndef SMS_LINK_H
#define SMS_LINK_H
#include <stdbool.h>

/* Envoi d'un SMS (texte ASCII, 160 caracteres max). Bloquant : jusqu'a ~30 s.
   Avec FEATURE_SIM = 0 : le SMS est seulement affiche ("[SMS-OFF]") et renvoie true. */
bool sms_send(const char *number, const char *text);

/* Recupere un SMS recu (expediteur + 1re ligne du texte). true si un SMS etait en attente. */
bool sms_receive(char *from, int from_size, char *text, int text_size);
#endif
