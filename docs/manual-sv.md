# FUTT – Användarmanual

*Svensk användarmanual. The technical documentation (in English) is in [display-api.md](display-api.md), [display-unit.md](display-unit.md) and [lora-protocol.md](lora-protocol.md).*

## 1. Vad FUTT är

FUTT (Free Universal Training Timer) är ett tidtagningssystem med fotoceller för träning, byggt för alpint men användbart på alla banor där åkarna startar en i taget och inte kör om varandra. Det är inte gjort för tävling. Manualen gäller master 1.12.0 och display 1.10.2.

Vid målet står en enda låda, målenheten. Den innehåller två separata delar, mastern och displayen. De har var sitt kort och var sin firmware och är kopplade till varandra med en kabel inne i lådan. Till målenheten kan upp till två trådlösa enheter anslutas. Bara mastern är nödvändig.

| Enhet | Var den står | Vad den gör |
| --- | --- | --- |
| Master | Vid målet | Tar tiden, håller reda på vem som är i banan, räknar fram resultaten och styr displayen. Fotoceller och knappar kopplas hit. |
| Display | Vid målet | 64 × 32 LED-panel (HUB75) som visar resultaten. Sparar alla resultat, har en webbsida för alla inställningar och visar menyn. Egen del med eget kort och egen firmware, i samma låda som mastern. |
| START | Vid starten | Trådlös enhet (LoRa) som skickar starttiden och vilken åkare som startade. Behövs inte om starten kopplas direkt till mastern. |
| SPLIT | Mitt i banan | Trådlös enhet för mellantid. Valfri. |

Åkarna kan bära en BLE-tagg (iBeacon). Taggens nummer visas som åkarnummer på displayen. Utan taggar fungerar systemet ändå: då paras start och mål ihop i den ordning åkarna startade.

Alla FUTT-enheter kör samma firmware. Vilken roll en enhet har (MASTER, START eller SPLIT) väljs en gång i dess inställningsportal, se avsnitt 6.

## 2. Koppla in

Mastern och displayen sitter i samma låda men är separata delar. Fotocellerna kopplas in på lådans ena sida, knapparna sitter på den andra sidan och batteriet sitter baktill.

![Målenheten: uttag för fotoceller på ena sidan, tre knappar på andra sidan och batterifäste baktill](images/enclosure.png)

Lådan är baksidan på LED-panelen och kan skrivas ut på en 3D-skrivare, antingen i ett stycke eller i två halvor som limmas ihop. Filerna, fästet för en 26 mm stolpe och instruktioner finns i [hardware/enclosure/hub75](../hardware/enclosure/hub75/README.md).

| Uttag på sidan | Antal | Kopplas till |
| --- | --- | --- |
| ALGE (banankontakter) | 3 | ALGE-fotoceller, eller mottagaren till en trådlös ALGE-startgrind |
| Omron | 2 | Omron-fotoceller |

I standardläget räknas alla fotoceller som mål. I paraslalom och speed används två av ALGE-uttagen, se avsnitt 5.

Lådan drivs av ett 18 V Milwaukee-batteri.

### Knappar

På lådan finns tre knappar: **PRG**, **minus** och **plus**. Med dem öppnar du menyn och ändrar inställningar, se avsnitt 3. Med menyn stängd är minus en manuell start och plus en manuell målgång, och ett kort tryck på PRG stryker en åkare som kört ur. I paraslalom startar PRG och minus ett heat.

### Uttagens namn i menyn

I menyn visas uttagen med namnen nedan. På webbsidan heter de efter sina nummer på kortet:

| Uttag | Namn i menyn |
| --- | --- |
| ALGE 1 | GPIO7 |
| ALGE 2 | GPIO6 |
| ALGE 3 | GPIO5 |
| Omron 1 | GPIO3 |
| Omron 2 | GPIO2 |

## 3. Knappar och menyn

Med lådans tre knappar kan du se status och ändra de vanligaste inställningarna direkt på LED-panelen, utan dator eller telefon.

