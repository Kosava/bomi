# Bomi za Qt 6

Ova lokalna verzija koristi Qt Widgets, Qt Quick, OpenGL, sistemski libmpv i FFmpeg.
Originalna verzija ostaje u src/bomi. Za izgradnju iz korena projekta na CachyOS-u pokreni

    cd arch
    makepkg -sf
    sudo pacman -U ./bomi-0.9.0.r3.qt6-16-x86_64.pkg.tar.zst

Desni klik otvara meni i u prikazu preko celog ekrana. Srednji klik pauzira.
Točkić miša podešava zvuk. Dvoklik uključuje ili isključuje ceo ekran.

| Prečica | Funkcija |
| --- | --- |
| Ctrl+L | Biblioteka filmova i serija |
| Ctrl+P | Slika u slici (PiP) |
| Ctrl+F ili Ctrl+O, Ctrl+G, Ctrl+U | Otvori fajlove, fasciklu ili URL |
| Space, F, Esc | Pauza, ceo ekran, prekid A–B i izlazak iz celog ekrana |
| ← / →, Page Up / Down, Home / End | Pomeri za 5, 30 ili 60 sekundi |
| Alt+← / →, Alt+B | Kadar po kadar ili sledeći crni kadar lokalnog videa |
| + / −, Backspace | Brzina i povratak na 1× |
| R, E | Obeleži A pa B ili ponavljaj trenutnu repliku |
| Shift+F, Shift+N, Shift+H | Dodaj, promeni ili sakrij titl |
| Shift+V | Pretraži lokalni tekstualni titl i dvoklikom skoči na repliku |
| A / D, Q, W / S | Sinhronizacija titla, reset i položaj |
| Ctrl+A, M, N | Promena zvučnog zapisa, utišavanje i normalizacija |
| Ctrl+S, Ctrl+Shift+S | Brzo snimanje ili pregled kadra |
| T / G, Y / H, U / J, I / K, O | Svetlina, kontrast, zasićenost, nijansa i reset |
| Ctrl+Z, Ctrl+Shift+Z | Poništi ili ponovi pojedinačne izmene poput svetline ili kašnjenja |
| L, C, P, Tab | Lista, istorija, podešavanja i podaci o reprodukciji |

Istorija pamti poslednjih 100 lokalnih fajlova i njihove pozicije. Briše se u prozoru istorije.
Preko P možeš isključiti pamćenje, nastavak gledanja ili izgled Classic.
Classic koristi originalne ikone. U podešavanjima su i kompleti Breeze, Breeze Dark i Faenza-Zukitwo. Stare QML teme i baza istorije ne učitavaju se direktno.
Pretraga titla radi uz FFmpeg za tekstualne zapise koje može da pretvori u SRT.
Slikovni titlovi, kao PGS, nemaju tekst za pretragu.

Komanda bomi --version ispisuje verzije biblioteka. Za grafičke testove iz korena
projekta pokreni bash src/qt6/check.sh. Testovi koriste privremena podešavanja,
sintetički video i tihi audio izlaz.

MPRIS povezuje plejer sa medijskim kontrolama radnog okruženja. Za rad je
potrebna korisnička D-Bus sesija. Test pokreće zasebnu sesiju.

## Revizija 3

U meniju Prozor → Traka za reprodukciju izaberi Standard, simple, modern ili GaN.
Poslednje tri trake su prilagođene za Qt Quick 6 sa originalnim slikama dugmadi.
Modern se može prikazati i preko videa. Prečice i desni klik ostaju dostupni u svakom izgledu.

U Podešavanjima (P) izaberi kartice Opšte, Video, Titl, Zvuk ili Prečice.
U polju prečice pritisni željenu kombinaciju, zatim potvrdi sa OK. Vraćanje
podrazumevanih kombinacija postaje trajno tek kada potvrdiš izmene.
Prikazane prečice u ovom dokumentu važe za početna podešavanja.

