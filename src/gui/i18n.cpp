#include "zoal_atc/gui/i18n.hpp"

#include <cstring>
#include <string_view>
#include <unordered_map>

namespace zoal_atc::gui {

namespace {

struct Row {
  const char *en;
  const char *es;
  const char *fr;
  const char *it;
};

// Every string the panel and the HUD write, in English, Spanish, French and
// Italian. The English is the key and must match the source exactly. A row ending in a
// space is a prefix: "Request " translates "Request FL230" and keeps the rest.
const Row kRows[] = {
    // The mast and the tabs.
    {"Console ", "Consola ", "Console ", "Console "},
    {"Radio Panel", "Panel de radio", "Panneau radio", "Pannello radio"},
    {"Home", "Inicio", "Accueil", "Home"},
    {"Settings", "Ajustes", "Réglages", "Impostazioni"},
    {"connected", "conectada", "connectée", "connessa"},
    {"disconnected", "desconectada", "déconnectée", "disconnessa"},
    {"subscribing", "suscribiendo", "abonnement", "sottoscrizione"},
    {"connected (", "conectada (", "connectée (", "connessa ("},
    {" in flight)", " en curso)", " en cours)", " in corso)"},
    // The mast's word on the plugin's own updates: a prefix, then the version.
    {"New version ", "Nueva versión ", "Nouvelle version ", "Nuova versione "},
    {"Downloading ", "Descargando ", "Téléchargement de ", "Scaricamento di "},
    {"Restart to use ", "Reinicie para usar ", "Redémarrez pour utiliser ", "Riavvia per usare "},
    {"Updated to ", "Actualizado a ", "Mis à jour vers ", "Aggiornato a "},
    {"A newer version of the plugin is out. Turn on Settings, Updates to have it installed for "
     "you, or download it from the plugin's releases page.",
     "Hay una versión más reciente del plugin. Active Ajustes, Actualizaciones para que se "
     "instale sola, o descárguela desde la página de versiones del plugin.",
     "Une version plus récente du plugin est disponible. Activez Réglages, Mises à jour pour "
     "qu'elle s'installe toute seule, ou téléchargez-la depuis la page des versions du plugin.",
     "È disponibile una versione più recente del plugin. Attiva Impostazioni, Aggiornamenti per "
     "farla installare da sola, oppure scaricala dalla pagina delle versioni del plugin."},
    {"The new version is being downloaded in the background.",
     "La nueva versión se está descargando en segundo plano.",
     "La nouvelle version est en cours de téléchargement en arrière-plan.",
     "La nuova versione è in fase di scaricamento in background."},
    {"The new version is installed. X-Plane uses it the next time it starts; this flight goes on "
     "with the version it started with.",
     "La nueva versión está instalada. X-Plane la usará la próxima vez que se inicie; este vuelo "
     "continúa con la versión con la que empezó.",
     "La nouvelle version est installée. X-Plane l'utilisera à son prochain démarrage ; ce vol "
     "continue avec la version avec laquelle il a commencé.",
     "La nuova versione è installata. X-Plane la userà al prossimo avvio; questo volo prosegue "
     "con la versione con cui è iniziato."},
    {"The plugin was updated the last time X-Plane ran.",
     "El plugin se actualizó la última vez que se ejecutó X-Plane.",
     "Le plugin a été mis à jour lors de la dernière utilisation de X-Plane.",
     "Il plugin è stato aggiornato l'ultima volta che X-Plane è stato eseguito."},
    {"Updates", "Actualizaciones", "Mises à jour", "Aggiornamenti"},
    {"Install updates automatically", "Instalar actualizaciones automáticamente",
     "Installer les mises à jour automatiquement", "Installa gli aggiornamenti automaticamente"},
    {"The plugin asks GitHub for its latest release when X-Plane starts and every six hours, and "
     "the mast says when a newer one is out. On, that version is downloaded in the background "
     "and put in place of this one without interrupting the flight; X-Plane uses it the next "
     "time it starts. Off, you are only told.",
     "El plugin pregunta a GitHub por su última versión al iniciar X-Plane y cada seis horas, y "
     "la cabecera avisa cuando hay una más reciente. Activado, esa versión se descarga en "
     "segundo plano y sustituye a esta sin interrumpir el vuelo; X-Plane la usará la próxima vez "
     "que se inicie. Desactivado, solo se le avisa.",
     "Le plugin demande à GitHub sa dernière version au démarrage de X-Plane et toutes les six "
     "heures, et le bandeau signale quand une plus récente est disponible. Activé, cette version "
     "est téléchargée en arrière-plan et remplace celle-ci sans interrompre le vol ; X-Plane "
     "l'utilisera à son prochain démarrage. Désactivé, vous êtes seulement prévenu.",
     "Il plugin chiede a GitHub la sua ultima versione all'avvio di X-Plane e ogni sei ore, e "
     "l'intestazione avvisa quando ne esiste una più recente. Attivo, quella versione viene "
     "scaricata in background e sostituisce questa senza interrompere il volo; X-Plane la userà "
     "al prossimo avvio. Disattivo, vieni solo avvisato."},
    // Home.
    {"to ", "a ", "à ", "a "},
    {"No transmissions yet", "Aún no hay transmisiones", "Aucune transmission pour l'instant",
     "Ancora nessuna trasmissione"},
    {"Hold push-to-talk, or type a transmission below.",
     "Mantenga pulsado el botón de transmisión o escriba una transmisión abajo.",
     "Maintenez l'alternat, ou tapez une transmission ci-dessous.",
     "Tieni premuto il pulsante di trasmissione o scrivi una trasmissione qui sotto."},
    {"Only me and ATC in the radio log", "Solo yo y ATC en el registro de radio",
     "Seulement moi et l'ATC dans le journal radio", "Solo io e ATC nel log radio"},
    {"The radio log on Home shows only your conversation with the controller. Off, it also shows "
     "what other aircraft and their controllers say.",
     "El registro de radio de Inicio muestra solo su conversación con el controlador. Desactivado, "
     "muestra también lo que dicen otras aeronaves y sus controladores.",
     "Le journal radio de l'accueil n'affiche que votre échange avec le contrôleur. Désactivé, il "
     "affiche aussi ce que disent les autres aéronefs et leurs contrôleurs.",
     "Il log radio della Home mostra solo la tua conversazione con il controllore. Disattivato, "
     "mostra anche ciò che dicono gli altri aerei e i loro controllori."},
    {"1 new transmission", "1 transmisión nueva", "1 nouvelle transmission",
     "1 nuova trasmissione"},
    {" new transmissions", " transmisiones nuevas", " nouvelles transmissions",
     " nuove trasmissioni"},
    {"Confirm", "Confirmar", "Confirmer", "Conferma"},
    {"Drop clearance", "Anular autorización", "Abandonner la clairance",
     "Annulla autorizzazione"},
    {"New flight", "Nuevo vuelo", "Nouveau vol", "Nuovo volo"},
    {"Reload", "Recargar", "Recharger", "Ricarica"},
    {"Flight", "Vuelo", "Vol", "Volo"},
    {"Altitude", "Altitud", "Altitude", "Altitudine"},
    {"Traffic", "Tránsito", "Trafic", "Traffico"},
    {"Facility", "Dependencia", "Organisme", "Ente"},
    {"Filed plan", "Plan presentado", "Plan déposé", "Piano presentato"},
    {"waiting", "esperando", "en attente", "in attesa"},
    {"Radio", "Radio", "Radio", "Radio"},
    {"Tune", "Sintonizar", "Régler", "Sintonizza"},
    {"Send", "Enviar", "Envoyer", "Invia"},
    {"Type a transmission\xE2\x80\xA6", "Escriba una transmisión\xE2\x80\xA6",
     "Tapez une transmission\xE2\x80\xA6", "Scrivi una trasmissione…"},
    {"sby ", "res ", "att ", "stby "},
    {"on ground", "en tierra", "au sol", "al suolo"},
    {" contacts", " contactos", " contacts", " contatti"},
    {"unavailable", "no disponible", "indisponible", "non disponibile"},
    {"1 aircraft", "1 aeronave", "1 appareil", "1 aeromobile"},
    {" aircraft", " aeronaves", " appareils", " aeromobili"},
    {"filed", "presentado", "déposé", "presentato"},
    {"first ", "primero ", "premier ", "primo "},
    {" updates dropped", " actualizaciones perdidas", " mises à jour perdues",
     " aggiornamenti persi"},
    {"Console unreachable \xE2\x80\x94 values are last known",
     "Consola inaccesible \xE2\x80\x94 valores de la última conexión",
     "Console injoignable \xE2\x80\x94 dernières valeurs connues",
     "Console irraggiungibile — ultimi valori noti"},
    {"Simulator paused", "Simulador en pausa", "Simulateur en pause", "Simulatore in pausa"},
    {"No telemetry for ", "Sin telemetría desde hace ", "Pas de télémétrie depuis ",
     "Nessuna telemetria da "},
    {"the panel is not attached to the plugin", "el panel no está conectado al plugin",
     "le panneau n'est pas relié au plugin", "il pannello non è collegato al plugin"},
    {"the request was refused", "la solicitud fue rechazada", "la demande a été refusée",
     "la richiesta è stata rifiutata"},
    // Settings.
    {"Reply language", "Idioma de las respuestas", "Langue des réponses", "Lingua delle risposte"},
    {"Controllers answer you in this language. Push-to-talk and typed calls are still English "
     "only: "
     "speak and type to them in English. Changing it reconnects to the console.",
     "Los controladores le responden en este idioma. El botón de transmisión y las llamadas "
     "escritas "
     "siguen siendo solo en inglés: hábleles y escríbales en inglés. Cambiarlo vuelve a conectar "
     "con la consola.",
     "Les contrôleurs vous répondent dans cette langue. L'alternat et les messages tapés restent "
     "en "
     "anglais uniquement : parlez-leur et écrivez-leur en anglais. La changer reconnecte la "
     "console.",
     "I controllori ti rispondono in questa lingua. Il pulsante di trasmissione e le chiamate "
     "scritte restano solo in inglese: parla e scrivi loro in inglese. Cambiarla riconnette "
     "alla console."},
    {"My voice", "Mi voz", "Ma voix", "La mia voce"},
    {"Previous", "Anterior", "Précédente", "Precedente"},
    {"Next", "Siguiente", "Suivante", "Successiva"},
    {"A call you make with the HUD's buttons is spoken in this voice on your radio, so you hear "
     "yourself call. It is never the voice the controller on that frequency speaks in.",
     "Una llamada hecha con los botones del HUD se dice con esta voz en su radio, para que se oiga "
     "llamar. Nunca es la voz del controlador de esa frecuencia.",
     "Un appel fait avec les boutons du HUD est dit avec cette voix sur votre radio, pour que vous "
     "vous entendiez appeler. Ce n'est jamais la voix du contrôleur de cette fréquence.",
     "Una chiamata fatta con i pulsanti dell'HUD viene detta con questa voce sulla tua radio, "
     "così ti senti chiamare. Non è mai la voce del controllore di quella frequenza."},
    {"American", "estadounidense", "américain", "americano"},
    {"British", "británico", "britannique", "britannico"},
    {"Spanish", "español", "espagnol", "spagnolo"},
    {"French", "francés", "français", "francese"},
    {"Hindi", "hindi", "hindi", "hindi"},
    {"Italian", "italiano", "italien", "italiano"},
    {"Japanese", "japonés", "japonais", "giapponese"},
    {"Portuguese", "portugués", "portugais", "portoghese"},
    {"Mandarin", "mandarín", "mandarin", "mandarino"},
    {" female", " femenina", " féminine", " femminile"},
    {" male", " masculina", " masculine", " maschile"},
    {"default", "predeterminada", "par défaut", "predefinita"},
    {"Speech recognition", "Reconocimiento de voz", "Reconnaissance vocale",
     "Riconoscimento vocale"},
    {"Model", "Modelo", "Modèle", "Modello"},
    {"Small", "Pequeño", "Petit", "Piccolo"},
    {"Medium", "Mediano", "Moyen", "Medio"},
    {"Large", "Grande", "Grand", "Grande"},
    {"Runs on", "Se ejecuta en", "S'exécute sur", "Eseguito su"},
    {"GPU", "GPU", "GPU", "GPU"},
    {"CPU", "CPU", "CPU", "CPU"},
    // The Settings tab's sidebar and its search.
    {"Search settings", "Buscar ajustes", "Rechercher dans les réglages",
     "Cerca nelle impostazioni"},
    {" setting", " ajuste", " réglage", " impostazione"},
    {" settings", " ajustes", " réglages", " impostazioni"},
    {"Results", "Resultados", "Résultats", "Risultati"},
    {"Nothing matches", "No coincide con nada", "Aucun résultat", "Nessuna corrispondenza"},
    {"Try a word for what you want to change, such as voice, hud or logbook.",
     "Pruebe una palabra para lo que quiera cambiar, como voz, hud o registro.",
     "Essayez un mot pour ce que vous voulez changer, comme la voix, le HUD ou le journal.",
     "Prova una parola per ciò che vuoi cambiare, come voce, hud o registro."},
    {"Mode", "Modo", "Mode", "Modalità"},
    {"HUD position", "Posición del HUD", "Position du HUD", "Posizione dell'HUD"},
    {"Where the HUD sits on the screen. Drag its bar to move it; this puts it back in the corner "
     "it starts in.",
     "Dónde se sitúa el HUD en la pantalla. Arrastre su barra para moverlo; esto lo devuelve a la "
     "esquina en la que empieza.",
     "Où se place le HUD à l'écran. Faites-le glisser pour le déplacer ; ceci le remet dans le "
     "coin où il commence.",
     "Dove si trova l'HUD sullo schermo. Trascina la sua barra per spostarlo; questo lo rimette "
     "nell'angolo in cui começa."},
    // The settings that were only lines in zoal_atc.cfg, now on the tab.
    {"Size", "Tamaño", "Taille", "Dimensione"},
    {"How big the HUD is drawn, text and all. 1 is the size it is designed at. Read when "
     "X-Plane starts, so a change shows from your next flight.",
     "El tamaño en que se dibuja el HUD, texto incluido. 1 es el tamaño para el que está pensado. "
     "Se "
     "lee al arrancar X-Plane, así que un cambio se nota en el próximo vuelo.",
     "La taille à laquelle le HUD est dessiné, texte compris. 1 est celle pour laquelle il est "
     "conçu. Lu au démarrage de X-Plane, un changement se voit donc dès le prochain vol.",
     "Quanto è grande l'HUD, testo compreso. 1 è la dimensione per cui è progettato. Letto "
     "all'avvio di X-Plane, così un cambio si vede dal prossimo volo."},
    {"\xC3\x97", "\xC3\x97", "\xC3\x97", "\xC3\x97"},
    {"Installation ID", "ID de instalación", "ID d'installation", "ID dell'installazione"},
    {"What the console knows this installation by, so it can tell two aircraft apart. Deleting the "
     "client_id line from zoal_atc.cfg makes the plugin write a new one at the next start; two "
     "installs copying the same line look like one aircraft to the console.",
     "Lo que la consola conoce de esta instalación, para poder distinguir dos aeronaves. Borrar la "
     "línea client_id de zoal_atc.cfg hace que el plugin escriba una nueva en el próximo arranque; "
     "dos instalaciones que copian la misma línea parecen una sola aeronave para la consola.",
     "Ce que la console connaît de cette installation, pour pouvoir distinguer deux appareils. "
     "Supprimer la ligne client_id de zoal_atc.cfg amène le plugin à en écrire une nouvelle au "
     "prochain démarrage ; deux installations qui copient la même ligne passent pour un seul "
     "appareil aux yeux de la console.",
     "Ciò con cui la console conosce questa installazione, per poter distinguere due aeromobili. "
     "Cancellare la riga client_id da zoal_atc.cfg fa sì che il plugin ne scriva una nuova al "
     "prossimo avvio; due installazioni che copiano la stessa riga sembrano un solo aeromobile."},
    {"Cockpit", "Cabina", "Poste de pilotage", "Cockpit"},
    {"Taxi lights", "Luces de rodaje", "Feux de roulage", "Luci di rullaggio"},
    {"The taxi route Ground cleared, once read back, lit as green lead-on lights on the stretch "
     "ahead and a red stop bar at the hold short. Always lights it whether or not the route "
     "matches "
     "the runway ahead; Matching only when it does. Read when X-Plane starts.",
     "La ruta de rodaje autorizada por Tierra, una vez leída, encendida como luces verdes de "
     "seguimiento en el tramo por delante y una barra roja de alto en la espera. Siempre la "
     "enciende "
     "aunque la ruta no coincida con la pista por delante; Solo si coincide cuando lo hace. Se lee "
     "al arrancar X-Plane.",
     "La route de roulage autorisée par le sol, une fois lue, allumée en feux verts de suivi sur "
     "la "
     "portion devant et une barre rouge d'arrêt à la position d'attente. Toujours les allume, que "
     "la "
     "route corresponde ou non à la piste devant ; Correspondant seulement quand elle le fait. Lu "
     "au "
     "démarrage de X-Plane.",
     "La rotta di rullaggio autorizzata dal Ground, una volta letta, accesa come luci verdi di "
     "seguimento sul tratto davanti e una barra rossa di stop alla posizione di attesa. Sempre le "
     "accende anche se la rotta non corrisponde alla pista davanti; Corrispondente solo quando "
     "corrisponde. Letto all'avvio di X-Plane."},
    {"Always", "Siempre", "Toujours", "Sempre"},
    {"Matching", "Coincidiendo", "Correspondant", "Corrispondente"},
    {"Pulse rate", "Velocidad del pulso", "Vitesse du pulse", "Velocità del pulsante"},
    {"How fast the light runs along the greens toward the aircraft. 0 leaves them steady. Read "
     "when "
     "X-Plane starts.",
     "Lo rápido que corre la luz por los verdes hacia la aeronave. 0 las deja fijas. Se lee al "
     "arrancar X-Plane.",
     "La vitesse à laquelle la lumière court le long des verts vers l'appareil. 0 les laisse "
     "fixes. Lu au démarrage de X-Plane.",
     "Quanto in fretta la luce corre lungo i verdi verso l'aeromobile. 0 le lascia fisse. Letto "
     "all'avvio di X-Plane."},
    {"Steady", "Fijo", "Fixe", "Fisso"},
    {" /s", " /s", " /s", " /s"},
    {"Small is the one the plugin ships, and is quick everywhere. Medium (539 MB) and large "
     "(574 MB) hear clipped and accented calls better, and take about three times as long and as "
     "much memory. Choose a larger one only if this computer has the room. A model takes effect "
     "from the next time X-Plane starts, and one that is not on this computer yet is downloaded "
     "then, while the small one goes on hearing you.",
     "El pequeño es el que trae el plugin y es rápido en todas partes. El mediano (539 MB) y el "
     "grande (574 MB) entienden mejor las llamadas cortadas o con acento, y tardan unas tres veces "
     "más y usan unas tres veces más memoria. Elija uno mayor solo si este ordenador tiene margen. "
     "Un modelo se aplica desde el próximo arranque de X-Plane, y uno que aún no está en este "
     "ordenador se descarga entonces, mientras el pequeño le sigue escuchando.",
     "Le petit est celui que fournit le plugin, et il est rapide partout. Le moyen (539 Mo) et le "
     "grand (574 Mo) comprennent mieux les appels coupés ou avec accent, et prennent environ trois "
     "fois plus de temps et de mémoire. N'en choisissez un plus grand que si cet ordinateur a de "
     "la marge. Un modèle s'applique dès le prochain démarrage de X-Plane, et un modèle absent de "
     "cet ordinateur est alors téléchargé, pendant que le petit continue de vous entendre.",
     "Il piccolo è quello fornito con il plugin ed è veloce ovunque. Il medio (539 MB) e il "
     "grande (574 MB) capiscono meglio le chiamate troncate o con accento, e richiedono circa "
     "il triplo del tempo e della memoria. Scegline uno più grande solo se questo computer ha "
     "margine. Un modello vale dal prossimo avvio di X-Plane, e uno non ancora presente su questo "
     "computer viene scaricato allora, mentre quello piccolo continua ad ascoltarti."},
    {"The GPU is quickest, but shares the graphics card with X-Plane. If the picture stutters as "
     "you let go of push-to-talk, move it to the CPU. The change applies from your next call.",
     "La GPU es lo más rápido, pero comparte la tarjeta gráfica con X-Plane. Si la imagen da "
     "tirones al soltar el botón de transmisión, páselo a la CPU. El cambio se aplica desde su "
     "próxima llamada.",
     "Le GPU est le plus rapide, mais partage la carte graphique avec X-Plane. Si l'image saccade "
     "quand vous relâchez l'alternat, passez sur le CPU. Le changement s'applique dès votre "
     "prochain appel.",
     "La GPU è la più veloce, ma condivide la scheda grafica con X-Plane. Se l'immagine "
     "scatta quando rilasci il pulsante di trasmissione, passa alla CPU. La modifica vale "
     "dalla prossima chiamata."},
    {"No graphics card on this computer offers itself for speech recognition, so speech is "
     "recognised on the CPU. Updating the graphics driver may change that.",
     "Ninguna tarjeta gráfica de este ordenador se ofrece para el reconocimiento de voz, así que "
     "la voz se reconoce en la CPU. Actualizar el controlador gráfico puede cambiarlo.",
     "Aucune carte graphique de cet ordinateur ne se propose pour la reconnaissance vocale : la "
     "voix est donc reconnue sur le CPU. Mettre à jour le pilote graphique peut y remédier.",
     "Nessuna scheda grafica di questo computer è disponibile per il riconoscimento vocale, "
     "quindi la voce viene riconosciuta sulla CPU. Aggiornare il driver grafico può cambiare "
     "le cose."},
    {"Auto readback", "Colación automática", "Collationnement automatique", "Rilettura automatica"},
    {"On", "Sí", "Oui", "Sì"},
    {"Off", "No", "Non", "No"},
    {"Reads back a clearance or instruction for you, with the readback button, once the "
     "transmission "
     "has finished playing on your radio. Off, you press the readback yourself.",
     "Colaciona por usted una autorización o instrucción, con el botón de colación, cuando la "
     "transmisión ha terminado de oírse en su radio. Desactivado, pulsa usted la colación.",
     "Collationne pour vous une clairance ou une instruction, avec le bouton de collationnement, "
     "une "
     "fois la transmission terminée sur votre radio. Désactivé, vous appuyez vous-même.",
     "Rilegge per te un'autorizzazione o un'istruzione, con il pulsante di rilettura, quando "
     "la trasmissione è finita sulla tua radio. Se disattivata, premi tu la rilettura."},
    {"HUD", "HUD", "HUD", "HUD"},
    {"Fixed", "Fijo", "Fixe", "Fisso"},
    {"Minimized", "Minimizado", "Réduit", "Ridotto"},
    {"Move back to the corner", "Volver a la esquina", "Remettre dans le coin",
     "Riporta nell'angolo"},
    {"Layout", "Disposición", "Disposition", "Layout"},
    {"Vertical", "Vertical", "Vertical", "Verticale"},
    {"Horizontal", "Horizontal", "Horizontal", "Orizzontale"},
    {"Vertical stacks the calls and the menu down the side. Horizontal runs them across the "
     "screen in rows, the way the HUD was laid out before.",
     "Vertical apila las llamadas y el menú por el lateral. Horizontal los pone en filas a lo "
     "ancho de la pantalla, como antes.",
     "Vertical empile les appels et le menu sur le côté. Horizontal les met en lignes sur toute "
     "la largeur de l'écran, comme avant.",
     "Vertical impila chiamate e menu sul lato. Orizzontale li mette in righe per tutta la "
     "larghezza dello schermo, come prima."},
    {"Fixed shows the whole HUD all the time. Minimized shows only its bar, and opens while you "
     "point at it and for a while after a controller calls you. Either way, drag the bar to put "
     "the HUD anywhere on the screen.",
     "Fijo muestra todo el HUD en todo momento. Minimizado muestra solo su barra, y se abre "
     "mientras lo señala y durante un rato después de que un controlador le llame. En ambos casos, "
     "arrastre la barra para colocar el HUD en cualquier lugar de la pantalla.",
     "Fixe affiche tout le HUD en permanence. Réduit n'affiche que sa barre, et s'ouvre quand vous "
     "le pointez et un moment après qu'un contrôleur vous appelle. Dans les deux cas, faites "
     "glisser "
     "la barre pour placer le HUD n'importe où sur l'écran.",
     "Fisso mostra sempre tutto l'HUD. Ridotto mostra solo la sua barra, e si apre quando lo "
     "punti e per un po' dopo che un controllore ti chiama. In entrambi i casi, trascina la "
     "barra per mettere l'HUD in qualsiasi punto dello schermo."},
    {"Pushback tug", "Tractor de pushback", "Tracteur de repoussage", "Trattore per il pushback"},
    {"Shows a tug at the other aircraft while they push back.",
     "Muestra un tractor en las otras aeronaves durante el pushback.",
     "Affiche un tracteur auprès des autres avions pendant leur repoussage.",
     "Mostra un trattore agli altri aerei durante il pushback."},
    {"Typing line on the HUD", "Línea de escritura en el HUD", "Ligne de saisie sur le HUD",
     "Riga di scrittura sull'HUD"},
    {"A line under the HUD's bar to type a call in and send with Enter, without opening this "
     "panel. "
     "Off, the HUD shows only its buttons.",
     "Una línea bajo la barra del HUD para escribir una llamada y enviarla con Intro, sin abrir "
     "este "
     "panel. Desactivado, el HUD muestra solo sus botones.",
     "Une ligne sous la barre du HUD pour taper un appel et l'envoyer avec Entrée, sans ouvrir ce "
     "panneau. Désactivé, le HUD n'affiche que ses boutons.",
     "Una riga sotto la barra dell'HUD per scrivere una chiamata e inviarla con Invio, senza "
     "aprire questo pannello. Se disattivata, l'HUD mostra solo i suoi pulsanti."},
    {"Transcript on the HUD", "Transcripción en el HUD", "Transcription sur le HUD",
     "Trascrizione sull'HUD"},
    {"The last few transmissions under the HUD's buttons. Off, you hear them on the radio and read "
     "them in this panel's radio log.",
     "Las últimas transmisiones bajo los botones del HUD. Desactivado, las oye en la radio y las "
     "lee "
     "en el registro de radio de este panel.",
     "Les dernières transmissions sous les boutons du HUD. Désactivé, vous les entendez à la radio "
     "et "
     "les lisez dans le journal radio de ce panneau.",
     "Le ultime trasmissioni sotto i pulsanti dell'HUD. Se disattivata, le senti alla radio e "
     "le leggi nel registro radio di questo pannello."},
    {"Other aircraft on the HUD", "Otras aeronaves en el HUD", "Autres aéronefs sur le HUD",
     "Altri aeromobili sull'HUD"},
    {"What other aircraft and their controllers say, in the HUD's transcript. Off, the HUD shows "
     "only your own exchanges; you still hear everyone on the radio and read them in this panel's "
     "radio log.",
     "Lo que dicen otras aeronaves y sus controladores, en la transcripción del HUD. Desactivado, "
     "el "
     "HUD muestra solo sus propios intercambios; sigue oyendo a todos en la radio y leyéndolos en "
     "el "
     "registro de radio de este panel.",
     "Ce que disent les autres aéronefs et leurs contrôleurs, dans la transcription du HUD. "
     "Désactivé, le HUD n'affiche que vos propres échanges ; vous entendez toujours tout le monde "
     "à "
     "la radio et les lisez dans le journal radio de ce panneau.",
     "Ciò che dicono gli altri aeromobili e i loro controllori, nella trascrizione dell'HUD. "
     "Se disattivato, l'HUD mostra solo i tuoi scambi; continui a sentire tutti alla radio e "
     "a leggerli nel registro radio di questo pannello."},
    {"Appearance", "Apariencia", "Apparence", "Aspetto"},
    {"Theme", "Tema", "Thème", "Tema"},
    {"Graphite", "Grafito", "Graphite", "Grafite"},
    {"Warm dark glass. The default.", "Cristal oscuro cálido. El predeterminado.",
     "Verre sombre et chaud. Par défaut.", "Vetro scuro e caldo. Il predefinito."},
    {"Daylight", "Luz de día", "Jour", "Giorno"},
    {"Light glass for a bright cockpit.", "Cristal claro para una cabina luminosa.",
     "Verre clair pour un cockpit lumineux.", "Vetro chiaro per una cabina luminosa."},
    {"Night", "Noche", "Nuit", "Notte"},
    {"Dim and low-glare, for flying in the dark.", "Tenue y sin reflejos, para volar de noche.",
     "Atténué et sans éblouissement, pour voler de nuit.",
     "Tenue e senza riflessi, per volare al buio."},
    {"Applies to this panel and the HUD, and is remembered for this aircraft.",
     "Se aplica a este panel y al HUD, y se recuerda para esta aeronave.",
     "S'applique à ce panneau et au HUD, et est mémorisé pour cet appareil.",
     "Vale per questo pannello e per l'HUD, e viene ricordato per questo aeromobile."},
    {"Calls by button", "Llamadas con botones", "Appels par bouton", "Chiamate con pulsante"},
    {"Connection", "Conexión", "Connexion", "Connessione"},
    {"Console", "Consola", "Console", "Console"},
    {"Where this plugin connects. Fixed here \xE2\x80\x94 change it in "
     "Output/preferences/zoal_atc.cfg "
     "if you run your own console.",
     "Adónde se conecta este plugin. Fijo aquí \xE2\x80\x94 cámbielo en "
     "Output/preferences/zoal_atc.cfg "
     "si usa su propia consola.",
     "Où ce plugin se connecte. Fixé ici \xE2\x80\x94 modifiez-le dans "
     "Output/preferences/zoal_atc.cfg "
     "si vous utilisez votre propre console.",
     "Dove si connette questo plugin. Fisso qui — cambialo in Output/preferences/zoal_atc.cfg "
     "se usi una tua console."},
    {"Access token", "Token de acceso", "Jeton d'accès", "Token di accesso"},
    {"Leave empty if the console is open", "Déjelo vacío si la consola es abierta",
     "Laissez vide si la console est ouverte", "Lascia vuoto se la console è aperta"},
    {"Hide", "Ocultar", "Masquer", "Nascondi"},
    {"Show", "Mostrar", "Afficher", "Mostra"},
    {"Save token", "Guardar token", "Enregistrer le jeton", "Salva token"},
    {"Authorises this aircraft with the console. Saving reconnects, so the status in the mast "
     "tells you straight away whether it was accepted. Unlike everything else here it is stored "
     "by the plugin, not the console \xE2\x80\x94 it has to work while the console is unreachable, "
     "because it is how it becomes reachable. Save it empty to clear it.",
     "Autoriza esta aeronave ante la consola. Guardarlo vuelve a conectar, así que el estado de la "
     "barra superior le dice enseguida si se aceptó. A diferencia de todo lo demás, lo guarda el "
     "plugin y no la consola \xE2\x80\x94 debe funcionar cuando la consola es inaccesible, porque "
     "es "
     "lo que la hace accesible. Guárdelo vacío para borrarlo.",
     "Autorise cet appareil auprès de la console. L'enregistrer reconnecte, donc l'état de la "
     "barre "
     "du haut vous dit tout de suite s'il a été accepté. Contrairement au reste, il est conservé "
     "par "
     "le plugin et non par la console \xE2\x80\x94 il doit fonctionner quand la console est "
     "injoignable, car c'est ce qui la rend joignable. Enregistrez-le vide pour l'effacer.",
     "Autorizza questo aeromobile presso la console. Salvarlo riconnette, quindi lo stato nella "
     "barra in alto ti dice subito se è stato accettato. A differenza di tutto il resto, è "
     "conservato dal plugin e non dalla console — deve funzionare quando la console è "
     "irraggiungibile, perché è ciò che la rende raggiungibile. Salvalo vuoto per cancellarlo."},
    // Group flight mode (x-z7a/zoal-atc#95). "Callsign" already has a row.
    {"Group flight mode", "Modo vuelo en grupo", "Mode vol en groupe", "Modalità volo di gruppo"},
    {"Group flying: ATC calls you the callsign below instead of the one your simulator reports "
     "from your SimBrief plan. Your filed plan, route and clearances are the same either way.",
     "Vuelo en grupo: el controlador le llama con el indicativo de abajo en lugar del que su "
     "simulador reporta desde su plan de SimBrief. Su plan presentado, su ruta y sus "
     "autorizaciones son los mismos en ambos casos.",
     "Vol en groupe : le contrôleur vous appelle avec l'indicatif ci-dessous au lieu de celui "
     "que votre simulateur annonce depuis votre plan SimBrief. Votre plan déposé, votre route "
     "et vos autorisations sont les mêmes dans les deux cas.",
     "Volo di gruppo: il controllore vi chiama con l'indicativo qui sotto invece di quello che "
     "il simulatore riporta dal vostro piano SimBrief. Il piano presentato, la rotta e le "
     "autorizzazioni sono gli stessi in entrambi i casi."},
    {"For example DAL123", "Por ejemplo DAL123", "Par exemple DAL123", "Ad esempio DAL123"},
    {"Letters, digits and spaces, up to 12; it is saved upper cased. Used only while group flight "
     "mode is on. Save it empty to go back to the one your simulator reports.",
     "Letras, dígitos y espacios, hasta 12; se guarda en mayúsculas. Solo se usa mientras el modo "
     "vuelo en grupo esté activado. Guárdelo vacío para volver al que reporta su simulador.",
     "Lettres, chiffres et espaces, 12 au maximum ; il est enregistré en majuscules. Utilisé "
     "seulement tant que le mode vol en groupe est activé. Enregistrez-le vide pour revenir à "
     "celui que votre simulateur annonce.",
     "Lettere, cifre e spazi, massimo 12; viene salvato in maiuscolo. Usato solo quando la "
     "modalità volo di gruppo è attiva. Salvatelo vuoto per tornare a quello che riporta il "
     "simulatore."},
    {"Flight plan", "Plan de vuelo", "Plan de vol", "Piano di volo"},
    {"SimBrief pilot ID", "ID de piloto de SimBrief", "Identifiant pilote SimBrief",
     "ID pilota SimBrief"},
    {"Pilot ID", "ID de piloto", "Identifiant pilote", "ID pilota"},
    {"Save", "Guardar", "Enregistrer", "Salva"},
    {"Remembered for this aircraft, so an import needs no ID. Two pilots connected to one console "
     "each keep their own.",
     "Se recuerda para esta aeronave, así que importar no necesita ID. Dos pilotos conectados a "
     "una "
     "consola guardan cada uno el suyo.",
     "Mémorisé pour cet appareil, donc l'import n'a pas besoin d'identifiant. Deux pilotes "
     "connectés à "
     "une console gardent chacun le leur.",
     "Ricordato per questo aeromobile, quindi un'importazione non richiede l'ID. Due piloti "
     "connessi a una console conservano ciascuno il proprio."},
    {"Imported plan", "Plan importado", "Plan importé", "Piano importato"},
    {"No plan imported yet.", "Aún no se ha importado ningún plan.",
     "Aucun plan importé pour l'instant.", "Nessun piano ancora importato."},
    {"Import now", "Importar ahora", "Importer maintenant", "Importa ora"},
    {"Logbook", "Registro de vuelo", "Carnet de vol", "Registro di volo"},
    {"Logs kept", "Registros guardados", "Journaux conservés", "Registri conservati"},
    {"All", "Todos", "Tous", "Tutti"},
    {"Your conversation with ATC is written to the logbook folder inside the zoal-atc plugin "
     "folder, one file per flight, in English and in the reply language, with the filed "
     "plan and the flight's times. flights.csv there lists every flight and is always kept. Only "
     "the newest files are kept; past 100 keeps them all.",
     "Su conversación con el ATC se escribe en la carpeta logbook dentro de la carpeta del plugin "
     "zoal-atc, un archivo por vuelo, en inglés y en el idioma de las respuestas, con el "
     "plan presentado y los tiempos del vuelo. Allí, flights.csv lista todos los vuelos y se "
     "conserva siempre. Solo se guardan los archivos más recientes; por encima de 100 se guardan "
     "todos.",
     "Votre conversation avec l'ATC est écrite dans le dossier logbook du dossier du plugin "
     "zoal-atc, "
     "un fichier par vol, en anglais et dans la langue des réponses, avec le "
     "plan déposé et les temps de vol. flights.csv y liste tous les vols et est toujours "
     "conservé. Seuls les "
     "fichiers les plus récents sont conservés ; au-delà de 100, tous le sont.",
     "La conversazione con l'ATC viene scritta nella cartella logbook dentro la cartella "
     "del plugin zoal-atc, un file per volo, in inglese e nella lingua delle "
     "risposte, con il piano presentato e i tempi del volo. Lì flights.csv elenca tutti i voli "
     "ed è sempre conservato. Si conservano solo i file più recenti; oltre 100 si conservano "
     "tutti."},
    // Home's figures and the Logbook tab.
    {"Last 30 days", "Últimos 30 días", "30 derniers jours", "Ultimi 30 giorni"},
    {"Total time", "Tiempo total", "Temps total", "Tempo totale"},
    {"Last flight", "Último vuelo", "Dernier vol", "Ultimo volo"},
    {"No flights yet", "Aún no hay vuelos", "Aucun vol pour l'instant", "Ancora nessun volo"},
    {"No flights", "Sin vuelos", "Aucun vol", "Nessun volo"},
    {"1 flight", "1 vuelo", "1 vol", "1 volo"},
    {" flights", " vuelos", " vols", " voli"},
    {" landings", " aterrizajes", " atterrissages", " atterraggi"},
    {"A flight is added when you have landed, stopped and shut down the engines.",
     "Un vuelo se añade cuando ha aterrizado, se ha detenido y ha apagado los motores.",
     "Un vol est ajouté une fois l'avion posé, arrêté et moteurs coupés.",
     "Un volo viene aggiunto dopo l'atterraggio, a velivolo fermo e motori spenti."},
    {"30 days", "30 días", "30 jours", "30 giorni"},
    {"12 months", "12 meses", "12 mois", "12 mesi"},
    {"Hours by day", "Horas por día", "Heures par jour", "Ore per giorno"},
    {"Hours by month", "Horas por mes", "Heures par mois", "Ore per mese"},
    {"Hours by year", "Horas por año", "Heures par an", "Ore per anno"},
    {"Aircraft by hours", "Aeronaves por horas", "Appareils par heures", "Aeromobili per ore"},
    {"Airports by flights", "Aeropuertos por vuelos", "Aéroports par vols", "Aeroporti per voli"},
    {"Block", "Bloque", "Bloc", "Blocco"},
    {"Air", "Aire", "Vol", "Aria"},
    {"Flights", "Vuelos", "Vols", "Voli"},
    {"Landings", "Aterrizajes", "Atterrissages", "Atterraggi"},
    {"Fuel used", "Combustible", "Carburant", "Carburante"},
    {"average ", "media ", "moyenne ", "media "},
    {"% of block", "% del bloque", "% du bloc", "% del blocco"},
    {" airport", " aeropuerto", " aéroport", " aeroporto"},
    {" airports", " aeropuertos", " aéroports", " aeroporti"},
    {" at night", " de noche", " de nuit", " di notte"},
    {"longest ", "mayor ", "max. ", "massima "},
    {" per hour", " por hora", " par heure", " all'ora"},
    {"up to ", "hasta ", "jusqu'à ", "fino a "},
    {"All flights", "Todos los vuelos", "Tous les vols", "Tutti i voli"},
    {"This flight's radio log is no longer kept",
     "El registro de radio de este vuelo ya no se conserva",
     "Le journal radio de ce vol n'est plus conservé",
     "Il registro radio di questo volo non è più conservato"},
    {"Settings has how many logs are kept.", "En Ajustes se elige cuántos registros se guardan.",
     "Le nombre de journaux conservés se choisit dans Réglages.",
     "Il numero di registri conservati si sceglie in Impostazioni."},
    {"No radio calls", "Sin llamadas de radio", "Aucun appel radio", "Nessuna chiamata radio"},
    {"Nothing was said on this flight.", "No se dijo nada en este vuelo.",
     "Rien n'a été dit sur ce vol.", "Non è stato detto nulla in questo volo."},
    {"Fuel in", "Combustible en", "Carburant en", "Carburante in"},
    {"For the Logbook tab and the flight logs. flights.csv is always in kg.",
     "Para la pestaña del registro y los registros de vuelo. flights.csv está siempre en kg.",
     "Pour l'onglet du carnet et les journaux de vol. flights.csv est toujours en kg.",
     "Per la scheda del registro e i registri di volo. flights.csv è sempre in kg."},
    {"Date", "Fecha", "Date", "Data"},
    {"Route", "Ruta", "Route", "Rotta"},
    {"Out", "Salida", "Départ", "Partenza"},
    {"In", "Llegada", "Arrivée", "Arrivo"},
    {"Ldg", "Aterr.", "Att.", "Att."},
    {"Jan", "ene", "janv.", "gen"},
    {"Feb", "feb", "févr.", "feb"},
    {"Mar", "mar", "mars", "mar"},
    {"Apr", "abr", "avr.", "apr"},
    {"May", "may", "mai", "mag"},
    {"Jun", "jun", "juin", "giu"},
    {"Jul", "jul", "juil.", "lug"},
    {"Aug", "ago", "août", "ago"},
    {"Sep", "sep", "sept.", "set"},
    {"Oct", "oct", "oct.", "ott"},
    {"Nov", "nov", "nov.", "nov"},
    {"Dec", "dic", "déc.", "dic"},
    // The HUD.
    {"Plan loaded", "Plan cargado", "Plan chargé", "Piano caricato"},
    {"Flight plan received", "Plan de vuelo recibido", "Plan de vol reçu",
     "Piano di volo ricevuto"},
    {"New flight: plan received", "Nuevo vuelo: plan recibido", "Nouveau vol : plan reçu",
     "Nuovo volo: piano ricevuto"},
    {"No flight plan loaded", "No se cargó ningún plan de vuelo", "Aucun plan de vol chargé",
     "Nessun piano di volo caricato"},
    {"via ", "vía ", "via ", "via "},
    {"Reload plan", "Recargar plan", "Recharger le plan", "Ricarica piano"},
    {"Started", "Iniciado", "Commencé", "Iniziato"},
    {"Open panel", "Abrir panel", "Ouvrir le panneau", "Apri pannello"},
    {"No action", "Ninguna acción", "Aucune action", "Nessuna azione"},
    {"Type a call, Enter to send", "Escriba una llamada, Intro para enviar",
     "Tapez un appel, Entrée pour envoyer", "Scrivi una chiamata, Invio per inviare"},
    {"CONSOLE UNREACHABLE", "CONSOLA INACCESIBLE", "CONSOLE INJOIGNABLE",
     "CONSOLE IRRAGGIUNGIBILE"},
    {"overheard", "escuchado", "entendu", "ascoltato"},
    {"Aircraft", "Aeronave", "Appareil", "Aeromobile"},
    {"You", "Usted", "Vous", "Tu"},
    {"the console refused", "la consola rechazó", "la console a refusé", "la console ha rifiutato"},
    {"the call could not be sent", "no se pudo enviar la llamada", "l'appel n'a pas pu être envoyé",
     "impossibile inviare la chiamata"},
    {"the message could not be sent", "no se pudo enviar el mensaje",
     "le message n'a pas pu être envoyé", "impossibile inviare il messaggio"},
    {"the radio could not be tuned", "no se pudo sintonizar la radio",
     "la radio n'a pas pu être réglée", "impossibile sintonizzare la radio"},
    {"the HUD is not attached to the console", "el HUD no está conectado a la consola",
     "le HUD n'est pas relié à la console", "l'HUD non è collegato alla console"},
    {"the console refused the call", "la consola rechazó la llamada", "la console a refusé l'appel",
     "la console ha rifiutato la chiamata"},
    // The positions, as the HUD names who said a line.
    {"Clearance Delivery", "Autorizaciones", "Prévol", "Delivery"},
    {"Ground", "Rodadura", "Sol", "Ground"},
    {"Tower", "Torre", "Tour", "Torre"},
    {"Departure", "Salidas", "Départ", "Partenze"},
    {"Approach", "Aproximación", "Approche", "Avvicinamento"},
    {"Center", "Control", "Contrôle", "Controllo"},
    {"Oceanic", "Oceánico", "Océanique", "Oceanico"},
    {"Ramp", "Plataforma", "Piste de trafic", "Piazzale"},
    // The calls the console offers as buttons. What a button says on the radio
    // is the console's English and is never translated; only its label is.
    {"Check in", "Contacto inicial", "Premier contact", "Primo contatto"},
    {"Radio check", "Prueba de radio", "Essai radio", "Prova radio"},
    {"Read back", "Colacionar", "Collationner", "Rileggi"},
    {"Say again", "Repita", "Répétez", "Ripetete"},
    {"IFR clearance", "Autorización IFR", "Clairance IFR", "Autorizzazione IFR"},
    {"VFR departure", "Salida VFR", "Départ VFR", "Partenza VFR"},
    {"No SID", "Sin SID", "Sans SID", "Senza SID"},
    {"Request pushback", "Solicitar remolque", "Demander le repoussage", "Richiedi pushback"},
    {"Taxi to the gate", "Rodar al puesto", "Rouler au poste", "Rullaggio al gate"},
    {"Clear of runway", "Pista libre", "Piste dégagée", "Pista liberata"},
    {"Ready for departure", "Listo para salir", "Prêt au départ", "Pronti alla partenza"},
    {"Inbound for landing", "En aproximación para aterrizar", "En approche pour atterrir",
     "In avvicinamento per atterraggio"},
    {"Going around", "Motor y al aire", "Remise des gaz", "Riattaccata"},
    {"Missed approach", "Aproximación frustrada", "Approche interrompue", "Mancato avvicinamento"},
    {"Position report", "Notificación de posición", "Compte rendu de position",
     "Riporto di posizione"},
    {"Altimeter?", "¿Altímetro?", "Calage ?", "Altimetro?"},
    {"Altitude?", "¿Altitud?", "Altitude ?", "Altitudine?"},
    {"Arrival?", "¿Llegada?", "Arrivée ?", "Arrivo?"},
    {"ATIS?", "¿ATIS?", "ATIS ?", "ATIS?"},
    {"Ceiling?", "¿Techo?", "Plafond ?", "Base nubi?"},
    {"Departure freq?", "¿Frecuencia de salida?", "Fréquence départ ?", "Frequenza partenze?"},
    {"Destination weather?", "¿Meteorología del destino?", "Météo à destination ?",
     "Meteo a destinazione?"},
    {"Ground freq?", "¿Frecuencia de rodadura?", "Fréquence sol ?", "Frequenza Ground?"},
    {"Heading?", "¿Rumbo?", "Cap ?", "Prua?"},
    {"Hold short?", "¿Espera?", "Point d'arrêt ?", "Punto attesa?"},
    {"Level?", "¿Nivel?", "Niveau ?", "Livello?"},
    {"Next fix?", "¿Próximo punto?", "Prochain point ?", "Prossimo punto?"},
    {"Runway?", "¿Pista?", "Piste ?", "Pista?"},
    {"Squawk?", "¿Transpondedor?", "Transpondeur ?", "Squawk?"},
    {"Taxi route?", "¿Ruta de rodaje?", "Cheminement ?", "Percorso di rullaggio?"},
    {"Tower freq?", "¿Frecuencia de torre?", "Fréquence tour ?", "Frequenza torre?"},
    {"Wind?", "¿Viento?", "Vent ?", "Vento?"},
    {"Request ", "Solicitar ", "Demander ", "Richiedi "},
    {"Holding short ", "En espera ", "Au point d'arrêt ", "In attesa "},
    {"Landing ", "Aterrizaje ", "Atterrissage ", "Atterraggio "},
    // The Traffic tab.
    {"Pilots", "Pilotos", "Pilotes", "Piloti"},
    {"AI", "IA", "IA", "IA"},
    {"Pilot", "Piloto", "Pilote", "Pilota"},
    {"Following", "Siguiendo", "Suivi caméra", "Seguito"},
    {"Tracking", "Seguimiento", "Pistage", "Tracciamento"},
    {"Distance", "Distancia", "Distance", "Distanza"},
    {"Bearing", "Rumbo", "Relèvement", "Rilevamento"},
    {"Relative", "Relativa", "Relative", "Relativa"},
    {"Speed", "Velocidad", "Vitesse", "Velocità"},
    {"Vertical", "Vertical", "Vertical", "Verticale"},
    {"Follow", "Seguir", "Suivre", "Segui"},
    {"Stop following", "Dejar de seguir", "Arrêter le suivi", "Smetti di seguire"},
    {"Untrack", "Dejar de marcar", "Ne plus pister", "Non tracciare"},
    {"Callsign", "Indicativo", "Indicatif", "Nominativo"},
    {"Type", "Tipo", "Type", "Tipo"},
    {"Dist", "Dist", "Dist", "Dist"},
    {"Brg", "Rbo", "Rlv", "Ril"},
    {"Alt", "Alt", "Alt", "Alt"},
    {"Rel", "Rel", "Rel", "Rel"},
    {"GS", "GS", "GS", "GS"},
    {"VS", "VS", "VS", "VS"},
    {"level", "nivelado", "palier", "livellato"},
    {" aircraft", " aeronaves", " aéronefs", " aeromobili"},
    {" pilots", " pilotos", " pilotes", " piloti"},
    {"No traffic nearby", "No hay tráfico cerca", "Aucun trafic à proximité",
     "Nessun traffico nelle vicinanze"},
    {"Nothing matches this filter", "Nada coincide con este filtro",
     "Rien ne correspond à ce filtre", "Nessun risultato per questo filtro"},
    {"Aircraft the console sends appear here, nearest first.",
     "Las aeronaves que envía la consola aparecen aquí, la más cercana primero.",
     "Les aéronefs envoyés par la console apparaissent ici, le plus proche en premier.",
     "Gli aeromobili inviati dalla console appaiono qui, dal più vicino."},
    {"All views", "Todas las vistas", "Toutes les vues", "Tutte le viste"},
    {"Hide in cockpit", "Ocultar en la cabina", "Masquer en cockpit", "Nascondi in cockpit"},
    {"Traffic labels", "Etiquetas de tráfico", "Étiquettes de trafic", "Etichette del traffico"},
    {"The callsign tags over other aircraft. Hide in cockpit leaves them for the "
     "views from outside, where they are read best, and off draws none.",
     "Las etiquetas con la matrícula sobre otras aeronaves. Ocultar en la cabina las "
     "deja solo para las vistas desde fuera, donde se leen mejor, y Desactivado no "
     "dibuja ninguna.",
     "Les étiquettes avec l'indicatif au-dessus des autres aéronefs. Masquer en cockpit "
     "les réserve aux vues de l'extérieur, où elles se lisent le mieux, et Non n'en "
     "dessine aucune.",
     "Le targette con la matricola sugli altri aeromobili. Nascondi in cockpit le "
     "lascia solo nelle viste dall'esterno, dove si leggono meglio, e Disattivo non ne "
     "disegna nessuna."},
    {"Traffic is off", "El tráfico está desactivado", "Le trafic est désactivé",
     "Il traffico è disattivato"},
    {"Traffic is not running in this build.", "El tráfico no funciona en esta versión.",
     "Le trafic ne fonctionne pas dans cette version.",
     "Il traffico non funziona in questa versione."},
    {"Traffic has not started.", "El tráfico no se ha iniciado.", "Le trafic n'a pas démarré.",
     "Il traffico non è stato avviato."},
    {"No CSL models found, so traffic is off. Choose the folder that holds your CSL models "
     "below.",
     "No se encontraron modelos CSL, así que el tráfico está desactivado. Elija abajo la "
     "carpeta que contiene sus modelos CSL.",
     "Aucun modèle CSL trouvé, le trafic est donc désactivé. Choisissez ci-dessous le dossier "
     "qui contient vos modèles CSL.",
     "Nessun modello CSL trovato, quindi il traffico è disattivato. Scegli qui sotto la "
     "cartella che contiene i tuoi modelli CSL."},
    {"Not on TCAS. It is held by ", "No aparece en el TCAS. Lo controla ",
     "Absent du TCAS. Il est contrôlé par ", "Non sul TCAS. È controllato da "},
    {". Disable that plugin to see this traffic there.",
     ". Desactive ese plugin para ver este tráfico en él.",
     ". Désactivez ce plugin pour y voir ce trafic.",
     ". Disattiva quel plugin per vedere lì questo traffico."},
    // The CSL folder picker.
    {"No CSL models found", "No se encontraron modelos CSL", "Aucun modèle CSL trouvé",
     "Nessun modello CSL trovato"},
    {"CSL models", "Modelos CSL", "Modèles CSL", "Modelli CSL"},
    {"Done", "Listo", "Terminé", "Fatto"},
    {"In use", "En uso", "Utilisé", "In uso"},
    {" models", " modelos", " modèles", " modelli"},
    {"Found on this computer", "Encontradas en este equipo", "Trouvés sur cet ordinateur",
     "Trovati su questo computer"},
    {"None under X-Plane's plugins folder.", "Ninguna en la carpeta de plugins de X-Plane.",
     "Aucun dans le dossier des plugins de X-Plane.",
     "Nessuno nella cartella dei plugin di X-Plane."},
    {"Use", "Usar", "Utiliser", "Usa"},
    {"Another folder", "Otra carpeta", "Un autre dossier", "Un'altra cartella"},
    {"Browse\xE2\x80\xA6", "Examinar\xE2\x80\xA6", "Parcourir\xE2\x80\xA6", "Sfoglia…"},
    {"Choosing\xE2\x80\xA6", "Eligiendo\xE2\x80\xA6", "Choix en cours\xE2\x80\xA6",
     "Scelta in corso…"},
    {"Path to a CSL folder", "Ruta a una carpeta CSL", "Chemin d'un dossier CSL",
     "Percorso di una cartella CSL"},
    {"Other pilots and the console's traffic are drawn with CSL aircraft models, and none were "
     "found where the plugin looks. Choose the folder that holds yours: a folder with aircraft "
     "packages in it, each with an xsb_aircraft.txt file.",
     "Los demás pilotos y el tráfico de la consola se dibujan con modelos de aeronave CSL, y no "
     "se encontró ninguno donde busca el plugin. Elija la carpeta que contiene los suyos: una "
     "carpeta con paquetes de aeronaves, cada uno con un archivo xsb_aircraft.txt.",
     "Les autres pilotes et le trafic de la console sont dessinés avec des modèles d'avions CSL, "
     "et aucun n'a été trouvé là où le plugin cherche. Choisissez le dossier qui contient les "
     "vôtres : un dossier de paquets d'avions, chacun avec un fichier xsb_aircraft.txt.",
     "Gli altri piloti e il traffico della console sono disegnati con modelli di aeromobili "
     "CSL, e non ne è stato trovato nessuno dove il plugin cerca. Scegli la cartella che "
     "contiene i tuoi: una cartella con pacchetti di aeromobili, ciascuno con un file "
     "xsb_aircraft.txt."},
    {"Other pilots and the console's traffic are drawn with these models. A new folder is used "
     "at once and remembered for the next flight.",
     "Los demás pilotos y el tráfico de la consola se dibujan con estos modelos. Una carpeta "
     "nueva se usa al instante y se recuerda para el próximo vuelo.",
     "Les autres pilotes et le trafic de la console sont dessinés avec ces modèles. Un nouveau "
     "dossier est utilisé aussitôt et retenu pour le prochain vol.",
     "Gli altri piloti e il traffico della console sono disegnati con questi modelli. Una "
     "nuova cartella viene usata subito e ricordata per il prossimo volo."},
    {"Type or choose a folder first.", "Escriba o elija una carpeta primero.",
     "Saisissez ou choisissez d'abord un dossier.", "Scrivi o scegli prima una cartella."},
    {"That folder has no CSL models: there is no xsb_aircraft.txt in it or below it.",
     "Esa carpeta no tiene modelos CSL: no hay ningún xsb_aircraft.txt en ella ni debajo.",
     "Ce dossier ne contient aucun modèle CSL : aucun xsb_aircraft.txt dedans ni en dessous.",
     "Quella cartella non ha modelli CSL: non c'è nessun xsb_aircraft.txt al suo interno né "
     "nelle sottocartelle."},
    {"Could not save it for next time: ", "No se pudo guardar para la próxima vez: ",
     "Impossible de l'enregistrer pour la prochaine fois : ",
     "Impossibile salvarla per la prossima volta: "},
    {"These models are already in use.", "Estos modelos ya están en uso.",
     "Ces modèles sont déjà utilisés.", "Questi modelli sono già in uso."},
    {"Loaded. The previous folder's models stay until X-Plane restarts.",
     "Cargado. Los modelos de la carpeta anterior se mantienen hasta reiniciar X-Plane.",
     "Chargé. Les modèles du dossier précédent restent jusqu'au redémarrage de X-Plane.",
     "Caricati. I modelli della cartella precedente restano fino al riavvio di X-Plane."},
    {"The folder dialog is already open.", "El diálogo de carpetas ya está abierto.",
     "La fenêtre de choix de dossier est déjà ouverte.",
     "La finestra di scelta della cartella è già aperta."},
    {"the folder dialog could not be opened", "no se pudo abrir el diálogo de carpetas",
     "la fenêtre de choix de dossier n'a pas pu s'ouvrir",
     "impossibile aprire la finestra di scelta della cartella"},
    {"no folder dialog is installed (zenity or kdialog); type the path instead",
     "no hay ningún diálogo de carpetas instalado (zenity o kdialog); escriba la ruta",
     "aucune fenêtre de choix de dossier n'est installée (zenity ou kdialog) ; saisissez le "
     "chemin",
     "nessuna finestra di scelta della cartella è installata (zenity o kdialog); scrivi "
     "invece il percorso"},
    {"Traffic could not start: ", "El tráfico no pudo iniciarse: ",
     "Le trafic n'a pas pu démarrer : ", "Impossibile avviare il traffico: "},
};

int language_column = 0; // 0 English, 1 Spanish, 2 French, 3 Italian
std::string current_language = "en";

const std::unordered_map<std::string_view, const Row *> &rows() {
  static const std::unordered_map<std::string_view, const Row *> index = [] {
    std::unordered_map<std::string_view, const Row *> out;
    for (const Row &row : kRows) {
      out.emplace(row.en, &row);
    }
    return out;
  }();
  return index;
}

const char *column(const Row &row) {
  switch (language_column) {
  case 1:
    return row.es;
  case 2:
    return row.fr;
  case 3:
    return row.it;
  default:
    return row.en;
  }
}

// composed holds the translations made by prefix, so tr can hand back a
// pointer that lives as long as the plugin.
std::unordered_map<std::string, std::string> &composed() {
  static std::unordered_map<std::string, std::string> cache;
  return cache;
}

} // namespace

void set_ui_language(const std::string &language) {
  if (language == "es") {
    language_column = 1;
  } else if (language == "fr") {
    language_column = 2;
  } else if (language == "it") {
    language_column = 3;
  } else {
    language_column = 0;
  }
  current_language = language_column == 0 ? "en" : language;
}

const std::string &ui_language() { return current_language; }

const char *tr(const char *english) {
  if (english == nullptr || language_column == 0) {
    return english;
  }
  const auto &index = rows();
  if (const auto found = index.find(english); found != index.end()) {
    return column(*found->second);
  }
  // A console label: its leading words translated, the rest kept.
  const std::string_view whole(english);
  for (const Row &row : kRows) {
    const std::size_t n = std::strlen(row.en);
    if (n > 1 && row.en[n - 1] == ' ' && whole.size() > n && whole.substr(0, n) == row.en) {
      const std::string key = current_language + "\x1f" + english;
      auto &cache = composed();
      auto [at, inserted] = cache.emplace(key, std::string());
      if (inserted) {
        at->second = std::string(column(row)) + std::string(whole.substr(n));
      }
      return at->second.c_str();
    }
  }
  return english;
}

std::string tr(const std::string &english) { return tr(english.c_str()); }

std::size_t translations() { return sizeof(kRows) / sizeof(kRows[0]); }

bool translation_complete(std::string *missing) {
  for (const Row &row : kRows) {
    for (const char *said : {row.es, row.fr, row.it}) {
      if (said == nullptr || *said == '\0') {
        if (missing != nullptr) {
          *missing = row.en;
        }
        return false;
      }
    }
  }
  return true;
}

} // namespace zoal_atc::gui
