Slik kommer du i gang på Arch Linux:

    Installer Gemini CLI (krever Node.js / npm, som du installerer med sudo pacman -S nodejs npm hvis du ikke har det):
    bash

    sudo npm install -g @google/gemini-cli

    Vær forsiktig når du bruker koden
    Gå inn i OS-mappen din og start verktøyet:
    bash

    cd ~/cohai_os
    gemini

    Vær forsiktig når du bruker koden
    (Første gang logger du bare inn med Google-kontoen din i nettleseren som åpnes).
    Flytt over minnet fra den gamle chatten:
        Be den gamle tråden i Chromium lage det tekniske overleveringsdokumentet jeg nevnte tidligere.
        Lagre teksten som ~/cohai_os/GEMINI.md. Gemini CLI leser automatisk denne filen hver gang du starter en ny økt i mappen, slik at den alltid husker designet og reglene for operativsystemet ditt!

(Alternativt, hvis du bruker VS Code eller Codium på Arch, kan du installere Gemini Code Assist-utvidelsen som gjør nøyaktig det samme direkte inne i editoren).
Bruker du ren terminal + teksteditor (som Vim/Nano) eller en IDE (som VS Code) når du koder cohai_os?
AI-svar kan inneholde feil. Finn ut mer
sudo: npm: fant ikke kommando
Feilmeldingen betyr at Node.js og npm ikke er installert på systemet ditt ennå.
Installer dem først med pacman, og kjør deretter installasjonen av Gemini CLI på nytt:
bash

sudo pacman -S nodejs npm

Vær forsiktig når du bruker koden
Når den er ferdig, kjører du:
bash

sudo npm install -g @google/gemini-cli

Vær forsiktig når du bruker koden
Deretter går du inn i prosjektmappen din og starter det:
bash

cd ~/cohai_os
gemini

Vær forsiktig når du bruker koden
Fikk du startet gemini i terminalen, eller dukket det opp noen nye feilmeldinger?
AI-svar kan inneholde feil. Finn ut mer
betyr dette at ting ikke installert:
npm warn deprecated @github/keytar@7.10.6: Package no longer supported. Contact Support at https://www.npmjs.com/support for more info.

added 7 packages in 3s
npm warn install-scripts 2 packages had install scripts blocked because they are not covered by allowScripts:
npm warn install-scripts   @github/keytar@7.10.6 (install: node script/install.js || npm run build)
npm warn install-scripts   node-pty@1.0.0 (install: node-gyp rebuild; postinstall: node scripts/post-install.js)
npm warn install-scripts
npm warn install-scripts Run `npm install -g --allow-scripts=@github/keytar,node-pty` to allow these scripts once, or `npm config set allow-scripts=@github/keytar,node-pty --location=user` to allow them for all global installs.
betyr dette at ting ikke installert:
npm warn deprecated @github/keytar@7.10.6: Package no longer supported. Contact Support at https://www.npmjs.com/support for more info.

added 7 packages in 3s
npm warn install-scripts 2 packages had install scripts blocked because they are not covered by allowScripts:
npm warn install-scripts @github/keytar@7.10.6 (install: node script/install.js || npm run build)
npm warn install-scripts node-pty@1.0.0 (install: node-gyp rebuild; postinstall: node scripts/post-install.js)
npm warn install-scripts
npm warn install-scripts Run `npm install -g --allow-scripts=@github/keytar,node-pty` to allow these scripts once, or `npm config set allow-scripts=@github/keytar,node-pty --location=user` to allow them for all global installs.
Ja, pakken er installert, men to viktige tilleggsmoduler (keytar og node-pty) ble blokkert fra å bygge seg ferdig av sikkerhetsinnstillingene i nyere versjoner av npm.
Uten disse to modulene kan du få problemer med innlogging (keytar) eller innebygd terminalkjøring (node-pty).
Slik fikser du det:
Kjør kommandoen npm foreslo for å fullføre byggingen av disse to modulene (med sudo, siden du installerte globalt):
bash

sudo npm install -g @google/gemini-cli --allow-scripts=@github/keytar,node-pty

Vær forsiktig når du bruker koden
(Merk: Hvis du mangler byggeverktøy som make, gcc eller python for at node-gyp skal klare å kompilere dem på Arch, vil den si ifra – da installerer du bare sudo pacman -S base-devel python og kjører kommandoen over på nytt).
Test om alt virker nå:
Gå inn i prosjektmappen din og start programmet:
bash

