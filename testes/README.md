# Testes — Grupo 2 (Senha Química)

Três testes, do mais simples ao integrado:

| Teste | O que prova | Precisa de |
|-------|-------------|------------|
| 1. Lógica no PC | regra da senha, tabela periódica e sorteio por nível | `g++` |
| 2. Roteiro local | jogo standalone na placa, sem rede | placa + teclado |
| 3. Central simulada | comunicação MQTT com a Central (RFC 001) | placa + broker + `mosquitto` |

## 1. Lógica no PC

Compila `Desafio.cpp` e `Elementos.cpp` no computador, com um `Arduino.h`
falso (`testes/Arduino.h`). A partir da raiz do repositório:

```sh
g++ -std=c++17 -Wall -I testes -I teclado_com_display testes/teste_logica.cpp teclado_com_display/Desafio.cpp teclado_com_display/Elementos.cpp -o teste_logica && ./teste_logica
```

Saída esperada:

```
ok  senha calculada a partir dos elementos
ok  simbolos da tabela periodica
ok  sorteio: 4 digitos, elementos dentro do limite de cada nivel
TODOS OS TESTES PASSARAM
```

Confere o exemplo do README (`Ne C B` → `1065`), símbolos fora do intervalo
(`?`) e 25 000 desafios sorteados (5 000 por nível): todos com 4 dígitos,
elementos dentro do limite do nível e senha batendo com os elementos.

## 2. Roteiro local (standalone)

Placa sem Wi-Fi (ou com a Central desligada) e Monitor Serial a 115200 baud.
A senha certa de cada rodada aparece no log (`Rodada: nivel 1, vidas 3, senha 1065`).

| # | Ação | Resultado esperado |
|---|------|--------------------|
| 1 | Ligar a placa | Tela inicial com o recorde |
| 2 | Apertar `#` | Rodada: nível 1, 3 vidas, 60 s, símbolos na tela |
| 3 | Digitar 2 dígitos, apertar `D` | Apaga só o último |
| 4 | Apertar `*` | Apaga tudo |
| 5 | Apertar `A`, `B`, `C` | `A` mostra "Sem Central"; `B`/`C` não fazem nada |
| 6 | Digitar senha errada | "Senha errada!", perde 1 vida, teclado trava 3 s |
| 7 | Digitar durante a trava | Nada é digitado |
| 8 | Digitar a senha certa | "Desarmado!", pontos sobem, nível 2 com 55 s |
| 9 | Deixar o tempo acabar | "Tempo! Era XXXX", perde 1 vida, nova rodada |
| 10 | Perder as 3 vidas | Tela de fim de jogo com pontos e recorde |
| 11 | Apertar `#`, desligar e religar | Recorde continua na tela inicial |

## 3. Central simulada (MQTT)

`central_simulada.sh` faz o papel da Central: publica `START`, serial, turno,
tempo, uma dica do Grupo 4 e `VICTORY`/`RESET`, e confere o que o módulo
publica. Algumas etapas pedem para usar o teclado ou olhar o display.

> **Atenção:** o script publica mensagens retidas em `jogo/estado`,
> `jogo/serial` e `jogo/modulo/ativo`. Rode com a Central real desligada (ou
> em um broker próprio). No fim ele deixa esses tópicos como após um `RESET`.

```sh
sudo dnf install mosquitto        # Fedora; no Ubuntu: sudo apt install mosquitto-clients
./testes/central_simulada.sh 192.168.2.100
```

Para testar fora do laboratório, rode um broker no PC (`mosquitto -v`) e
coloque o IP do PC em `MQTT_BROKER` (`teclado_com_display/Config.h`).

Etapas conferidas:

1. `ONLINE` em `jogo/modulo/2/status`
2. `START` fora da vez: tela **AGUARDE** e `SN: B4-93`
3. Dica recebida em `jogo/modulo/2/dica/4` aparece na tela
4. `jogo/modulo/ativo = 2`: rodada liberada, tempo vindo de `jogo/tempo`
5. `A` publica `Soma digitos: N` em `jogo/modulo/2/dica`, só uma vez
6. Senha errada publica `ERROR` em `jogo/modulo/2/evento`
7. Senha certa publica `SOLVED`; a dica recebida continua na tela
8. `VICTORY` mostra a tela final; `RESET` volta à tela inicial

O script termina com `Resultado: N passaram, M falharam` e a lista de tudo que
o módulo publicou (sai com código 0 só se nada falhar).