Ctrl+Shift+F otvara pretragu titlova. Za direktan pristup unesi svoj API ključ
sa https://www.opensubtitles.com/consumers ili ga prosledi preko promenljive
OPENSUBTITLES_API_KEY. Program ne čuva ključ na disku. Pretraga šalje naziv
i oznaku jezika servisu OpenSubtitles. Google dugme otvara pretragu u pregledaču
i šalje Google-u upit sa nazivom i oznakom jezika, bez ključa.
Izaberi rezultat i odredi gde da sačuvaš .srt fajl. Ako je isti video i dalje
otvoren, program učitava titl. Preuzimanje koristi kvotu servisa.

## Revizija 4

Kada otvoriš jednu lokalnu epizodu, Bomi prepoznaje obrasce poput
Serija.S01E02, Serija 1x02 i Serija Epizoda 2. Pravi listu iz iste fascikle
i počinje od izabranog fajla. Redosled je numerički. U P → Opšte možeš
izabrati Epizode, Fascikla (svi fajlovi istog tipa) ili Isključeno.
Ako već izabereš više fajlova, Bomi poštuje taj izbor.

U korisničkoj D-Bus sesiji novi poziv programa podrazumevano koristi postojeći
prozor. Ctrl+N ili bomi --new-window otvara zaseban prozor. Komanda
bomi --enqueue putanja dodaje na listu bez prekidanja reprodukcije.
Komanda bomi --wake prikazuje postojeći glavni prozor.

Opšta podešavanja uključuju pauzu videa pri minimizovanju, sistemsku ikonu
i pamćenje zvučnih zapisa, titlova i njihovog kašnjenja uz istoriju lokalnih
fajlova. Brisanje istorije uklanja i sačuvani izbor zapisa. Klik na sistemsku
ikonu skriva ili prikazuje plejer ako radno okruženje podržava tu ikonu.
Zatvaranjem prozora program se gasi.

## Revizija 5

Ctrl+B otvara podešavanja boje, a Ctrl+E desetopojasni ekvilajzer. Promene
se odmah vide ili čuju. OK pamti izabrane vrednosti za sledeće pokretanje,
a Otkaži vraća početno stanje. Za sopstveni profil unesi ime, klikni
Sačuvaj profil pa OK. Profil uključuje i boje i ekvilajzer.
Dugme za vraćanje na nulu deluje samo na otvorenu karticu.

Video → Isecanje kadra omogućava centrirano isecanje bez menjanja izvornog
fajla. Opcija Prema prozoru koristi odnos stranica prozora u trenutku izbora.
Izvorni kadar uklanja isecanje. Video → Poravnanje slike određuje položaj
u slobodnom prostoru prozora. Shift+X vraća položaj i uvećanje.

P → Kontrole menja ponašanje točkića i srednjeg klika, korake zvuka i
premotavanja, vreme skrivanja kontrola i izgled poruka preko videa.
Shift+točkić premotava, a Ctrl+točkić menja uvećanje.

## Revizija 6

Ctrl+S čuva kadar. U P → Kadrovi izaberi fasciklu, PNG ili JPEG i kvalitet
JPEG slike. Ctrl+Shift+S otvara pregled sa zumiranjem, uklapanjem u prozor,
prikazom sa ili bez titla i kopiranjem u međuspremnik. Zumiranje pregleda
ne menja rezoluciju snimka.

Zadrži pokazivač iznad vremenske trake za prikaz vremena i sličice lokalnog
videa. Slike se privremeno čuvaju u memoriji. U P → Kadrovi možeš da ih isključiš.
Ctrl+M beleži trenutnu poziciju lokalnog fajla. U Reprodukcija → Obeleživači
izaberi mesto za skok, preimenovanje ili uklanjanje. Obeleživači se čuvaju
nezavisno od istorije.

Shift+V otvara tekstualni titl. Pauziraj na pravom mestu, označi repliku
i klikni Replika počinje sada. Kašnjenje možeš i ručno da podesiš u sekundama.
Izvezi SRT čuva novi UTF-8 fajl sa pomerenim vremenima. Replike koje su cele
pre početka videa se izostavljaju. Kada učitaš izvezeni titl, pritisni Q
da isti pomak ne primeniš dvaput.

## Revizija 7

Prozor → Tema prozora nudi Ponoć, Grafit, Šumu i Sumrak.
Izbor teme ne menja izabranu traku za reprodukciju.