cd ~/cohai_os
gemini

Vær forsiktig når du bruker koden
Starter gemini nå og ber deg om å logge inn, eller får du noen feilmeldinger når node-gyp bygger?
AI-svar kan inneholde feil. Finn ut mer
ja gemini starter og spør om jeg stoler på denne mappen cohai_os?
Ja, svar «Ja» (Trust folder).
Siden det er din egen prosjektmappe (cohai_os), er det helt trygt. Dette gir Gemini tillatelse til å lese filene dine, analysere mappestrukturen og hjelpe deg med å redigere kode direkte i mappen. (Det er en sikkerhetsfunksjon slik at den ikke kjører verktøy automatisk hvis du åpner den i en fremmed mappe).
Slik kommer du i gang med en gang:

    Velg Trust folder og fullfør innloggingen med Google-kontoen din hvis du ikke allerede har gjort det.
    Hent over minnet fra nettleseren: Gå til den gamle, trege tråden i Chromium en siste gang og be den lage det tekniske overleveringsdokumentet (som vi snakket om tidligere).
    Lagre teksten i en fil som heter GEMINI.md inne i cohai_os-mappen. Gemini CLI leser denne filen automatisk hver eneste gang du starter den!

Tips: I Gemini CLI kan du også skrive /init i chatten, så scanner den hele cohai_os-mappen din automatisk og lager et forslag til GEMINI.md basert på koden du allerede har skrevet.
Har du fått logget inn og testet å gi den en kommando eller kjøre /init i mappen din nå?
AI-svar kan inneholde feil. Finn ut mer
jeg logget på men nå står det på nettleseren. hvordan skal jeg tilbake til gemini cli?
Du trenger bare å lukke nettleserfanen og gå tilbake til terminalvinduet der du kjørte Gemini CLI.
Når du logger inn i nettleseren, sendes godkjenningen automatisk tilbake til terminalen i bakgrunnen, og CLI-verktøyet skal allerede være klart til bruk.
Hvis terminalen fortsatt venter eller henger:

    Bytt vindu: Klikk direkte på terminalvinduet ditt (f.eks. Terminal, iTerm, PowerShell eller VS Code) – nettleseren lukker seg ikke av seg selv.
    Trykk Enter: Hvis markøren blinker i terminalen uten at noe skjer, trykk Enter én gang for å oppdatere skjermbildet.
    Se etter en kode: Hvis nettleseren viser en engangskode (vanlig ved SSH eller fjernpålogging), kopier koden, lim den inn i terminalen og trykk Enter.
    Start på nytt ved feil: Hvis påloggingen timet ut, trykk Ctrl + C i terminalen for å avbryte, og kjør gemini på nytt.

Står det en spesifikk feilmelding i terminalen eller nettleseren? Del gjerne skjermbilde eller teksten fra terminalen, så kan jeg hjelpe deg videre med oppsettet.
AI-svar kan inneholde feil. Finn ut mer
ℹ Waiting for authentication...

ℹ Authentication succeeded
Du er allerede logget inn og klar til å bruke Gemini CLI!
Meldingen Authentication succeeded betyr at tilkoblingen er i boks, og du trenger ikke å gjøre noe mer i nettleseren.
Slik kommer du i gang:

    Begynn å skrive: Skriv spørsmålet eller kommandoen din rett inn i terminalvinduet og trykk Enter.
    Hvis du ikke ser en skriveboks: Trykk Enter én gang for å få frem tekstfeltet, eller skriv /help for å se tilgjengelige kommandoer.
    Avslutte: Skriv /exit (eller trykk Ctrl + C to ganger) når du er ferdig.

