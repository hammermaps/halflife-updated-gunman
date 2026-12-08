# Plan: Gunman-Entities in Klassenmodule aufteilen

## Ziel

Alle Gunman-spezifischen Server-Entities werden aus den Sammeldateien in eigene Klassenmodule verschoben. Eine Entity wie `CDecoreSack` bekommt `dlls/gunman/CDecoreSack.h` und `dlls/gunman/CDecoreSack.cpp`. Gemeinsames Gunman-Verhalten wandert in passende Gunman-Basisklassen, damit die Änderungen nicht länger direkt an `CBaseMonster` hängen.

Die Zielhierarchien für die ersten Familien sind:

```text
CBaseMonster
└── CGunmanMonster
    └── CAIGirl

CBaseMonster
└── CBaseDecore
    └── CDecoreSack
```

`CBaseDecore` bleibt zunächst ein direkter `CBaseMonster`-Nachfolger wie in diesem Entwurf. Nur wenn die Bestandsanalyse zeigt, dass jede Decore zwingend die gemeinsamen `CGunmanMonster`-Dienste braucht, wird `CBaseDecore` stattdessen davon abgeleitet. Entity-Klassennamen, Map-Klassennamen und Laufzeitverhalten bleiben bei der Extraktion gleich.

## Umfang und Ablage

Im Umfang sind alle Gunman-spezifischen serverseitigen `LINK_ENTITY_TO_CLASS`-Klassen: Monster, Deko, Kartenobjekte, Fahrzeuge, Trigger, Projektile, Gobs, Ammo- und Waffen-Entities. Stock-SDK-Klassen bleiben an ihrem bisherigen Ort. Die Extraktion richtet sich nach C++-Klassen, nicht allein nach der aktuellen Datei oder Map.

Zielstruktur:

```text
dlls/gunman/
  CGunmanMonster.h/.cpp
  CBaseDecore.h/.cpp
  CDecoreSack.h/.cpp
  CAIGirl.h/.cpp
  ...
  CMakeLists.txt
  gunman_entity_manifest.md
```

Jede konkrete Klasse erhält genau ein Header/Implementierungspaar. Kleine Hilfs- oder Projektilklassen erhalten ebenfalls eigene Paare, wenn sie selbst als Entity registriert sind. Gemeinsam verwendete Nicht-Entity-Helfer kommen in eng begrenzte `gunman_*`-Hilfsdateien und nicht in einen neuen Sammel-Monolithen.

`LINK_ENTITY_TO_CLASS` bleibt in der `.cpp` der konkreten Klasse. Header enthalten nur die Deklaration und erforderliche Basisklassen; Includes werden möglichst durch Forward-Deklarationen ersetzt. Save/Restore-Deskriptoren (`TYPEDESCRIPTION`), `IMPLEMENT_SAVERESTORE`, Export-Think/Touch/Use-Methoden und statische Daten wandern vollständig mit ihrer Klasse.

## Vorarbeit: vollständiges Klasseninventar

Vor dem Verschieben wird `gunman_entity_manifest.md` aus den aktuellen `LINK_ENTITY_TO_CLASS`-Registrierungen erzeugt und manuell gegen Karten-/FGD-Klassennamen geprüft. Pro Eintrag werden festgehalten:

- Map-Klassenname und C++-Klasse;
- aktuelle Datei und aktuelle Basisklasse;
- geplante Zieldatei und neue Basisklasse;
- Eltern-/Kindklassen, gemeinsam genutzte Helfer und Nutzer-Maps;
- Save/Restore-Felder, externe Referenzen und Build-Eintrag;
- Teststatus: Build, Entity-Spawn, Save/Load, Karten-Smoke-Test.

