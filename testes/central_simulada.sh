#!/usr/bin/env bash
# =============================================================================
#  Teste de comunicação MQTT: faz o papel da Central (RFC 001) e confere o que
#  o módulo 2 publica. Algumas etapas pedem que alguém use o teclado.
#
#  Uso:   ./testes/central_simulada.sh [broker]      (padrão: 192.168.2.100)
#  Exige: mosquitto_pub e mosquitto_sub (pacote mosquitto / mosquitto-clients)
#
#  ATENÇÃO: publica mensagens retidas em jogo/estado, jogo/serial e
#  jogo/modulo/ativo. Rode com a Central real DESLIGADA (ou em um broker
#  próprio). No fim, o script deixa esses tópicos como após um RESET.
# =============================================================================
set -u

BROKER="${1:-192.168.2.100}"
ID=2
SERIAL="B4-93"  # termina em ímpar: dá para conferir o serial no rodapé
LOG="$(mktemp)"
PASSOU=0
FALHOU=0

for cmd in mosquitto_pub mosquitto_sub; do
  command -v "$cmd" >/dev/null || { echo "Falta o comando $cmd (instale o mosquitto)."; exit 2; }
done

pub()        { mosquitto_pub -h "$BROKER" -t "$1" -m "$2"; }
pub_retido() { mosquitto_pub -h "$BROKER" -r -t "$1" -m "$2"; }

# Tudo que o módulo publica vai para o LOG ("tópico payload", um por linha)
mosquitto_sub -h "$BROKER" -v -t "jogo/modulo/$ID/#" >"$LOG" &
SUB=$!
TEMPO_PID=""

limpar() {
  [ -n "$TEMPO_PID" ] && kill "$TEMPO_PID" 2>/dev/null
  # Estado de lobby, igual ao que a Central deixa após RESET
  pub_retido jogo/estado RESET
  pub_retido jogo/modulo/ativo 0
  pub_retido jogo/serial -----
  kill "$SUB" 2>/dev/null
  rm -f "$LOG"
}
trap limpar EXIT

# esperar "<tópico> <payload>" <segundos>: 0 se a linha aparecer no LOG
esperar() {
  local i
  for ((i = 0; i < $2 * 10; i++)); do
    grep -qxF "$1" "$LOG" && return 0
    sleep 0.1
  done
  return 1
}

# esperar_prefixo "<início da linha>" <segundos>: mostra a linha encontrada
esperar_prefixo() {
  local i
  for ((i = 0; i < $2 * 10; i++)); do
    grep -m1 "^$1" "$LOG" && return 0
    sleep 0.1
  done
  return 1
}

resultado() {  # resultado <0|1> <descrição>
  if [ "$1" -eq 0 ]; then echo "  [PASSOU] $2"; PASSOU=$((PASSOU + 1))
  else                    echo "  [FALHOU] $2"; FALHOU=$((FALHOU + 1)); fi
}

conferir_tela() {  # pergunta a quem está olhando o display
  local r
  read -r -p "  $1 (s/n) " r
  [ "$r" = "s" ] || [ "$r" = "S" ]
  resultado $? "$1"
}

pausa() { read -r -p "  >> $1 e aperte Enter "; }

echo "== Central simulada no broker $BROKER =="

echo "1. Registro de presença"
pausa "Ligue (ou reinicie) a placa"
esperar "jogo/modulo/$ID/status ONLINE" 30
resultado $? "módulo publicou ONLINE em jogo/modulo/$ID/status"

echo "2. Início da partida, fora da nossa vez"
pub_retido jogo/serial "$SERIAL"
pub_retido jogo/modulo/ativo 0
pub_retido jogo/estado START
sleep 1
conferir_tela "Tela mostra AGUARDE e 'SN: $SERIAL' no rodapé?"

echo "3. Dica recebida de outro grupo (Grupo 4)"
pub "jogo/modulo/$ID/dica/4" "Teste: dica do Grupo 4"
sleep 1
conferir_tela "Tela mostra a dica 'Teste: dica do Grupo 4' (origem G4)?"

echo "4. Nossa vez"
( t=300; while [ $t -ge 0 ]; do pub jogo/tempo "$t"; t=$((t - 1)); sleep 1; done ) &
TEMPO_PID=$!
pub_retido jogo/modulo/ativo "$ID"
sleep 1
conferir_tela "Rodada liberada, tempo vindo da Central (~300 s) e rodapé 'G4: ...'?"

echo "5. Envio da nossa dica"
pausa "Aperte A no teclado"
linha=$(esperar_prefixo "jogo/modulo/$ID/dica Soma digitos: " 10)
resultado $? "dica publicada em jogo/modulo/$ID/dica (${linha:-nada recebido})"
conferir_tela "Tela mostrou só 'Dica enviada!' (sem a dica em si)?"
pausa "Aperte A de novo"
sleep 2
[ "$(grep -c "^jogo/modulo/$ID/dica " "$LOG")" -eq 1 ]
resultado $? "dica não foi reenviada (só uma vez por partida)"

echo "6. Senha errada"
pausa "Digite uma senha ERRADA (4 dígitos)"
esperar "jogo/modulo/$ID/evento ERROR" 10
resultado $? "módulo publicou ERROR"
conferir_tela "Tela mostrou 'Senha errada!' e travou o teclado por ~3 s?"

echo "7. Senha certa (aparece no Monitor Serial: 'Rodada: ... senha XXXX')"
pausa "Digite a senha CERTA"
esperar "jogo/modulo/$ID/evento SOLVED" 10
resultado $? "módulo publicou SOLVED"
conferir_tela "Tela mostra DESARMADO! e a dica do G4 continua visível?"

echo "8. Fim da partida"
pub_retido jogo/modulo/ativo 0
pub_retido jogo/estado VICTORY
sleep 1
conferir_tela "Tela mostra VITORIA! com os pontos?"
pub_retido jogo/estado RESET
sleep 1
conferir_tela "Após RESET voltou para a tela inicial?"

echo
echo "Mensagens publicadas pelo módulo durante o teste:"
sed 's/^/  /' "$LOG"
echo
echo "Resultado: $PASSOU passaram, $FALHOU falharam"
[ "$FALHOU" -eq 0 ]