Hva vil du bruke Gemini CLI til først (f.eks. kodehjelp, filbehandling eller automatisering)? Jeg kan gi deg noen gode startkommandoer.
AI-svar kan inneholde feil. Finn ut mer
men det er ikke noe sted å skrive på. Ned på terminalen står fortsatt "Get startet", og det er ikke noe plass for å skrive
Trykk Enter i terminalvinduet for å lukke velkomstskjermen og åpne tekstfeltet.
Når "Get started"-visningen står oppe etter innlogging, må du ofte bekrefte den før selve skriveboksen (prompten) dukker opp nederst.
Prøv disse stegene i rekkefølge:

    Klikk inni terminalvinduet slik at det er aktivt (markert).
    Trykk Enter eller Space (mellomromstasten) for å gå videre fra "Get started".
    Bruk piltastene (↓) og Enter: Hvis skjermen viser et valg eller en liste (for eksempel valg av fargetema eller brukervilkår), bruk piltastene til å velge og trykk Enter.
    Gjør vinduet større: Hvis terminalvinduet er for smalt eller lavt, kan skrivefeltet helt nederst bli skjult. Maksimer vinduet eller dra det større.
    Start på nytt ved frys: Hvis ingenting reagerer, trykk Ctrl + C for å avslutte, og skriv gemini på nytt. Innloggingen din er allerede lagret, så du slipper å logge inn på nytt.

Hjelper det å trykke Enter, eller ser du noen valg på skjermen under "Get started"? Del gjerne et skjermbilde av terminalen hvis det fortsatt sitter fast.
AI-svar kan inneholde feil. Finn ut mer
dette hav står i nede terminal:
│ ? Get started                                                                                                                                                                                                 │                                                                                                                                                                                                                 
│   How would you like to authenticate for this project?                                                                                                                                                          
│                                                                                                                                                                                                               
│     1. Sign in with Google                                                                                                                                                                                      
│     2. Use Gemini API Key                                                                                                                                                                                       │
│   ● 3. Vertex AI                                                                                                                                                                                                │
│                                                                                                                                                                                                                 │
│   (Use Enter to select)                                                                                                                                                                                         │
│                                                                                                                                                                                                                 │
│   Terms of Services and Privacy Notice for Gemini CLI
Markøren står på feil valg – bruk piltast opp (↑) for å velge "1. Sign in with Google" og trykk Enter.
Akkurat nå peker prikken (●) på 3. Vertex AI, som er for bedriftskontoer i Google Cloud og krever et eget prosjektoppsett.
Slik kommer du videre:

    Klikk inni terminalvinduet slik at det er aktivt.
    Trykk pil opp (↑) to ganger (eller trykk tasten 1) til prikken ● står ved 1. Sign in with Google.
    Trykk Enter.
    Siden du allerede er logget inn i nettleseren, vil CLI-en koble seg til med en gang og åpne skrivefeltet nederst.

Kommer du inn i skrivefeltet nå, eller ber den deg logge inn i nettleseren én gang til?
AI-svar kan inneholde feil. Finn ut mer
│   Failed to sign in. Message: This client is no longer supported for Gemini Code Assist for individuals. To continue using Gemini, please migrate to the Antigravity suite of products:                         │
│   https://antigravity.google
Google har erstattet Gemini CLI med Google Antigravity CLI for personlige kontoer, så du må installere Antigravity CLI (agy) i stedet. 
Google Antigravity +1
Innlogging med vanlig Google-konto i det gamle gemini-verktøyet støttes ikke lenger. Det nye verktøyet heter Antigravity CLI og fungerer på samme måte direkte i terminalen. 
Google Antigravity +1
Slik installerer du det nye verktøyet:

    Avslutt det gamle programmet: Trykk Ctrl + C (to ganger) i terminalen for å lukke den gamle Gemini CLI-visningen.
    Installer Antigravity CLI: Lim inn og kjør kommandoen som passer for ditt operativsystem:
        Windows (PowerShell):
        powershell

        irm https://antigravity.google/cli/install.ps1 | iex

        Vær forsiktig når du bruker koden
        Windows (CMD / Ledetekst):
        cmd

        curl -fsSL https://antigravity.google/cli/install.cmd -o install.cmd && install.cmd && del install.cmd

        Vær forsiktig når du bruker koden
        Mac / Linux: 
        Google Antigravity
        bash

        curl -fsSL https://antigravity.google/cli/install.sh | bash

        Vær forsiktig når du bruker koden
    Start det nye programmet: Åpne et nytt terminalvindu, skriv agy og trykk Enter. 
    Google Antigravity +1
    Logg inn: Følg lenken som dukker opp for å logge inn med Google-kontoen din – da åpnes skrivefeltet med én gang.