Besonders zu inventarisieren sind die 4.300-Zeilen-Datei `gunman_custom_entities.cpp`, die Map-Sammeldateien `rust*_misc.cpp`, `mayan*_misc.cpp`, `rebar_*.cpp`, `cinematic2_misc.cpp` und `west1_misc.cpp` sowie die Familien `human_*`, `vehicle_tank.cpp`, `endboss.cpp` und `cutcontent_penta_battery.cpp`. Die aktuelle Datei `rebar_fauna.cpp` enthält unter anderem `CDecoreSack` und `CAIGirl`; die neue Basisklasse darf diese beiden unterschiedlichen Verhaltensfamilien nicht vermischen.

## Basisklassen und Zuständigkeiten

### `CGunmanMonster : CBaseMonster`

Enthält ausschließlich Verhalten, das mehrere Gunman-Monster teilen und das nicht zum generischen Half-Life-SDK gehört. Vorgesehene Kandidaten aus dem aktuellen Diff:

- Gunman-Monsterprofil und dessen Anwendung auf Blutfarbe, Blut-Sprite und Sichtfeld;
- Gunman-Blutspray in `TraceBleed`;
- Gunman-spezifische Gib-Auswahl;
- kleine Wrapper für Gunman-Angriffs-/Trace-Daten, sofern mehrere Monster sie brauchen;
- gemeinsame Gunman-Monster-Initialisierung.

`CAIGirl`, Gunner, Rustbit, Maggot, Scorpion, Gator, Renesaur, Ourano, Xenome, Gunman-Endgegner und weitere tatsächlich passende Monster werden schrittweise auf `CGunmanMonster` umgestellt. Die Basisklasse enthält keine für alle Gunman-Entities erzwungene KI: spezielle Entities dürfen bei `CBaseMonster`, `CGrenade`, `CBaseEntity`, `CBaseBird` oder einer bestehenden SDK-Familie bleiben, wenn ihr Verhalten das erfordert.

### `CBaseDecore`

Nimmt nur die gemeinsamen Dekorationsregeln auf, die heute in `CDecore` stecken, etwa gemeinsame Spawn-/Precache-/Use-/Think-Logik und zugehörige Save/Restore-Felder. Bestehende `CDecore*`-Klassen werden auf diese Basisklasse umgestellt. `CDecoreSack` wird nur dann davon abgeleitet, wenn die Verhaltensprüfung bestätigt, dass es tatsächlich dieselben Decore-Invarianten nutzt; andernfalls bleibt es `CGunmanMonster` oder `CBaseMonster`. Keine bloße Namensähnlichkeit als Vererbungsgrund.

### Änderungen, die nicht blind in `CGunmanMonster` verschoben werden

Jede Änderung an `CBaseMonster` wird vor der Extraktion einzeln klassifiziert:

| Änderung im aktuellen Stand | Plan |
| --- | --- |
| `MonsterProfile()`-Hook und Profilwerte | Gunman-spezifisch in `CGunmanMonster` verschieben; Baseline-Hook aus `CBaseMonster` entfernen, sofern keine SDK-weit neutrale Schnittstelle gebraucht wird. |
| Profil-Blutspray / `TraceBleed` | Override in `CGunmanMonster`; Standardverhalten der SDK-Basis erhalten. |
| `CustomGibModel()` | Gunman-Gib-Auswahl aus der Basis herauslösen. Falls `CBaseMonster::GibMonster()` dafür einen Hook braucht, zuerst Gib-Auswahl in einen neutralen Helper/strategischen Parameter aufteilen; nicht stillschweigend Gunman-Defaultverhalten für Stock-Monster einführen. |
| `m_flCineGraceEnd` | Derzeit von `CGenericMonster` und Gunman-Figuren genutzt. Nicht verschieben, bevor geklärt ist, ob der Fix ein allgemeiner Scripted-Sequence-Fix ist. Falls allgemein: SDK-Basisteil behalten und sauber dokumentieren; falls nur Gunman: Grace-Zustand in den jeweiligen abgeleiteten Klassen halten. Save/Restore mitprüfen. |
| `SetActivity()`-Korrektur für vorherige Activity und Script-Aktivitätstags | Generischer AI-/Cinematic-Fix; als eigenständige SDK-Korrektur behandeln, nicht als Gunman-Monsterfunktion tarnen. |
| erweiterte `FTriangulate()`-Routensuche | Betrifft aktuell alle `CBaseMonster`. Separat entscheiden: allgemeiner Nav-Fix oder opt-in Gunman-Override. Im Gunman-Fall Funktion virtualisieren bzw. Route-Helfer extrahieren, statt Gunman-Regeln global auf Stock-Monster anzuwenden. |
| 21×21-Beziehungstabelle und neue Gunman-Classify-Werte | Klassenwerte müssen bidirektional mit Stock-Monstern funktionieren. Als gemeinsame Schnittstelle/Beziehungshilfe planen; ein reiner Override in `CGunmanMonster` könnte asymmetrische Beziehungen erzeugen. Bounds für Classify-Indizes absichern. |
| Diagnoseausgaben und `TaskFail()`-Logging | Aus Basisklassen entfernen oder hinter einem Debug-Schalter kapseln; nicht als reguläres Entity-Verhalten übernehmen. |
| erweiterte `CheckTraceHullAttack`-Parameter | Wenn nur Gunman-Angriffe den Trace benötigen, bevorzugt einen zusätzlichen Gunman-Wrapper verwenden; andernfalls die generische API-Erweiterung separat dokumentieren. |

