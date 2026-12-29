// The launcher's and the settings panel's strings in the game's subtitle language.
// See ui_strings.h for why and for the font limits that shape the spellings.
//
// Four columns — English, French, Italian, Spanish — in the order of the Xbox
// language IDs 1, 4, 6, 5 (part 99 measured which banks the disc carries).
// Written as the language is, accents included. The launcher's 5x7 font has neither accents nor
// small letters, so it draws them through UiCapitals (ui_font.h); it also has the tighter limits,
// at 12 px a character: 50 for a help line, 54 for a line in its box, and a label with its tag and
// value on one row. tools/settings_menu_test.cpp lays every string out in both menus and fails on
// one that does not fit.
// A missing entry is a bug, so the table is indexed by the enum and sized by it:
// a new UiStr without its four strings fails to compile.
#include "ui_strings.h"

#include <cstdio>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "settings.h"

namespace
{
struct Entry
{
    const char* en;
    const char* fr;
    const char* it;
    const char* es;
};

constexpr Entry kTable[] = {
    // Resolution
    {"Resolution", "Résolution", "Risoluzione", "Resolución"},
    // DisplayMode
    {"Display mode", "Mode affichage", "Modo schermo", "Modo pantalla"},
    // VSync
    {"VSync", "VSync", "VSync", "VSync"},
    // FrameCap
    {"Frame cap", "Limite FPS", "Limite FPS", "Límite FPS"},
    // FieldOfView
    {"Field of view", "Champ de vision", "Campo visivo", "Campo de visión"},
    // MetalFx
    {"MetalFX upscaling", "Upscaling MetalFX", "Upscaling MetalFX", "Escalado MetalFX"},
    // Shadows
    {"Shadows", "Ombres", "Ombre", "Sombras"},
    // ShadowBias
    {"Shadow bias", "Biais ombres", "Bias ombre", "Sesgo sombras"},
    // Msaa
    {"MSAA", "MSAA", "MSAA", "MSAA"},
    // Brightness
    {"Brightness", "Luminosité", "Luminosità", "Brillo"},
    // ZombieDetail
    {"Zombie detail", "Détail zombies", "Dettaglio zombi", "Detalle zombis"},
    // WorldDetail
    {"World detail", "Détail décor", "Dettaglio mondo", "Detalle mundo"},
    // PadLayout
    {"Controller layout", "Type de manette", "Tipo di controller", "Tipo de mando"},
    // MouseSensitivity
    {"Mouse sensitivity", "Sensibilité souris", "Sensibilità mouse", "Sensibilidad ratón"},
    // Subtitles
    {"Subtitles", "Sous-titres", "Sottotitoli", "Subtítulos"},
    // QuickCamera
    {"Quick camera", "Caméra rapide", "Telecamera rapida", "Cámara rápida"},
    // SkipIntroLogos
    {"Skip intro logos", "Passer les logos intro", "Salta loghi intro", "Saltar logos intro"},
    // PerfPanel
    {"Performance panel", "Infos performances", "Info prestazioni", "Panel rendimiento"},
    // PerfPanelCorner
    {"Panel position", "Position des infos", "Posizione info", "Posición del panel"},
    // PerfPanelLayout
    {"Panel layout", "Forme des infos", "Disposizione info", "Forma del panel"},
    // PerfPanelOpacity
    {"Panel opacity", "Opacité des infos", "Opacità info", "Opacidad del panel"},
    // MetalHud
    {"Metal overlay", "Infos Metal", "Info Metal", "Panel Metal"},
    // HelpResolution
    {"Render size. Lower runs faster",
     "Taille du rendu. Plus bas, plus rapide",
     "Dimensione del render. Più bassa, più veloce",
     "Tamaño de render. Menos es más rápido"},
    // HelpDisplayMode
    {"How the game fills the screen",
     "Comment le jeu occupe l'écran",
     "Come il gioco occupa lo schermo",
     "Cómo ocupa el juego la pantalla"},
    // HelpVSync
    {"Stops tearing. Can add a little input delay",
     "Évite les déchirements. Léger délai possible",
     "Evita il tearing. Può dare un lieve ritardo",
     "Evita el tearing. Puede dar algo de retraso"},
    // HelpFrameCap
    {"Highest frame rate. The list fits your screen",
     "Images par seconde max, selon votre écran",
     "FPS massimi, in base al tuo schermo",
     "FPS máximos, según tu pantalla"},
    // HelpFieldOfView
    {"Degrees wider or narrower than the original",
     "Degrés en plus ou en moins que l'original",
     "Gradi in più o in meno dell'originale",
     "Grados de más o de menos que el original"},
    // HelpMetalFx
    {"Upscales to the window with Apple MetalFX",
     "Agrandit l'image à la fenêtre avec MetalFX",
     "Ingrandisce l'immagine con MetalFX",
     "Amplía la imagen con MetalFX"},
    // HelpShadows
    {"Shadow sharpness. Higher costs GPU time",
     "Netteté des ombres. Plus haut charge le GPU",
     "Nitidezza delle ombre. Più alta, più GPU",
     "Nitidez de las sombras. Más alta, más GPU"},
    // HelpShadowBias
    {"Lower keeps thin shadows. 1.00 is the original",
     "Plus bas garde les ombres fines. Original: 1.00",
     "Più basso tiene le ombre sottili. Originale: 1.00",
     "Más bajo conserva sombras finas. Original: 1.00"},
    // HelpMsaa
    {"Smooths jagged edges. Higher costs GPU time",
     "Lisse les bords. Plus haut charge le GPU",
     "Ammorbidisce i bordi. Più alto, più GPU",
     "Suaviza los bordes. Más alto, más GPU"},
    // HelpBrightness
    {"Higher is brighter",
     "Plus haut, plus clair",
     "Più alto, più luminoso",
     "Más alto, más claro"},
    // HelpZombieDetail
    {"Zombie detail at distance. 1.0 is the original",
     "Détail des zombies au loin. Original: 1.0",
     "Dettaglio zombi in lontananza. Originale: 1.0",
     "Detalle de zombis lejanos. Original: 1.0"},
    // HelpWorldDetail
    {"Building detail at distance. 1.0 is the original",
     "Détail du décor au loin. Original: 1.0",
     "Dettaglio edifici in lontananza. Originale: 1.0",
     "Detalle de edificios lejanos. Original: 1.0"},
    // HelpPadLayout
    {"Button names shown in the game. Nothing moves",
     "Noms des boutons affichés. Rien ne bouge",
     "Nomi dei tasti mostrati. Nulla si sposta",
     "Nombres de botones en pantalla. Nada se mueve"},
    // HelpMouseSensitivity
    {"Camera speed with the mouse",
     "Vitesse de la caméra à la souris",
     "Velocità della telecamera col mouse",
     "Velocidad de la cámara con el ratón"},
    // HelpSubtitles
    {"Language of the game text and these menus",
     "Langue des textes du jeu et de ces menus",
     "Lingua dei testi del gioco e di questi menu",
     "Idioma del texto del juego y de estos menús"},
    // HelpQuickCamera
    {"Stick camera as quick as at 60 fps, at any rate",
     "Caméra au stick aussi vive qu'à 60 fps",
     "Telecamera con lo stick rapida come a 60 fps",
     "Cámara con el stick tan rápida como a 60 fps"},
    // HelpSkipIntroLogos
    {"Starts at the title screen, without the logos",
     "Démarre à l'écran titre, sans les logos",
     "Parte dalla schermata del titolo, senza loghi",
     "Empieza en la pantalla de título, sin logos"},
    // HelpPerfPanel
    {"Shows the frame rate, CPU and GPU load. F6 too",
     "Affiche les FPS et la charge CPU et GPU. Ou F6",
     "Mostra FPS e carico di CPU e GPU. Anche con F6",
     "Muestra los FPS y la carga de CPU y GPU. O F6"},
    // HelpPerfPanelCorner
    {"The corner the performance panel sits in",
     "Le coin où s'affichent les performances",
     "L'angolo in cui appaiono le prestazioni",
     "La esquina del panel de rendimiento"},
    // HelpPerfPanelLayout
    {"The readings under the graph or beside it",
     "Les chiffres sous le graphique ou à côté",
     "I valori sotto il grafico o accanto",
     "Los datos debajo del gráfico o al lado"},
    // HelpPerfPanelOpacity
    {"Lower shows more of the game behind the panel",
     "Plus bas laisse mieux voir le jeu derrière",
     "Più bassa lascia vedere meglio il gioco dietro",
     "Más baja deja ver mejor el juego detrás"},
    // HelpMetalHud
    {"Apple's own graph and GPU readings",
     "Le graphique et les mesures GPU d'Apple",
     "Il grafico e le misure GPU di Apple",
     "El gráfico y las medidas GPU de Apple"},
    // HelpTabDisplay
    {"Window, frame rate and field of view",
     "Fenêtre, FPS et champ de vision",
     "Finestra, FPS e campo visivo",
     "Ventana, FPS y campo de visión"},
    // HelpTabGraphics
    {"Shadows, MSAA, brightness and detail",
     "Ombres, MSAA, luminosité et détail",
     "Ombre, MSAA, luminosità e dettaglio",
     "Sombras, MSAA, brillo y detalle"},
    // HelpTabGame
    {"Mouse, subtitles and intro logos",
     "Souris, sous-titres et logos intro",
     "Mouse, sottotitoli e loghi intro",
     "Ratón, subtítulos y logos intro"},
    // DefaultIs
    {"Default: %s", "Défaut: %s", "Predefinito: %s", "Predeterminado: %s"},
    // NowRunning
    {"Now running %s", "En cours: %s", "In uso: %s", "En uso: %s"},
    // ScreenIs
    {"Screen %s", "Écran %s", "Schermo %s", "Pantalla %s"},
    // AppliesNextLaunch
    {"Applies next launch", "Au prochain lancement", "Al prossimo avvio", "Se aplica al reiniciar"},
    // NoEffectHere
    {"No effect at this resolution",
     "Sans effet à cette résolution",
     "Inattivo a questa risoluzione",
     "Sin efecto a esta resolución"},
    // NeedsPerfPanel
    {"Turn the performance panel on first",
     "Activez d'abord les infos performances",
     "Attiva prima le info prestazioni",
     "Activa antes el panel rendimiento"},
    // LockedBy
    {"Locked by %s", "Fixé par %s", "Bloccato da %s", "Fijado por %s"},
    // PressToApply
    {"Press %s to apply", "%s pour appliquer", "%s per applicare", "%s para aplicar"},
    // PressAgainToQuit
    {"Press %s again to quit",
     "Encore %s pour quitter",
     "Ancora %s per uscire",
     "%s otra vez para salir"},
    // TagNotApplied
    {"Not applied", "Non appliqué", "Non applicata", "Sin aplicar"},
    // TagNextLaunch
    {"Next launch", "Au redémarrage", "Al riavvio", "Al reiniciar"},
    // TagLocked
    {"Locked", "Fixé", "Bloccato", "Fijado"},
    // Window
    {"Window", "Fenêtre", "Finestra", "Ventana"},
    // Borderless
    {"Borderless", "Sans bordure", "Senza bordi", "Sin bordes"},
    // Fullscreen
    {"Fullscreen", "Plein écran", "Schermo intero", "Pantalla completa"},
    // Off
    {"Off", "Non", "No", "No"},
    // On
    {"On", "Oui", "Sì", "Sí"},
    // Low
    {"Low", "Faible", "Bassa", "Baja"},
    // Medium
    {"Medium", "Moyen", "Media", "Media"},
    // High
    {"High", "Élevé", "Alta", "Alta"},
    // RtLow
    {"RT low", "RT faible", "RT bassa", "RT baja"},
    // RtMedium
    {"RT medium", "RT moyen", "RT media", "RT media"},
    // RtHigh
    {"RT high", "RT élevé", "RT alta", "RT alta"},
    // TopLeft
    {"Top left", "Haut gauche", "Alto sinistra", "Arriba izquierda"},
    // TopRight
    {"Top right", "Haut droite", "Alto destra", "Arriba derecha"},
    // BottomLeft
    {"Bottom left", "Bas gauche", "Basso sinistra", "Abajo izquierda"},
    // BottomRight
    {"Bottom right", "Bas droite", "Basso destra", "Abajo derecha"},
    // Vertical
    {"Vertical", "Vertical", "Verticale", "Vertical"},
    // Horizontal
    {"Horizontal", "Horizontal", "Orizzontale", "Horizontal"},
    // TabDisplay
    {"Display", "Affichage", "Schermo", "Pantalla"},
    // TabGraphics
    {"Graphics", "Graphismes", "Grafica", "Gráficos"},
    // TabGame
    {"Game", "Jeu", "Gioco", "Juego"},
    // KeyEnter
    {"Enter", "Entrée", "Invio", "Intro"},
    // KeyEsc
    {"Esc", "Échap", "Esc", "Esc"},
    // KeyArrows
    {"Arrows", "Flèches", "Frecce", "Flechas"},
    // KeyDpad
    {"D-pad", "Croix", "Croce", "Cruceta"},
    // DoChange
    {"Change", "Changer", "Cambia", "Cambiar"},
    // DoSection
    {"Section", "Rubrique", "Sezione", "Sección"},
    // DoApply
    {"Apply", "Appliquer", "Applica", "Aplicar"},
    // DoReset
    {"Reset", "Défaut", "Ripristina", "Restablecer"},
    // DoClose
    {"Close", "Fermer", "Chiudi", "Cerrar"},
    // DoQuit
    {"Quit", "Quitter", "Esci", "Salir"},
    // PcSettings
#if defined(__APPLE__) && TARGET_OS_IPHONE
    {"iPad settings", "Paramètres iPad", "Impostazioni iPad", "Ajustes iPad"},
#elif defined(__APPLE__)
    {"Mac settings", "Paramètres Mac", "Impostazioni Mac", "Ajustes Mac"},
#else
    {"PC settings", "Paramètres PC", "Impostazioni PC", "Ajustes PC"},
#endif
    // Play
    {"Play", "Jouer", "Gioca", "Jugar"},
    // InstalledPressKey
    {"Game installed - press %s to play",
     "Jeu installé - %s pour jouer",
     "Gioco installato - %s per giocare",
     "Juego instalado - %s para jugar"},
    // InstallTheGame
    {"Install the game", "Installer le jeu", "Installa il gioco", "Instalar el juego"},
    // InstallHow
    {"Drop your XBLA package here, or press %s to browse",
     "Déposez le paquet XBLA ici, ou %s pour parcourir",
     "Trascina qui il pacchetto XBLA, o %s per sfogliare",
     "Arrastra aquí el paquete XBLA, o %s para examinar"},
    // InstallSize
    {"About 825 MB. Needs 2 GB of free space",
     "Environ 825 Mo. 2 Go d'espace libre requis",
     "Circa 825 MB. Servono 2 GB liberi",
     "Unos 825 MB. Necesita 2 GB libres"},
    // Installing
    {"Installing", "Installation", "Installazione", "Instalando"},
    // Copying
    {"Copying - %u of %u MB",
     "Copie - %u sur %u Mo",
     "Copia - %u di %u MB",
     "Copiando - %u de %u MB"},
    // Unpacking
    {"Unpacking - %u of %u MB",
     "Extraction - %u sur %u Mo",
     "Estrazione - %u di %u MB",
     "Extrayendo - %u de %u MB"},
    // NotAPackage
    {"That file is not an Xbox 360 package",
     "Ce fichier n'est pas un paquet Xbox 360",
     "Quel file non è un pacchetto Xbox 360",
     "Ese archivo no es un paquete Xbox 360"},
    // OtherGame
    {"That package is not Dead Rising 2: Case Zero",
     "Ce paquet n'est pas Dead Rising 2: Case Zero",
     "Quel pacchetto non è Dead Rising 2: Case Zero",
     "Ese paquete no es Dead Rising 2: Case Zero"},
    // NotInFolder
    {"Dead Rising 2: Case Zero is not in that folder",
     "Dead Rising 2: Case Zero n'est pas dans ce dossier",
     "Dead Rising 2: Case Zero non è in quella cartella",
     "Dead Rising 2: Case Zero no está en esa carpeta"},
    // RightPackage
    {"The right one has no extension and is about 825 MB",
     "Le bon n'a pas d'extension et fait environ 825 Mo",
     "Quello giusto è senza estensione, circa 825 MB",
     "El correcto no tiene extensión y ocupa unos 825 MB"},
    // CouldNotCopy
    {"Could not copy the package",
     "Copie du paquet impossible",
     "Impossibile copiare il pacchetto",
     "No se pudo copiar el paquete"},
    // InstallFailed
    {"Install failed", "Échec de l'installation", "Installazione fallita", "Fallo de instalación"},
    // NoPicker
    {"No file picker found",
     "Aucun sélecteur de fichiers",
     "Nessun selettore di file",
     "No hay selector de archivos"},
    // DropInstead
    {"Drop the package onto this window instead",
     "Déposez plutôt le paquet sur cette fenêtre",
     "Trascina il pacchetto su questa finestra",
     "Arrastra el paquete a esta ventana"},
};
static_assert(sizeof(kTable) / sizeof(kTable[0]) == size_t(UiStr::Count),
              "every UiStr needs its four strings, in enum order");
} // namespace

int UiTextLanguage()
{
    switch (Settings_Language())
    {
        case 4: return 4;   // French
        case 6: return 6;   // Italian
        case 5: return 5;   // Spanish
        default: return 1;  // English — and Japanese (2) / Korean (7), which
                            // neither menu's font can draw
    }
}

const char* UiText(UiStr id)
{
    const size_t i = size_t(id);
    if (i >= size_t(UiStr::Count))
        return "?";
    const Entry& e = kTable[i];
    switch (UiTextLanguage())
    {
        case 4: return e.fr;
        case 6: return e.it;
        case 5: return e.es;
        default: return e.en;
    }
}