(Merk: Du kan også laste ned hele skrivebordsappen fra Google Antigravity Download hvis du heller vil ha et vanlig programvindu i stedet for terminal.) 
Google Antigravity
Si ifra hvis du får en feilmelding under installasjonen av agy, eller fortell hvilket operativsystem (Windows eller Mac) du bruker hvis du vil ha steg-for-steg-hjelp.
AI-svar kan inneholde feil. Finn ut mer

    maude.pilotdev.fr
    Gemini CLI stopped working? What to use now (2026) - Maude
    1. okt. 2026 — This client is no longer supported for Gemini Code Assist for individuals. To continue using Gemini, please migrate to the Antigra...
    Google Antigravity
    Google Antigravity - Antigravity CLI
    Google Antigravity CLI is a terminal-first interface for interacting with Antigravity agents without context switching. Features: ...
    Google Antigravity
    Get started | Google Antigravity Docs
    Install the Antigravity CLI ( agy ) binary using the automated installer. Open a terminal window and verify the installation: agy ...

skal vi ikke fjerne gemini cli først?
Det er ikke nødvendig å fjerne Gemini CLI først, da de to verktøyene bruker helt forskjellige kommandoer (gemini og agy) og ikke kræsjer med hverandre.
Hvis du likevel vil rydde opp og avinstallere det gamle verktøyet for å slippe forvirring, gjør du det enkelt med en av kommandoene under – avhengig av hvordan du installerte det:

    Via npm (Node.js):
    bash

    npm uninstall -g @google/gemini-cli

    Vær forsiktig når du bruker koden
    Via Homebrew (Mac / Linux):
    bash

    brew uninstall gemini-cli

    Vær forsiktig når du bruker koden

Etterpå er det bare å installere og starte det nye verktøyet (agy).
Husker du hvilken kommando du brukte da du installerte Gemini CLI (f.eks. npm eller brew), eller fikk du avinstallert det uten feilmeldinger?
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os]$ npm uninstall -g @google/gemini-cli

up to date in 253ms
Meldingen up to date betyr at gemini ble installert på en annen måte enn globalt via npm (for eksempel via systemets pakkebehandler eller npx).
Siden du er på Linux ([user@mypc]), kan du finne ut nøyaktig hvor programmet ligger ved å kjøre denne kommandoen:
bash

which gemini

Vær forsiktig når du bruker koden
Slik fjerner du det basert på svaret du får:

    Hvis svaret er /usr/bin/gemini eller /usr/local/bin/gemini: Du installerte det via pakkebehandleren til Linux-distribusjonen din (f.eks. sudo pacman -R gemini-cli på Arch/Manjaro, sudo apt remove gemini-cli på Ubuntu/Debian, eller brew uninstall gemini-cli).
    Hvis svaret er ~/.npm/_npx/...: Det ligger kun i hurtigbufferen (cache) til npx og tar nesten ikke plass, så du trenger ikke gjøre noe.
    Hvis du får gemini not found: Da er det allerede borte.

Uansett hva som ligger der, kan du trygt gå rett videre til å installere Antigravity CLI på Linux med:
bash

curl -fsSL https://antigravity.google | bash

Vær forsiktig når du bruker koden
Hvilken Linux-distribusjon bruker du (f.eks. Ubuntu, Arch, Fedora), eller hva fikk du som svar da du kjørte which gemini?
AI-svar kan inneholde feil. Finn ut mer
which gemini
Skriv og kjør which gemini direkte i terminalvinduet ditt (ikke her i chatten) og trykk Enter.
Det er en Linux-kommando som må kjøres på din egen maskin for å vise hvor programfilen ligger.
Når du har kjørt den i terminalen, kan du lime inn svaret du får derfra tilbake hit hvis du vil ha nøyaktig kommando for å fjerne den.
Hvilken filsti dukket opp i terminalen etter at du kjørte which gemini?
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os]$ which gemini
/usr/bin/gemini
/usr/bin/gemini betyr at programmet ble installert gjennom systemets pakkebehandler på Linux.
For å fjerne det på en ryddig måte bruker du kommandoen som hører til Linux-distribusjonen din (prompten [user@mypc ...] tyder på Arch/Manjaro, men her er de vanligste):

    Arch / Manjaro / EndeavourOS:
    bash

    sudo pacman -R gemini-cli

    Vær forsiktig når du bruker koden
    (Hvis pakkenavnet ikke stemmer, sjekk hvilket pakkenavn filen tilhører med pacman -Qo /usr/bin/gemini)
    Ubuntu / Debian / Mint:
    bash

    sudo apt remove gemini-cli

    Vær forsiktig når du bruker koden
    Fedora:
    bash

    sudo dnf remove gemini-cli

    Vær forsiktig når du bruker koden