## Migrationsreihenfolge

1. **Inventar und Baseline sichern.** Manifest aus Registrierungen erstellen. Vorher/nachher Build-Konfigurationen, bekannte Kartenstarts und relevante Entity-Klassen notieren. Keine Verhaltenskorrekturen mit Umzügen vermischen.
2. **Gunman-Basen einführen.** `CGunmanMonster` und `CBaseDecore` deklarieren, gemeinsame Methoden/Felder gezielt übertragen, Save/Restore und Precache-Pfade festlegen. Zunächst ohne Entity-Migration bauen.
3. **Vertikale Probe migrieren.** `CAIGirl` und `CDecoreSack` als getrennte Tests nach `dlls/gunman/` extrahieren. Sie prüfen beide Zielhierarchien. Die jeweiligen `LINK_ENTITY_TO_CLASS`-Namen unverändert lassen.
4. **Decore-Familie.** `CDecore` in `CBaseDecore` überführen; danach `CDecoreBaboon`, `CDecoreHumanGibsParts` samt `CDecoreBodygib`/`CDecoreGutspile`/`CDecoreHatgib`, `CDecoreCactus`, `CDecoreMonkeySkull`, `CDecoreLabstuff`, `CDecoreMushroom`, `CDecoreMushroom2`, `CDecorePrickle`, `CDecoreSittingTubeMortar` und `CDecoreSwampPlants` jeweils einzeln auslagern. Sonderfälle wie `CDecoreCam`, `CDecorePipes`, `CDecoreExplode`, `CDecoreIceBeak` und Gib-Klassen nach tatsächlicher Basisklasse behandeln.
5. **Monolith `gunman_custom_entities.cpp`.** In unabhängige Entity-Module zerlegen: Asteroid/Dummy-Bots, Licht-/Sprecher-/HUD-Entities, Space-/Sphere-Debris und Explosionen, Digits, Hologramm-Familie, Decore-Familie, BigFoot-Crush und verbleibende Klassen. Abhängigkeiten über Header ausdrücken; keine Reihenfolge-Abhängigkeit statischer Registrierung voraussetzen.
6. **Kartenfamilien extrahieren.** `mayan*`, `rust*`, `rebar*`, `west1*`, `cinematic2_misc.cpp`, `end_misc.cpp`, `endboss.cpp`, `vehicle_tank.cpp`, `cutcontent_penta_battery.cpp` einzeln nach Manifest abarbeiten. Die bestehenden Map-Dateien können während der Übergangsphase als unveränderte Quellreferenz dienen, werden nach jeder abgeschlossenen Gruppe aus CMake entfernt.
7. **Menschen, Waffen und Hilfs-Entities.** `human_base` zuerst als gemeinsame menschliche KI-Basis prüfen, dann Bandit/Gunman/Scientist/Demoman/Unarmed/Chopper trennen. Projektile, Munition und Waffen-Entities ebenfalls einzeln auslagern, falls sie zum Gunman-Code gehören; deren Nachrichten, Weapon-IDs und Event-Dateien im Manifest referenzieren.
8. **Build und Dokumentation abschließen.** Neue `dlls/gunman/CMakeLists.txt` mit expliziter Quellenliste hinzufügen und über `add_subdirectory(gunman)` einbinden. Danach alte Sammeldateien entfernen, README-Dateinamenkonvention, FGD und Entity-Manifest aktualisieren.

