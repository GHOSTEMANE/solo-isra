# isra: versão própria do MeshCore Solo para o Wio Tracker L1

Firmware para o Seeed Wio Tracker L1: o [MeshCore Solo](https://github.com/MarekZegare4/MeshCore-Solo) oficial com algumas alterações por cima (isra).

- Ramo **`isra`**: a versão que vai para o rádio. Um commit por alteração, por cima da versão oficial indicada em `.isra-base`.
- Ramo **`upstream`**: a versão oficial em que a `isra` assenta, sem alterações.
- `.isra-version`: o nome da versão (aparece no aparelho e no nome do UF2).

Versão atual: **v2.3.0-isra4**, sobre o Solo **v2.3.0**.

As alterações 3 e 4 usam o protocolo isra (`docs/isra-protocol.md`, revisão 2): um comando privado, 0xE1, que só uma app que o conheça (a MeshCore One com as alterações isra) usa. A app diz no início de cada ligação o que sabe fazer (HELLO), por ligação; o rádio só lhe manda o que ela pediu. Na resposta ao HELLO o rádio diz o estado do aparelho (Phone pos, GPS, GPS pwr) e a política de posição nos adverts; quando um deles muda (no aparelho, na consola ou por outra ligação) avisa cada app com o protocolo (STATE, 0xE1 0x11), no máximo uma vez por segundo, para a app nunca mostrar um estado velho. Uma app sem isto (a MeshCore One da App Store, a app oficial, a meshcli) não o envia e funciona como no Solo oficial; num rádio sem a isra, a MC1 isra recebe "comando desconhecido" e desliga tudo isto.

## As alterações

### 1. `set dutycycle` corrigido

No Solo v2.3.0 o comando respondia OK mas não aplicava o valor (o rádio ficava em 50 % de tempo de emissão). Agora aceita 1 a 100 e recusa o resto.

- Estado no Solo: aceite no `dev` (#69). Desaparece desta lista quando sair a versão que o traz.
- Testar: `meshcli … cli "set dutycycle 10"` → OK e `get dutycycle` = 10.0%; `set dutycycle 0` → erro.

### 2. Posição na telemetria com o GPS a poupar bateria

Com "GPS pwr" ligado, o GPS dorme entre leituras e o Solo deixava de enviar a posição nos pedidos de telemetria. Agora envia o último fix do GPS enquanto tiver menos de dois ciclos mais dois minutos (32 min com 15 min). Nunca uma posição escrita à mão, nunca 0,0.

- Estado no Solo: aceite no `dev` (#70 e #71).
- Testar: fix na rua, depois um contacto de confiança pede a telemetria com o GPS já a dormir: chega a posição.

### 3. Mensagens escritas no aparelho aparecem na app

Uma mensagem enviada pelo teclado do aparelho (ou o SOS) passa a aparecer na app, na conversa certa. Fica só na fila da app em RAM: nada vai para o ar nem para a flash, e perde-se se o rádio ficar sem corrente antes de a app ligar.

- Com uma app que conhece o protocolo isra: aparece como **enviada**, sem notificação, com o estado de entrega (enviada, entregue com o tempo de ida e volta, a repetir, falhada). Tramas SENT_DM, SENT_CHANNEL e SENT_STATUS (0xE1 0x20/0x21/0x22: as tramas 30/31/32 da proposta `protocolo-mensagens-do-aparelho.md`, passadas para dentro do 0xE1 na revisão 2 para nunca chocarem com códigos novos do MeshCore); uma mensagem direta escrita no aparelho tem hora única e sempre ímpar (`getCurrentTimeUnique` subida ao segundo ímpar seguinte; a MC1 isra usa horas pares nas dela, por isso a mesma mensagem enviada pelos dois no mesmo segundo nunca tem o mesmo código de confirmação) e a confirmação chega também em direto (0x82).
- Com qualquer outra app: como na isra2, recebida, com notificação, "texto · enviada pelo Wio" (num canal, "Nome: texto · enviada pelo Wio"); os estados de entrega não lhe chegam.
- A fila decide no momento em que cada app a lê, ligação a ligação, por isso uma mensagem escrita com a app desligada chega certa à app que ligar depois.
- Com a fila da app cheia (128 lugares no Wio), sai primeiro a cópia mais antiga de uma mensagem do aparelho, depois a mensagem de canal mais antiga; um estado de entrega (SENT_STATUS) nunca tira o lugar a nada (perde-se ele).
- O que uma app pediu no HELLO fica com a ligação Bluetooth dela: se cair e ligar outra app (mesmo que entre duas voltas do ciclo principal), o rádio conta a ligação nova e esquece o pedido da anterior.
- Testar: com a MeshCore One da App Store, uma DM escrita no aparelho aparece como na isra2. Com a MC1 isra, aparece do lado enviado e passa a entregue quando chega a confirmação.
- Estado no Solo: não proposto nesta forma (proposta geral na MeshCore One #506 e em meshcore-dev/MeshCore#3225).

### 4. Posição do telemóvel para a telemetria ("Phone pos")

Opção no aparelho: **Settings › Telemetry › Phone position** ("Phone pos"), consola `telemetry.loc.phone`, desligada por omissão.

Com o GPS a poupar bateria ("GPS pwr"), a posição que a app manda responde aos pedidos de localização em vez de acordar o GPS: dentro de casa há sempre posição e o GPS do rádio poupa bateria.

- **Mudou na isra4:** a app manda a posição pelo comando próprio (PHONE_POS, com altitude, precisão e idade) e o rádio pede-a quando precisa (POSITION REQUEST: quando a app liga, e quando não tem posição ou ela tem um intervalo do GPS, no máximo uma vez por minuto). Saiu o truque da isra3: o rádio já não diz à app que a política de adverts é 2, já não segura posições à espera de um advert, e o comando 14, o SELF_INFO e as definições voltam a ser exatamente os do Solo.
- **Por isso a MeshCore One da App Store já não dá a posição do iPhone:** os contactos de confiança recebem só a posição do GPS do rádio (último fix com menos de dois ciclos). A posição do iPhone só chega com a MC1 isra.
- Só em RAM: nunca num advert, nunca gravada, nunca a posição do próprio rádio. Só na telemetria, com as permissões de sempre. Nunca 0,0. Altitude só se o telemóvel a der (senão 0).
- Vale 32 min contados da hora do fix no telemóvel (2 × intervalo + 2 min) com o Bluetooth ligado; se o Bluetooth cair, um ciclo do GPS mais 1 min (16 min) e o GPS acorda logo. A telemetria dá a mais recente das duas (GPS ou telemóvel).
- Recusada (erro) com a opção desligada, o GPS desligado ou o GPS sem poupança; e com 0,0, fora dos limites, precisão pior que 1000 m ou idade acima de 600 s.
- Documentação em `docs/solo/settings.md` (Privacy › Phone pos). Testes unitários: `test/test_phone_fix` e `test/test_isra_proto`.
- Testar: com a MC1 isra ligada por Bluetooth, um contacto de confiança pede a telemetria e recebe a posição do iPhone (com altitude); `meshcli … get advert_loc_policy` continua 0 e a posição do rádio (Settings › Privacy › Position) não muda.
- Estado no Solo: não proposto.

## Compilar

```
FIRMWARE_VERSION="$(cat .isra-version)" bash build.sh build-firmware WioTrackerL1_companion_solo_dual
pio test -e native
```

O UF2 fica em `out/`. A Action **isra - testar e compilar** faz o mesmo a cada envio para o ramo `isra` e guarda o UF2 como artefacto durante 30 dias.

## Instalar no rádio

Sempre por USB, nunca por Bluetooth.

1. Backup completo por USB (chave privada, canais, contactos, definições). Os backups ficam no Mac, nunca neste repositório.
2. Duplo clique no RST → unidade TRACKER L1 → copiar o UF2 (sem apagar a flash).
3. Tirar o cabo e desligar o interruptor 15 s (o rádio fica nos três pontos depois de instalar). Nunca reiniciar por software.
4. Conferir contra o backup: identidade, canais, contactos com flags, definições e rádio.

## Quando sai uma versão nova do Solo

A Action **isra - nova versão do Solo?** vê todos os dias se saiu versão nova. Se sim, tenta reaplicar a `isra` por cima, só dentro da Action. Com conflitos, abre uma issue a dizer onde choca. Sem conflitos, corre os testes, compila o UF2 e abre uma issue com a ligação para o descarregar (artefacto da execução, 30 dias) e o SHA-256; a issue chega por email. O ramo `isra` não muda e nada é instalado: instala-se à mão por USB e depois atualiza-se o ramo (ver abaixo). Para ver o caminho todo a funcionar: Run workflow com "teste" ligado (compila sobre a versão atual; issue com "[teste]").

À mão:

```
git clone https://github.com/GHOSTEMANE/solo-isra.git && cd solo-isra       # uma vez
git remote add solo https://github.com/MarekZegare4/MeshCore-Solo.git       # uma vez
git fetch solo --tags
git checkout isra
git rebase --onto vX.Y.Z "$(cat .isra-base)" isra   # os commits que o Solo já tem desaparecem
echo vX.Y.Z > .isra-base ; echo vX.Y.Z-isra1 > .isra-version
git branch -f upstream vX.Y.Z
```

Depois: compilar, testar, rever este ficheiro (tirar o que o Solo já tem), enviar os dois ramos (`git push --force-with-lease origin isra upstream`), backup e instalar.
