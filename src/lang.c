#include <string.h>
#include "lang.h"
#include "platform.h"

const char *const lang_code[LANG_COUNT] = { "auto", "de", "en" };
static int cur = LANG_DE;

static const struct { const char *de, *en; } tab[] = {
    /* Zustaende */
    { "An", "On" }, { "Aus", "Off" }, { "Offen", "Open" }, { "Zu", "Closed" },
    { "Fehlt noch", "Not set up" }, { "Öffnet …", "Opening …" }, { "Schließt …", "Closing …" },
    { "%.0f %% offen", "%.0f %% open" }, { "Soll %.1f °C", "Set to %.1f °C" }, { "Soll", "Target" },
    { "Entriegelt", "Unlocked" }, { "Verriegelt", "Locked" }, { "Drücken", "Press" },
    { "Läuft", "Running" }, { "Starten", "Start" }, { "Bewegung", "Motion" }, { "Ruhig", "Clear" },
    { "Da", "Home" }, { "Weg", "Away" }, { "Nass", "Wet" }, { "Trocken", "Dry" },
    { "Rauch!", "Smoke!" }, { "Alles gut", "All clear" }, { "Aktiv", "Active" },
    { "%d an", "%d on" }, { "Alles aus", "All off" }, { "Alle aus", "All off" },
    { "Schaltet ein …", "Turning on …" }, { "Schaltet aus …", "Turning off …" },
    { "Schaltet …", "Working …" }, { "Sicher?", "Sure?" }, { "Nochmal tippen", "Tap again" },
    { "Gute Luft", "Good air" }, { "Bitte lüften", "Open a window" }, { "Dringend lüften", "Air out now" },
    /* Meldungen */
    { "%s hat nicht reagiert", "%s did not respond" },
    { "Zu viele Befehle auf einmal", "Too many commands at once" },
    { "Keine Verbindung – nicht geschaltet", "No connection – nothing switched" },
    { "%s ist gerade offline", "%s is offline" },
    { "%s ist noch nicht eingerichtet", "%s is not set up yet" },
    { "Diese Heizung hat gerade keinen Sollwert", "This thermostat has no target right now" },
    { "Nicht geschaltet: %s", "Not switched: %s" },
    { "Noch keine Dashboards", "No dashboards yet" },
    { "Oben rechts auf das Zahnrad tippen oder START drücken.", "Tap the gear at the top right or press START." },
    /* Datum */
    { "Sonntag", "Sunday" }, { "Montag", "Monday" }, { "Dienstag", "Tuesday" }, { "Mittwoch", "Wednesday" },
    { "Donnerstag", "Thursday" }, { "Freitag", "Friday" }, { "Samstag", "Saturday" },
    { "Jan.", "Jan" }, { "Feb.", "Feb" }, { "März", "Mar" }, { "Apr.", "Apr" }, { "Mai", "May" },
    { "Juni", "Jun" }, { "Juli", "Jul" }, { "Aug.", "Aug" }, { "Sep.", "Sep" }, { "Okt.", "Oct" },
    { "Nov.", "Nov" }, { "Dez.", "Dec" },
    /* Verbindung */
    { "Home Assistant antwortet nicht", "Home Assistant is not responding" },
    { "Home Assistant nicht erreichbar", "Cannot reach Home Assistant" },
    { "Adresse nicht gefunden", "Address not found" },
    { "Token wird abgelehnt", "Token was rejected" },
    { "Home Assistant meldet Fehler %ld", "Home Assistant reports error %ld" },
    { "Unerwartete Antwort von Home Assistant", "Unexpected reply from Home Assistant" },
    { "Verbunden", "Connected" }, { "Nicht eingerichtet", "Not set up" }, { "Verbinde …", "Connecting …" },
    /* Gruppen neuer Dashboards */
    { "Klima", "Climate" }, { "Beleuchtung", "Lights" }, { "Rollos", "Covers" }, { "Steckdosen", "Switches" },
    { "Szenen", "Scenes" }, { "Fenster & Türen", "Windows & doors" }, { "Geräte", "Devices" },
    { "Werte", "Sensors" },
    /* Einstellungen */
    { "Einstellungen", "Settings" },
    { "Automatisch", "Automatic" },
    { "Dashboards konnten nicht gespeichert werden", "Could not save the dashboards" },
    { "Einstellungen konnten nicht gespeichert werden", "Could not save the settings" },
    { "Tastatur ließ sich nicht öffnen", "Could not open the keyboard" },
    { "Mehr Dashboards gehen nicht", "No more dashboards possible" },
    { "Erst die Verbindung einrichten.", "Set up the connection first." },
    { "Geräte konnten nicht gelesen werden.", "Could not read the devices." },
    { "Geräte konnten nicht gelesen werden", "Could not read the devices" },
    { "Nochmal versuchen", "Try again" }, { "Geräte werden gelesen …", "Reading devices …" },
    { "%d Dashboard angelegt", "%d dashboard created" }, { "%d Dashboards angelegt", "%d dashboards created" },
    { "Keine neuen Räume gefunden", "No new rooms found" },
    { "Verbindung zu Home Assistant", "Home Assistant connection" },
    { "Verbunden! Wie möchtest du anfangen?", "Connected! How would you like to start?" },
    { "Dashboards automatisch aus Räumen anlegen", "Create dashboards from rooms automatically" },
    { "Leer anfangen und selbst zusammenstellen", "Start empty and choose devices myself" },
    { "Geräte neu einlesen", "Read devices again" }, { "Läuft …", "Working …" },
    { "Wischen oder L / R: Dashboard wechseln     START: Einstellungen     X: schalten",
      "Swipe or L / R: change dashboard     START: settings     X: switch" },
    { "Rollos und Heizung mit Tasten: Dreieck auf/wärmer, Quadrat zu/kälter",
      "Covers and heating with buttons: triangle open/warmer, square close/cooler" },
    { "Verbindung", "Connection" },
    { "Willkommen – Verbindung einrichten", "Welcome – set up the connection" },
    { "Adresse", "Address" }, { "z. B. 192.168.1.10:8123", "e.g. 192.168.1.10:8123" },
    { "IP-Adresse von Home Assistant", "Home Assistant IP address" },
    { "Bitte die IP-Adresse eingeben, z. B. 192.168.1.10:8123",
      "Please enter the IP address, e.g. 192.168.1.10:8123" },
    { "https:// geht noch nicht, bitte http:// nehmen, z. B. 192.168.1.10:8123",
      "https:// does not work yet, please use http://, e.g. 192.168.1.10:8123" },
    { "https:// geht noch nicht, bitte http://", "https:// not supported yet, use http://" },
    { "Gesetzt (%d Zeichen)", "Set (%d characters)" }, { "Fehlt", "Missing" },
    { "Zugriffstoken eintippen", "Type in the access token" },
    { "Langlebiges Zugriffstoken", "Long-lived access token" },
    { "Bequemer: am Handy oder Computer eingeben", "Easier: enter it on your phone or computer" },
    { "Webseite konnte nicht gestartet werden", "Could not start the web page" },
    { "alle %d Sekunden", "every %d seconds" }, { "Aktualisieren", "Refresh" },
    { "Token erstellen: in Home Assistant auf Profil, Sicherheit, Langlebige Zugriffstoken.",
      "To create a token: in Home Assistant open Profile, Security, Long-lived access tokens." },
    { "Am Handy oder Computer eingeben", "Enter on your phone or computer" },
    { "Im selben WLAN diese Seite im Browser öffnen:", "On the same Wi-Fi, open this page in a browser:" },
    { "und dort diesen Code eingeben:", "and enter this code there:" },
    { "Die Übertragung ist unverschlüsselt – nur im eigenen WLAN benutzen.",
      "The transfer is not encrypted – only use it on your own Wi-Fi." },
    { "Zugangsdaten empfangen", "Login details received" },
    { "Neues Dashboard aus einem Raum", "New dashboard from a room" },
    { "Neues leeres Dashboard", "New empty dashboard" }, { "Name des Dashboards", "Dashboard name" },
    { "Seite %d von %d", "Page %d of %d" }, { "%d Kacheln", "%d tiles" }, { "Raum wählen", "Choose a room" },
    { "Alle fehlenden Räume", "All missing rooms" }, { "Gibt es schon", "Already exists" },
    { "In diesem Raum gibt es nichts Passendes", "Nothing suitable in this room" },
    { "In Home Assistant sind noch keine Geräte einem Raum zugeordnet.",
      "No devices are assigned to an area in Home Assistant yet." },
    { "Geräte auswählen", "Choose devices" }, { "Kacheln bearbeiten", "Edit tiles" },
    { "Umbenennen", "Rename" }, { "Symbol", "Icon" }, { "Platz %d von %d", "Position %d of %d" },
    { "Weiter nach vorn", "Move forward" }, { "Weiter nach hinten", "Move back" },
    { "Dashboard löschen", "Delete dashboard" }, { "Symbol wählen", "Choose an icon" },
    { "Gewählt", "Selected" }, { "Geräte aus …", "Devices from …" }, { "Dieser Raum", "This room" },
    { "Ohne Raum", "No room" }, { "Auf dem Dashboard", "On the dashboard" },
    { "Auf diesem Dashboard ist kein Platz mehr", "This dashboard is full" },
    { "Klein", "Small" }, { "Breit", "Wide" }, { "Hoch", "Tall" }, { "Groß", "Large" },
    { "Noch leer – zuerst Geräte auswählen.", "Still empty – choose devices first." },
    { "Wie in Home Assistant", "Same as Home Assistant" },
    { "Name (leer = wie in Home Assistant)", "Name (empty = same as Home Assistant)" },
    { "Größe", "Size" }, { "Vor dem Schalten nachfragen", "Ask before switching" },
    { "Immer", "Always" }, { "Nur beim Ausschalten", "Only when turning off" },
    { "Ja", "Yes" }, { "Nein", "No" }, { "Nur anzeigen, nicht schalten", "Display only, no switching" },
    { "Braucht lange zum Schalten", "Takes long to switch" },
    { "Überschrift der Gruppe", "Group heading" }, { "Vom Dashboard entfernen", "Remove from dashboard" },
    { "Eingang: nur einer der Gruppe ist aktiv", "Input: only one in the group is active" },
    { "Als Gauge anzeigen", "Show as gauge" }, { "Skala von", "Scale from" }, { "Skala bis", "Scale to" },
    { "Farben", "Colours" }, { "Eigene", "Custom" }, { "Einfarbig", "Single colour" },
    { "Hoch ist gut", "High is good" }, { "Hoch ist schlecht", "High is bad" },
    { "Das passt nicht zusammen", "These values do not fit" },
    { "Löschen: Zeile lange drücken.     Reihenfolge ändern: rechts am Griff ziehen.",
      "Delete: press and hold a row.     Reorder: drag the handle on the right." },
    { "%s löschen?", "Delete %s?" }, { "Ja, löschen", "Yes, delete" }, { "Abbrechen", "Cancel" },
    { "Gelöscht wird nur die Ansicht auf der Vita. In Home Assistant ändert sich nichts.",
      "This only deletes the view on the Vita. Nothing changes in Home Assistant." },
    { "%d Geräte gelesen", "%d devices read" },
    { "Standby im Akkubetrieb", "Standby on battery" }, { "nach %d min", "after %d min" }, { "Nie", "Never" },
    /* Webseite */
    { "Code auf der Vita", "Code shown on the Vita" }, { "Zugriffstoken", "Access token" },
    { "In Home Assistant: Profil &rarr; Sicherheit &rarr; Langlebige Zugriffstoken",
      "In Home Assistant: Profile &rarr; Security &rarr; Long-lived access tokens" },
    { "An die Vita senden", "Send to the Vita" },
    { "Zu viele Versuche. Bitte auf der Vita neu öffnen.", "Too many attempts. Please reopen this on the Vita." },
    { "Der Code stimmt nicht.", "The code is wrong." },
    { "Adresse und Token werden gebraucht.", "Address and token are required." },
    { "Gesendet. Weiter geht es auf der Vita.", "Sent. Continue on the Vita." },
};
#define NTAB (sizeof(tab) / sizeof(tab[0]))

void lang_set(int l)
{
    if (l == LANG_AUTO) l = plat_german() ? LANG_DE : LANG_EN;
    cur = l;
}

int lang_de(void) { return cur == LANG_DE; }

const char *T(const char *de)
{
    if (cur == LANG_DE) return de;
    for (size_t i = 0; i < NTAB; i++) if (!strcmp(tab[i].de, de)) return tab[i].en;
    return de;
}

int lang_same(const char *text, const char *de)
{
    if (!strcmp(text, de)) return 1;
    for (size_t i = 0; i < NTAB; i++) if (!strcmp(tab[i].de, de)) return !strcmp(tab[i].en, text);
    return 0;
}