## Abnahmekriterien je Entity

Eine Entity gilt erst als migriert, wenn alle Punkte erfüllt sind:

1. genau ein Header-/CPP-Paar unter `dlls/gunman/`, ohne doppelte Definition oder übrig gebliebene Registrierung;
2. derselbe `LINK_ENTITY_TO_CLASS`-Klassenname und unveränderte Map-Keyvalues;
3. gleiche Elternmethoden, Spawnflags, Precache-, Think-, Touch-, Use- und Damage-Pfade;
4. vollständige Save/Restore-Felder und kein verlorener Zustand bei Save/Load;
5. CMake-Quellenliste und Includes korrekt; Debug- und Release-Build kompilieren;
6. Smoke-Test mindestens auf einer Karte, die die Entity tatsächlich platziert; Monster zusätzlich mit Animation/KI und Sequenz-Wiederholung testen;
7. Diffs zeigen nur Extraktion/Vererbungsumstellung, keine unbeabsichtigte Verhaltensänderung.

Nach jeder kleinen Gruppe werden Build und passende Smoke-Tests ausgeführt. Erst nach bestandener Abnahme wird die alte Definition gelöscht. Ein abschließender Audit vergleicht Manifest, alle `LINK_ENTITY_TO_CLASS`-Einträge, FGD-Klassennamen und Karten-Entitynamen.

## Risiken und Gegenmaßnahmen

- **Verdeckte Querverweise:** Vor dem Verschieben alle Verwendungen von Klasse, statischen Methoden und `TYPEDESCRIPTION` suchen; benötigte Klassen über Header deklarieren.
- **Vererbung ändert KI-Verhalten:** Basisklassen nur anhand geteilter Invarianten bilden, nicht anhand ähnlicher Namen. `CAIGirl` und `CDecoreSack` als frühe Gegenproben verwenden.
- **Savegames:** Neue Felder nicht unnötig in die Basisklasse schieben; Feldreihenfolge nicht als Savegame-Format ansehen, aber Deskriptoren und Typen exakt erhalten. Alte Savegame-Kompatibilität explizit prüfen.
- **Globaler SDK-Effekt:** Generische Fixes, Relationship-Matrix und Wegfindung getrennt von Gunman-Overrides halten und in beiden Klassenwelten testen.
- **Build-/Registrierungsfehler:** Explizite CMake-Quellenliste und automatischer Manifest-Audit verhindern, dass eine extrahierte Entity beim Linken fehlt oder doppelt registriert ist.

## Empfohlener erster Arbeitsblock

1. Manifest nur für `rebar_fauna.cpp` und `gunman_custom_entities.cpp` erstellen.
2. `CGunmanMonster` und `CBaseDecore` ohne Entity-Umzüge einführen.
3. `CAIGirl` nach `dlls/gunman/CAIGirl.h/.cpp` migrieren.
4. `CDecoreSack` nach `dlls/gunman/CDecoreSack.h/.cpp` migrieren und die direkte Ableitung von `CBaseDecore` durch In-Game-Verhalten bestätigen.
5. Erst danach die übrige Decore-Familie und den großen Monolithen abarbeiten.
