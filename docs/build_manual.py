import os
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Image,
                                Table, TableStyle, PageBreak, KeepTogether, NextPageTemplate)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

F = "/usr/share/fonts/truetype/dejavu/"
pdfmetrics.registerFont(TTFont("Body", F + "DejaVuSans.ttf"))
pdfmetrics.registerFont(TTFont("BodyB", F + "DejaVuSans-Bold.ttf"))
pdfmetrics.registerFont(TTFont("BodyI", F + "DejaVuSans-Oblique.ttf"))
pdfmetrics.registerFontFamily("Body", normal="Body", bold="BodyB", italic="BodyI", boldItalic="BodyB")

ACCENT = colors.HexColor("#a5631b")
AMBER = colors.HexColor("#c47f1c")
INK = colors.HexColor("#1d1d22")
GREY = colors.HexColor("#6b6b73")
LIGHT = colors.HexColor("#f2f3f2")

body = ParagraphStyle("body", fontName="Body", fontSize=10.5, leading=15.5, textColor=INK, spaceAfter=7, alignment=TA_LEFT)
small = ParagraphStyle("small", parent=body, fontSize=9, leading=12.5, textColor=GREY)
h1 = ParagraphStyle("h1", fontName="BodyB", fontSize=19, leading=24, textColor=INK, spaceBefore=4, spaceAfter=10)
h2 = ParagraphStyle("h2", fontName="BodyB", fontSize=13, leading=17, textColor=ACCENT, spaceBefore=12, spaceAfter=5)
cell = ParagraphStyle("cell", parent=body, fontSize=9, leading=12, spaceAfter=0)
cellb = ParagraphStyle("cellb", parent=cell, fontName="BodyB")
note = ParagraphStyle("note", parent=body, fontSize=9.8, leading=14, backColor=LIGHT, borderPadding=(8, 10, 8, 10),
                      leftIndent=10, rightIndent=10, spaceBefore=6, spaceAfter=12)

S = []
P = lambda t, st=body: S.append(Paragraph(t, st))


def table(rows, widths):
    data = [[Paragraph(c, cellb if i == 0 else cell) for c in r] for i, r in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1)
    t.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#e4efe9")),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LINEBELOW", (0, 0), (-1, -1), 0.4, colors.HexColor("#d5d7d5")),
        ("TOPPADDING", (0, 0), (-1, -1), 5), ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
        ("LEFTPADDING", (0, 0), (-1, -1), 6), ("RIGHTPADDING", (0, 0), (-1, -1), 6),
    ]))
    S.append(t)
    S.append(Spacer(1, 10))


# ------------------------------------------------------------------ cover
S.append(Spacer(1, 70 * mm))
S.append(Paragraph("DVIANCE", ParagraphStyle("c1", fontName="BodyB", fontSize=34, leading=40, textColor=INK)))
S.append(Paragraph("MID RECOVER", ParagraphStyle("c2", fontName="BodyB", fontSize=34, leading=42, textColor=ACCENT)))
S.append(Spacer(1, 8))
S.append(Paragraph("Manuel d'utilisation — version 1.9.2", ParagraphStyle("c3", fontName="Body", fontSize=14, leading=20, textColor=GREY)))
S.append(Spacer(1, 18))
S.append(Paragraph("Restauration du mid, compatibilité mono et phantom center, en trois bandes.<br/>"
                   "VST3 (Windows, macOS), AU (macOS) et JSFX (REAPER).",
                   ParagraphStyle("c4", parent=body, fontSize=11, leading=16, textColor=GREY)))
S.append(NextPageTemplate("main"))
S.append(PageBreak())

# ------------------------------------------------------------------ 1
P("1. À quoi sert Mid Recover", h1)
P("Certaines sources sont trop larges : synthés en unisson très désaccordé, chorus, doublages décalés, effet Haas, "
  "réverbérations stéréo. En stéréo, elles sonnent amples ; en mono, une partie de leur énergie s'annule et le mix perd "
  "de la puissance. Réduire simplement la largeur ne règle pas le problème, car le contenu en opposition de phase "
  "disparaît au lieu de revenir au centre.")