| Knapp | Menyn stängd | Menyn öppen |
| --- | --- | --- |
| PRG kort tryck | Stryker åkaren närmast mål, DNF (standard). Startar ett heat (paraslalom). | Nästa menyval. En osparad ändring släpps. |
| PRG håll 1 s | Öppnar menyn | Sparar en ändrad inställning. Utan ändring: stänger menyn. |
| Minus | Manuell start (standard). Startar ett heat (paraslalom). | Ändrar värdet nedåt. På statussidor: föregående val. |
| Plus | Manuell målgång (standard) | Ändrar värdet uppåt. På statussidor: nästa val. |

Håller du inne minus eller plus upprepas stegen, och efter en stund tar de tio gånger större steg. Menyn stänger sig själv efter 30 sekunder utan knapptryck.

### När menyn är stängd

I standardläget är minus en manuell start och plus en manuell målgång, praktiskt om en fotocell krånglar eller för att testa. En manuell start har ingen tagg, så resultatet visas med \* om match-läget är HYBRID. I paraslalom startar PRG och minus ett heat. Minus och plus räknas direkt när du trycker. PRG räknas när du släpper den, men tiden tas från när du tryckte ned den. Därför startar ett långt tryck på PRG aldrig ett heat av misstag. Medan menyn är öppen gör knapparna ingenting i tidtagningen.

### När en åkare kör ur

Tryck kort på PRG med menyn stängd (standardläget). Då stryks den åkare som är närmast mål, alltså den som startade först av dem i banan. Displayen visar `DNF`, en vit punkt släcks och inget resultat sparas. Stryker du inte åkaren kan nästa målgång räknas på fel person, särskilt utan taggar. Har någon längre bak kört ur: vänta tills åkarna framför har gått i mål och tryck sedan. Strykningen går inte att ångra. Precis efter att menyn stängts räknas inte PRG (1,5 s).

### Menyns innehåll

Menyn visar bara de val som hör till det läge systemet kör i. Överst står valets nummer, till exempel 10/12.

| Val | Typ | Visar eller ändrar |
| --- | --- | --- |
| Clients | Status | Hur många trådlösa enheter som är online, och de två första med roll |
| Timing | Status | Tidtagningsläge, match-läge, antal åkare i banan och startkälla |
| Inputs | Status | Vilka ingångar som är aktiva just nu. Bra när du riktar in fotoceller. |
| WiFi | Status | Displayens WiFi-status och IP-adress |
| Firmware | Status | Versionerna på mastern och displayen |
| Time mode | Inställning | Tidtagningsläge: STANDARD, PARASLALOM eller SPEED |
| Match mode | Inställning | Hur målgång paras med åkare: STRICT, HYBRID eller NOCHIP (standard) |
| Start in | Inställning | Var starten kommer från: LoRa (START-enhet) eller ett uttag på lådan (standard och paraslalom) |
| Lane A / Lane B | Inställning | Vilket uttag som är målfotocell för bana A och bana B (paraslalom) |
| Min time | Inställning | Kortaste godkända åktid (standard) |
| Norm time | Inställning | Normal åktid (standard) |
| Max course | Inställning | Hur länge en åkare får vara i banan innan den tas bort (standard) |
| Run time | Inställning | Löpande tid på översta raden, ON eller OFF (standard) |
| Max gap | Inställning | Största visade marginal i paraslalom |
| Cooldown | Inställning | Spärrtid efter ett heat (paraslalom) eller en mätning (speed) |
| Gate 1 / Gate 2 | Inställning | Vilket uttag som är grind 1 och grind 2 (speed) |
| Gate dist | Inställning | Avstånd mellan grindarna i speed, i meter |
| Timeout | Inställning | Hur länge speed väntar på andra grinden |

En ändrad men osparad inställning visas i orange. När du sparar står det först “Sending...” och sedan “Saved”, eller ett felmeddelande från mastern om värdet inte godtogs. Inställningar som sparas i menyn sparas på samma sätt som från webbsidan.

Exempelbilder av menyn finns i slutet av avsnitt 4.