Ctrl+Shift+L uključuje ili isključuje plutajuće kontrole u prozoru.
Na celom ekranu traka se uvek prikazuje preko videa. Pomeri miš preko
slike da se traka pojavi. Kada izađeš iz celog ekrana, prethodno otvorena
lista se vraća. Animacija trake se isključuje u P → Opšte, a vreme skrivanja
se podešava u P → Kontrole.

## Revizija 8

Ctrl+U ili dugme Internet otvara prozor za mrežnu reprodukciju. Unesi
direktnu adresu ili YouTube link i klikni Otvori adresu. Za YouTube možeš
izabrati automatski kvalitet, željenu maksimalnu visinu ili samo zvuk.
Dostupnost zavisi od izvora i yt-dlp. Ako nema odgovarajuće varijante,
plejer pokušava sa najboljim dostupnim formatom. Arch paket zahteva yt-dlp.

Za IPTV ili internet radio klikni M3U fajl ili unesi URL i klikni Učitaj
M3U adresu. Izaberi grupu, pretraži stanice po nazivu i pokreni kanal
dvoklikom. Dodaj na listu stavlja izabranu stanicu u red za reprodukciju.
HLS se otvara kao jedan prenos. Uvoz podržava do 30 000 mrežnih stavki
iz UTF-8 liste do 12 MiB. Za lokalne medije koristi Lista → Otvori listu.

Uvezena lista ostaje u memoriji do zatvaranja programa. Dodaj u omiljene
pamti izabranu stanicu, a ikona za čuvanje u polju adrese pamti direktan
link. Omiljene stanice i ručno izvezene liste sadrže cele adrese bez
šifrovanja. Ako URL sadrži podatke za pristup, nemoj deliti te fajlove.
Mrežna reprodukcija se ne dodaje u istoriju lokalnih fajlova.

Grafički test koristi HTTP server na adresi 127.0.0.1, testni video i
generisanu tišinu. Ne kontaktira javne radio-stanice ili YouTube.

## Revizija 9

U Podešavanja (P) → Titl izaberi jezik za automatsku pretragu.
Ako video nema titl, Bomi proverava i fascikle Subs, Subtitles i Titlovi
uz film. Za srpski prepoznaje npr. Film.sr.srt i Film.srp.srt.
Podržani su i nastavci .ass, .ssa i .vtt. Opcija „no” isključuje pretragu.

Automatsko preuzimanje sa OpenSubtitles je podrazumevano isključeno.
Uključi ga na istoj kartici i unesi API ključ za sesiju ili postavi
OPENSUBTITLES_API_KEY pre pokretanja. Ponovo otvori film.
Za lokalni video bez titlova od najmanje 128 KiB, u fascikli sa pravom
pisanja, Bomi šalje otisak fajla i jezik. Svako preuzimanje koristi kvotu.
Prihvata samo rezultat u jednom fajlu za koji servis potvrdi podudaranje
otiska i jezika. Čuva ga kao Film.sr.srt uz video bez zamene postojećeg
fajla. Ako nema podudaranja, probaj ručnu pretragu preko Ctrl+Shift+F.

## Revizija 10

U Podešavanja (P) → Video ostavi hardversko dekodiranje na auto-safe
za automatski izbor. Ako video zastajkuje, probaj auto-copy ili vaapi-copy
na AMD i Intel karticama. Opcija no bira softversko dekodiranje.

Dugmad Brzo, Uravnoteženo i Kvalitet popunjavaju tri polja za skaliranje.
Možeš ih zasebno izmeniti pre potvrde. Za zahtevne 4K snimke probaj Brzo
ako broj ispuštenih kadrova raste.

Za SDR monitor možeš izabrati SDR • BT.709 / BT.1886 i mapiranje tonova
bt.2390. Izbor izlaza važi i za SDR video. Ostavi vršnu svetlinu na auto
ako ne znaš vrednost za monitor. Ovo podešava obradu slike u mpv-u.
Bomi ne uključuje sistemski HDR režim monitora.

Tab prikazuje rezoluciju, ulazni format i oznake PQ ili HLG kad postoje,
aktivan dekoder, podešavanja izlaza i broj ispuštenih kadrova.