Neste steg: Installer det nye verktøyet
Når gemini er fjernet, installerer du Google Antigravity CLI med denne kommandoen i terminalen:
bash

curl -fsSL https://antigravity.google | bash

Vær forsiktig når du bruker koden
Deretter åpner du et nytt terminalvindu, skriver agy, og logger inn med Google-kontoen din.
Fikk du fjernet pakken, eller fikk du en feilmelding om pakkenavnet (f.eks. target not found)?
AI-svar kan inneholde feil. Finn ut mer
pacman feil: valget ble ikke funnet: gemini-cli
Kjør pacman -Qo /usr/bin/gemini i terminalen for å finne ut hvilket pakkenavn programmet ligger under (ofte nodejs-gemini-cli eller gemini-cli-bin fra AUR).
Når du har kjørt den kommandoen, får du opp en linje som sier /usr/bin/gemini is owned by [pakkenavn] [versjon].
Slik gjør du:

    Finn pakkenavnet:
    bash

    pacman -Qo /usr/bin/gemini

    Vær forsiktig når du bruker koden
    Fjern pakken med navnet som dukker opp (bytt ut PAKKENAVN med navnet du fikk i steg 1):
    bash

    sudo pacman -Rns PAKKENAVN

    Vær forsiktig når du bruker koden
    (Hvis pacman -Qo sier «No package owns /usr/bin/gemini», ble filen lagt der manuelt eller av sudo npm, og kan slettes med sudo rm /usr/bin/gemini.)
    Installer det nye verktøyet (Antigravity CLI):
    bash

    curl -fsSL https://antigravity.google | bash

    Vær forsiktig når du bruker koden

Hvilket pakkenavn dukket opp da du kjørte pacman -Qo /usr/bin/gemini?
AI-svar kan inneholde feil. Finn ut mer
feil: Ingen pakke eier /usr/bin/gemini
Da ble filen installert manuelt (eller med sudo npm), og du kan trygt fjerne den med sudo rm /usr/bin/gemini og sudo npm uninstall -g @google/gemini-cli.
Kjør disse to kommandoene i terminalen for å rydde opp alt:

    Fjern global npm-pakke (hvis installert med sudo):
    bash

    sudo npm uninstall -g @google/gemini-cli

    Vær forsiktig når du bruker koden
    Slett selve filen hvis den fortsatt ligger igjen:
    bash

    sudo rm -f /usr/bin/gemini

    Vær forsiktig når du bruker koden

Installer det nye verktøyet
Nå som det gamle er borte, installerer du Google Antigravity CLI med:
bash

curl -fsSL https://antigravity.google | bash

Vær forsiktig når du bruker koden
Etterpå er det bare å åpne et nytt terminalvindu (eller kjøre source ~/.bashrc / source ~/.zshrc), skrive agy og logge inn.
Fikk du fjernet den gamle filen og startet installasjonen av agy, eller dukker det opp noen nye feilmeldinger?
AI-svar kan inneholde feil. Finn ut mer
før jeg installere den må spørre om den er like god som gemini eller den AI jeg bruker gjennom chromium?
Ja, Antigravity CLI bruker nøyaktig de samme Gemini-modellene som i nettleseren, men er mye bedre og kraftigere enn gamle Gemini CLI fordi den kan jobbe direkte med filene og kommandoene på PC-en din. 
Google Antigravity +2
Det er den offisielle etterfølgeren som Google bygget for å erstatte det gamle verktøyet. 
Google for Developers Blog +1
Slik er den sammenlignet med alternativene:
Egenskap	Antigravity CLI (agy)	Gamle Gemini CLI	Gemini i nettleser (Chromium)
AI-modeller	Nyeste Gemini-modeller (f.eks. Gemini 4 og 3.8)	Eldre modeller (støtte er lagt ned)	Nyeste Gemini-modeller
Tilgang til PC-en	Kan lese/redigere filer og kjøre terminal-kommandoer direkte	Begrenset og tregere	Ingen tilgang (du må kopiere og lime inn manuelt)
Hastighet og flyt	Svært rask og kan kjøre oppgaver i bakgrunnen	Ofte tregere og mer ustabil	Rask til vanlig chat, men tungvint til koding
Kort oppsummert:

    Bedre enn gamle Gemini CLI: Den er raskere, støtter bakgrunnsoppgaver og er spesielt tilpasset moderne koding og systemarbeid i terminalen. 
    Google Antigravity +1
    Annerledes enn i Chromium: I nettleseren får du bare tekstsvar du må kopiere selv. I Antigravity CLI kan AI-en faktisk opprette filer, redigere koden i cohai_os-mappen din og kjøre tester for deg mens du ser på. 
    The New Stack
    Én ulempe å vite om: Fordi den gjør mer avansert arbeid i bakgrunnen, bruker den opp gratis-kvoten raskere på store oppgaver enn vanlig nettprat. 
    YouTube· Byte-Size AI Learning Hub