## 4. Displayen

Displayen är en LED-panel på 64 × 32 punkter. Den visar de fyra senaste resultatraderna, med den nyaste överst.

### När displayen startar

Först visas `FUTT 1.10.2` och `STARTING...`. När WiFi är klart visas `WIFI OK` och displayens IP-adress. Hittar displayen inget känt nätverk visas i stället `AP: FUTT-Display` och adressen 192.168.4.1. Så fort mastern skickar data ersätts startbilden av resultatvyn. IP-adressen finns sedan kvar under menyvalet WiFi.

### Resultatvyn

Raderna får färg efter ålder: den nyaste är grön, sedan gulgrön, orange och grå. I paraslalom färgas raderna i stället efter vem som vann: vinnaren grön, förloraren röd.

| Rad | Betyder |
| --- | --- |
| `38.09 20` | Åktid 38,09 s för åkare nummer 20 |
| `1:02.45 20` | Över en minut visas minuter:sekunder |
| `41.32 *17` | Stjärnan betyder att identiteten inte är bekräftad: systemet tror att det är nummer 17 |
| `DNF 22` | Åkare 22 ströks med PRG och sparas inte |
| `25.00` | Ingen tagg används (NOCHIP eller lokal start) |
| `+01.67` / `-00.42` | Skillnad mot åkarens personbästa |
| `S 22.85 20` | Mellantid från SPLIT |
| `A 14.00` / `B +0.34` | Paraslalom: vinnande bana och tid, förlorande bana och marginal |
| `36.0 km/h` | Speed: uppmätt fart |

### Löpande tid

Slå på **Run time** i menyn eller **Show running time** på webbsidan (avstängt från början). När någon är i banan visar översta raden i vitt den löpande tiden i minuter och sekunder, till exempel `00:38 22`, för åkaren som är närmast mål. De tre senaste resultaten visas under. Vid målgång flyttas resultatet ned till raden under och nästa åkares tid tar över. Är banan tom visas fyra resultat som vanligt. Gäller bara standardläget.

### Statuskolumnen

Längst till höger på panelen finns en smal statuskolumn:

- **Punkten överst** visar de trådlösa enheterna. Grön: alla är online. Orange: någon saknas. Röd: en enhet har lågt batteri. Släckt: inga enheter kända.
- **Vita punkter nedifrån** visar hur många åkare som är i banan just nu (standardläget).

### Exempel på panelen

Bilderna nedan visar hur panelen ser ut i de olika lägena. Ljusstyrka och exakta färger varierar med panelen.

**Startbild:** WiFi klart, med displayens IP-adress.

![Startbild med WIFI OK och IP-adress](images/manual/boot.png)

**Standard:** nyaste resultatet överst, åkare 20 på 38,09 s, 1,67 s efter sitt personbästa, med mellantiden under. Längst ned ett äldre, ej bekräftat resultat för åkare 17. Grön punkt uppe till höger: alla enheter online. Vit punkt nere till höger: en åkare i banan.

![Standardläge med fyra resultatrader](images/manual/standard.png)

**Lokal start:** inga åkarnummer, bara tider. Två vita punkter: två åkare i banan.

![Lokal start med tider utan nummer](images/manual/localstart.png)

**Paraslalom:** två heat. Senaste heatet överst: bana A vann på 14,00 s, bana B var 0,34 s efter.

![Paraslalom med vinnare i grönt och förlorare i rött](images/manual/para.png)

**Speed:** tre mätningar, den senaste överst.

![Speed med farter i km/h](images/manual/speed.png)

**Menyn, ändrad inställning:** Norm time ändrad till 121 s men inte sparad (orange).

![Menyn med en osparad ändring](images/manual/menu_setting.png)

**Menyn, sparad inställning:** mastern har tagit emot värdet.

![Menyn efter att värdet sparats](images/manual/menu_saved.png)

**Menyn, WiFi:** displayens IP-adress.

![Menyvalet WiFi med IP-adress](images/manual/menu_wifi.png)