P("Mid Recover sépare le signal en trois bandes et travaille chacune en Mid/Side. Il peut rétrécir une bande et "
  "replier dans le centre ce qui s'annulerait en mono (<b>Recover</b>), surveiller et corriger automatiquement la "
  "compatibilité mono (<b>Mono Guard</b>), régler le niveau du centre façon Waves Center (<b>Center</b>), et agir sur le "
  "centre fantôme réel, c'est-à-dire ce que l'oreille place au milieu (<b>Phantom center</b>).")
P("Le plugin est pensé pour rester propre en mastering : tous les réglages au neutre, la sortie est identique au bit "
  "près à l'entrée, et le traitement n'ajoute que la correction demandée.", note)

# ------------------------------------------------------------------ 2
P("2. Installation", h1)
P("<b>Windows.</b> Copiez <i>DVIANCE Mid Recover.vst3</i> dans <i>C:\\Program Files\\Common Files\\VST3</i>, puis relancez "
  "le scan des plugins de votre DAW.")
P("<b>macOS.</b> Copiez le fichier <i>.vst3</i> dans <i>~/Library/Audio/Plug-Ins/VST3</i> et, pour Logic ou les hôtes AU, le "
  "fichier <i>.component</i> dans <i>~/Library/Audio/Plug-Ins/Components</i>. Le plugin n'est pas signé : lancez une fois "
  "dans le Terminal <i>xattr -dr com.apple.quarantine</i> suivi du chemin du plugin, sinon macOS refusera de le charger.")
P("<b>REAPER (JSFX).</b> Placez <i>DVIANCE_MidRecover.jsfx</i> dans le dossier Effects de REAPER (Options &gt; Show REAPER "
  "resource path). Le JSFX peut aussi être chargé dans d'autres DAW via l'hôte gratuit YSFX.")
P("Les versions VST3 et AU se compilent automatiquement à chaque modification du dépôt GitHub du projet, dans l'onglet "
  "Actions.", small)

# ------------------------------------------------------------------ 3
S.append(PageBreak())
P("3. L'interface", h1)
img = Image(os.path.join(os.path.dirname(os.path.abspath(__file__)), "MidRecover_interface.png"), width=170 * mm, height=170 * mm * 724 / 1290)
S.append(img)
S.append(Paragraph("Exemple : Mono Guard actif sur le médium et l'aigu, Recover à 150 % sur le grave, Gain match actif. À droite : vectorscope, ruban stéréo par fréquence et historique de corrélation.", small))
P("L'interface se lit de haut en bas. La <b>barre du haut</b> réunit les presets, le comparateur A/B, la case Single "
  "band, le Bypass, le mode de traitement, le menu Monitor (ce que vous écoutez) et l'interrupteur Tips. Viennent ensuite <b>trois cadres de bande</b>, grave, médium et aigu ; leur titre "
  "indique la plage de fréquences réelle, mise à jour quand vous déplacez les crossovers. Chaque cadre contient le "
  "vumètre de la bande, un bouton S (solo), la case Guard et quatre boutons rangés en deux sections : IMAGE (Width, Recover) et CENTRE "
  "(Center, Phantom). Ces boutons n'agissent que sur leur bande.")
P("Le cadre <b>GLOBAL</b> rassemble les réglages communs aux trois bandes : les deux fréquences de séparation, la "
  "tolérance et la réaction du Mono Guard, le Focus et la protection des transitoires du phantom center, le gain de sortie et le Gain match. Tout en bas, le "
  "<b>panneau Tips</b> donne un diagnostic en temps réel. Le cadre <b>ANALYSE</b>, à droite, montre le vectorscope et "
  "le ruban stéréo par fréquence et l'historique de corrélation (chapitre 9).")
P("La fenêtre est redimensionnable : tirez son coin inférieur droit. Les proportions sont conservées, de 60 à 160 % de "
  "la taille d'origine, et la taille est mémorisée avec le projet.")

P("Lire le vumètre de corrélation", h2)
P("Chaque bande a un vumètre gradué de +1 à −1. En haut (+1), la bande est parfaitement mono ; au milieu (0), gauche et "
  "droite n'ont aucun lien ; en bas (−1), tout s'annule en mono. Le <b>trait blanc</b> montre le signal qui entre. La "
  "<b>barre</b> montre le signal qui sort après traitement : crème quand c'est sain, rouge sous zéro. Le <b>trait "
  "ambre</b> est la tolérance du Mono Guard. La fine <b>jauge ambre</b> à droite descend quand Guard rétrécit la bande, "
  "comme un indicateur de réduction de gain ; quand Guard est coché, le pourcentage de réduction s'affiche sous les "
  "valeurs in et out.")