Vil du kjøre installasjonskommandoen for agy nå, eller vil du vite mer om hvordan gratis-kvoten fungerer før du setter i gang?
AI-svar kan inneholde feil. Finn ut mer

    The New Stack
    Gemini CLI vs. Antigravity: What works, not the spec sheet - The New Stack
    June 20, 2026 — Google shut down Gemini CLI, replacing it with the closed-source Go binary Antigravity CLI (agy). Antigravity experienced zero 503...
    Augment Code
    Google Antigravity vs Gemini CLI: Agent
    January 30, 2026 — Antigravity uses Gemini models for reasoning and specialized agent roles, with the exact model mix depending on the current platfo...
    YouTube· Byte-Size AI Learning Hub
    Gemini CLI vs Antigravity CLI: Which AI Coding Tool Wins in ...
    7. juli 2026 — gemini CLI is headless friendly with a simple API. Gemini simply describes edits it cannot make the cost divide is stark. the lega...
    8:16

da kan vi fortsette med antigravity installasjon og bruk?
Kjør installasjonsskriptet i terminalen din nå, og start programmet med kommandoen agy etterpå.
Her er hele prosessen fra installasjon til du har sendt din første melding:
1. Installer Antigravity CLI
Lim inn og kjør denne kommandoen i terminalen:
bash

curl -fsSL https://antigravity.google | bash

Vær forsiktig når du bruker koden
2. Oppdater terminalen og start agy
Når installasjonen er ferdig, må terminalen laste inn den nye kommandoen. Kjør:
bash

exec $SHELL
agy

Vær forsiktig når du bruker koden
(Hvis du får agy: command not found, lukk terminalvinduet helt og åpne et nytt.)
3. Logg inn med Google-kontoen din

    Når agy starter for første gang, velger du Sign in with Google.
    En nettleserfane (Chromium) åpnes automatisk – logg inn med Google-kontoen din og trykk godkjenn.
    Gå tilbake til terminalen. Nå skal det stå et skrivefelt (>) nederst hvor du kan skrive.

4. Kom i gang med de viktigste kommandoene
Når du er inne i agy, kan du bruke den akkurat som vanlig chat, eller gi den oppgaver i mappen du står i (cohai_os):

    Spør om prosjektet ditt: Skriv f.eks. "Hvilke filer ligger i denne mappen, og hva gjør koden?" (Den vil spørre deg om lov før den leser eller endrer filer).
    Se alle hurtigkommandoer: Skriv /help
    Bytt AI-modell: Skriv /model
    Avslutt programmet: Skriv /exit (eller trykk Ctrl + C to ganger)

