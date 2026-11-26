# isra: versão própria do MeshCore Solo para o Wio Tracker L1

Firmware para o Seeed Wio Tracker L1: o [MeshCore Solo](https://github.com/MarekZegare4/MeshCore-Solo) oficial com algumas alterações por cima (isra).

- Ramo **`isra`**: a versão que vai para o rádio. Um commit por alteração, por cima da versão oficial indicada em `.isra-base`.
- Ramo **`upstream`**: a versão oficial em que a `isra` assenta, sem alterações.
- `.isra-version`: o nome da versão (aparece no aparelho e no nome do UF2).

Versão atual: **v2.3.0-isra3**, sobre o Solo **v2.3.0**.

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

Uma mensagem enviada pelo teclado do aparelho passa a aparecer na MeshCore One, na conversa certa, como "texto · enviada pelo Wio" (num canal, "Nome: texto · enviada pelo Wio"). Fica só na fila da app em RAM: nada vai para o ar nem para a flash, e perde-se se o rádio ficar sem corrente antes de a app ligar.

- Limite: a app mostra-a como recebida (do lado esquerdo, com notificação). Para aparecer como enviada é preciso suporte na app: proposto na MeshCore One #506 e em meshcore-dev/MeshCore#3225.
- Só minha (não proposta ao Solo nesta forma).

### 4. Posição do telemóvel para a telemetria ("Phone pos")

Opção no aparelho: **Settings › Telemetry › Phone position** ("Phone pos"), consola `telemetry.loc.phone`, desligada por omissão.

Quando a MeshCore One envia um advert, manda primeiro a posição do iPhone. Com a opção ligada, essa posição responde aos pedidos de localização em vez de acordar o GPS: dentro de casa há sempre posição e o GPS do rádio poupa bateria.

- Só em RAM: nunca num advert, nunca gravada. Só na telemetria, com as permissões de sempre.
- Vale 32 min com o Bluetooth ligado; se o Bluetooth cair, um ciclo do GPS (16 min) desde que chegou, e o GPS acorda logo (um fix novo substitui-a).
- Com o GPS desligado no aparelho, nenhuma posição.
- Para a app enviar a posição, o rádio diz-lhe (só pelo Bluetooth) que a política de adverts é 2; os adverts continuam sem posição. Mudar "Advert pos" só no aparelho.
- Uma posição sem advert nos 10 s seguintes foi escrita à mão e é gravada como antes.
- Na app: Localização → Fonte de GPS = Telemóvel, Atualizar automaticamente e Partilhar ligados. Escolher a fonte desliga o GPS do rádio: voltar a ligá-lo no aparelho.
- Documentação completa em `docs/solo/settings.md` (Privacy › Phone pos). Teste unitário: `test/test_phone_pos`.
- Testar: advert Zero-hop pela app; um contacto de confiança pede a telemetria e recebe a posição do iPhone (altitude 0); `meshcli … get advert_loc_policy` por USB continua 0.
- Estado no Solo: não proposto. O truque da política dificilmente seria aceite; a solução limpa é a app enviar a posição só para a telemetria.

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

A Action **isra - nova versão do Solo?** vê todos os dias se saiu versão nova. Se sim, tenta reaplicar a `isra` por cima, só dentro da Action, e abre uma issue a dizer se reaplica sem conflitos ou onde choca. Não envia nem instala nada.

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