# ------------------------------------------------------------------ 4
S.append(PageBreak())
P("4. Les réglages de bande", h1)
P("<b>Width</b> règle la largeur de la bande, de 0 à 200 %. À 100 % rien ne change ; en dessous, le Side est réduit "
  "(0 % rend la bande mono) ; au-dessus, la bande est élargie. Élargir augmente le risque de pertes en mono : gardez un "
  "œil sur le vumètre.")
P("<b>Recover</b> va de 0 à 200 %. Jusqu'à 100 %, il décide du sort du Side retiré par Width ou par Mono Guard : à 0 %, "
  "il est simplement supprimé ; à 100 %, valeur par défaut, il est replié dans le centre, décorrélé pour ne pas créer "
  "de filtrage. Recover est intelligent : il ne récupère que la part du Side qui s'annulerait réellement en mono. Une "
  "source simplement pannée sur un côté ne prend donc pas de niveau quand vous la rétrécissez ; une source en "
  "opposition de phase, elle, retrouve tout son niveau.")
P("En Linear phase, ce qui est replié au centre subit une rotation exacte de 90° : l'image reste parfaitement "
  "symétrique, quelle que soit la largeur, et la récupération reste complète jusqu'à 25 Hz environ (−0,7 dB à 20 Hz). "
  "En Zero latency, faute de latence, cette rotation n'est pas possible et le plugin utilise un décorrélateur. Sur des "
  "sons tenus et une largeur intermédiaire (Width entre 10 et 90 % avec Recover), certaines notes peuvent alors se "
  "décaler à gauche ou à droite. Pour ce type de réglage sur des pads ou des accords, préférez le mode Linear phase. "
  "À Width 0 % ou 100 %, le problème ne se pose pas.", note)
P("Au-delà de 100 %, Recover renforce en mono ce qui s'y annule, même avec Width à 100 % : un pad très large ou une "
  "réverbération qui disparaît sur une enceinte mono redevient présent. À 200 %, ce contenu est restitué en mono à son "
  "niveau stéréo d'origine, et jusqu'à +6 dB au-dessus si la bande est aussi rétrécie. En stéréo, on ajoute au centre "
  "une copie décorrélée de ce contenu : poussé fort, cela peut adoucir les transitoires ou donner un léger effet "
  "chorus. Montez progressivement en écoutant en Mono check, puis vérifiez en stéréo.")
P("En Linear phase, la plage au-delà de 100 % ajoute aussi une logique de <b>puissance</b>. Jusqu'à 100 %, Recover "
  "garde un mono exact : une source pannée que vous rétrécissez conserve son niveau en mono, mais perd environ 3 dB "
  "en stéréo, puisqu'elle passe d'un côté au centre. Au-delà, la part pannée de ce que vous retirez est elle aussi "
  "repliée au centre, avec une rotation exacte de 90° qui évite toute coloration. À 200 %, ce que vous rétrécissez "
  "garde tout son poids stéréo ; en contrepartie, ces éléments pannés deviennent jusqu'à 3 dB plus forts en mono. "
  "Cette logique n'agit que sur ce que Width ou Guard retirent, donc pas à Width 100 %. Elle n'existe pas en Zero "
  "latency, où elle créerait du filtrage en peigne.")
P("<b>Center</b> est le gain du Mid de la bande, de −12 à +12 dB. Il avance ou recule tout ce qui est commun aux deux "
  "canaux, à la manière d'un Waves Center. C'est un réglage large : il entraîne aussi la part centrale des éléments "
  "pannés et des réverbérations.")
P("<b>Phantom</b> est le gain du centre fantôme, de −6 à +6 dB par pas de 0,05 dB. Contrairement à Center, il ne touche "
  "que ce qui arrive au même niveau et en phase des deux côtés, fréquence par fréquence : en pratique la voix lead, "
  "la snare et les attaques. Il n'existe que sur les bandes médium et aigu : le grave, sous la coupure Low/Mid (120 Hz en "
  "Single band), est volontairement exclu du traitement, filtre raide à l'appui, pour ne jamais modifier l'équilibre "
  "kick/basse. Il n'est actif qu'en mode Linear phase (voir chapitre 6) ; en Zero latency, le bouton "
  "apparaît grisé.")
