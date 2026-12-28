# Audit tranzicije Bomi na Qt 6

**28. decembar 2026.** Pregledana je [revizija 14, komit 875e77d0](https://github.com/Kosava/bomi/tree/875e77d06c22515ff00721374e94fa6e1b51efbd), paket `bomi-0.9.0.r3.qt6-14-x86_64.pkg.tar.zst`.

**Preporuka je zadržati status kandidata za izdanje.** Za postojeće korisnike X11 verzija prolazi osnovne scenarije. Pre stabilne oznake popraviti nastavak gledanja, pamćenje isključenog titla i proveru preuzetog SRT sadržaja. Posebno odlučiti koji deo stare funkcionalnosti treba preneti. Nema osnova za tvrdnju da je tranzicija potpuna.

## Šta je provereno

| Provera | Rezultat |
|---|---|
| Integritet instalacije | `pacman -Qkk bomi` je na sistemu proverio 44 stavke, bez odstupanja. Izvršni fajl iz paketa i /usr/bin/bomi su identični. |
| Pokretač i zavisnosti | desktop-file-validate prolazi. ldd ne prijavljuje nedostajuće biblioteke. Učitavaju se Qt 6 i libmpv.so.2. |
| GCC 16.2.1, Qt 6.12.1, mpv 0.42.0, FFmpeg 9.1 | Kompilacija testova sa dodatnim upozorenjima, AddressSanitizer i UndefinedBehaviorSanitizer. Svih 141 provera je prošlo bez prijavljene greške sanitizatora. Detekcija curenja memorije je bila isključena. |
| Clang 23.1.7 | Aplikacija i testovi se ne kompajliraju u izvornom stanju. Izolovana izmena dve deklaracije omogućila je izgradnju aplikacije. |
| X11, privremena podešavanja i zasebna D-Bus sesija | Testovi obuhvataju reprodukciju, MPRIS, PiP, listu, titlove, snimke kadra, biblioteku, HTTP i završetak reprodukcije. HEVC 3840×2160 je prijavio vaapi-copy, p010, PQ i BT.2020. |
| Dodatne provere, GCC Release | U oba pokretanja 34 od 40 provera su prošle. Istih šest odstupanja je opisano ispod. Skup ponovo koristi deo postojećih provera, pa se brojevi ne sabiraju. |
| Biblioteka sa 5.000 praznih datoteka sa nastavkom .mp4 | Prikazano svih 5.000. Sinhroni deo ponovnog filtriranja svih stavki trajao je 12–18 ms. Za 111 pogodaka 1 ms. Merenje ne uključuje početno skeniranje, iscrtavanje, stvarne postere ni mrežni disk. |

SHA-256 ispitanog paketa je `10091906b2955415af3047f4f3ff62784b3549a5c112b2d6e7e2092cf4f0497b`. Ovaj otisak identifikuje konkretan lokalni paket.

## Nalazi po prioritetu

### 1. Visok — kraći snimak na istoj putanji odmah završava

U testu je za snimak od 20 sekundi sačuvana pozicija posle osme sekunde. Posle prelaska na drugi video, original je u privremenoj fascikli preimenovan i na istu putanju je kopiran snimak od dve sekunde. Pri otvaranju zamene plejer je za 1,15 s već bio u stanju mirovanja. U oba pokušaja provera oznake odgledanog videa je prošla.

[main.cpp, pamćenje putanje](../../src/qt6/main.cpp#L271) vezuje stanje za putanju. [Nastavak gledanja](../../src/qt6/main.cpp#L347) šalje svaku pozitivnu poziciju bez poređenja s trajanjem. Ista putanja takođe određuje zapise titlova i oznake gledanja.

**Uslov za zatvaranje nalaza** — odbaciti zastarelu poziciju van trajanja i početi od nule. Ako trajanje još nije poznato, odložiti odluku. Proveriti i zamenu drugim sadržajem iste dužine, uz očuvanje nastavka gledanja neizmenjenog fajla.

### 2. Visok — ponovo se uključuje ručno isključen titl

Otvoren je Chosen.mp4 sa Subs/Chosen.sr.srt. Posle isključivanja titla i prelaska na drugi video u podešavanjima je potvrđeno `sid=no`. Po povratku je aktivan `sid=1` i ponovo je izabran isti SRT.

[Obnova zapisa](../../src/qt6/session.inc#L80) zadaje isključivanje, a [odložena pretraga](../../src/qt6/main.cpp#L310) naknadno pokreće [automatski izbor](../../src/qt6/online.inc#L129). Provera gleda vidljivost i prisutnost zapisa, ali ne razlikuje izričito isključivanje od nedostatka titla.

**Uslov za zatvaranje nalaza** — zapamtiti eksplicitan izbor korisnika. Kada je isključen, ne birati lokalni titl i ne slati automatski upit. Kada fajl ranije nije imao titl, naknadno dodat SRT i dalje treba pronaći. Mrežni upit nakon ručnog isključivanja nije zasebno reprodukovan.

### 3. Srednji — vremenska oznaka prolazi kao SRT bez replike

[Provera sadržaja](../../src/qt6/online.inc#L31) prihvatila je HTML sa jednom vremenskom oznakom. [Automatsko čuvanje](../../src/qt6/online.inc#L211) i [ručno čuvanje](../../src/qt6/online.inc#L369) koriste istu proveru. Test dokazuje prihvatanje pogrešnog formata u funkciji za proveru. Ne tvrdi da je živi servis poslao takav odgovor.

Tražiti bar jedan ispravan blok sa rastućim vremenima i nepraznom replikom. Pokriti BOM, CRLF, različita kodiranja i legitimne oznake za stil. Ne kreirati datoteku ako provera ne uspe. Zadržati postojeću zaštitu od zamene lokalnog fajla pri automatskom čuvanju.

### 4. Srednji — Clang odbija dve deklaracije

[session.inc, red 33](../../src/qt6/session.inc#L33) i [library.inc, red 205](../../src/qt6/library.inc#L205) inicijalizuju QCollator sa dvostrukim oblim zagradama. Clang ih tumači kao deklaracije funkcija. U izdvojenoj kopiji su proverene sledeće zamene.

```cpp
QCollator order{QLocale(QLocale::English)};
QCollator collator{QLocale(QLocale::English)};
```

Ponoviti kompilaciju oba cilja sa oba kompajlera nakon izmene. Ovaj nalaz je nezavisan od šest funkcionalnih odstupanja.

### 5. Srednji — dva odstupanja u MPRIS stanju mešanja liste

U prvom testu direktna komanda mpv-a za mešanje uspeva, a MPRIS ostaje na false. To je provera integracije ispod korisničkog interfejsa. U drugom se preko MPRIS-a uključi mešanje i učita druga lista sa dve stavke. Obe stavke se pojave, dok Shuffle ostaje true. Test vrši zamenu preko libmpv istom komandom koju koristi [meni Lista](../../src/qt6/controls.inc#L880).

[Player::command](../../src/qt6/main.cpp#L251) menja lokalni indikator pre rezultata komande, dok [MPRIS](../../src/qt6/mpris.inc#L105) čita taj indikator. Zamena preko loadlist izostaje. Definisati da li mešanje važi za novu listu, pa uskladiti redosled, stanje menija i D-Bus svojstvo pri zameni, pražnjenju i neuspehu komande.

### 6. Nizak — numerisani filmovi mogu postati jedna serija

[Prepoznavanje epizoda](../../src/qt6/session.inc#L14) vraća grupu i za Film 2.mp4. Zato se nastavci filmova mogu dodati na listu kao epizode. Ovo je dvosmislen slučaj, ne kvar dekodera. U testu je namerno primenjen stroži kriterijum. Predlog je izbor strogog režima za S01E02, 1x02 i eksplicitne oznake epizoda, uz opcioni režim za prosto numerisanje.

## Nalazi iz pregleda koda i pakovanja

- **Liste i privatnost.** [Izvoz M3U](../../src/qt6/controls.inc#L885) upisuje celu adresu, uključujući parametre ako postoje. [Čuvanje stanice](../../src/qt6/streams.inc#L226) već upozorava na to. Pre izvoza dodati odgovarajuću napomenu, naročito za liste namenjene deljenju. Brisanje istorije ostavlja zasebne omiljene fajlove, stanice i fascikle biblioteke.
- **Servisi za titlove.** Automatski pristup je isključen po početnim podešavanjima. U lokalnom testu ključ nije poslat serveru sa sadržajem titla. Pri promeni snimka zastareli odgovor nije primenjen. Ručna pretraga šalje naslov, a automatska otisak i jezik.
- **WebP.** [Čitač naslovnica](../../src/qt6/library.inc#L45) pokušava WebP. Dodatak libqwebp.so na ovoj mašini pripada paketu qt6-imageformats. [PKGBUILD](../../arch/PKGBUILD) ga ne navodi. Dodati kao opcionu zavisnost za te naslovnice.
- **Velike biblioteke.** Skeniranje radi u pozadini. [Ponovna izgradnja prikaza](../../src/qt6/library.inc#L157) i čitanje izabrane naslovnice rade na niti interfejsa. Pre većih promena izmeriti kolekciju sa pravim posterima na sporom disku.
- **Automatizacija.** Paket proverava oznaku verzije, pomoć i desktop fajl. Grafički testovi se pokreću odvojeno. U ovoj reviziji nema GitHub Actions tokova. Dodati izgradnju sa GCC i Clang i zasebnu proveru sa stvarnim grafičkim uređajem.

## Funkcije originala i Qt 6 izdanja

| Oblast | Rezultat poređenja |
|---|---|
| Reprodukcija i prozor | Testirani lista, nastavak, izbor epizode, fullscreen, PiP, plutajuća traka i MPRIS. Dva rubna slučaja upravljanja listom opisana su iznad. |
| Izgled i baza | Standard, simple, modern i GaN su prilagođeni. Stare Qt 5 QML teme i history.db nemaju direktan uvoz. [Stara putanja baze](../../src/bomi/player/app.cpp#L169) i [Qt 6 uputstvo](../../src/qt6/README.md#L33). |
| Diskovi | Qt 6 nudi otvaranje DVD, BD i CDDA i poglavlja. Nedostaju zasebne akcije za [DVD meni i izbor izdanja](../../src/bomi/player/mainwindow_m.cpp#L298). Rad sa fizičkim diskovima nije potvrđen. |
| Titlovi | Postoje glavni i drugi titl. Nema potpune zamene za [izbor svih zapisa](../../src/bomi/player/mainwindow_m.cpp#L594) i grupni rad sa spoljnim titlovima. |
| Podešavanja | Stari [pref.hpp](../../src/bomi/player/pref.hpp#L88) sadrži detaljnije mape kanala, miša, korake podešavanja i odvojene keševe za mrežu, lokalne fajlove i diskove. Qt 6 izlaže podskup. |
| Završetak liste | Zatvaranje aplikacije prošlo je test sa dva video fajla. [Gašenje računara](../../src/bomi/player/mainwindow_m.cpp#L818) nije preneto. O tome odlučiti zasebno. |

## Ponovljivost i granice

Iz korena repozitorijuma u grafičkoj sesiji pokrenuti sledeće dve komande odvojeno. Za ovaj audit korišćen je Qt platform plugin xcb. Svaki test nakratko otvara prozor i koristi privremena podešavanja.

```sh
bash src/qt6/check.sh
bash docs/audit-14/run.sh
```

Druga komanda koristi Git arhivu tačno određene revizije i Python 3 za ubacivanje [dodatnih provera](probes.inc) u privremenu kopiju postojećeg testa. Radna kopija programa ostaje netaknuta. Rezultati se čuvaju u build/audit14.*/probes.log. Na reviziji 14 očekivani izlazni kod je 6. Za proveru novog komita koristi se `bash docs/audit-14/run.sh HEAD` dok je struktura test.cpp kompatibilna.

Za ponavljanje provere sanitizatorima u čistoj kopiji revizije 14 pre prve komande podesiti sledeće promenljive. Koristiti zaseban direktorijum za izgradnju da se ne naslede druge CMake opcije.

```sh
export CXX=g++
export CXXFLAGS='-O0 -g1 -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic'
export ASAN_OPTIONS=detect_leaks=0
export UBSAN_OPTIONS=print_stacktrace=1
```

Testovi koriste generisani video i tihi audio, mrežne imitacije na lokalnom računaru i privremene putanje. Nisu provereni stvarni zvučni uređaji, dugotrajna reprodukcija, izvorni Wayland, HDR izlaz monitora, fizički diskovi, prijavljen OpenSubtitles nalog ni YouTube uživo. Potvrda 4K dekodiranja ne dokazuje HDR izlaz. Nije rađen iscrpan pregled izvornog koda biblioteka trećih strana.

**Redosled za sledeću reviziju** — prvo ispravke nastavka gledanja i izbora titla, zatim provera SRT sadržaja i prenosivost kompajlera. Potom uskladiti MPRIS i pravila grupisanja. Posle ponovnih testova objaviti podržani skup funkcija i spisak provera na stvarnom hardveru.