**Menyn, ingångar:** GPIO2 och GPIO39 är aktiva just nu.

![Menyvalet Inputs med aktiva ingångar](images/manual/menu_inputs.png)

## 5. Tidtagningslägen

FUTT har tre lägen, som väljs i menyn under Time mode. Standardläget kan dessutom köras med starten kopplad direkt till lådan. Ett byte av läge avbryter ett pågående heat eller en pågående mätning.

### Standard

Vanlig tidtagning från start till mål, med valfri mellantid. Åkarna startar en i taget och kör aldrig om varandra, så den ordning de startar i är den ordning de går i mål. Taggarna används bara för att bekräfta vem som är vem.

1. START-enheten skickar starttiden och vilken tagg som var närmast när fotocellen bröts.
2. SPLIT (om den finns) ger den äldsta åkaren utan mellantid sin mellantid.
3. Vid målet paras målgången med en åkare i banan, och resultatet visas.

Hur målgången paras styrs av match-läget, menyvalet Match mode:

| Match-läge | Hur det fungerar | Visas som |
| --- | --- | --- |
| HYBRID (standard) | Åkarens tagg bekräftar resultatet. Hörs ingen tagg gissar systemet utifrån startordningen. | `38.09 20`, eller `38.09 *20` om det är gissat |
| STRICT | Bara bekräftade resultat. Systemet gissar aldrig. | `38.09 20` |
| NOCHIP | Ingen tagg används. Första start blir första målgång. | `38.09` |

Bara bekräftade resultat jämförs med personbästa (`+01.67`) och kan bli nytt personbästa. En målgång utan någon åkare i banan visas inte.

Inställningen Min time spärrar målgångar som kommer för tidigt efter starten, till exempel när någon går genom målfotocellen. Max course tar bort en åkare som varit i banan för länge, till exempel om någon har kört ut.

### Lokal start

Starten kan kopplas direkt till lådan i stället för att komma från en START-enhet, till exempel klubbens trådlösa ALGE-startgrind via dess mottagare. Koppla mottagaren till ett ALGE-uttag och välj det uttaget i menyn under Start in.

- Den ingången räknas då som start, och alla andra fotocellsingångar som mål.
- Starter som kommer via LoRa ignoreras, så det blir aldrig dubbla starter.
- Inga taggar används. Resultaten paras i startordning, som i NOCHIP, och visas utan nummer.
- En ny start inom 2 sekunder på samma ingång räknas som studs och ignoreras.
- Tiden blir mycket exakt, eftersom både start och mål stämplas av masterns egen klocka.

Välj LoRa under Start in för att gå tillbaka till START-enheten.

### Paraslalom

Två åkare kör parallellt i var sin bana med gemensam start. Varje bana har en målfotocell: bana A på ALGE 3 och bana B på ALGE 1 som standard. Det ändras i menyn under Lane A och Lane B.

- Starten kommer från START-enheten, från en knapp på mastern eller från en lokal startingång.
- Panelen visar två rader per heat: vinnarens bana och tid i grönt (`A 14.00`), förlorarens bana och marginal i rött (`B +0.34`).
- Kommer ingen start står `WIN` i stället för tiden. Vinnare och marginal stämmer ändå.
- Går bara en bana i mål visas resultatet efter Max gap, med marginalen satt till Max gap.
- Efter ett heat spärras allt under Cooldown (standard 10 s), så att studsar inte räknas.
- En ny start medan ett heat pågår avbryter det heatet.

I paraslalom sparas inga personbästa.

### Speed

Fartmätning med två fotoceller: grind 1 på ALGE 3 och grind 2 på ALGE 1 som standard, ändras under Gate 1 och Gate 2 i menyn. Avståndet mellan grindarna ställs med Gate dist (standard 2,0 m). Ingen START-enhet behövs.

- Farten visas som `36.0 km/h`.
- Mätningen fungerar åt båda hållen.
- Bryts inte den andra grinden inom Timeout (standard 10 s) släpps mätningen utan att något visas.
- Efter en mätning spärras allt under Cooldown (standard 2 s).