P("<b>Guard</b> active le Mono Guard sur la bande (chapitre 5).")

P("Plages et valeurs par défaut", h2)
table([
    ["Réglage", "Plage", "Défaut", "Rôle"],
    ["Width", "0 à 200 %", "100 %", "Largeur de la bande"],
    ["Recover", "0 à 200 %", "100 %", "Repli dans le centre de ce qui s'annulerait en mono ; au-delà de 100 %, renfort mono"],
    ["Center", "−12 à +12 dB", "0 dB", "Gain du Mid de la bande"],
    ["Phantom", "−6 à +6 dB", "0 dB", "Gain du centre fantôme, médium et aigu (Linear phase)"],
    ["Guard", "Off / On", "Off", "Protection mono automatique"],
    ["Low/Mid", "40 à 1000 Hz", "180 Hz", "Séparation grave / médium"],
    ["Mid/High", "1 à 12 kHz", "2,5 kHz", "Séparation médium / aigu (toujours au moins le double de Low/Mid)"],
    ["Tolérance", "Strict, Équilibré, Large ou Perso", "Équilibré", "Seuil d'intervention du Mono Guard"],
    ["Réaction", "Lente, Moyenne, Rapide", "Lente", "Vitesse du Mono Guard"],
    ["Focus", "1 à 10", "4", "Sélectivité du phantom center"],
    ["Transients", "0 à 100 %", "60 %", "Protection des attaques du phantom center"],
    ["Output", "−12 à +12 dB", "0 dB", "Gain de sortie"],
    ["Gain match", "Off / On", "Off", "Compensation automatique du niveau"],
    ["Single band", "Off / On", "Off", "Spectre complet via la bande centrale"],
    ["Mix", "0 à 100 %", "100 %", "Dosage global du traitement (parallèle)"],
    ["Bypass", "Off / On", "Off", "Signal d'origine, latence compensée"],
    ["Solo", "Off, Low, Mid, High", "Off", "Écoute d'une seule bande"],
], [28 * mm, 42 * mm, 22 * mm, 78 * mm])

# ------------------------------------------------------------------ 5
P("5. Mono Guard", h1)
P("Mono Guard protège une bande contre les pertes en mono sans que vous ayez à surveiller le vumètre. Cochez Guard sur "
  "une bande : tant que sa corrélation de sortie reste au-dessus du trait ambre, il ne fait rien. Si elle descend "
  "durablement dessous, il calcule la largeur exacte qui permet de revenir au niveau du trait, en tenant compte de ce "
  "que Recover replie au centre, et s'y rend en douceur. La correction est proportionnelle : un petit écart donne une "
  "petite correction. La quantité repliée suit le réglage Recover de la bande ; à 0 %, Guard se contente de rétrécir.")
P("Guard mesure la corrélation sur une durée qui dépend de la Réaction, alors que le vumètre de la bande montre "
  "l'image en temps réel. Il est donc normal de voir la barre plonger brièvement sous le trait ambre sans que Guard "
  "intervienne : il ignore les creux passagers et ne corrige que ce qui dure.", note)
P("La <b>Tolérance</b> fixe ce seuil. <b>Strict</b> (0,3) intervient tôt et garde une image serrée, utile pour la radio, "
  "les clubs ou la gravure vinyle. <b>Équilibré</b> (0) laisse passer tout le stéréo large mais sain et n'agit que "
  "quand une bande commence à s'annuler en mono ; il convient à la plupart des situations. <b>Large</b> (−0,3) laisse "
  "beaucoup de liberté et ne rattrape que les annulations franches. Pour un réglage fin, "
  "faites glisser le trait ambre directement sur n'importe quel vumètre ; la tolérance passe alors en <b>Perso</b> et sa "
  "valeur s'affiche dans le cadre GLOBAL.")
P("La <b>Réaction</b> règle à la fois la durée de mesure et la vitesse de correction. <b>Lente</b> agit comme une correction invisible qui suit l'évolution du morceau, "
  "idéale en mastering. <b>Moyenne</b> convient au mix. <b>Rapide</b> attrape les effets stéréo ponctuels, au risque "
  "d'entendre l'image bouger. Le retour à la largeur d'origine est toujours quatre fois plus lent que la correction, "
  "pour éviter que l'image ne « respire ».")