Kjør installasjonskommandoen nå og gi beskjed når du har fått opp skrivefeltet i agy (eller lim inn teksten hvis det dukker opp en feilmelding).
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os]$ curl -fsSL https://antigravity.google | bash
bash: linje 1: syntaksfeil ved «<», som er et uforventet symbol
bash: linje 1: `<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><!-- Anti-FOUC masking style: hides text elements while non-default language strings hydrate --><style>'
curl: (23) Failure writing output to destination, passed 1378 returned 1130
Du manglet /cli/install.sh på slutten av nettadressen – kjør den fullstendige lenken curl -fsSL https://antigravity.google/cli/install.sh | bash. 
Google Antigravity +1
Fordi du bare kjørte https://antigravity.google, lastet curl ned selve forsiden (HTML-koden) i stedet for installasjonsskriptet, som fikk bash til å gi syntaksfeil.
Kjør denne nøyaktige kommandoen i terminalen:
bash

curl -fsSL https://antigravity.google/cli/install.sh | bash

Vær forsiktig når du bruker koden
(Tips: Bruk kopier-knappen oppe til høyre i kodeboksen her, så er du sikker på at hele adressen følger med.)
Når installasjonen er ferdig:

    Last inn terminalen på nytt og start programmet:
    bash

    exec $SHELL
    agy

    Vær forsiktig når du bruker koden
    Velg Sign in with Google og logg inn i nettleseren når den åpner seg. 
    CodeAgentSwarm

Kjør den fullstendige kommandoen nå og gi beskjed om installasjonen går gjennom eller om det dukker opp en ny melding.
AI-svar kan inneholde feil. Finn ut mer

    Google Antigravity
    Get started | Google Antigravity Docs
    Install the Antigravity CLI ( agy ) binary using the automated installer for your operating system: macOS / Linux … https://antigr...
    Google Antigravity
    Download
    Describe what you need, and Antigravity handles the rest. * macOS curl -fsSL https://antigravity.google/cli/install.sh | bash * Li...
    CodeAgentSwarm
    How to Install Antigravity CLI on Linux (Ubuntu, Debian, Fedora)
    5. okt. 2026 — Open a terminal, run "curl … then type "agy" inside a project folder and sign in with your Google account. In this guide we cover ...

installasjon gikk OK, og samme med logging. Og nå står markøren og blinker. Det står auto. Hva skal jeg gjøre videre?
Nå er du helt inne og klar! Skriv bare det du lurer på eller vil ha hjelp til rett inn i terminalen og trykk Enter.
At det står auto nederst betyr bare at Antigravity automatisk velger den beste Gemini-modellen (som Gemini 4 Neon eller Hydrogen) for oppgaven du gir den.
Slik bruker du det i praksis:

    Spør som i en vanlig chat: Skriv f.eks. "Hei, forklar hva du kan hjelpe meg med" og trykk Enter.
    Jobb med prosjektet ditt (cohai_os): Siden du startet programmet inne i cohai_os-mappen, kan du skrive "Se gjennom filene i denne mappen og gi meg en oppsummering" (den vil alltid be deg om lov før den leser eller endrer filer).
    Nyttige hurtigkommandoer:
        /help – viser alle tilgjengelige kommandoer og snarveier.
        /model – lar deg bytte modell manuelt hvis du ikke vil bruke auto.
        /exit – avslutter Antigravity CLI når du er ferdig.

Har du en konkret oppgave du vil teste i cohai_os-mappen nå (f.eks. skrive kode, feilsøke eller automatisere noe), så kan jeg foreslå en god startkommando?
AI-svar kan inneholde feil. Finn ut mer
hva hvis jeg vil at den skal se cohai_os mappen og sjekke mappe og fil struktur og lagre den logging for videre plan?
Skriv en konkret instruksjon rett inn i agy-prompten og be den kartlegge cohai_os-mappen og lagre resultatet i en egen fil (f.eks. PROSJEKT_OVERSIKT.md).
Antigravity CLI har innebygd tilgang til mappen du startet programmet fra (cohai_os), så den kan både utforske alle undermapper, lese filer og opprette et dokument for deg.
Kopier og lim inn denne meldingen i terminalen (agy):

    Gå gjennom hele mappe- og filstrukturen i denne mappen (cohai_os). Analyser hva som finnes her, hva de viktigste filene gjør, og lag en ryddig oversikt. Lagre hele denne kartleggingen i en ny fil som heter PROSJEKT_OVERSIKT.md i rotmappen slik at vi kan bruke den som grunnlag for videre planlegging.

Hva som skjer når du trykker Enter:

    Den ber om tillatelse: Før agy lister ut filer, leser kode eller oppretter PROSJEKT_OVERSIKT.md, vil den stoppe opp og spørre deg om lov i terminalen.
    Du godkjenner: Trykk Enter (eller velg Allow / Always allow) for å la den jobbe.
    Resultatet lagres: Når den er ferdig, ligger PROSJEKT_OVERSIKT.md lagret på disken din, og du kan si til den: "Basert på PROSJEKT_OVERSIKT.md, hva bør være neste steg i planen?"

(Tips: Du kan også lagre en GEMINI.md eller AGENTS.md-fil i prosjektmappen senere – dette er en fil Antigravity leser automatisk hver gang du starter programmet, slik at den alltid husker konteksten og reglene for prosjektet ditt).
Si ifra når du har kjørt kommandoen i agy, eller fortell hva cohai_os-prosjektet ditt går ut på hvis du vil ha hjelp til å formulere neste steg i planen.
AI-svar kan inneholde feil. Finn ut mer
jeg har en fil med log fra forrige AI, kan jeg be agy om å lese den for at vi fortsette med det vi holdt på?
Ja, det kan du absolutt gjøre! Bare oppgi filnavnet i meldingen din til agy, så leser den loggen og fortsetter akkurat der dere slapp.
Hvis loggfilen allerede ligger inne i cohai_os-mappen (eller en undermappe), trenger du bare å nevne navnet på den.
Kopier og tilpass denne meldingen i agy:

    Les filen [NAVN_PÅ_LOGGFIL] som ligger i denne mappen. Oppsummer kort hva vi holdt på med sist, sjekk nåværende mappe- og filstruktur i cohai_os opp mot det som står i loggen, og foreslå hva vårt neste steg bør være.

(Bytt ut [NAVN_PÅ_LOGGFIL] med det faktiske navnet, f.eks. logg.txt eller chat_historikk.md. Hvis du ikke husker nøyaktig filnavn, kan du bare skrive «loggfilen som ligger i mappen», så finner den filen selv.)
Tips hvis filen ligger et annet sted på PC-en:

    Skriv inn hele filstien, for eksempel: Les filen ~/Nedlastinger/logg.txt ...
    Eller kopier loggfilen inn i cohai_os-mappen først.

Har du navnet eller filstien på loggfilen, eller vil du ha hjelp til å formulere en fast instruksjonsfil (AGENTS.md) slik at agy alltid husker reglene og fremdriften i prosjektet?
AI-svar kan inneholde feil. Finn ut mer
Nå jobber agy med filen. Men må jeg logge på hver gang jeg bruker agy?
Nei, du trenger ikke logge på hver gang – innloggingen lagres automatisk lokalt på PC-en din.
Neste gang du åpner terminalen og skriver agy, starter den rett opp og er klar til bruk med én gang.
De eneste gangene du må logge inn på nytt er hvis:

    Innloggingstokenet utløper av sikkerhetsgrunner etter lang tid (vanligvis flere uker eller måneder).
    Du sletter konfigurasjonsmappen for Antigravity i hjemmemappen din (~/.antigravity eller ~/.config/antigravity).
    Du bevisst logger ut ved å kjøre /logout eller en tilsvarende kommando.

Fikk agy lest ferdig loggfilen og gitt deg en god oppsummering av prosjektet, eller dukket det opp noen spørsmål underveis?
AI-svar kan inneholde feil. Finn ut mer
Nå er agy lest ferdig filen og kom med en del forslag. Mitt spørsmål er: kan jeg ta med agy til en annen PC, med samme log vi har jobbet med?
Ja, du kan bruke agy på så mange PC-er du vil med samme Google-konto, men selve prosjektfilene og loggene lagres lokalt på PC-en og må overføres (f.eks. via GitHub eller en minnepinne) til den andre maskinen.
Selve programmet og kvoten din er knyttet til Google-kontoen din i skyen, mens arbeidet ditt ligger i cohai_os-mappen på harddisken.
Slik flytter du arbeidet til en annen PC:

    Be agy lagre dagens økt først:
    Før du lukker programmet på denne PC-en, skriv til agy:

        Oppdater loggfilen (eller lagre en ny fil STATUS_LOGG.md) med alt vi har gått gjennom, besluttet og planlagt i dag, slik at jeg kan ta med meg mappen til en annen PC og fortsette der vi slapp.

    Overfør cohai_os-mappen til den andre PC-en:
        Beste metode (Git / GitHub): Hvis du bruker Git, gjør du bare git push fra denne PC-en og git pull på den andre. Da får du automatisk med deg all kode og alle logger.
        Enkel metode (Minnepinne / Sky): Kopier hele cohai_os-mappen over på en USB-pinne, Google Drive eller lignende, og legg den inn på den andre PC-en.
    Installer og start agy på den nye PC-en:
        Installer agy på den andre PC-en og logg inn med samme Google-konto.
        Åpne terminalen inne i cohai_os-mappen på den nye PC-en, start agy, og skriv:

            Les STATUS_LOGG.md og prosjektfilene i denne mappen, så fortsetter vi der vi slapp.

Bruker du Git/GitHub for cohai_os-prosjektet ditt, eller ønsker du en rask forklaring på hvordan du kan sette det opp slik at filene alltid er synkronisert mellom PC-ene dine?