## 6. Trådlösa enheter: START och SPLIT

START och SPLIT är batteridrivna enheter som pratar med mastern via LoRa på 868 MHz. Varje enhet har en Heltec-modul, två 18650-batterier och en fotocell. Bilder på enheterna kommer i en senare version av manualen.

- **START** står vid starten. När fotocellen bryts skickar den starttiden till mastern, tillsammans med vilken tagg som hördes starkast just då.
- **SPLIT** står mitt i banan och skickar mellantid. Den behövs inte, men dess avläsningar hjälper också till att avgöra vem som är vem.

Enheterna synkar sin klocka mot mastern automatiskt och får sina inställningar från den. Ett tryck på en knapp på en START- eller SPLIT-enhet ger en testpassage, praktiskt när man kontrollerar att allt fungerar.

### Välja roll och systemlösenord

Varje enhet ställs in en gång:

1. Slå på enheten. Medan OLED-skärmen visar **Press PRG for setup** (cirka 1,5 s), tryck på PRG. Håll inte in PRG när strömmen slås på, då hamnar kortet i ett läge för USB-flashning i stället.
2. Anslut till WiFi-nätet **FUTT-Setup-xxxx** och öppna http://192.168.4.1. Välj **Setup**.
3. Välj **Role**: MASTER, START eller SPLIT. Fyll i **System password**, samma på alla enheter i ditt system. Spara, så startar enheten om med den nya rollen.

Systemlösenordet gör att enheterna bara lyssnar på varandra och inte på andra FUTT-system i närheten. Vid uppstart visar varje enhet en systemnyckel med fyra tecken. Alla enheter i samma system ska visa samma nyckel.

En START- eller SPLIT-enhet lär sig vilken master den hör till första gången den hör mastern, och håller sig sedan till den.

### Batteri

START och SPLIT mäter sitt batteri. Det syns på enhetens egen OLED (till exempel `84%`, eller `LOW 9%`), i menyvalet Clients och på displayens webbsida. Under cirka 3,45 V (ungefär 10 % kvar) blir statuspunkten på displayen röd.

Har batteriet legat under 3,25 V i en minut går enheten i djupsömn, så att cellen inte laddas ur för djupt. OLED:en visar då `BATTERY EMPTY`. Ladda batteriet och tryck sedan på RST, eller slå av och på strömbrytaren. Masterns batteri mäts inte än.

### Status på enheterna

- På masterns OLED och i menyvalet Clients syns vilka enheter som är online.
- På enheternas egna OLED visar `cfg OK` att inställningarna från mastern har kommit fram. `cfg PENDING` betyder att de ännu inte har det.
- En enhet räknas som offline efter 90 sekunder utan kontakt.

## 7. Avancerat: displayens webbsida

Displayen har en webbsida där du ser status, ändrar alla inställningar och hämtar resultat. Den nås från en dator eller telefon i samma nätverk.

### Hitta webbsidan

- **I ett WiFi-nätverk:** gå till http://futt-display.local/ eller till IP-adressen under menyvalet WiFi.
- **Utan nätverk:** displayen öppnar sitt eget nät **FUTT-Display** (lösenord `password` tills du byter det). Anslut och gå till http://192.168.4.1/.
- **Byta WiFi-nätverk:** displayens nätverksval finns på port 8080, till exempel http://192.168.4.1:8080/.

### Delar av webbsidan

| Del | Vad du gör där |
| --- | --- |
| Master | Ser masterns firmware, vilka enheter den känner till och om de är online, samt antal åkare i banan. Uppdateras var 30:e sekund. |
| Display | Ställer ljusstyrka, rotation, hastigheten mot mastern och om resultat med `*` ska visas på panelen (de sparas alltid) och om löpande tid ska visas. |
| Passwords | Byter lösenord för displayens eget WiFi-nät och för uppdatering via WiFi. Startar om displayen. |
| Master settings | Alla masterns inställningar i grupper. Bara ändrade värden skickas. Avvisar mastern ett värde visas felet bredvid inställningen. |
| Results | Laddar ned resultaten som CSV, ställer in uppladdning till Google Sheets, skickar allt igen eller rensar. |
| SUPERDEBUG | Samlar felsökningsloggar från alla enheter. |
| Master maintenance | Sätter mastern i uppdateringsläge eller återställer dess inställningar. |
| Log | De senaste 500 raderna i displayens logg. Kan filtreras, kopieras och laddas ned. |