table([
    ["Tolérance", "Corrélation visée", "Réaction", "Mesure", "Correction"],
    ["Strict", "0,3", "Lente", "450 ms", "300 ms"],
    ["Équilibré", "0", "Moyenne", "120 ms", "80 ms"],
    ["Large", "−0,3", "Rapide", "30 ms", "20 ms"],
], [30 * mm, 38 * mm, 30 * mm, 36 * mm, 36 * mm])

# ------------------------------------------------------------------ 6
P("6. Modes de traitement", h1)
P("<b>Zero latency</b> est le mode par défaut. Il n'ajoute aucun retard, ce qui le rend utilisable en enregistrement ou "
  "en jeu live. Les bandes sont séparées par un crossover complémentaire : elles se ré-additionnent toujours exactement "
  "au signal d'origine. Ses pentes sont plus douces que celles d'un crossover classique, ce qui reste en général "
  "inaudible pour un traitement d'image stéréo. Le phantom center n'est pas disponible dans ce mode.")
P("<b>Linear phase</b> utilise des filtres FIR à phase linéaire, avec une séparation de plus de 100 dB entre les bandes et "
  "aucune rotation de phase, ainsi que l'analyse spectrale du phantom center. Il ajoute une latence de 4096 échantillons "
  "à 44,1 et 48 kHz (environ 93 et 85 ms), et du double ou du quadruple d'échantillons aux fréquences plus élevées, pour "
  "une durée équivalente. Le plugin annonce cette latence à votre DAW, qui la compense automatiquement. Comme tout "
  "traitement à phase linéaire, il peut produire un léger pré-écho sur les transitoires très marqués quand on pousse "
  "fort les réglages. Il consomme plus de ressources que le mode Zero latency, environ 5 % d'un cœur à 48 kHz.")
P("<b>Changer de mode en cours de lecture</b> se fait sans clic : le son s'efface en 10 ms, le moteur change, puis le "
  "son revient en fondu. En passant en Linear phase, il y a en plus un court silence (la durée de la latence, environ "
  "85 ms) le temps que le moteur se remplisse. La latence annoncée au DAW change aussi : si votre DAW ne la recompense "
  "pas immédiatement, relancez simplement la lecture. En Linear phase, <b>déplacer un crossover</b> est également sans "
  "clic : les nouveaux filtres sont préparés en arrière-plan puis prennent le relais en fondu. Le changement s'entend "
  "donc environ 0,2 s après le geste, et une automation rapide est suivie par paliers successifs.")
P("<b>Single band.</b> La case Single band, dans la barre du haut, désactive le multibande. Seule la bande centrale "
  "reste active, renommée FULL : ses réglages, son vumètre et son Guard s'appliquent alors au spectre complet, sans "
  "aucun crossover. Les bandes grave et aigu, ainsi que les fréquences de séparation, sont grisées et ignorées, mais "
  "leurs réglages sont conservés pour le retour en multibande. Le phantom center suit la même logique : seul le gain "
  "Phantom de la bande centrale s'applique, sur tout le spectre. Ce mode convient aux corrections globales rapides ou "
  "aux sources dont le problème de largeur n'est pas lié à une zone de fréquence. Il fonctionne dans les deux modes de "
  "traitement et reste transparent au bit près au neutre.")
P("Dans les deux modes, avec tous les réglages au neutre, la sortie est identique au bit près à l'entrée, retard compris "
  "en Linear phase. Le plugin ne filtre jamais le signal sec : il lui ajoute seulement les corrections demandées. Ne "
  "l'utilisez donc pas en parallèle avec une copie non traitée du signal en Linear phase sans compenser la latence.", note)

P("7. Phantom center", h1)
P("Le Mid n'est pas « ce qu'on entend au centre » : c'est la somme de ce qui est commun à gauche et à droite. Une guitare "
  "pannée à 70 % ou une réverbération large y laissent une bonne partie de leur énergie. Monter le Mid monte donc aussi "
  "ces éléments et resserre l'image. Le phantom center ne retient que ce que l'oreille place réellement au milieu, ce "
  "qui permet d'avancer ou de reculer la voix et la snare sans toucher à la largeur du reste. Le grave est exclu : "
  "sous la coupure Low/Mid, le phantom center n'agit pas, même en écoute Phantom center only.")