## Revizija 11

Ctrl+L otvara biblioteku lokalnih video fajlova. Izaberi „Dodaj fasciklu…”.
Bomi pamti spisak fascikli i skenira njihove podfascikle pri otvaranju
biblioteke i na dugme „Osveži”. Uklanjanje sa spiska ostavlja fajlove na disku.

Za Film.mkv stavi Film.jpg ili Film-poster.png pored videa. Zajednička
naslovnica može se zvati poster.jpg, folder.jpg ili cover.jpg. Prikazuje se
uz izabrani naslov. Bomi grupiše epizode poput Serija.S01E02 po sezonama.
Pretraga i filteri važe za sve dodate fascikle. Dvoklik pokreće video.

Ako je uključena istorija, završetak reprodukcije označava video kao odgledan.
Oznaku možeš promeniti i ručno. Ručno označavanje kao odgledano uklanja
sačuvanu poziciju. Filter „Nastavi gledanje” prikazuje video sa sačuvanom
pozicijom iz istorije (do 100 poslednjih fajlova). Za automatski nastavak
uključi „Nastavi od sačuvane pozicije” u podešavanjima. Brisanje istorije
briše i oznake gledanja, a zadržava spisak fascikli.

## Revizija 12

Ctrl+P otvara mini plejer iznad drugih prozora. Pomeri ga naslovnom
trakom i promeni veličinu ivicama prozora. Bomi posebno pamti veličinu
i položaj mini plejera i glavnog prozora. Upravljač prozora određuje
da li će poštovati položaj i zahtev da mini plejer ostane na vrhu.

Pomeri miš preko videa za pauzu, nastavak, premotavanje, isključivanje
zvuka i izbor režima prozora. Ctrl+P, Esc ili dugme ↩ vraćaju glavni
prozor. F ili dvoklik otvaraju ceo ekran. U celom ekranu pomeri miš
za dugmad PiP i ↩ u gornjem desnom uglu.

## Revizija 13

F1 otvara pretragu aktivnih prečica po imenu komande ili kombinaciji
tastera. U meniju Pomoć → O programu prikazane su verzije Qt, mpv i FFmpeg.