### Byt lösenorden

Standardlösenordet `password` gäller både displayens eget WiFi-nät och uppdatering via WiFi. Byt båda under Passwords innan systemet används ute. Lösenordet till WiFi-nätet måste vara 8–63 tecken. De nya lösenorden gäller efter omstart.

### Displayen bestämmer inställningarna

Displayen sparar en egen kopia av masterns inställningar och den kopian gäller. När displayen eller mastern startar jämförs inställningarna, och de som skiljer skickas från displayen till mastern. Byter du master, eller återställer den, får den alltså tillbaka dina inställningar automatiskt.

### Resultat och Google Sheets

Alla resultat sparas i en fil på displayen innan de visas. De kan laddas ned som CSV från webbsidan. Displayen kan också skicka varje resultat till ett Google-kalkylark:

1. Öppna kalkylarket och välj **Tillägg → Apps Script**. Klistra in skriptet `tools/sheets/Code.gs` från FUTT-repot.
2. Skriv in ett eget hemligt ord i `EXPECTED_SECRET` i skriptet.
3. Välj **Distribuera → Ny distribution → Webbapp**, kör som *Jag* och ge åtkomst till *Alla*.
4. Slå på uppladdning på displayens webbsida och klistra in webbappens adress och samma hemliga ord.

Resultaten hamnar på bladet *Results*. Inget resultat försvinner eller kommer dubbelt, även om nätet är borta en stund eller displayen startas om.

## 8. Avancerat: inställningar

Alla inställningar ändras på displayens webbsida under Master settings. De vanligaste går också att ändra i menyn. Tider anges i millisekunder på webbsidan (10000 = 10 s), men i sekunder i menyn. Inställningar märkta *klient* skickas automatiskt vidare till START och SPLIT.

### Tidtagning

| Namn | Standard | Betyder |
| --- | --- | --- |
| `TIMINGMODE` | STANDARD | Läge: STANDARD, PARASLALOM eller SPEED |
| `MODE` | HYBRID | Match-läge: STRICT, HYBRID eller NOCHIP (*klient*) |
| `STARTIN` | 0 | 0 = start via LoRa. Ett GPIO-nummer = lokal start på den ingången. |
| `MINTIME` | 10000 ms | Målgång tidigare än så efter starten ignoreras |
| `NORMTIME` | 120000 ms | Normal åktid. Används för att sortera bort orimliga personbästa. |
| `EXPECTEDMAXAGE` | 600000 ms | En åkare som varit i banan längre tas bort |
| `SPLITLIVE` | 1 | Visa mellantiden direkt när den kommer |
| `SHOWDIFF` | 1 | Visa skillnad mot personbästa |

### Paraslalom och speed

| Namn | Standard | Betyder |
| --- | --- | --- |
| `PARALANEA` / `PARALANEB` | 5 / 7 | Ingångar för bana A och B |
| `PARADNFMS` | 500 ms | Största visade marginal. Också hur länge systemet väntar på den andra banan. |
| `PARACOOLDOWN` | 10000 ms | Spärrtid efter ett heat |
| `SPEEDGATE1` / `SPEEDGATE2` | 5 / 7 | Ingångar för grind 1 och 2 |
| `SPEEDDIST` | 20 dm | Avstånd mellan grindarna i decimeter (20 = 2 m) |
| `SPEEDTIMEOUT` | 10000 ms | Max tid mellan grindarna |
| `SPEEDCOOLDOWN` | 2000 ms | Spärrtid efter en mätning |

### Ingångar