P("Pour la compatibilité mono, il agit dans les deux sens : remonter légèrement le centre solidifie le mix en mono sans "
  "le rétrécir en stéréo ; le baisser donne une impression de largeur sans pousser le Side, donc sans créer "
  "d'annulations. Il peut aussi dépanner pour rééquilibrer une voix noyée dans un mix dont vous n'avez pas les pistes.")
P("Le réglage <b>Focus</b> fixe la sélectivité de l'extraction. À 4, valeur par défaut, l'extraction est équilibrée ; "
  "plus haut, seul le centre strict est touché. Vérifiez toujours ce qui est extrait avec Monitor &gt; Phantom center "
  "only : vous devriez entendre surtout la voix et la rythmique. Si des guitares ou des réverbérations s'y glissent, "
  "montez le Focus.")
P("Le réglage <b>Transients</b> (Transient protect) évite que le phantom center accentue les attaques. Les consonnes, "
  "plosives et frappes sont les moments les plus purement centraux d'un mix : sans protection, elles reçoivent le "
  "gain complet alors que le corps de la voix, mêlé au reste, n'en reçoit qu'une partie, ce qui crée des crêtes. Avec "
  "la protection, le plugin compare à chaque fréquence le niveau instantané à son niveau récent et, sur une attaque, "
  "n'applique le gain qu'au niveau tenu. La voix est avancée dans son ensemble, sans que ses attaques ressortent. À "
  "0 %, le comportement est brut ; la valeur par défaut, 60 %, convient à la plupart des cas, et 100 % aux voix très "
  "percussives. Sur un test avec attaques centrées, l'accentuation passe de +1,35 dB sans protection à +0,1 dB à 100 %.")
P("En mastering, des valeurs de 0,3 à 1,5 dB suffisent. Comme seule la différence est ajoutée, un réglage de +1 dB "
  "n'ajoute qu'environ 12 % du signal extrait : les éventuelles imperfections de l'extraction restent très en dessous "
  "du programme. Sur des mixes très denses, où le centre et les côtés se recouvrent beaucoup en fréquence, restez "
  "léger.", note)

# ------------------------------------------------------------------ 8
P("8. Gain match", h1)
P("Monter Center, Phantom ou Recover augmente le niveau global, et l'oreille préfère toujours ce qui est plus fort : "
  "les comparaisons avant/après sont alors faussées. L'option <b>Gain match</b>, dans le groupe SORTIE, compare en "
  "continu le niveau traité au niveau d'origine sur quelques secondes et corrige la sortie en douceur, pour que seul "
  "l'équilibre change, pas le volume. La compensation appliquée s'affiche sous la case. Elle reste exactement à 0 dB "
  "quand tous les réglages sont au neutre, et ne s'applique qu'aux écoutes Stereo et Mono check.")
P("La mesure étant lente, la compensation met quelques secondes à se stabiliser après un changement de réglage. C'est "
  "voulu : un auto-gain rapide ferait pomper le son. Pour l'export final, vous pouvez la garder active ou la désactiver "
  "et ajuster Output à la main.", note)

P("9. Comparer et analyser", h1)
P("<b>Bypass.</b> Le bouton Bypass, dans la barre du haut, fait entendre le signal d'origine pour comparer. Il est "
  "compensé en latence, donc la comparaison reste calée dans le temps même en Linear phase, et il passe par un fondu "
  "de 20 ms pour éviter les clics. Il neutralise aussi Gain match et Output : vous comparez le traitement, pas un "
  "changement de volume. Le bypass de votre DAW utilise le même mécanisme.")
P("<b>Mix.</b> Dans le groupe SORTIE, Mix dose l'ensemble du traitement, de 0 % (signal d'origine) à 100 %. Seules les "
  "corrections sont dosées : c'est un vrai traitement parallèle, sans filtrage en peigne, même en Linear phase, ce "
  "qu'un mélange sec/traité classique ne permet pas. Vous pouvez par exemple régler franchement, puis ne garder que "
  "30 à 50 % de l'effet. Le gain Output reste appliqué à 0 %.")