Ctrl+R ponovo učitava izabrani izgled i traku za reprodukciju.
Taster ` prilagođava sliku na približno 15% površine dostupnog ekrana,
uz ograničenja veličine prozora. Ctrl+Alt+M minimizuje plejer. Meni
Prozor nudi i maksimizovanje i povratak na prethodnu veličinu.

Ctrl+Shift+B dodaje ili uklanja trenutni lokalni fajl iz omiljenih.
Alatke → Omiljeni fajlovi čuva putanje nezavisno od istorije. Uklanjanje
sa tog spiska ne briše fajl. U biblioteci Ctrl+L koristi zvezdicu i filter
Omiljeni za fajlove unutar skeniranih fascikli.

Meni Video nudi zasebna podešavanja kvaliteta uvećanja i smanjenja.
Ctrl+Shift+T menja način raspoređivanja šuma pri smanjenju dubine boje
(fruit, ordered, no). Ctrl+Alt+T menja dubinu boje, a Ctrl+T i dalje otvara
skok na vreme. Video → Filteri → Isključi sve filtere slike uklanja efekte
dodate kroz taj meni.

## Revizija 14

Komanda `bomi --version` prikazuje oznaku paketa i verzije biblioteka.
Za lokalni CMake build podrazumevana oznaka je qt6-dev. Pokreni
`bomi --help` za pregled opcija. Obe komande rade i bez grafičke sesije.
Paket sadrži ovo uputstvo u /usr/share/doc/bomi/README.md.

Alatke → Zatvori posle poslednjeg fajla čeka završetak liste i upisuje
oznaku gledanja pre zatvaranja. Opcija važi samo za tekuću sesiju.

Za proveru paketa pokreni `makepkg -s` iz arch. Proveravaju se oznaka
izdanja, pomoć i desktop datoteka. Grafičke provere pokreni posebno,
iz korena projekta, pomoću `bash src/qt6/check.sh`.

### Opseg provere

Automatski testovi koriste lokalne snimke i testni HTTP server.
Pristup pravom OpenSubtitles nalogu, YouTube uživo, fizički DVD i Blu-ray
diskovi i izvorni HDR izlaz zahtevaju posebnu proveru. Qt 6 izdanje ne
učitava stare Qt 5 teme direktno i ne prenosi staru bazu istorije.

## Revizija 15

Bomi uz istoriju pamti veličinu i vreme poslednje izmene lokalnog fajla.
Kada se jedan od tih podataka promeni, pri sledećem otvaranju odbacuje
staru poziciju, izbor zapisa i oznaku gledanja za tu putanju. Samo promena
datuma može poništiti nastavak. Ako se oba podatka poklapaju, Bomi ne može
pouzdano razlikovati zamenu od originala. Pozicija izvan trajanja se odbacuje
i za stare zapise koji nemaju ove podatke.

Kada su uključeni istorija i pamćenje zapisa, izbor „Isključeno” za titl
sprečava naknadnu automatsku pretragu za taj video. Ručno dodavanje titla
ponovo omogućava izbor. Za fajlove koji nisu imali titlove pri prvom gledanju
pretraga ostaje aktivna. Pre čuvanja preuzetog SRT fajla proveravaju se
početni blok, redosled vremena i prisustvo teksta.

Podešavanja → Opšte → Automatska lista sada podrazumevano prepoznaje oznake
poput S01E02, 1x02 i Epizoda 2. Izaberi „Epizode i brojevi” za staro
grupisanje naziva poput Film 1 i Film 2. Za WebP naslovnice na Arch Linuxu
možeš instalirati opcioni paket qt6-imageformats.

MPRIS prati redosled preko identifikatora stavki. Zamena ili pražnjenje liste
poništava indikator mešanja. Za promene izvan Bomija plejer može prepoznati
promenu poretka, ali ne i uzrok promene ili mešanje koje je dalo isti poredak.

## Revizija 16

**Zvuk.** Meni Zvuk → Raspored zvuka može da zameni levi i desni kanal,
pošalje samo levi ili desni na oba izlaza ili spoji kanale u mono.
U Podešavanja → Zvuk izaberi izvor za svaki stereo izlaz zasebno, uključujući
tišinu. Kombinacija Levi / Desni uklanja dodatni filter i čuva izvorni
raspored. Ostale kombinacije koriste stereo miks. Ekvilajzer ostaje zaseban.

**Titlovi.** Shift+F otvara izbor više titlova. Možeš ih i prevući na aktivni
video. Prvi se bira odmah, ostali postaju dostupni preko menija Titl.
Ctrl+Shift+R ponovo učitava sve spoljne titlove. Uklanjanje iz plejera
ostavlja fajlove na disku. Za dva istovremena titla izaberi glavni zapis i
Drugi titl. U podmeniju Podešavanje drugog titla menjaj njegovo kašnjenje
ili vidljivost nezavisno od prvog titla.

**Miš.** Podešavanja → Kontrole nudi izbor za dvoklik, srednji klik,
oba bočna tastera i točkić sa Ctrl ili Shift. Za skok napred ili nazad
koristi se korak strelica.

**Keš.** U Podešavanja → Opšte odredi zasebno ponašanje za lokalne fajlove,
mrežne adrese i optičke diskove. Automatski prepušta izbor mpv-u.
Broj u MiB ograničava količinu podataka koje mpv učitava unapred.
Promena važi od sledećeg otvaranja, uključujući prelaz na narednu stavku
liste. Tab prikazuje aktivne vrednosti.

**Diskovi.** U Opšte uključi otvaranje u meniju pre nego što otvoriš
Blu-ray sa navigacijom. Reprodukcija → Navigacija diska sadrži komande
za DVD i Blu-ray. U aktivnom meniju diska koristi strelice i Enter.
Reprodukcija → Izdanja i naslovi prikazuje dostupna izdanja koja prijavi
mpv. Mogućnosti zavise od diska i instaliranog mpv-a. BD-J meniji mogu
zahtevati dodatno Java okruženje i podršku biblioteke libbluray.