Varje ingång har en egen inställning, `IN2`, `IN3`, `IN4`, `IN5`, `IN6`, `IN7`, `IN38`, `IN39` och `IN40` (*klient*). En ändring gäller direkt, utan omstart.

| Värde | Betyder |
| --- | --- |
| `OFF` | Ingången används inte |
| `CELL` | Fotocell som triggar på fallande flank (standard) |
| `CELLRISE` | Fotocell som triggar på stigande flank, för en givare som slår åt andra hållet |
| `BUTTON` | Knapp. De två första knappingarna blir menyns − och +. |

Eftersom inställningarna skickas till alla enheter måste alla enheter vara kopplade på samma sätt.

### Taggar och fotoceller

| Namn | Standard | Betyder |
| --- | --- | --- |
| `DEBOUNCE` | 200 ms | Fotocellen tar inte emot en ny signal förrän efter denna tid (*klient*) |
| `REARM` | 500 ms | En ingång måste ha varit i vila (stråle hel, startgrind stängd) så här länge innan den kan trigga igen. Hindrar dubbla starter när grinden stängs, hur länge den än stått öppen. (*klient*) |
| `STARTBOUNCE` | 2000 ms | En ny start på samma ingång inom denna tid är en studs (*klient*) |
| `STARTRSSIMIN` | −80 dBm | Svagare taggar än så räknas inte vid starten (*klient*) |
| `FINISHRSSIMIN` | −90 dBm | Hur stark taggen måste vara för att bekräfta ett resultat vid målet |
| `CONFMARGIN` | 5 dB | Hur mycket starkare den starkaste taggen måste vara än näst starkaste (*klient*) |
| `IDENTWAIT` | 3000 ms | Väntetid på en tydligare taggavläsning. Tiden påverkas inte. (*klient*) |

### Radio

| Namn | Standard | Betyder |
| --- | --- | --- |
| `TXPOWER` | 17 dBm | Sändareffekt för LoRa, −9 till 22 (*klient*) |
| `PEERTIMEOUT` | 90000 ms | En enhet räknas som offline efter så länge utan kontakt (*klient*) |

Den fullständiga listan, med alla gränsvärden, finns i `docs/display-api.md` i FUTT-repot.

### Sparade inställningar efter uppdatering

När en ny firmware lägger till eller tar bort inställningar startar mastern en gång med standardvärden. Displayen skickar sedan tillbaka sina värden automatiskt, så länge displayen är inkopplad när mastern startar. Kontrollera ändå de viktigaste värdena efter en uppdatering.

## 9. Avancerat: uppdatera firmware

FUTT-enheterna och displayen har var sin firmware, `firmware/FUTT` och `firmware/FUTTDisplay` i FUTT-repot. Alla FUTT-enheter (master, START och SPLIT) kör samma firmware och ska ha samma version. Enheter med olika protokollversion struntar i varandra.

### Förbered Arduino IDE

|  | FUTT (master, START, SPLIT) | FUTTDisplay |
| --- | --- | --- |
| Kortpaket | esp32 av Espressif, 3.x | esp32 av Espressif, 3.x |
| Kort | Heltec WiFi LoRa 32(V3) | Adafruit MatrixPortal ESP32-S3 |
| Partitionsschema | Standard | TinyUF2 8MB (2MB APP/3.7MB FATFS). Med ett annat schema sparas inga resultat. |
| Bibliotek | RadioLib 7.x, ThingPulse SSD1306 4.x, NimBLE-Arduino 2.x, WiFiManager 2.x | ESP32 HUB75 LED MATRIX PANEL DMA Display 3.x, Adafruit GFX, WiFiManager 2.x |
| Fil att öppna | `firmware/FUTT/FUTT.ino` | `firmware/FUTTDisplay/FUTTDisplay.ino` |

Tips för snabbare kompilering: öppna FUTT och FUTTDisplay i var sitt fönster i Arduino IDE och byt aldrig kort i ett fönster. Lägg inte Arduino-mappen i OneDrive, och undanta Arduinos mappar från antivirusskanning.

### Uppdatera displayen via WiFi