P("<b>Solo.</b> Le bouton S de chaque bande fait entendre cette bande seule, traitée, sans le phantom center. Recliquez "
  "pour revenir à l'écoute complète. C'est le moyen le plus rapide de repérer où se trouve un problème de largeur et de "
  "placer les crossovers. Le solo n'existe pas en Single band.")
P("<b>Presets et A/B.</b> Le menu Presets propose des points de départ : Init (tout au neutre), Mastering sûr, Grave "
  "mono, Voix devant, Synthé trop large, Élargir sans perte mono et Mono Guard partout. Un preset remet d'abord tout au "
  "neutre, sauf Tips et Bypass. Les boutons A et B sont deux mémoires de réglages : cliquez sur l'autre lettre pour "
  "basculer, le réglage en cours étant mémorisé automatiquement. Le bouton A → B (ou B → A) copie le réglage en cours "
  "dans l'autre mémoire. Les mémoires A/B durent le temps de la session.")
P("<b>Vectorscope.</b> Le cadre ANALYSE montre le signal de sortie tel que vous l'entendez en stéréo. Un signal mono "
  "forme une ligne verticale (axe M) ; plus l'image est large, plus le nuage s'étale ; un nuage qui penche vers "
  "l'horizontale (axe S) signale du contenu en opposition de phase, qui s'annulera en mono. Les diagonales L et R "
  "indiquent les sons pannés à fond.")
P("<b>Ruban stéréo par fréquence.</b> Sous le vectorscope, un ruban parcourt le spectre de 20 Hz à 20 kHz et "
  "montre à la fois la largeur, la position et la phase de chaque zone de fréquences. Son <b>épaisseur</b> indique la "
  "largeur : un ruban fin signale un contenu cohérent, mono ou simplement panné ; un ruban épais, un contenu large ou "
  "décorrélé. Sa <b>position</b> indique le placement : il monte quand le contenu penche à gauche (L) et descend "
  "quand il penche à droite (R). Sa <b>couleur</b> indique la phase : crème quand tout va bien, rouge quand le contenu "
  "est en opposition de phase et s'annulera en mono. Les crossovers sont indiqués en pointillés ambre. Un grave qui "
  "s'épaissit ou rougit est le signe typique d'un bas trop large, à resserrer avec Width sur la bande grave. Comme "
  "tout affichage, il guide l'écoute sans la remplacer : vérifiez toujours en Mono check. Le ruban intègre le "
  "signal sur environ deux secondes et lisse les fréquences voisines : il montre la tendance, pas chaque transitoire, "
  "et met donc un instant à réagir après un changement de réglage.")
P("<b>Historique de corrélation.</b> Sous le ruban, la courbe retrace la corrélation globale de sortie sur les "
  "cinq dernières secondes, avec la tolérance du Mono Guard en ambre. Elle distingue un problème ponctuel, comme un "
  "effet sur quelques notes que Guard suffit à traiter, d'un problème permanent, qu'il vaut mieux corriger avec Width "
  "et Recover.")

P("10. Monitor et Tips", h1)
P("Le menu <b>Monitor</b> propose quatre écoutes. <b>Stereo</b> est l'écoute normale. <b>Mono check</b> somme la sortie en "
  "mono pour vérifier la compatibilité. <b>Recovered only</b> fait entendre uniquement ce que Recover et Mono Guard "
  "réinjectent dans le centre, pratique pour doser. <b>Phantom center only</b> fait entendre le centre extrait (mode "
  "Linear phase). Pensez à revenir sur Stereo avant d'exporter.")
P("Quand <b>Tips</b> est activé, chaque réglage affiche une info-bulle au survol, et le panneau du bas diagnostique en "
  "continu la bande la moins compatible mono : il signale une corrélation négative ou faible et propose des réglages de "
  "départ. Il indique aussi ce que fait le Mono Guard (par exemple « Médium : Guard rétrécit de 35 % pour tenir la "
  "tolérance Équilibré »), et rappelle quand le phantom center est inactif à cause du mode.")

P("11. Méthodes de travail", h1)
P("Rattraper une source trop large", h2)
P("Placez Mid Recover sur la piste ou le bus concerné. Repérez la bande dont le trait blanc est bas ou sous zéro. "
  "Laissez Recover à 100 % et descendez Width de cette bande jusqu'à ce que la barre ne soit plus rouge, en général entre 30 "
  "et 70 %. Comparez en Mono check : la source doit garder son niveau et sa présence. Si le problème est intermittent, "
  "laissez Width à 100 % et cochez plutôt Guard.")