1. Displayen och datorn ska vara i samma nätverk.
2. Välj porten **futt-display** under Verktyg → Port i Arduino IDE.
3. Ladda upp. Lösenordet är `password` tills du har bytt det på webbsidan.

Displayen kan också uppdateras via USB.

### Uppdatera mastern via WiFi

1. På displayens webbsida, under Master maintenance, tryck **Update master firmware (OTAMODE)**. Panelen visar `master` och `Flash`.
2. Mastern slutar ta tid och ansluter till sitt sparade WiFi-nät. Har den inget öppnar den nätet **FUTT-Update** där du väljer nätverk.
3. Välj porten **futt-master** i Arduino IDE och ladda upp.
4. Mastern startar om av sig själv efter uppladdningen. Vill du avbryta: bryt strömmen.

Uppdateringsläget har inget lösenord. Använd det bara när du har koll på nätverket.

### Uppdatera via USB

START och SPLIT uppdateras via USB, och mastern kan också göra det.

1. Ta ur DS3231-klockan om den sitter i. Med den isatt går det inte att flasha via USB.
2. Anslut USB och välj enhetens COM-port.
3. Ladda upp.
4. Sätt tillbaka DS3231.

### I vilken ordning

När en ny version kommer: uppdatera displayen först, sedan mastern och sist START och SPLIT. Nya funktioner som delas mellan mastern och displayen, som menyn, kräver att båda är uppdaterade.

## 10. Felsökning

| Problem | Trolig orsak | Gör så här |
| --- | --- | --- |
| Displayen får ingen kontakt med mastern | Fel ledare, TX och RX omkastade, ingen gemensam GND | Kontrollera att kabeln är korskopplad och att GND är gemensam. Masterns startlogg visar vilka GPIO länken använder. |
| En fotocell ger ingen tid | Ingången är `OFF`, fel spänning eller fel polaritet | Titta på menyvalet Inputs medan du bryter strålen. Syns ingen ändring: kontrollera kopplingen. |
| Tiden kommer när strålen sluts, inte bryts | Givaren slår åt andra hållet | Sätt ingången till `CELLRISE` |
| `*` vid många resultat | Taggen hörs inte tillräckligt bra vid målet | Kontrollera taggens placering och batteri, eller sänk `FINISHRSSIMIN` |
| Ingen tid trots start och mål | Målgången kom före Min time, eller åkaren hade tagits bort efter Max course | Kontrollera Min time och Max course |
| Två starter eller två målgångar för samma åkare | Startgrinden studsar när den stängs, eller strålen bryts två gånger | Höj `REARM` (till exempel 2000 ms för en startgrind som alltid är stängd minst 3 s före nästa åkare) |
| Fel åkare får tiden efter att någon kört ur | Åkaren ligger kvar i kön | Stryk åkaren med ett kort tryck på PRG |
| Statuspunkten är orange | Någon START- eller SPLIT-enhet är offline | Se menyvalet Clients. Kontrollera batteri och räckvidd. |
| En enhet syns aldrig | Fel systemlösenord eller äldre firmware | Jämför systemnyckeln vid uppstart med masterns. Uppdatera firmware. |
| Knapparna startar inget heat | Menyn är öppen | Stäng menyn med ett långt tryck på PRG, eller vänta 30 s |
| Menyn öppnas inte | Displayen saknas eller kör äldre firmware | Kontrollera displaylänken och att displayen har 1.7.0 eller senare |
| Klockan på displayen står på noll | Ingen WiFi och ingen DS3231 i mastern | Ge displayen WiFi, eller sätt i DS3231. Tidtagningen påverkas inte. |
| Inställningarna är återställda efter uppdatering | Nya inställningar i firmwaren | Displayen skickar tillbaka sina värden. Kontrollera dem på webbsidan. |
| Kortet startar inte normalt | PRG hölls inne när strömmen kom | Bryt strömmen och starta igen utan att hålla PRG |

Vid svårare fel: använd Log på displayens webbsida, eller SUPERDEBUG för att samla loggar från alla enheter.