P("Un grave mono et solide", h2)
P("Réglez Low/Mid entre 100 et 200 Hz et Width de la bande grave entre 0 et 20 %. Le bas du spectre devient compact, "
  "plus puissant sur les petits systèmes et compatible avec la gravure vinyle.")
P("Sécuriser un master", h2)
P("Partez du preset Mastering sûr, ou passez en Linear phase et cochez Guard sur les trois bandes avec la tolérance Équilibré et la réaction Lente : le "
  "plugin n'interviendra que sur les passages problématiques. Si besoin, ajustez le centre avec Phantom par petites "
  "touches, après avoir vérifié l'extraction en Phantom center only. Comparez avec Bypass, dosez avec Mix si besoin, "
  "et un dernier passage en Mono check confirme le résultat.")

P("12. Questions fréquentes", h1)
P("<b>Pourquoi Recover ne change rien ?</b> Jusqu'à 100 %, il ne s'applique qu'au Side retiré : laissez Width sous "
  "100 %, activez Guard, ou montez Recover au-delà de 100 %. Et si la source est simplement pannée, ou déjà compatible "
  "mono, il n'y a rien à récupérer, c'est voulu.")
P("<b>Pourquoi Phantom et Focus sont-ils grisés ?</b> Le phantom center demande une analyse spectrale qui n'existe qu'en "
  "mode Linear phase.")
P("<b>Le plugin colore-t-il le son au neutre ?</b> Non : la sortie est identique au bit près, dans les deux modes. Cette "
  "propriété est vérifiée automatiquement à chaque compilation.")
P("<b>Le phantom center fait ressortir les attaques de la voix ?</b> Montez Transients vers 80 à 100 %, et "
  "éventuellement baissez un peu le Focus.")
P("<b>Pourquoi le niveau bouge-t-il lentement après un réglage ?</b> C'est Gain match qui se recale sur quelques "
  "secondes. Désactivez-le si vous préférez régler le niveau vous-même.")
P("<b>Quelle version ai-je ?</b> Le numéro est affiché à côté du nom du plugin, en haut à gauche. Il change à "
  "chaque mise à jour, ce qui permet aussi à votre DAW de détecter la nouvelle version.")
P("<b>Le plugin accepte-t-il le mono ?</b> Non, il est conçu pour une entrée et une sortie stéréo.")
S.append(Spacer(1, 16))
P("DVIANCE Mid Recover 1.9.2 — DVIANCE, Bruxelles.", small)


# ------------------------------------------------------------------ page decoration
def cover(c, d):
    c.saveState()
    c.setFillColor(colors.HexColor("#151517"))
    c.rect(0, A4[1] - 52 * mm, A4[0], 52 * mm, fill=1, stroke=0)
    c.setFillColor(ACCENT)
    c.rect(0, A4[1] - 54 * mm, A4[0], 2 * mm, fill=1, stroke=0)
    c.restoreState()


def page(c, d):
    c.saveState()
    c.setFont("Body", 8.5)
    c.setFillColor(GREY)
    c.drawString(20 * mm, 12 * mm, "DVIANCE Mid Recover — Manuel")
    c.drawRightString(A4[0] - 20 * mm, 12 * mm, str(d.page))
    c.setStrokeColor(colors.HexColor("#d5d7d5"))
    c.setLineWidth(0.5)
    c.line(20 * mm, 16 * mm, A4[0] - 20 * mm, 16 * mm)
    c.restoreState()


doc = BaseDocTemplate(os.path.join(os.path.dirname(os.path.abspath(__file__)), "DVIANCE_MidRecover_Manuel.pdf"), pagesize=A4,
                      leftMargin=20 * mm, rightMargin=20 * mm, topMargin=20 * mm, bottomMargin=22 * mm,
                      title="DVIANCE Mid Recover — Manuel", author="DVIANCE")
fr = Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="f")
doc.addPageTemplates([PageTemplate(id="cover", frames=[fr], onPage=cover),
                      PageTemplate(id="main", frames=[fr], onPage=page)])
doc.build(S)
print("ok")
